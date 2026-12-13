#!/usr/bin/env python3
"""Verdict mécanisme d'une session fair Xbox — exactement 3 lignes superviseur.

Usage : xbox-mechanism-verdict.py SESSION [--short] [--json]
        [--bootstrap N] [--delta-ms X] [--exclude NOM ...]
        xbox-mechanism-verdict.py --arms DIR_A DIR_B [--short] [--json]
        [--bootstrap N] [--delta-ms X]

SESSION contient A1/ B1/ B2/ A2/ (ABBA) ou A/ B/.
`--exclude NOM` (répétable) écarte une manche du pool (ex. B2 à scène
divergée : draws/flip divergent de plus de 12 % → manche exclue).
`--arms DIR_A DIR_B` compare deux manches choisies arbitraires
(Δ = DIR_B − DIR_A), au lieu du pool par bras.
Produit, dans l'ordre : les 3 lignes standard vb (`% ≥3 vb` puis `% ≥4 vb`
par bras, Δ B−A en points avec IC95 de Newcombe, verdict vb ;
docs/perf/VERDICT-VB.md), puis :
  1. `Δ draw/gap moyen`  : Δ moyen B−A (ms/image, et %) de la durée/image.
  2. `IC`                : IC bootstrap 95 % du Δ (bornes, exclut/inclut 0).
  3. `conclusion mécanisme` : mécanisme confirmé / non concluant.
Puis (sauf --short) un bloc de preuve détaillé. --json : même contenu en JSON
(champ `vb_lines` = les 3 lignes standard, `vb` = comptes/Δ détaillés).

Critère primaire (LIVE-POWER) : moyennes stables (±2–12 %), pas les spikes/min
(CV 35–55 %/manche). Métrique primaire = `gap` de frames.bin (GFRM1) ;
si `gap` est absent mais les lignes `framebudget:` du log sont présentes,
repli explicite sur `draw_ms`. Les trois composantes framebudget
(`draw_ms`, `wait_ms`, `submit_ms`) sont toujours détaillées quand présentes.

Méthode :
  - Fenêtre marche identique pour tous les bras : `ly-` +5,2 → +62,2 s
    (t_ly+at+5,0 .. t_ly+at+for) ; sans ly-, span observé, signalé.
  - Par manche et par bras (pool des manches du bras) : n, moyenne, médiane,
    écart-type, IC bootstrap 95 % de la moyenne.
  - Bootstrap par blocs circulaires (longueur 10 images, ala φ≈10/bursts de
    LIVE-POWER) : l'iid sous-estimerait l'incertitude. Graine fixe.
  - Δ apparié session = moyenne(B) − moyenne(A) sur les pools ; son IC par
    rééchantillonnages indépendants des deux bras (les images de manches
    différentes ne s'apparient pas image à image).
  - Images requises pour une précision δ : n = (1,96·σ/δ)² par bras
    (--delta-ms, défaut 1 ms/image).

Verdict : `mécanisme confirmé` si l'IC95 du Δ moyen exclut 0 ET |Δ| ≥ 1 ms/image ;
`non concluant` sinon (le signe est précisé : baisse = gain de durée).

Lignes vb (tête de sortie) : compteurs par image depuis GVBS1 apparié
(exact) sinon log `framebudget: vb=N` (exact) sinon `round(gap/16,6667 ms)`
(estimé, étiqueté) ; Δ refusé si les sources diffèrent entre bras.

Tolérant : tout absent/corrompu → `n/a`, jamais de traceback.
Stdlib uniquement. Lecture seule.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import random
import re
import struct
import sys

NA = "n/a"
ABBA = ("A1", "B1", "B2", "A2")
SIMPLE = ("A", "B")
BLOCK = 10            # longueur de bloc bootstrap (φ≈10, LIVE-POWER)
SEED = 20261213
DELTA_MIN_MS = 1.0    # |Δ| minimal pour « mécanisme confirmé » (ms/image)
Z95 = 1.96
ZVB = 1.959963984540054
VB_MS = 1000.0 / 60.0
MIN_POOL = 100  # effectif poolé minimal par bras pour conclure sur un Δ vb

GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")   # t, gap, draw, ... (80 o)
GVBS_REC = struct.Struct("<4q3q2Q2I")  # appariement éventuel (80 o)
REC_SIZE = 80

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_LY = re.compile(
    r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_FB = re.compile(r"framebudget:\s")
RE_FB_DRAW = re.compile(r"\bdraw_ms=([0-9]+(?:\.[0-9]+)?)")
RE_FB_WAIT = re.compile(r"\bwait_ms=([0-9]+(?:\.[0-9]+)?)")
RE_FB_SUBMIT = re.compile(r"\bsubmit_ms=([0-9]+(?:\.[0-9]+)?)")
FB_METRICS = (("draw_ms", RE_FB_DRAW), ("wait_ms", RE_FB_WAIT),
              ("submit_ms", RE_FB_SUBMIT))
RE_FB_VB = re.compile(r"\bvb=(\d+)\s+total_ms=")


def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def fmt_signed(v, nd=2):
    return NA if v is None else ("%+.*f" % (nd, float(v)))


def quantile(sorted_vals, q):
    if not sorted_vals:
        return None
    if len(sorted_vals) == 1:
        return sorted_vals[0]
    pos = q * (len(sorted_vals) - 1)
    lo = int(pos)
    hi = min(lo + 1, len(sorted_vals) - 1)
    frac = pos - lo
    return sorted_vals[lo] * (1.0 - frac) + sorted_vals[hi] * frac


def mean_sd(vals):
    n = len(vals)
    if n == 0:
        return None, None
    m = sum(vals) / n
    if n < 2:
        return round(m, 6), None
    var = sum((v - m) ** 2 for v in vals) / (n - 1)
    return round(m, 6), round(math.sqrt(var), 6)


def median_of(vals):
    if not vals:
        return None
    return quantile(sorted(vals), 0.5)


def n_required(sd, delta_ms):
    """Images pour une précision δ : n = (1,96·σ/δ)² (arrondi sup)."""
    if sd is None or delta_ms is None or delta_ms <= 0:
        return None
    return int(math.ceil((Z95 * sd / delta_ms) ** 2))


# ------------------------------------------------------- bootstrap par blocs

def _block_prefix(vals, block):
    """Préfixes des sommes de blocs circulaires (2n pour les fenêtres)."""
    n = len(vals)
    ext = vals + vals[:block - 1] if block > 1 else vals
    pref = [0.0]
    for v in ext:
        pref.append(pref[-1] + v)
    return pref


def _resample_mean(vals, pref, block, rng):
    """Moyenne d'un rééchantillon blocs circulaires, O(n/bloc)."""
    n = len(vals)
    total, remaining = 0.0, n
    while remaining > 0:
        ln = block if remaining >= block else remaining
        s = rng.randrange(n)
        total += pref[s + ln] - pref[s]
        remaining -= ln
    return total / n


def bootstrap_mean_ci(vals, n_iter, seed, block=BLOCK):
    """IC 95 % (percentiles 2,5/97,5) de la moyenne, blocs circulaires."""
    if not vals or len(vals) < 2 or n_iter < 20:
        return None
    blk = max(1, min(block, len(vals)))
    pref = _block_prefix(vals, blk)
    rng = random.Random(seed)
    means = sorted(_resample_mean(vals, pref, blk, rng) for _ in range(n_iter))
    return [round(quantile(means, 0.025), 4), round(quantile(means, 0.975), 4)]


def bootstrap_delta_ci(a_vals, b_vals, n_iter, seed, block=BLOCK):
    """IC 95 % de Δ = moy(B) − moy(A), rééchantillonnages indépendants."""
    if len(a_vals) < 2 or len(b_vals) < 2 or n_iter < 20:
        return None
    ba = max(1, min(block, len(a_vals)))
    bb = max(1, min(block, len(b_vals)))
    pa, pb = _block_prefix(a_vals, ba), _block_prefix(b_vals, bb)
    rng = random.Random(seed)
    diffs = sorted(
        _resample_mean(b_vals, pb, bb, rng) - _resample_mean(a_vals, pa, ba, rng)
        for _ in range(n_iter))
    return [round(quantile(diffs, 0.025), 4), round(quantile(diffs, 0.975), 4)]


# ------------------------------------------------------------------- sources

def parse_frames_gaps(path):
    """([(t, gap_ms, nb_vb|None)], notes, paired) depuis frames.bin GFRM1.

    Même logique que xbox-spike-verdict.py : paires adjacentes
    GFRM1[n]/GVBS1[n] vérifiées → blocs pairs ; sinon GFRM1 seul.
    Retourne (records, notes, paired) ; records=[] si inexploitable.
    """
    notes = []
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except Exception as exc:
        return [], ["frames.bin illisible (%s)" % exc], False
    if len(data) < 8 or data[:8] != GFRM_MAGIC:
        return [], ["frames.bin sans en-tête GFRM1 (lu %r)" % data[:8]], False
    body = data[8:]
    nblocks = len(body) // REC_SIZE
    if len(body) % REC_SIZE:
        notes.append("queue partielle de %d o ignorée" % (len(body) % REC_SIZE))
    if nblocks < 2:
        return [], notes + ["frames.bin tronqué (%d enregistrement(s))" % nblocks], False
    blocks = [body[i * REC_SIZE:(i + 1) * REC_SIZE] for i in range(nblocks)]
    paired = False
    gvbs = []
    if nblocks >= 2:
        ok, cand, seqs = True, [], []
        for i in range(0, nblocks - 1, 2):
            v = GVBS_REC.unpack(blocks[i + 1])
            t_now, t_flip, nb_vb, vb_seq = v[0], v[3], v[7], v[8]
            if t_now <= 0 or (t_flip != -1 and t_flip < t_now) or nb_vb > 10000:
                ok = False
                break
            cand.append((nb_vb, vb_seq, t_flip))
            seqs.append(vb_seq)
        if ok and cand and all(seqs[i] <= seqs[i + 1] for i in range(len(seqs) - 1)):
            paired, gvbs = True, cand
    notes.append("apparié GVBS1" if paired else "GFRM1 seul")
    g_blocks = blocks[0::2] if paired else blocks
    recs, bad = [], 0
    for idx, blk in enumerate(g_blocks):
        row = GFRM_REC.unpack(blk)
        t, gap = float(row[0]), float(row[1])
        if not (math.isfinite(t) and math.isfinite(gap)) or gap < 0:
            bad += 1
            continue
        nb_vb = None
        if paired and idx < len(gvbs) and gvbs[idx][2] != -1:
            nb_vb = gvbs[idx][0]
        recs.append((t, gap, nb_vb))
    if bad:
        notes.append("%d enregistrement(s) non finis/négatifs exclus" % bad)
    return recs, notes, paired


def scan_log(path):
    """Fenêtre ly- + lignes framebudget (t, draw_ms, wait_ms, submit_ms) + vb=."""
    s = {"ly": [], "fb": [], "fb_vb": []}
    if not path or not os.path.isfile(path):
        return s
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return s
    with fh:
        for line in fh:
            m = RE_TS.match(line)
            if not m:
                continue
            t = float(m.group(1))
            ml = RE_LY.search(line)
            if ml:
                s["ly"].append((t, float(ml.group(1)), float(ml.group(2))))
                continue
            if RE_FB.search(line):
                vals = {}
                for name, rgx in FB_METRICS:
                    mm = rgx.search(line)
                    vals[name] = float(mm.group(1)) if mm else None
                if any(v is not None for v in vals.values()):
                    s["fb"].append((t, vals))
                mvb = RE_FB_VB.search(line)
                if mvb:
                    s["fb_vb"].append((t, int(mvb.group(1))))
    return s


def leg_window(ly_list, span_lo, span_hi):
    if ly_list:
        t_line, at_s, for_s = ly_list[-1]
        return {"lo": round(t_line + at_s + 5.0, 6),
                "hi": round(t_line + at_s + for_s, 6),
                "source": "ly- t=%.3f at=%.2fs for=%.2fs (+5,2..+62,2 s)"
                          % (t_line, at_s, for_s)}
    if span_lo is not None:
        return {"lo": span_lo, "hi": span_hi, "source": "span observé (pas de ly-)"}
    return None


def in_window(vals_with_t, window):
    if window is None:
        return [v for _t, v in vals_with_t]
    return [v for t, v in vals_with_t if window["lo"] <= t <= window["hi"]]


def analyze_leg(root, leg):
    """Valeurs par métrique d'une manche : gap + composantes framebudget."""
    d = {"leg": leg, "present": False, "window": None,
         "values": {"gap": [], "draw_ms": [], "wait_ms": [], "submit_ms": []},
         "notes": [], "issues": [],
         "vb_source": None, "vb_exact": False, "vb_n": None,
         "vb_ge3": None, "vb_ge4": None}
    legdir = os.path.join(root, leg)
    if not os.path.isdir(legdir):
        d["issues"].append("manche absente")
        return d
    d["present"] = True

    scans = {}
    for name in ("ps3base.log", "nav.log"):
        p = os.path.join(legdir, name)
        if os.path.isfile(p):
            scans[name] = scan_log(p)
    ly_all = sorted([x for s in scans.values() for x in s["ly"]], key=lambda x: x[0])
    fb_all = sorted([x for s in scans.values() for x in s["fb"] if x[1]],
                     key=lambda x: x[0])
    # dédoublonnage si les deux logs contiennent les mêmes lignes framebudget
    seen, fb_rows = set(), []
    for t, vals in fb_all:
        key = (round(t, 6), vals.get("draw_ms"), vals.get("wait_ms"),
               vals.get("submit_ms"))
        if key not in seen:
            seen.add(key)
            fb_rows.append((t, vals))

    gaps, notes, paired = [], [], False
    fpath = os.path.join(legdir, "frames.bin")
    if os.path.isfile(fpath):
        gaps, notes, paired = parse_frames_gaps(fpath)
    else:
        notes.append("frames.bin absent")
    d["notes"].extend(notes)

    window = leg_window(ly_all,
                        gaps[0][0] if gaps else (fb_rows[0][0] if fb_rows else None),
                        gaps[-1][0] if gaps else (fb_rows[-1][0] if fb_rows else None))
    d["window"] = window
    if window and "pas de ly-" in window["source"]:
        d["issues"].append("fenêtre = span observé (pas de ly-)")
    d["values"]["gap"] = in_window([(t, g) for (t, g, _nb) in gaps], window)
    # --- vb par image (lignes standard) : GVBS1 > log vb= > gap estimé
    fb_vb_all = []
    for _sc in scans.values():
        fb_vb_all.extend(_sc.get("fb_vb", []))
    _vb_rows = None
    if paired and gaps:
        _r = [(t, nb) for (t, _g, nb) in gaps
              if nb is not None and (window is None or window["lo"] <= t <= window["hi"])]
        if _r:
            _vb_rows, d["vb_source"], d["vb_exact"] = _r, "gvbs", True
    if _vb_rows is None and fb_vb_all:
        _r = [(t, vb) for (t, vb) in sorted(fb_vb_all)
              if window is None or window["lo"] <= t <= window["hi"]]
        if _r:
            _vb_rows, d["vb_source"], d["vb_exact"] = _r, "log", True
    if _vb_rows is None and gaps:
        _r = [(t, int(round(g / VB_MS))) for (t, g, _nb) in gaps
              if window is None or window["lo"] <= t <= window["hi"]]
        if _r:
            _vb_rows, d["vb_source"], d["vb_exact"] = _r, "gap", False
            d["notes"].append("vb ESTIMÉ = round(gap/16,6667 ms) (pas de GVBS1/log vb=) — étiqueté estimé")
    if _vb_rows:
        d["vb_n"] = len(_vb_rows)
        d["vb_ge3"] = sum(1 for _t, vb in _vb_rows if vb >= 3)
        d["vb_ge4"] = sum(1 for _t, vb in _vb_rows if vb >= 4)
    for name, _rgx in FB_METRICS:
        rows = [(t, v[name]) for t, v in fb_rows if v.get(name) is not None]
        d["values"][name] = in_window(rows, window)
    if not fb_rows:
        d["notes"].append("aucune ligne framebudget dans le log")
    if not d["values"]["gap"] and not fb_rows:
        d["issues"].append("aucune donnée exploitable (ni frames.bin ni framebudget)")
    return d


# ------------------------------------------------------------- vb (standard)

def _wilson(k, n, z=ZVB):
    if not n:
        return None
    p = k / n
    denom = 1.0 + z * z / n
    centre = (p + z * z / (2.0 * n)) / denom
    half = z * math.sqrt(p * (1.0 - p) / n + z * z / (4.0 * n * n)) / denom
    return (max(0.0, centre - half), min(1.0, centre + half))


def _newcombe(k_a, n_a, k_b, n_b, z=ZVB):
    if not n_a or not n_b:
        return None
    pa, pb = k_a / n_a, k_b / n_b
    wa, wb = _wilson(k_a, n_a, z), _wilson(k_b, n_b, z)
    d = pb - pa
    lo = d - math.sqrt((pb - wb[0]) ** 2 + (wa[1] - pa) ** 2)
    hi = d + math.sqrt((wb[1] - pb) ** 2 + (pa - wa[0]) ** 2)
    return (d, lo, hi)


def _rnd4(v):
    return None if v is None else round(float(v), 4)


def vb_pool(legs, names):
    """Pool vb d'un bras (sommes des manches utilisées, sources rassemblées)."""
    used = [legs[n] for n in names if legs.get(n) and legs[n].get("vb_n")]
    if not used:
        return {"n": 0, "ge3": 0, "ge4": 0, "srcs": [], "exact": False,
                "source_id": None, "legs_used": []}
    srcs = [d["vb_source"] for d in used]
    exacts = [bool(d["vb_exact"]) for d in used]
    sid = srcs[0] if len(set(srcs)) == 1 else (
        "mixte-exact" if all(exacts) else "mixte")
    return {"n": sum(d["vb_n"] for d in used),
            "ge3": sum(d["vb_ge3"] for d in used),
            "ge4": sum(d["vb_ge4"] for d in used),
            "srcs": srcs, "exact": all(exacts), "source_id": sid,
            "legs_used": [d["leg"] for d in used]}


def vb_compare(pa, pb):
    """(comparable, raison, diff_ge3, diff_ge4) ; Δ refusé si sources ≠."""
    if not pa["n"] or not pb["n"]:
        return False, "bras sans vb exploitable", None, None
    if not ((pa["exact"] and pb["exact"]) or pa["source_id"] == pb["source_id"]):
        return False, ("sources incomparables (%s vs %s) — Δ refusé"
                       % (pa["source_id"], pb["source_id"])), None, None
    if pa["n"] < MIN_POOL or pb["n"] < MIN_POOL:
        return True, ("effectif poolé insuffisant (%d vs %d < %d/bras)"
                      % (pa["n"], pb["n"], MIN_POOL)), None, None

    def blk(ka, kb):
        d, lo, hi = _newcombe(ka, pa["n"], kb, pb["n"])
        return {"delta_pct": _rnd4(100.0 * d),
                "ic95_pct": [_rnd4(100.0 * lo), _rnd4(100.0 * hi)]}

    return True, "", blk(pa["ge3"], pb["ge3"]), blk(pa["ge4"], pb["ge4"])


def _vpct(k, n):
    return NA if not n else "%.1f%% (%d/%d)" % (100.0 * k / n, k, n)


def _vdiff_txt(diff):
    if diff is None:
        return " — Δ refusé (sources incomparables/n)"
    lo, hi = diff["ic95_pct"]
    return " — Δ=%s pts IC95 [%s ; %s]" % (fmt(diff["delta_pct"], 1), fmt(lo, 1), fmt(hi, 1))


def vb_head_lines(res):
    """3 lignes standard vb (docs/perf/VERDICT-VB.md) depuis `res` ; None si aucun vb."""
    legs = res.get("legs", {}) or {}
    if res.get("mode") == "arms":
        names_a, names_b = [res["expected"][0]], [res["expected"][1]]
    elif res.get("abba"):
        names_a, names_b = ("A1", "A2"), ("B1", "B2")
        names_a = tuple(n for n in names_a if n not in (res.get("excluded") or []))
        names_b = tuple(n for n in names_b if n not in (res.get("excluded") or []))
    else:
        names_a, names_b = ("A",), ("B",)
    pa, pb = vb_pool(legs, list(names_a)), vb_pool(legs, list(names_b))
    if not pa["n"] and not pb["n"]:
        return None, None
    wlabel = "fenêtre marche ly- +5,2..+62,2 s"
    if any((legs.get(n) or {}).get("window") and "pas de ly-" in legs[n]["window"]["source"]
           for n in list(names_a) + list(names_b)):
        wlabel += " (span observé sur au moins une manche : pas de ly-)"
    sa = "source=%s" % (pa["source_id"] or "n/a") if pa["exact"] else "source=estimée"
    sb = "source=%s" % (pb["source_id"] or "n/a") if pb["exact"] else "source=estimée"
    _c, raison, d3, d4 = vb_compare(pa, pb)
    l1 = ("vb : ≥3 vb A=%s vs B=%s%s [%s vs %s] ; %s, nA=%d nB=%d"
          % (_vpct(pa["ge3"], pa["n"]), _vpct(pb["ge3"], pb["n"]),
             _vdiff_txt(d3), sa, sb, wlabel, pa["n"], pb["n"]))
    l2 = ("vb : ≥4 vb A=%s vs B=%s%s [%s vs %s] ; %s, nA=%d nB=%d"
          % (_vpct(pa["ge4"], pa["n"]), _vpct(pb["ge4"], pb["n"]),
             _vdiff_txt(d4), sa, sb, wlabel, pa["n"], pb["n"]))
    if d3 is None:
        verdict = "indéterminée"
        l3 = "verdict : indéterminée — Δ refusé : %s" % raison if raison else "verdict : indéterminée"
    else:
        lo, hi = d3["ic95_pct"]
        verdict = "amélioration" if hi < 0 else ("dégradation" if lo > 0 else "neutre")
        l3 = "verdict : %s" % verdict
    l3 += (" — objectif final ≥3 vb ≈ 0 ; jalon 0 ≥4 vb, jamais présenté "
           "comme objectif atteint")
    detail = {"A": pa, "B": pb, "comparable": _c, "raison": raison or None,
              "diff_ge3": d3, "diff_ge4": d4, "verdict_vb": verdict,
              "window": wlabel}
    return [l1, l2, l3], detail


# ------------------------------------------------------------- métriques / Δ

def describe(vals, n_iter, seed, delta_ms):
    mean, sd = mean_sd(vals)
    svals = sorted(vals) if vals else []
    return {"n": len(vals) or None, "mean_ms": mean,
            "median_ms": round(median_of(vals), 4) if vals else None,
            "sd_ms": sd,
            "max_ms": round(max(vals), 4) if vals else None,
            "p99_9_ms": round(quantile(svals, 0.999), 4) if vals else None,
            "mean_ci95": bootstrap_mean_ci(vals, n_iter, seed),
            "n_required": n_required(sd, delta_ms)}


def ci_excludes_zero(ci):
    return ci is not None and (ci[0] > 0 or ci[1] < 0)


def analyze_arm_dir(path):
    """Manche arbitraire (DIR_A/DIR_B de --arms) : nom = basename."""
    leg = os.path.basename(os.path.abspath(path)) or "?"
    d = analyze_leg(os.path.dirname(os.path.abspath(path)), leg)
    d["path"] = os.path.abspath(path)
    return leg, d


def build(root, n_iter, delta_ms, exclude=()):
    present = {n for n in ABBA if os.path.isdir(os.path.join(root, n))}
    abba = bool(present)
    expected_all = list(ABBA) if abba else list(SIMPLE)
    # manches exclues (--exclude) : hors pool, mais tracées dans la preuve
    excluded = [n for n in expected_all if n in exclude]
    expected = [n for n in expected_all if n not in exclude]
    legs = {n: analyze_leg(root, n) for n in expected_all}
    metrics = ("gap", "draw_ms", "wait_ms", "submit_ms")

    leg_stats, pools = {}, {"A": {m: [] for m in metrics},
                            "B": {m: [] for m in metrics}}
    for n in expected:
        arm = "A" if n.startswith("A") else "B"
        leg_stats[n] = {}
        for m in metrics:
            vals = legs[n]["values"][m]
            pools[arm][m].extend(vals)
            # graine par manche/métrique : reproductible, décorrélée
            seed = SEED + (expected_all.index(n) * 131 + metrics.index(m) * 17)
            leg_stats[n][m] = describe(vals, n_iter, seed, delta_ms)
    for n in excluded:
        leg_stats[n] = {}
        for m in metrics:
            seed = SEED + (expected_all.index(n) * 131 + metrics.index(m) * 17)
            leg_stats[n][m] = describe(legs[n]["values"][m], n_iter, seed, delta_ms)

    arms, deltas = {}, {}
    for arm in ("A", "B"):
        arms[arm] = {}
        for m in metrics:
            seed = SEED + (7919 if arm == "A" else 104729) + metrics.index(m) * 17
            arms[arm][m] = describe(pools[arm][m], n_iter, seed, delta_ms)
    for m in metrics:
        ma, mb = arms["A"][m]["mean_ms"], arms["B"][m]["mean_ms"]
        delta = round(mb - ma, 4) if (ma is not None and mb is not None) else None
        pct = round(100.0 * (mb - ma) / ma, 3) if (delta is not None and ma) else None
        deltas[m] = {"delta_ms": delta, "delta_pct": pct,
                     "ci95": bootstrap_delta_ci(pools["A"][m], pools["B"][m],
                                                n_iter, SEED + metrics.index(m) * 17),
                     "mean_A_ms": ma, "mean_B_ms": mb}

    primary = "gap" if deltas["gap"]["delta_ms"] is not None else (
        "draw_ms" if deltas["draw_ms"]["delta_ms"] is not None else None)
    confirmed = (primary is not None
                 and ci_excludes_zero(deltas[primary]["ci95"])
                 and abs(deltas[primary]["delta_ms"]) >= DELTA_MIN_MS)
    verdict = "mécanisme confirmé" if confirmed else "non concluant"

    issues = []
    for n in expected:
        if not legs[n]["present"]:
            issues.append("%s absente" % n)
        elif legs[n]["issues"]:
            issues.append("%s: %s" % (n, "; ".join(legs[n]["issues"])))

    return {"legs": legs, "leg_stats": leg_stats, "arms": arms,
            "deltas": deltas, "primary": primary, "verdict": verdict,
            "confirmed": confirmed, "issues": issues, "expected": expected,
            "expected_all": expected_all, "excluded": excluded,
            "abba": abba, "pools": pools, "mode": "session"}


def build_arms(dir_a, dir_b, n_iter, delta_ms):
    """Verdict Δ = DIR_B − DIR_A sur deux manches choisies (--arms)."""
    metrics = ("gap", "draw_ms", "wait_ms", "submit_ms")
    name_a, leg_a = analyze_arm_dir(dir_a)
    name_b, leg_b = analyze_arm_dir(dir_b)
    legs = {name_a: leg_a, name_b: leg_b}
    expected = [name_a, name_b]

    leg_stats = {}
    for idx, name in enumerate(expected):
        leg_stats[name] = {}
        for m in metrics:
            seed = SEED + (idx * 131 + metrics.index(m) * 17)
            leg_stats[name][m] = describe(legs[name]["values"][m],
                                          n_iter, seed, delta_ms)
    arms = {"A": leg_stats[name_a], "B": leg_stats[name_b]}
    pools = {"A": {m: legs[name_a]["values"][m] for m in metrics},
             "B": {m: legs[name_b]["values"][m] for m in metrics}}

    deltas = {}
    for m in metrics:
        ma, mb = arms["A"][m]["mean_ms"], arms["B"][m]["mean_ms"]
        delta = round(mb - ma, 4) if (ma is not None and mb is not None) else None
        pct = round(100.0 * (mb - ma) / ma, 3) if (delta is not None and ma) else None
        deltas[m] = {"delta_ms": delta, "delta_pct": pct,
                     "ci95": bootstrap_delta_ci(pools["A"][m], pools["B"][m],
                                                n_iter, SEED + metrics.index(m) * 17),
                     "mean_A_ms": ma, "mean_B_ms": mb}

    primary = "gap" if deltas["gap"]["delta_ms"] is not None else (
        "draw_ms" if deltas["draw_ms"]["delta_ms"] is not None else None)
    confirmed = (primary is not None
                 and ci_excludes_zero(deltas[primary]["ci95"])
                 and abs(deltas[primary]["delta_ms"]) >= DELTA_MIN_MS)
    verdict = "mécanisme confirmé" if confirmed else "non concluant"

    issues = []
    for name in expected:
        if not legs[name]["present"]:
            issues.append("%s absente (%s)" % (name, legs[name].get("path", name)))
        elif legs[name]["issues"]:
            issues.append("%s: %s" % (name, "; ".join(legs[name]["issues"])))

    return {"legs": legs, "leg_stats": leg_stats, "arms": arms,
            "deltas": deltas, "primary": primary, "verdict": verdict,
            "confirmed": confirmed, "issues": issues, "expected": expected,
            "expected_all": expected, "excluded": [], "abba": False,
            "pools": pools, "mode": "arms",
            "arm_dirs": {"A": os.path.abspath(dir_a), "B": os.path.abspath(dir_b)}}


def fmt_ci(ci):
    if not ci:
        return NA
    return "[%s, %s]" % (fmt(ci[0], 2), fmt(ci[1], 2))


def build_lines(res, delta_ms):
    d = res["deltas"]
    p = res["primary"]
    if p is None:
        return ["Δ draw/gap moyen B−A : n/a (ni gap frames.bin ni draw_ms framebudget)",
                "IC95 Δ : n/a",
                "conclusion mécanisme : non concluant — Δ moyen inconnu"]
    dd = d[p]
    label = "gap (frames.bin)" if p == "gap" else "draw_ms (framebudget, repli)"
    line1 = ("Δ draw/gap moyen B−A (%s) : %s ms/image (%s%%) — A %s vs B %s ms/image"
             % (label, fmt_signed(dd["delta_ms"]), fmt_sign_pct(dd["delta_pct"]),
                fmt(dd["mean_A_ms"]), fmt(dd["mean_B_ms"])))
    if d["draw_ms"]["delta_ms"] is not None and p == "gap":
        line1 += " ; draw_ms framebudget Δ %s ms/image (%s%%)" % (
            fmt_signed(d["draw_ms"]["delta_ms"]),
            fmt_sign_pct(d["draw_ms"]["delta_pct"]))
    ci = dd["ci95"]
    line2 = "IC95 Δ (%s, bootstrap blocs L=%d) : %s ms/image" % (p, BLOCK, fmt_ci(ci))
    if ci:
        line2 += " — %s 0" % ("exclut" if ci_excludes_zero(ci) else "inclut")
    if res["confirmed"]:
        sens = "baisse" if dd["delta_ms"] < 0 else "hausse"
        line3 = ("conclusion mécanisme : mécanisme confirmé — Δ %s ms/image (%s%%), "
                 "IC95 exclut 0 et |Δ| ≥ %.0f ms/image (sens : %s)"
                 % (fmt_signed(dd["delta_ms"]), fmt_sign_pct(dd["delta_pct"]),
                    DELTA_MIN_MS, sens))
    else:
        raisons = []
        if ci is None:
            raisons.append("IC incalculable (données insuffisantes)")
        elif not ci_excludes_zero(ci):
            raisons.append("IC95 inclut 0")
        if dd["delta_ms"] is not None and abs(dd["delta_ms"]) < DELTA_MIN_MS:
            raisons.append("|Δ| < %.0f ms/image" % DELTA_MIN_MS)
        line3 = "conclusion mécanisme : non concluant — " + "; ".join(raisons or ["n/a"])
    na = res["arms"]["A"][p]["n_required"]
    nb = res["arms"]["B"][p]["n_required"]
    if na is not None or nb is not None:
        line3 += " ; images requises (δ=%.2f ms) n_A=%s n_B=%s" % (
            delta_ms, na if na is not None else NA, nb if nb is not None else NA)
    if res["issues"]:
        line3 += " ; (%s)" % "; ".join(res["issues"])
    return [line1, line2, line3]


def fmt_sign_pct(v):
    return NA if v is None else ("%+.1f" % float(v))


def proof_lines(res, delta_ms, n_iter):
    mode = res.get("mode", "session")
    if mode == "arms":
        cmp_txt = "Δ = manche B (%s) − manche A (%s)" % (
            res.get("arm_dirs", {}).get("B", NA), res.get("arm_dirs", {}).get("A", NA))
    else:
        cmp_txt = "Δ = pool B − pool A"
        if res.get("excluded"):
            cmp_txt += " (hors pool : %s)" % ", ".join(res["excluded"])
    out = ["--- preuve détaillée ---",
           "bootstrap blocs circulaires L=%d, %d itérations, graine fixe ; "
           "IC = moyenne ; %s ; n requis = (1,96·σ/δ)², δ=%s ms ; "
           "max/p99.9 par bras ci-dessous"
           % (BLOCK, n_iter, cmp_txt, fmt(delta_ms))]
    for n in res["expected"]:
        leg = res["legs"][n]
        _vb = ("≥3vb=%s/%s (%s%%) ≥4vb=%s (%s%%) src_vb=%s" % (
            leg.get("vb_ge3") if leg.get("vb_ge3") is not None else NA,
            leg.get("vb_n") if leg.get("vb_n") is not None else NA,
            fmt(100.0 * leg["vb_ge3"] / leg["vb_n"], 2) if leg.get("vb_n") and leg.get("vb_ge3") is not None else NA,
            leg.get("vb_ge4") if leg.get("vb_ge4") is not None else NA,
            fmt(100.0 * leg["vb_ge4"] / leg["vb_n"], 2) if leg.get("vb_n") and leg.get("vb_ge4") is not None else NA,
            leg.get("vb_source") or NA))
        out.append("  vb %s : %s" % (n, _vb))
        w = leg["window"]
        wtxt = ("fenêtre %s [%s..%s]" % (w["source"], fmt(w["lo"], 2), fmt(w["hi"], 2))
                if w else "fenêtre n/a")
        tag = " EXCLUE" if n in res.get("excluded", []) else ""
        out.append("%s %s%s | %s" % (n, "ABSENTE" if not leg["present"] else "présente", tag, wtxt))
        for m in ("gap", "draw_ms", "wait_ms", "submit_ms"):
            s = res["leg_stats"][n][m]
            out.append("  %s : n=%s moy=%s ms méd=%s ms σ=%s max=%s ms p99.9=%s ms IC95 moy=%s n_req=%s" % (
                m, s["n"] if s["n"] is not None else NA, fmt(s["mean_ms"]),
                fmt(s["median_ms"]), fmt(s["sd_ms"]), fmt(s.get("max_ms")),
                fmt(s.get("p99_9_ms")), fmt_ci(s["mean_ci95"]),
                s["n_required"] if s["n_required"] is not None else NA))
        if leg["notes"]:
            out.append("  notes : " + "; ".join(leg["notes"]))
    for arm in ("A", "B"):
        lbl = "bras %s (manche choisie) :" % arm if mode == "arms" else "bras %s (pool) :" % arm
        out.append(lbl)
        for m in ("gap", "draw_ms", "wait_ms", "submit_ms"):
            s = res["arms"][arm][m]
            out.append("  %s : n=%s moy=%s ms méd=%s ms σ=%s max=%s ms p99.9=%s ms IC95 moy=%s n_req=%s" % (
                m, s["n"] if s["n"] is not None else NA, fmt(s["mean_ms"]),
                fmt(s["median_ms"]), fmt(s["sd_ms"]), fmt(s.get("max_ms")),
                fmt(s.get("p99_9_ms")), fmt_ci(s["mean_ci95"]),
                s["n_required"] if s["n_required"] is not None else NA))
    out.append("Δ B−A par métrique :")
    for m in ("gap", "draw_ms", "wait_ms", "submit_ms"):
        dd = res["deltas"][m]
        out.append("  %s : Δ=%s ms/image (%s%%) IC95=%s ms/image"
                   % (m, fmt_signed(dd["delta_ms"]), fmt_sign_pct(dd["delta_pct"]),
                      fmt_ci(dd["ci95"])))
    out.append("primaire : %s ; seuil |Δ| ≥ %.0f ms/image ; fenêtre ly- +5,2..+62,2 s "
               "identique tous bras (repli span signalé)."
               % (res["primary"] or NA, DELTA_MIN_MS))
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Verdict mécanisme (3 lignes) d'une session fair Xbox.")
    ap.add_argument("session", nargs="?", default=None,
                    help="dossier de session (A1/B1/B2/A2 ou A/B) ; "
                         "inutile avec --arms")
    ap.add_argument("--arms", nargs=2, metavar=("DIR_A", "DIR_B"), default=None,
                    help="comparer deux manches choisies : Δ = DIR_B − DIR_A "
                         "(répertoires arbitraires, ex. .../A1 .../B1)")
    ap.add_argument("--exclude", action="append", default=[], metavar="NOM",
                    help="écarter une manche du pool (répétable, ex. --exclude B2)")
    ap.add_argument("--short", action="store_true",
                    help="imprimer seulement les 3 lignes (sans la preuve)")
    ap.add_argument("--json", action="store_true", help="sortie JSON au lieu du texte")
    ap.add_argument("--bootstrap", type=int, default=2000,
                    help="itérations bootstrap (défaut 2000)")
    ap.add_argument("--delta-ms", type=float, default=DELTA_MIN_MS,
                    help="précision δ (ms/image) pour n requis (défaut 1.0)")
    args = ap.parse_args(argv)
    if args.arms:
        if args.session is not None:
            ap.error("SESSION et --arms sont exclusifs")
        if args.exclude:
            ap.error("--exclude est sans objet avec --arms")
    elif not args.session:
        ap.error("il faut SESSION ou --arms DIR_A DIR_B")
    n_iter = max(0, args.bootstrap)
    delta_ms = args.delta_ms if args.delta_ms and args.delta_ms > 0 else DELTA_MIN_MS
    try:
        if args.arms:
            res = build_arms(args.arms[0], args.arms[1], n_iter, delta_ms)
        elif os.path.isdir(args.session):
            res = build(args.session, n_iter, delta_ms, exclude=tuple(args.exclude))
            res["issues"] = list(res["issues"])
        else:
            res = {"legs": {}, "leg_stats": {}, "arms": {"A": {}, "B": {}},
                   "deltas": {}, "primary": None, "verdict": "non concluant",
                   "confirmed": False,
                   "issues": ["dossier de session absent : %s" % args.session],
                   "expected": list(SIMPLE), "expected_all": list(SIMPLE),
                   "excluded": [], "abba": False, "mode": "session"}
            for m in ("gap", "draw_ms", "wait_ms", "submit_ms"):
                res["arms"]["A"][m] = res["arms"]["B"][m] = {
                    "n": None, "mean_ms": None, "median_ms": None, "sd_ms": None,
                    "max_ms": None, "p99_9_ms": None,
                    "mean_ci95": None, "n_required": None}
                res["deltas"][m] = {"delta_ms": None, "delta_pct": None,
                                    "ci95": None, "mean_A_ms": None, "mean_B_ms": None}
        lines = build_lines(res, delta_ms)
        vb_head, vb_detail = vb_head_lines(res)
    except Exception as exc:  # jamais de traceback, toujours les 3 lignes
        res = None
        vb_head, vb_detail = None, None
        lines = ["Δ draw/gap moyen B−A : n/a (%s)" % exc,
                 "IC95 Δ : n/a",
                 "conclusion mécanisme : non concluant (erreur interne: %s)" % exc]

    if args.json:
        sess_name = (os.path.basename(os.path.abspath(args.session))
                     if args.session else "arms")
        payload = {"session": sess_name,
                   "mode": (res or {}).get("mode"),
                   "arms": (res or {}).get("arm_dirs"),
                   "excluded": (res or {}).get("excluded", []),
                   "primary": (res or {}).get("primary"),
                   "verdict": (res or {}).get("verdict", "non concluant"),
                   "confirmed": (res or {}).get("confirmed", False),
                   "delta_ms_precision": delta_ms,
                   "bootstrap": {"iterations": n_iter, "block": BLOCK, "seed": SEED},
                   "legs": {n: {k: v for k, v in leg.items() if k != "values"}
                            for n, leg in (res or {}).get("legs", {}).items()},
                   "leg_stats": (res or {}).get("leg_stats", {}),
                   "arms": (res or {}).get("arms", {}),
                   "deltas": (res or {}).get("deltas", {}),
                   "issues": (res or {}).get("issues", []),
                   "vb_lines": vb_head,
                   "vb": vb_detail,
                   "lines": lines,
                   "proof": proof_lines(res, delta_ms, n_iter) if res else []}
        print(json.dumps(payload, indent=2, ensure_ascii=False))
        return 0
    if vb_head:
        for line in vb_head:
            print(line)
    for line in lines:
        print(line)
    if not args.short and res:
        print("\n".join(proof_lines(res, delta_ms, n_iter)))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # filet ultime : les 3 lignes, jamais de traceback
        print("Δ draw/gap moyen B−A : n/a (%s)" % exc)
        print("IC95 Δ : n/a")
        print("conclusion mécanisme : non concluant (%s)" % exc)
        sys.exit(0)
