#!/usr/bin/env python3
"""Verdict spikes d'une session fair Xbox — exactement 3 lignes superviseur.

Usage : xbox-spike-verdict.py SESSION [--short] [--json]

SESSION contient A1/ B1/ B2/ A2/ (ABBA) ou A/ B/. Produit, dans l'ordre :
  les 3 lignes standard vb (`% ≥3 vb` puis `% ≥4 vb` par bras, Δ B−A en
  points avec IC95 de Newcombe, puis verdict vb ; docs/perf/VERDICT-VB.md),
  puis :
  1. `spikes/min A vs B` : images >50 ms par minute, A contre B (Δ et %).
  2. `p99 A vs B`        : p99 des gaps, A contre B (Δ et %).
  3. `conclusion`        : gain / perte / neutre / mitigé / indéterminée.
Puis (sauf --short) un bloc de preuve détaillé. --json : même contenu en JSON
(champ `vb_lines` = les 3 lignes standard, `vb` = comptes/Δ détaillés).

Sources par manche (priorité) :
  1. frames.bin GFRM1 (`<d12f6I`, champ gap ms) — vraie distribution :
     spikes/min, p99 et max EXACTS. Si le flux est apparié GVBS1
     (`<4q3q2Q2I`, paires GFRM1[n]/GVBS1[n] adjacentes, cohérence vérifiée
     comme dans vblanksync_report.py), les compteurs vb par image
     (≥3 vb, ≥4 vb) sont EXACTS. Sans GVBS1 cohérent, les vb des lignes
     vb sont ESTIMÉS par round(gap/16,6667 ms) (étiquetés `source=estimée`,
     jamais présentés comme exacts) ; repli log `framebudget: vb=N`
     exact si présent (cf. xbox-vb-dist.py).
  2. Sinon, compteurs du log `rsx: flip ... >50ms N, >100ms N` PAR BLOC
     de 60 flips (ps3base.log, sinon nav.log) : spikes/min exact (somme
     des compteurs des blocs de la fenêtre), max exact (max des `worst`
     par bloc), mais p99 = n/a — une distribution par bloc ne donne pas
     de quantile par image, jamais inventée. Si un bloc de la fenêtre n'a
     pas ses compteurs, spikes/max de la manche = n/a (somme partielle
     présentée comme exacte serait une invention).

Fenêtre, identique pour tous les bras : marche `ly-` +5,2 s → +62,2 s
(dernière ligne `vpad file: ly- at As for Bs` : [t+at+5,0 ; t+at+for] —
pour les sessions standard at=0,20 s, for=62,00 s, soit t+5,2 → t+62,2).
Sans ligne ly-, repli explicite sur le span observé de la manche,
signalé dans la preuve et la conclusion (partielle).

Agrégat ABBA : moyenne arithmétique des deux manches par bras
(spikes/min, p99) ; dérive = |manche1 − manche2| (absolue, et % de la
moyenne), affichée ligne 1 entre crochets et dans la preuve.

Conclusion (seuils affichés dans le code, jamais implicites) :
  Δspikes/min relatif (B−A)/A ≤ −20 % → gain ; ≥ +20 % → perte ;
  sinon neutre. Si le p99 des deux bras contredit les spikes
  (gain spikes mais p99 B > A, ou inverse) → mitigé.
  Manche absente/incomplète → mention explicite ; bras sans donnée →
  indéterminée. 0 spike des deux côtés → neutre.

Tolérant : tout absent/corrompu → `n/a`, jamais de traceback.
Stdlib uniquement. Lecture seule.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
import struct
import sys

NA = "n/a"
ABBA = ("A1", "B1", "B2", "A2")
SIMPLE = ("A", "B")
GAIN_PCT = 20.0  # Δspikes/min relatif (B vs A) au-delà → gain/perte
Z95 = 1.959963984540054
VB_MS = 1000.0 / 60.0
MIN_POOL = 100  # effectif poolé minimal par bras pour conclure sur un Δ vb

GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")   # t, gap, draw, ... (80 o)
GVBS_REC = struct.Struct("<4q3q2Q2I")  # ... nb_vb@56, vb_seq@64 (80 o)
REC_SIZE = 80

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_LY = re.compile(
    r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_FLIP = re.compile(
    r"rsx:\s*flip\s+([0-9]+)\s*\(buffer\s+[0-9]+\)\s*worst\s+"
    r"([0-9]+(?:\.[0-9]+)?)\s*ms,\s*>50ms\s+([0-9]+),\s*>100ms\s+([0-9]+)")
RE_FLIP_LOOSE = re.compile(r"\brsx:\s*flip\s+(\d+)", re.I)
RE_LOST = re.compile(r"DEVICE\s+LOST|device lost|crash:\s*signal|segfault", re.I)
RE_FB_VB = re.compile(r"framebudget:\s*f=(\d+).*?\bvb=(\d+)\s+total_ms=")


def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def fmt_signed(v, nd=2):
    return NA if v is None else ("%+.*f" % (nd, float(v)))


def fmt_count(v):
    """Compte (éventuellement moyenné sur 2 manches) sans zéros inutiles."""
    if v is None:
        return NA
    return "%g" % float(v)


def quantile(sorted_vals, q):
    """Interpolation linéaire sur le rang q*(n-1) (convention frames_report.py)."""
    if not sorted_vals:
        return None
    if len(sorted_vals) == 1:
        return sorted_vals[0]
    pos = q * (len(sorted_vals) - 1)
    lo = int(pos)
    hi = min(lo + 1, len(sorted_vals) - 1)
    frac = pos - lo
    return sorted_vals[lo] * (1.0 - frac) + sorted_vals[hi] * frac


def mean_or_none(vals):
    vals = [v for v in vals if v is not None]
    return round(sum(vals) / len(vals), 6) if vals else None


# ---------------------------------------------------------------- logs

def scan_log(path):
    """Mono-passe tolérante : injections ly-, lignes flip par bloc, pertes, vb=."""
    s = {"ly": [], "flips": [], "lost": 0, "fb_vb": []}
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
            mf = RE_FLIP.search(line)
            if mf:
                s["flips"].append((t, int(mf.group(1)), float(mf.group(2)),
                                    int(mf.group(3)), int(mf.group(4))))
                continue
            m2 = RE_FLIP_LOOSE.search(line)
            if m2:
                s["flips"].append((t, int(m2.group(1)), None, None, None))
                continue
            if RE_LOST.search(line):
                s["lost"] += 1
            mf2 = RE_FB_VB.search(line)
            if mf2:
                s["fb_vb"].append((t, int(mf2.group(1)), int(mf2.group(2))))
    return s


def counter_metrics(flips, lo, hi):
    """Métriques compteurs-blocs sur la fenêtre ; None si inexploitable.

    Les compteurs d'un bloc sont ceux de la ligne `rsx: flip` d'arrivée
    (par bloc de 60 flips, jamais cumulatifs). Tout bloc sans compteur
    rend spikes/max inconnus (n/a) plutôt que partiels.
    """
    out = {"usable": False, "notes": []}
    win = [f for f in flips if lo <= f[0] <= hi]
    if len(win) < 2:
        out["notes"].append("moins de 2 lignes flip dans la fenêtre")
        return out
    blocks = []
    for (t0, c0, _w0, _a0, _b0), (t1, c1, w1, a1, b1) in zip(win, win[1:]):
        delta = c1 - c0
        if delta < 0:
            delta = c1
        if delta <= 0 or t1 <= t0:
            continue
        blocks.append((delta, w1, a1, b1))
    if not blocks:
        out["notes"].append("aucun bloc de flips exploitable dans la fenêtre")
        return out
    total = sum(b[0] for b in blocks)
    duration = win[-1][0] - win[0][0]
    out.update({"usable": True, "images": total,
                "duration_s": round(duration, 3),
                "fps": round(total / duration, 3) if duration > 0 else None,
                "blocks_n": len(blocks)})
    if all(b[2] is not None for b in blocks):
        out["spikes_n"] = sum(b[2] for b in blocks)
        out["ge100_n"] = sum(b[3] for b in blocks)
    else:
        missing = sum(1 for b in blocks if b[2] is None)
        out["notes"].append(
            "compteurs >50ms absents sur %d/%d blocs : spikes n/a" % (missing, len(blocks)))
    if all(b[1] is not None for b in blocks):
        out["max_ms"] = round(max(b[1] for b in blocks), 3)
    out["p99_ms"] = None
    out["n_3vb"] = None
    return out


# ------------------------------------------------------------ frames.bin

def parse_frames_bin(path):
    """Lit un frames.bin GFRM1, apparié GVBS1 si cohérent.

    Retourne (records, info) : records = [(t, gap_ms, nb_vb|None)],
    info = {paired, holes, orphan, partial_bytes, notes}. records=None
    si en-tête absent ou fichier illisible (l'appelant retombe compteurs).
    Appariement GVBS1 : paires adjacentes GFRM1[n]/GVBS1[n] ; cohérence
    = t_now>0, t_flip_done==-1 ou >= t_now, nb_vb<=10000, vb_seq
    monotone croissant (critères de vblanksync_report.py, durcis).
    Un fichier GFRM1 seul qui échoue à la cohérence reste GFRM1 seul.
    """
    info = {"paired": False, "holes": 0, "orphan": False,
            "partial_bytes": 0, "notes": []}
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except Exception as exc:
        info["notes"].append("frames.bin illisible (%s)" % exc)
        return None, info
    if len(data) < 8 or data[:8] != GFRM_MAGIC:
        info["notes"].append("frames.bin sans en-tête GFRM1 (lu %r)" % data[:8])
        return None, info
    body = data[8:]
    nblocks = len(body) // REC_SIZE
    info["partial_bytes"] = len(body) % REC_SIZE
    if info["partial_bytes"]:
        info["notes"].append("queue partielle de %d o ignorée" % info["partial_bytes"])
    if nblocks < 2:
        info["notes"].append("frames.bin tronqué (%d enregistrement(s))" % nblocks)
        return [], info
    blocks = [body[i * REC_SIZE:(i + 1) * REC_SIZE] for i in range(nblocks)]

    # --- tentative d'appariement GVBS1 (blocs impairs)
    paired = False
    gvbs = []  # (nb_vb, vb_seq, t_flip_done) par paire
    if nblocks >= 2:
        ok = True
        cand = []
        for i in range(0, nblocks - 1, 2):
            v = GVBS_REC.unpack(blocks[i + 1])
            t_now, _sub, _pres, t_flip, _att, _pre, _post, nb_vb, vb_seq, _fs, _r = v
            if t_now <= 0 or (t_flip != -1 and t_flip < t_now) or nb_vb > 10000:
                ok = False
                break
            cand.append((nb_vb, vb_seq, t_flip))
        if ok and cand and all(cand[i][1] <= cand[i + 1][1]
                               for i in range(len(cand) - 1)):
            paired = True
            gvbs = cand
    info["paired"] = paired
    if paired:
        info["holes"] = sum(1 for c in gvbs if c[2] == -1)
        if info["holes"]:
            info["notes"].append("%d flip(s) GVBS1 sans flip_done (t=-1) exclus du 3 vb"
                                 % info["holes"])
        if nblocks % 2 == 1:
            info["orphan"] = True
            info["notes"].append("dernier GFRM1 orphelin sans GVBS1 (run coupé en paire)")
        g_blocks = blocks[0::2]
    else:
        g_blocks = blocks

    records = []
    bad = 0
    for idx, blk in enumerate(g_blocks):
        row = GFRM_REC.unpack(blk)
        t, gap = float(row[0]), float(row[1])
        if not (math.isfinite(t) and math.isfinite(gap)) or gap < 0:
            bad += 1
            continue
        nb_vb = None
        if paired and idx < len(gvbs) and gvbs[idx][2] != -1:
            nb_vb = gvbs[idx][0]
        records.append((t, gap, nb_vb))
    if bad:
        info["notes"].append("%d enregistrement(s) non finis/négatifs exclus" % bad)
    return records, info


def frames_metrics(records, lo, hi):
    """Distribution exacte sur la fenêtre : spikes, p99, max, 3 vb."""
    out = {"usable": False, "notes": []}
    win = [(t, g, nb) for (t, g, nb) in records if lo <= t <= hi]
    if len(win) < 2:
        out["notes"].append("moins de 2 images frames.bin dans la fenêtre")
        return out
    gaps = sorted(g for _t, g, _nb in win)
    duration = win[-1][0] - win[0][0]
    if duration <= 0:
        out["notes"].append("durée nulle dans la fenêtre frames.bin")
        return out
    spikes = sum(1 for g in gaps if g > 50.0)
    nb3 = [nb for _t, _g, nb in win if nb is not None]
    n_ge3 = sum(1 for nb in nb3 if nb >= 3) if nb3 else None
    n_ge4 = sum(1 for nb in nb3 if nb >= 4) if nb3 else None
    out.update({
        "usable": True, "images": len(win),
        "duration_s": round(duration, 3),
        "fps": round(len(win) / duration, 3),
        "spikes_n": spikes,
        "ge100_n": sum(1 for g in gaps if g > 100.0),
        "p99_ms": round(quantile(gaps, 0.99), 3),
        "p50_ms": round(quantile(gaps, 0.50), 3),
        "max_ms": round(gaps[-1], 3),
        "n_3vb": sum(1 for nb in nb3 if nb == 3) if nb3 else None,
        "n_3vb_base": len(nb3) if nb3 else None,
        "n_ge3vb": n_ge3, "n_ge4vb": n_ge4,
        "n_vb_base": len(nb3) if nb3 else None,
    })
    return out


# ---------------------------------------------------------------- manche

def analyze_leg(root, leg):
    d = {"leg": leg, "present": False, "source": NA, "images": None,
         "duration_s": None, "fps": None, "spikes_n": None, "spikes_pct": None,
         "spikes_per_min": None, "p99_ms": None, "p50_ms": None, "max_ms": None,
         "ge100_n": None, "n_3vb": None, "pct_3vb": None,
         "window": None, "notes": [], "complete": True, "issues": [],
         "vb_source": None, "vb_exact": False, "vb_n": None,
         "vb_ge3": None, "vb_ge4": None}
    legdir = os.path.join(root, leg)
    if not os.path.isdir(legdir):
        d["issues"].append("manche absente")
        d["complete"] = False
        return d
    d["present"] = True

    # logs : flips depuis ps3base.log sinon nav.log ; ly- cherché des deux côtés
    scans = {}
    for name in ("ps3base.log", "nav.log"):
        p = os.path.join(legdir, name)
        if os.path.isfile(p):
            scans[name] = scan_log(p)
    primary = scans.get("ps3base.log") or scans.get("nav.log") or {"ly": [], "flips": [], "lost": 0}
    if not primary["flips"] and scans.get("nav.log") and scans["nav.log"] is not scans.get("ps3base.log"):
        primary = scans["nav.log"]
    ly_all = sorted(
        [x for s in scans.values() for x in s["ly"]], key=lambda x: x[0])
    window = None
    if ly_all:
        t_line, at_s, for_s = ly_all[-1]
        window = {"lo": round(t_line + at_s + 5.0, 6),
                  "hi": round(t_line + at_s + for_s, 6),
                  "source": "ly- t=%.3f at=%.2fs for=%.2fs (+5,2..+62,2 s)"
                            % (t_line, at_s, for_s)}
    lost = sum(s["lost"] for s in scans.values())
    if lost:
        d["issues"].append("DEVICE LOST/crash signalé (%d)" % lost)

    metrics = None
    frames_failed = False
    frames_records, frames_paired = None, False
    # 1) frames.bin (distribution exacte), repli compteurs si inexploitable
    fpath = os.path.join(legdir, "frames.bin")
    if os.path.isfile(fpath):
        records, info = parse_frames_bin(fpath)
        frames_records, frames_paired = records, bool(info.get("paired"))
        d["notes"].extend(info["notes"])
        src = "frames.bin GFRM1%s" % ("+GVBS1" if info["paired"] else "")
        if records:
            w = window or {"lo": records[0][0], "hi": records[-1][0],
                           "source": "span frames.bin (pas de ly-)"}
            m = frames_metrics(records, w["lo"], w["hi"])
            d["notes"].extend(m["notes"])
            if m["usable"]:
                metrics = m
                window = w
                d["source"] = src
                if not info["paired"]:
                    d["notes"].append("pas de GVBS1 cohérent : 3 vb = n/a")
            else:
                frames_failed = True
                d["notes"].append(
                    "frames.bin inexploitable dans la fenêtre : repli compteurs log ci-dessous")
        else:
            frames_failed = True
            d["notes"].append(
                "frames.bin illisible/tronqué : repli compteurs log ci-dessous")
    # 2) compteurs log (repli explicite)
    if metrics is None and primary["flips"]:
        w = window or {"lo": primary["flips"][0][0], "hi": primary["flips"][-1][0],
                       "source": "span log (pas de ly-)"}
        m = counter_metrics(primary["flips"], w["lo"], w["hi"])
        d["notes"].extend(m["notes"])
        if m["usable"]:
            metrics = m
            window = w
            d["source"] = "compteurs log (>50ms/bloc)"

    # --- vb par image (lignes standard) : GVBS1 > log vb= > gap estimé
    fb_vb_all = []
    for _nm, _sc in scans.items():
        fb_vb_all.extend(_sc.get("fb_vb", []))
    if window is not None:
        _lo, _hi = window["lo"], window["hi"]
    else:
        _lo = _hi = None
    if frames_paired and frames_records:
        _vb_rows = [(t, nb) for (t, _g, nb) in frames_records
                    if nb is not None and (_lo is None or _lo <= t <= _hi)]
        if _vb_rows:
            d["vb_source"], d["vb_exact"] = "gvbs", True
    if d["vb_source"] is None and fb_vb_all:
        _vb_rows = [(t, vb) for (t, _f, vb) in sorted(fb_vb_all)
                    if _lo is None or _lo <= t <= _hi]
        if _vb_rows:
            d["vb_source"], d["vb_exact"] = "log", True
    if d["vb_source"] is None and frames_records:
        _vb_rows = [(t, int(round(g / VB_MS))) for (t, g, _nb) in frames_records
                    if _lo is None or _lo <= t <= _hi]
        if _vb_rows:
            d["vb_source"], d["vb_exact"] = "gap", False
            d["notes"].append("vb ESTIMÉ = round(gap/16,6667 ms) (pas de GVBS1/log vb=) — étiqueté estimé")
    if d["vb_source"]:
        d["vb_n"] = len(_vb_rows)
        d["vb_ge3"] = sum(1 for _t, vb in _vb_rows if vb >= 3)
        d["vb_ge4"] = sum(1 for _t, vb in _vb_rows if vb >= 4)

    if metrics is None:
        d["issues"].append("aucune donnée exploitable (ni frames.bin ni flips log)")
        d["complete"] = False
        return d
    if frames_failed:
        d["issues"].append("frames.bin présent mais inexploitable → repli compteurs")
        d["complete"] = False
    if window is not None and "pas de ly-" in window["source"]:
        d["issues"].append("fenêtre = span observé (pas de ly-)")
    d["window"] = window
    d.update({k: metrics.get(k) for k in
              ("images", "duration_s", "fps", "spikes_n", "ge100_n",
               "p99_ms", "p50_ms", "max_ms", "n_3vb")})
    if metrics.get("n_3vb_base"):
        d["pct_3vb"] = round(100.0 * metrics["n_3vb"] / metrics["n_3vb_base"], 3)
    if d["spikes_n"] is not None and d["images"]:
        d["spikes_pct"] = round(100.0 * d["spikes_n"] / d["images"], 4)
    if d["spikes_n"] is not None and d["duration_s"]:
        d["spikes_per_min"] = round(d["spikes_n"] * 60.0 / d["duration_s"], 4)
    if d["issues"]:
        d["complete"] = False
    return d


# ------------------------------------------------------------- agrégation

def wilson_ci(k, n, z=Z95):
    if not n:
        return None
    p = k / n
    denom = 1.0 + z * z / n
    centre = (p + z * z / (2.0 * n)) / denom
    half = z * math.sqrt(p * (1.0 - p) / n + z * z / (4.0 * n * n)) / denom
    return (max(0.0, centre - half), min(1.0, centre + half))


def newcombe_diff(k_a, n_a, k_b, n_b, z=Z95):
    if not n_a or not n_b:
        return None
    pa, pb = k_a / n_a, k_b / n_b
    wa, wb = wilson_ci(k_a, n_a, z), wilson_ci(k_b, n_b, z)
    d = pb - pa
    lo = d - math.sqrt((pb - wb[0]) ** 2 + (wa[1] - pa) ** 2)
    hi = d + math.sqrt((wb[1] - pb) ** 2 + (pa - wa[0]) ** 2)
    return (d, lo, hi)


def _rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


def vb_pool(legs, names):
    """Pool vb d'un bras : sommes k/n (≥3, ≥4) + sources ; Δ Newcombe si comparable."""
    used = [legs[n] for n in names if legs[n].get("vb_n")]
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
            "srcs": srcs,
            "exact": all(exacts),
            "source_id": sid,
            "legs_used": [d["leg"] for d in used]}


def vb_compare(pa, pb):
    """(comparable, raison, diff_ge3, diff_ge4) ; Δ refusé si sources ≠."""
    if not pa["n"] or not pb["n"]:
        return False, "bras sans vb exploitable", None, None
    if pa["exact"] and pb["exact"]:
        comp = True
    elif pa["source_id"] == pb["source_id"]:
        comp = True
    else:
        comp = False
    if not comp:
        return False, ("sources incomparables (%s vs %s) — Δ refusé"
                       % (pa["source_id"], pb["source_id"])), None, None
    if pa["n"] < MIN_POOL or pb["n"] < MIN_POOL:
        return True, ("effectif poolé insuffisant (%d vs %d < %d/bras)"
                      % (pa["n"], pb["n"], MIN_POOL)), None, None

    def blk(ka, kb):
        d, lo, hi = newcombe_diff(ka, pa["n"], kb, pb["n"])
        return {"delta_pct": _rnd(100.0 * d),
                "ic95_pct": [_rnd(100.0 * lo), _rnd(100.0 * hi)]}

    return True, "", blk(pa["ge3"], pb["ge3"]), blk(pa["ge4"], pb["ge4"])


def _vpct(k, n):
    return NA if not n else "%.1f%% (%d/%d)" % (100.0 * k / n, k, n)


def _vdiff_txt(diff):
    if diff is None:
        return " — Δ refusé (sources incomparables/n)"
    lo, hi = diff["ic95_pct"]
    return " — Δ=%s pts IC95 [%s ; %s]" % (fmt(diff["delta_pct"], 1), fmt(lo, 1), fmt(hi, 1))


def vb_lines(legs, names_a, names_b, abba):
    """3 lignes standard vb (docs/perf/VERDICT-VB.md) ; None si aucun vb."""
    pa, pb = vb_pool(legs, names_a), vb_pool(legs, names_b)
    if not pa["n"] and not pb["n"]:
        return None
    wlabel = "fenêtre marche ly- +5,2..+62,2 s"
    if any(legs[n].get("window") and "pas de ly-" in legs[n]["window"]["source"]
           for n in list(names_a) + list(names_b) if legs[n].get("present")):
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
        if raison:
            l3 = "verdict : indéterminée — Δ refusé : %s" % raison
        else:
            l3 = "verdict : indéterminée"
    else:
        lo, hi = d3["ic95_pct"]
        if hi < 0:
            verdict = "amélioration"
        elif lo > 0:
            verdict = "dégradation"
        else:
            verdict = "neutre"
        l3 = "verdict : %s" % verdict
    l3 += (" — objectif final ≥3 vb ≈ 0 ; jalon 0 ≥4 vb, jamais présenté "
           "comme objectif atteint")
    detail = {"A": pa, "B": pb, "comparable": _c, "raison": raison or None,
              "diff_ge3": d3, "diff_ge4": d4, "verdict_vb": verdict,
              "window": wlabel}
    return [l1, l2, l3], detail


def arm_aggregate(legs, names):
    used = [legs[n] for n in names if legs[n]["spikes_per_min"] is not None]
    agg = {"legs_used": [d["leg"] for d in used],
           "spikes_per_min": mean_or_none([d["spikes_per_min"] for d in used]),
           "spikes_n": mean_or_none([float(d["spikes_n"]) for d in used
                                     if d["spikes_n"] is not None]),
           "spikes_pct": mean_or_none([d["spikes_pct"] for d in used]),
           "p99_ms": mean_or_none([d["p99_ms"] for d in used if d["p99_ms"] is not None]),
           "max_ms": max([d["max_ms"] for d in used if d["max_ms"] is not None],
                         default=None),
           "drift_spikes_per_min": None, "drift_spikes_pct": None,
           "drift_p99_ms": None}
    if len(used) == 2:
        a, b = used[0]["spikes_per_min"], used[1]["spikes_per_min"]
        agg["drift_spikes_per_min"] = round(abs(a - b), 4)
        m = agg["spikes_per_min"]
        if m:
            agg["drift_spikes_pct"] = round(100.0 * abs(a - b) / m, 3)
        pa, pb = used[0]["p99_ms"], used[1]["p99_ms"]
        if pa is not None and pb is not None:
            agg["drift_p99_ms"] = round(abs(pa - pb), 3)
    return agg


def rel_delta(a, b):
    """(Δ signé B−A, Δ% relatif vs A) ; % None si A nul/inconnu."""
    if a is None or b is None:
        return None, None
    d = round(b - a, 4)
    if a == 0:
        return d, None
    return d, round(100.0 * (b - a) / a, 3)


def bracket(legs, names, key, nd=2, suffix=""):
    vals = []
    for n in names:
        v = legs[n][key]
        vals.append("%s %s%s" % (n, fmt(v, nd), suffix))
    return "[" + ", ".join(vals) + "]"


def source_tag(legs, names):
    srcs = {legs[n]["source"] for n in names if legs[n]["present"]}
    if not srcs or srcs == {NA}:
        return "aucune source"
    if len(srcs) == 1:
        return srcs.pop()
    return "mixte (%s)" % " / ".join(sorted(srcs))


def build_lines(legs, arms, issues, abba):
    names_a = ("A1", "A2") if abba else ("A",)
    names_b = ("B1", "B2") if abba else ("B",)
    A, B = arms["A"], arms["B"]

    # --- ligne 1 : spikes/min A vs B
    def spikes_arm(label, agg, names):
        s = "%s %s/min (%s spikes, %s%%)" % (
            label, fmt(agg["spikes_per_min"], 2), fmt_count(agg["spikes_n"]),
            fmt(agg["spikes_pct"], 2))
        if abba:
            s += " " + bracket(legs, names, "spikes_per_min", 2, "/min")
        return s

    d_spk, r_spk = rel_delta(A["spikes_per_min"], B["spikes_per_min"])
    line1 = "spikes/min A vs B : %s vs %s" % (
        spikes_arm("A", A, names_a), spikes_arm("B", B, names_b))
    if d_spk is not None:
        if A["spikes_per_min"] == 0 and B["spikes_per_min"] == 0:
            line1 += " — Δ 0.00/min (0 des deux côtés)"
        elif r_spk is None:
            line1 += " — Δ %s/min (A=0)" % fmt_signed(d_spk, 2)
        else:
            line1 += " — Δ %s/min (%s%%)" % (fmt_signed(d_spk, 2), fmt_signed(r_spk, 1))

    # --- ligne 2 : p99 A vs B (jamais inventé hors distribution)
    def p99_arm(label, agg, names):
        s = "%s %s ms" % (label, fmt(agg["p99_ms"], 2))
        if abba:
            s += " " + bracket(legs, names, "p99_ms", 2, " ms")
        return s

    if A["p99_ms"] is None and B["p99_ms"] is None:
        line2 = ("p99 A vs B : n/a — pas de distribution frames.bin "
                 "(compteurs >50ms/bloc uniquement)")
    else:
        line2 = "p99 A vs B : %s vs %s" % (p99_arm("A", A, names_a),
                                           p99_arm("B", B, names_b))
        d_p99, r_p99 = rel_delta(A["p99_ms"], B["p99_ms"])
        if d_p99 is not None:
            if r_p99 is None:
                line2 += " — Δ %s ms" % fmt_signed(d_p99, 2)
            else:
                line2 += " — Δ %s ms (%s%%)" % (fmt_signed(d_p99, 2),
                                                 fmt_signed(r_p99, 1))
        else:
            line2 += " (p99 seulement si frames.bin sur le bras)"

    # --- ligne 3 : conclusion
    both_zero = (A["spikes_per_min"] == 0 and B["spikes_per_min"] == 0)
    if A["spikes_per_min"] is None or B["spikes_per_min"] is None:
        missing = [x for x, v in (("A", A["spikes_per_min"]), ("B", B["spikes_per_min"]))
                   if v is None]
        line3 = "conclusion : indéterminée — spikes/min inconnu bras %s" % ", ".join(missing)
        if issues:
            line3 += " (%s)" % "; ".join(issues)
    else:
        if both_zero:
            head = "neutre — aucun spike >50 ms des deux côtés"
        elif r_spk is not None and r_spk <= -GAIN_PCT:
            head = "gain — B réduit les spikes de %.1f%%" % abs(r_spk)
        elif r_spk is not None and r_spk >= GAIN_PCT:
            head = "perte — B augmente les spikes de %.1f%%" % r_spk
        elif A["spikes_per_min"] == 0:
            head = "perte — A à 0 spike/min, B à %s/min" % fmt(B["spikes_per_min"], 2)
        elif B["spikes_per_min"] == 0:
            head = "gain — B à 0 spike/min, A à %s/min" % fmt(A["spikes_per_min"], 2)
        else:
            head = "neutre — Δspikes/min %s%% sous le seuil de %.0f%%" % (
                fmt_signed(r_spk, 1), GAIN_PCT)
        # contradiction éventuelle du p99 (mitigé)
        if A["p99_ms"] is not None and B["p99_ms"] is not None:
            d_p99, _r = rel_delta(A["p99_ms"], B["p99_ms"])
            gain_spk = head.startswith("gain")
            perte_spk = head.startswith("perte")
            if d_p99 is not None and ((gain_spk and d_p99 > 0) or
                                      (perte_spk and d_p99 < 0)):
                head += ", mais p99 %s (%s ms) → mitigé" % (
                    "en hausse" if d_p99 > 0 else "en baisse", fmt_signed(d_p99, 2))
            elif gain_spk:
                head += ", p99 en baisse"
            elif perte_spk:
                head += ", p99 en hausse"
        src = source_tag(legs, names_a + names_b)
        head += " ; source : %s" % src
        if A["p99_ms"] is None and B["p99_ms"] is None:
            head += " (p99 n/a : compteurs seuls)"
        if issues:
            head = "partielle (%s) — %s" % ("; ".join(issues), head)
        line3 = "conclusion : " + head
    return [line1, line2, line3]


def proof_lines(legs, arms, expected, abba):
    out = ["--- preuve détaillée ---"]
    for leg in expected:
        d = legs[leg]
        if not d["present"]:
            out.append("%s : ABSENTE" % leg)
            continue
        w = d["window"]
        wtxt = ("fenêtre %s [%s..%s]" % (w["source"], fmt(w["lo"], 2), fmt(w["hi"], 2))
                if w else "fenêtre n/a")
        out.append(
            "%s [%s] %s | images=%s durée=%ss spikes>50ms=%s (%s%%) spikes/min=%s "
            "p99=%sms p50=%sms max=%sms ≥100ms=%s 3vb=%s (%s%%) "
            "≥3vb=%s (%s%%) ≥4vb=%s (%s%%) src_vb=%s fps=%s%s" % (
                leg, d["source"] or NA, wtxt,
                d["images"] if d["images"] is not None else NA,
                fmt(d["duration_s"], 2),
                d["spikes_n"] if d["spikes_n"] is not None else NA,
                fmt(d["spikes_pct"], 2), fmt(d["spikes_per_min"], 2),
                fmt(d["p99_ms"], 2), fmt(d["p50_ms"], 2), fmt(d["max_ms"], 2),
                d["ge100_n"] if d["ge100_n"] is not None else NA,
                d["n_3vb"] if d["n_3vb"] is not None else NA,
                fmt(d["pct_3vb"], 2),
                d["vb_ge3"] if d.get("vb_ge3") is not None else NA,
                fmt(100.0 * d["vb_ge3"] / d["vb_n"], 2) if d.get("vb_n") and d.get("vb_ge3") is not None else NA,
                d["vb_ge4"] if d.get("vb_ge4") is not None else NA,
                fmt(100.0 * d["vb_ge4"] / d["vb_n"], 2) if d.get("vb_n") and d.get("vb_ge4") is not None else NA,
                d.get("vb_source") or NA, fmt(d["fps"], 2),
                (" | notes : " + "; ".join(d["notes"])) if d["notes"] else ""))
    for label, names in (("A", ("A1", "A2") if abba else ("A",)),
                         ("B", ("B1", "B2") if abba else ("B",))):
        agg = arms[label]
        s = ("agrégat %s : spikes/min moy=%s p99 moy=%sms max=%sms (manches: %s)"
             % (label, fmt(agg["spikes_per_min"], 2), fmt(agg["p99_ms"], 2),
                fmt(agg["max_ms"], 2), ", ".join(agg["legs_used"]) or NA))
        if abba:
            s += (" | dérive spikes/min |%s−%s|=%s/min (%s%% de la moyenne)"
                  " dérive p99=%sms" % (
                      names[0], names[1], fmt(agg["drift_spikes_per_min"], 2),
                      fmt(agg["drift_spikes_pct"], 2), fmt(agg["drift_p99_ms"], 2)))
        out.append(s)
    out.append("fenêtre protocole : ly- +5,2 → +62,2 s, identique tous bras ; "
               "repli span signalé par manche le cas échéant.")
    out.append("compteurs log : sommés sur les transitions intra-fenêtre (la 1re ligne "
               "de la fenêtre est exclue : son bloc chevauche le bord) — même périmètre "
               "que les images comptées, ≠ somme brute des lignes de la fenêtre.")
    return out


def analyze(root):
    if not os.path.isdir(root):
        legs = {n: analyze_leg(root, n) for n in SIMPLE}
        arms = {"A": arm_aggregate(legs, ("A",)), "B": arm_aggregate(legs, ("B",))}
        issues = ["dossier de session absent : %s" % root]
        lines = build_lines(legs, arms, issues, abba=False)
        return {"legs": legs, "arms": arms, "issues": issues, "lines": lines,
                "expected": list(SIMPLE), "abba": False}
    present = {n for n in ABBA if os.path.isdir(os.path.join(root, n))}
    abba = bool(present)
    expected = list(ABBA) if abba else list(SIMPLE)
    legs = {n: analyze_leg(root, n) for n in expected}
    names_a = ("A1", "A2") if abba else ("A",)
    names_b = ("B1", "B2") if abba else ("B",)
    arms = {"A": arm_aggregate(legs, names_a), "B": arm_aggregate(legs, names_b)}
    issues = []
    for n in expected:
        if not legs[n]["present"]:
            issues.append("%s absente" % n)
        elif legs[n]["issues"]:
            issues.append("%s: %s" % (n, "; ".join(legs[n]["issues"])))
    lines = build_lines(legs, arms, issues, abba)
    vb = vb_lines(legs, names_a, names_b, abba)
    vb_head, vb_detail = (vb if vb else (None, None))
    return {"legs": legs, "arms": arms, "issues": issues, "lines": lines,
            "vb_lines": vb_head, "vb_detail": vb_detail,
            "expected": expected, "abba": abba}


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Verdict spikes (3 lignes superviseur) d'une session fair Xbox.")
    ap.add_argument("session", help="dossier de session (A1/B1/B2/A2 ou A/B)")
    ap.add_argument("--short", action="store_true",
                    help="imprimer seulement les 3 lignes (sans la preuve)")
    ap.add_argument("--json", action="store_true", help="sortie JSON au lieu du texte")
    args = ap.parse_args(argv)
    try:
        res = analyze(args.session)
    except Exception as exc:  # jamais de traceback, toujours les 3 lignes
        res = {"legs": {}, "arms": {"A": {}, "B": {}}, "issues": ["erreur interne: %s" % exc],
               "lines": ["spikes/min A vs B : n/a vs n/a",
                         "p99 A vs B : n/a",
                         "conclusion : indéterminée (erreur interne: %s)" % exc],
               "expected": [], "abba": False}

    if args.json:
        payload = {
            "session": os.path.basename(os.path.abspath(args.session)),
            "abba": res["abba"],
            "expected_legs": res["expected"],
            "window_protocol": "ly- +5,2 -> +62,2 s (t_ly+at+5,0 .. t_ly+at+for), identique tous bras",
            "legs": res["legs"],
            "arms": res["arms"],
            "issues": res["issues"],
            "lines": res["lines"],
            "vb_lines": res.get("vb_lines"),
            "vb": res.get("vb_detail"),
            "proof": proof_lines(res["legs"], res["arms"], res["expected"], res["abba"])
                     if res["expected"] else [],
        }
        print(json.dumps(payload, indent=2, ensure_ascii=False))
        return 0

    if res.get("vb_lines"):
        for line in res["vb_lines"]:
            print(line)
    for line in res["lines"]:
        print(line)
    if not args.short and res["expected"]:
        print("\n".join(proof_lines(res["legs"], res["arms"],
                                    res["expected"], res["abba"])))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # filet ultime : les 3 lignes, jamais de traceback
        print("spikes/min A vs B : n/a vs n/a")
        print("p99 A vs B : n/a")
        print("conclusion : indéterminée (%s)" % exc)
        sys.exit(0)
