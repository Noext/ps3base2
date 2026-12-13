#!/usr/bin/env python3
"""Coût par draw (µs/draw) par image — décomposition du `draw` total.

Usage :
  xbox-drawcost.py --arms DIR_A DIR_B [--json] [--bootstrap N] [--block L]
  xbox-drawcost.py SESSION [--exclude NOM ...] [--json] ...
  xbox-drawcost.py --all [ROOT ...] [--json] ...   sessions archivées, tableau unique

Critère primaire des leviers de draw : le **coût par draw**, pas le total
bruité. Une scène plus légère ferait baisser `draw` sans aucun levier ;
ce outil sépare les deux effets.

Par image fenêtrée avec `draws > 0` :
  ms_per_draw = draw_ms / draws            (critère primaire normalisé)
  us_per_draw = ms_per_draw * 1000         (conservé pour compatibilité)
  (GFRM1 `<d12f6I` : draw@2, draws@13)
Fenêtre marche identique pour tous les bras : `ly-` +5,2 → +62,2 s
(t_ly+at+5,0 .. t_ly+at+for) ; sans ly-, span observé, signalé.

Par bras (pool ; manches concaténées dans l'ordre temporel) : distribution
du coût par draw (n, moyenne, σ, p50/p90/p95/p99, max) + IC95 bootstrap
blocs circulaires L=10 de la moyenne ; même description pour draws/image
et draw_ms (mêmes images utilisables).

Comparaison A vs B (Δ = B − A) : Δ coût/draw (µs et %), Δ draws/image,
Δ draw_ms effectif. Décomposition exacte du Δ draw (ordonnancement
favorable au coût, interaction isolée à part) :
  Δdraw = (cB−cA)·nA/1000          [effet coût, ms]
        + cB·(nB−nA)/1000          [effet nombre, ms]
        + résidu = Δdraw effectif − les deux termes   [interaction/covariance]
Verdict (un seul) :
  `coût par draw en baisse`  — IC95 Δ coût exclut 0 (borne haute < 0) et Δ ≤ −2 %
  `nombre de draws en baisse` — idem sur draws/image, coût non en baisse
  `scène différente`         — les deux baisses significatives ensemble
  sinon `non concluant` (raisons précisées : IC, seuil 2 %, données).

Critère normalisé (champ `verdict_cout`, 3 voies, sur ms/draw) :
  `coût par draw en baisse` — Δ ≤ −2 % et IC95 < 0 ; `coût par draw en hausse`
  — Δ ≥ +2 % et IC95 > 0 ; sinon `coût par draw neutre` (`non concluant` sans
  données). `n_required` : images/bras requis pour détecter ±5 %/±2 %
  (α 5 % bilatéral, puissance 80 %, × DEFF blocs). `--all` : tableau unique
  de toutes les sessions archivées découvertes sous les racines données.
`--exclude NOM` (répétable) écarte une manche du pool (ex. B2 à
draws/flip divergent) ; elle reste tracée, marquée EXCLUE, dans la preuve.

Tolérant : tout absent/corrompu → `n/a`, jamais de traceback.
Stdlib uniquement. Lecture seule, aucun run.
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
COST_MIN_PCT = 2.0    # |Δ| minimal (%) pour un verdict « en baisse »
NREQ_PCTS = (5.0, 2.0)  # effets (%) visés par n_required (images/bras)
Z975 = 1.959963984540054
Z80 = 0.8416212335729143
ZSUM = Z975 + Z80       # α 5 % bilatéral, puissance 80 % (xbox-aa-variance)

LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")
GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")   # t, gap, draw, ..., draws@13 (80 o)
GVBS_REC = struct.Struct("<4q3q2Q2I")
REC_SIZE = 80

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_LY = re.compile(
    r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
METRICS = ("ms_per_draw", "us_per_draw", "draws_per_image", "draw_ms")
DEFAULT_ALL_ROOTS = ("/root/Dev/ps3/xbox-proof/sessions",
                     "/root/Dev/ps3/xbox-proof")


def fmt(v, nd=3):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def fmt_signed(v, nd=3):
    return NA if v is None else ("%+.*f" % (nd, float(v)))


def fmt_pct(v, nd=1):
    return NA if v is None else ("%+.*f%%" % (nd, float(v)))


def quantile(sorted_vals, q):
    """Interpolation linéaire rang q*(n-1) (convention des outils)."""
    if not sorted_vals:
        return None
    if len(sorted_vals) == 1:
        return sorted_vals[0]
    pos = q * (len(sorted_vals) - 1)
    lo = int(pos)
    hi = min(lo + 1, len(sorted_vals) - 1)
    frac = pos - lo
    return sorted_vals[lo] * (1.0 - frac) + sorted_vals[hi] * frac


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


# ------------------------------------------------------- bootstrap par blocs

def _block_prefix(vals, block):
    n = len(vals)
    ext = vals + vals[:block - 1] if block > 1 else vals
    pref = [0.0]
    for v in ext:
        pref.append(pref[-1] + v)
    return pref


def _resample_mean(vals, pref, block, rng):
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


def ci_excludes_zero_neg(ci):
    return ci is not None and ci[1] < 0


def _sd(vals):
    if len(vals) < 2:
        return None
    m = sum(vals) / len(vals)
    return math.sqrt(sum((v - m) ** 2 for v in vals) / (len(vals) - 1))


def n_required_images(a_vals, b_vals, pct, block=BLOCK, n_ai=None, n_bi=None):
    """Images/bras requis pour détecter ±pct % (α 5 % bilat., puiss. 80 %).

    n = Z²·(σA²+σB²)/Δ² avec Δ = pct % de moy(A). Corrélation par blocs
    (L) : DEFF = 1+2·Σ_{k=1..L−1}(1−k/L)·ρ̂(k) (ρ̂ poolé, paires ≥30), n
    effectif gonflé par DEFF. Retourne None si données insuffisantes.

    `n_ai`/`n_bi` : n effectif déjà corrigé (mode poolé par manche) ;
    `a_vals`/`b_vals` : σ et moyenne par bras. Sans eux, DEFF = ρ̂ des pools.
    """
    if not a_vals or not b_vals or len(a_vals) < 2 or len(b_vals) < 2:
        return None
    ma = sum(a_vals) / len(a_vals)
    sa, sb = _sd(a_vals), _sd(b_vals)
    if not ma or sa is None or sb is None:
        return None
    delta = abs(pct) / 100.0 * abs(ma)
    if delta <= 0:
        return None
    if sa == 0 and sb == 0:
        return 1
    if n_ai is not None and n_bi is not None:
        deff = 1.0
    else:
        deff = 1.0
        try:
            pairs = 0
            num = den = 0.0
            for vals in (a_vals, b_vals):
                m = sum(vals) / len(vals)
                v0 = sum((v - m) ** 2 for v in vals)
                if v0 <= 0:
                    continue
                for k in range(1, max(1, min(int(block), len(vals) - 1))):
                    w = 1.0 - k / float(block)
                    num += w * sum((vals[i] - m) * (vals[i + k] - m)
                                   for i in range(len(vals) - k))
                    den += w * v0
                    pairs += len(vals) - k
            rho = num / den if den else 0.0
            deff = max(1.0, 1.0 + 2.0 * rho) if pairs >= 30 else 1.0
        except Exception:
            deff = 1.0
    n_eff = deff * (ZSUM ** 2) * (sa * sa + sb * sb) / (delta * delta)
    return int(math.ceil(n_eff))


def cost_verdict(delta_pct, ci):
    """Verdict coût à 3 voies (ms/draw) : baisse / neutre / hausse."""
    if delta_pct is None or ci is None:
        return "non concluant"
    if delta_pct <= -COST_MIN_PCT and ci[1] < 0:
        return "coût par draw en baisse"
    if delta_pct >= COST_MIN_PCT and ci[0] > 0:
        return "coût par draw en hausse"
    return "coût par draw neutre"


# ------------------------------------------------------------------- sources

def parse_frames_bin(path):
    """GFRM1 (+GVBS1 apparié cohérent) → records {t, draw_ms, draws}.

    Même logique d'appariement GVBS1 que xbox-objective-gate.py.
    records=None si en-tête absent/illisible, liste vide si tronqué.
    """
    notes = []
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except Exception as exc:
        return None, ["frames.bin illisible (%s)" % exc]
    if len(data) < 8 or data[:8] != GFRM_MAGIC:
        return None, ["frames.bin sans en-tête GFRM1 (lu %r)" % data[:8]]
    body = data[8:]
    nblocks = len(body) // REC_SIZE
    if len(body) % REC_SIZE:
        notes.append("queue partielle de %d o ignorée" % (len(body) % REC_SIZE))
    if nblocks < 2:
        return [], notes + ["frames.bin tronqué (%d enregistrement(s))" % nblocks]
    blocks = [body[i * REC_SIZE:(i + 1) * REC_SIZE] for i in range(nblocks)]
    paired = False
    if nblocks >= 2:
        ok, cand = True, []
        for i in range(0, nblocks - 1, 2):
            v = GVBS_REC.unpack(blocks[i + 1])
            t_now, t_flip, nb_vb, vb_seq = v[0], v[3], v[7], v[8]
            if t_now <= 0 or (t_flip != -1 and t_flip < t_now) or nb_vb > 10000:
                ok = False
                break
            cand.append(vb_seq)
        if ok and cand and all(cand[i] <= cand[i + 1] for i in range(len(cand) - 1)):
            paired = True
    notes.append("frames.bin GFRM1%s" % ("+GVBS1" if paired else ""))
    g_blocks = blocks[0::2] if paired else blocks
    recs, bad = [], 0
    for blk in g_blocks:
        row = GFRM_REC.unpack(blk)
        t, draw, draws = float(row[0]), float(row[2]), int(row[13])
        if not (math.isfinite(t) and math.isfinite(draw)) or draw < 0:
            bad += 1
            continue
        recs.append({"t": t, "draw_ms": draw, "draws": draws})
    if bad:
        notes.append("%d enregistrement(s) non finis/négatifs exclus" % bad)
    return recs, notes


def scan_log_ly(path):
    """Injections ly- (t_ligne, at, for) d'un log."""
    lys = []
    if not path or not os.path.isfile(path):
        return lys
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return lys
    with fh:
        for line in fh:
            m = RE_TS.match(line)
            if not m:
                continue
            ml = RE_LY.search(line)
            if ml:
                lys.append((float(m.group(1)), float(ml.group(1)), float(ml.group(2))))
    return lys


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


def analyze_leg(legdir):
    """Images fenêtrées utilisables d'une manche : coût, draws, draw alignés."""
    label = os.path.basename(os.path.abspath(legdir)) or "leg"
    d = {"leg": label, "path": os.path.abspath(legdir),
         "present": os.path.isdir(legdir), "window": None,
         "n_records_window": None, "n_usable": 0, "n_zero_draws": 0,
         "values": {m: [] for m in METRICS}, "notes": [], "issues": []}
    if not d["present"]:
        d["issues"].append("manche absente")
        return d
    ly_all = []
    for name in LOG_CANDIDATES:
        ly_all.extend(scan_log_ly(os.path.join(legdir, name)))
    ly_all.sort(key=lambda x: x[0])
    fpath = os.path.join(legdir, "frames.bin")
    if not os.path.isfile(fpath):
        d["issues"].append("frames.bin absent")
        return d
    recs, notes = parse_frames_bin(fpath)
    d["notes"].extend(notes)
    if recs is None:
        d["issues"].append("frames.bin inexploitable")
        return d
    if not recs:
        d["issues"].append("frames.bin tronqué/vide")
        return d
    win = leg_window(ly_all, recs[0]["t"], recs[-1]["t"])
    d["window"] = win
    if win is None:
        d["issues"].append("fenêtre indéterminable (pas de ly-, pas de données)")
        return d
    if "pas de ly-" in win["source"]:
        d["issues"].append("fenêtre = span observé (pas de ly-)")
    lo, hi = win["lo"], win["hi"]
    win_recs = [r for r in recs if lo <= r["t"] <= hi]
    d["n_records_window"] = len(win_recs)
    for r in win_recs:
        if r["draws"] <= 0:
            d["n_zero_draws"] += 1
            continue
        d["values"]["ms_per_draw"].append(r["draw_ms"] / r["draws"])
        d["values"]["us_per_draw"].append(r["draw_ms"] * 1000.0 / r["draws"])
        d["values"]["draws_per_image"].append(float(r["draws"]))
        d["values"]["draw_ms"].append(r["draw_ms"])
    d["n_usable"] = len(d["values"]["us_per_draw"])
    if d["n_usable"] == 0:
        d["issues"].append("aucune image utilisable (draws>0) dans la fenêtre")
    return d


# ------------------------------------------------------------------ analyse

def describe(vals, n_iter, seed, block):
    """Distribution complète + IC95 bootstrap blocs de la moyenne."""
    if not vals:
        return {"n": None, "mean": None, "sd": None, "p50": None, "p90": None,
                "p95": None, "p99": None, "max": None, "mean_ci95": None}
    sv = sorted(vals)
    n = len(vals)
    mean = sum(vals) / n
    sd = None
    if n >= 2:
        sd = math.sqrt(sum((v - mean) ** 2 for v in vals) / (n - 1))
    return {"n": n, "mean": rnd(mean), "sd": rnd(sd),
            "p50": rnd(quantile(sv, 0.50)), "p90": rnd(quantile(sv, 0.90)),
            "p95": rnd(quantile(sv, 0.95)), "p99": rnd(quantile(sv, 0.99)),
            "max": rnd(sv[-1]), "mean_ci95": bootstrap_mean_ci(vals, n_iter, seed, block)}


def compare(pools, n_iter, block):
    """Δ B−A, décomposition et verdict à partir des pools par bras."""
    arms, deltas = {}, {}
    for arm in ("A", "B"):
        arms[arm] = {}
        for mi, m in enumerate(METRICS):
            seed = SEED + (7919 if arm == "A" else 104729) + mi * 17
            arms[arm][m] = describe(pools[arm][m], n_iter, seed, block)
    for mi, m in enumerate(METRICS):
        ma, mb = arms["A"][m]["mean"], arms["B"][m]["mean"]
        delta = rnd(mb - ma) if (ma is not None and mb is not None) else None
        pct = rnd(100.0 * (mb - ma) / ma, 3) if (delta is not None and ma) else None
        deltas[m] = {"delta": delta, "delta_pct": pct,
                     "ci95": bootstrap_delta_ci(pools["A"][m], pools["B"][m],
                                                n_iter, SEED + mi * 17, block),
                     "mean_A": ma, "mean_B": mb}
    # n requis (ms/draw, pools bruts) + verdict coût normalisé (3 voies).
    nreq = {}
    for pct in NREQ_PCTS:
        nreq["n_%d" % int(pct)] = n_required_images(
            pools["A"]["ms_per_draw"], pools["B"]["ms_per_draw"], pct, block)
    verdict_cout = cost_verdict(deltas["ms_per_draw"]["delta_pct"],
                                deltas["ms_per_draw"]["ci95"])
    # Décomposition exacte (moyennes par image, mêmes images utilisables).
    cA, cB = arms["A"]["us_per_draw"]["mean"], arms["B"]["us_per_draw"]["mean"]
    nA = arms["A"]["draws_per_image"]["mean"]
    nB = arms["B"]["draws_per_image"]["mean"]
    dA = arms["A"]["draw_ms"]["mean"]
    dB = arms["B"]["draw_ms"]["mean"]
    decomp = {"effet_cout_ms": None, "effet_nombre_ms": None,
              "residu_ms": None, "delta_draw_ms": None,
              "pred_A_ms": None, "pred_B_ms": None}
    if None not in (cA, cB, nA, nB, dA, dB):
        effet_cout = (cB - cA) * nA / 1000.0
        effet_nombre = cB * (nB - nA) / 1000.0
        delta_draw = dB - dA
        decomp = {"effet_cout_ms": rnd(effet_cout),
                  "effet_nombre_ms": rnd(effet_nombre),
                  "residu_ms": rnd(delta_draw - effet_cout - effet_nombre),
                  "delta_draw_ms": rnd(delta_draw),
                  "pred_A_ms": rnd(cA * nA / 1000.0),
                  "pred_B_ms": rnd(cB * nB / 1000.0)}
    # Verdict : baisses significatives (IC < 0) et ≥ 2 %.
    def baisse(m):
        dd = deltas[m]
        return (dd["delta_pct"] is not None and dd["delta_pct"] <= -COST_MIN_PCT
                and ci_excludes_zero_neg(dd["ci95"]))
    raisons = []
    cost_down, draws_down = baisse("us_per_draw"), baisse("draws_per_image")
    if cost_down and draws_down:
        verdict = "scène différente"
    elif cost_down:
        verdict = "coût par draw en baisse"
    elif draws_down:
        verdict = "nombre de draws en baisse"
    else:
        verdict = "non concluant"
        for m, lbl in (("us_per_draw", "coût/draw"), ("draws_per_image", "draws/image")):
            dd = deltas[m]
            if dd["delta"] is None:
                raisons.append("%s : Δ inconnu (données insuffisantes)" % lbl)
            elif dd["delta_pct"] > -COST_MIN_PCT:
                raisons.append("%s Δ %s (seuil −%.0f %% non atteint)"
                               % (lbl, fmt_pct(dd["delta_pct"]), COST_MIN_PCT))
            else:
                raisons.append("%s IC95 inclut 0" % lbl)
    return arms, deltas, decomp, verdict, raisons, nreq, verdict_cout


def build_session(session, n_iter, block, exclude):
    present = {n for n in ABBA if os.path.isdir(os.path.join(session, n))}
    expected_all = list(ABBA) if present else list(SIMPLE)
    excluded = [n for n in expected_all if n in exclude]
    expected = [n for n in expected_all if n not in exclude]
    legs = {n: analyze_leg(os.path.join(session, n)) for n in expected_all}
    pools = {"A": {m: [] for m in METRICS}, "B": {m: [] for m in METRICS}}
    for n in expected:
        arm = "A" if n.startswith("A") else "B"
        for m in METRICS:
            pools[arm][m].extend(legs[n]["values"][m])
    arms, deltas, decomp, verdict, raisons, nreq, verdict_cout = compare(
        pools, n_iter, block)
    issues = []
    for n in expected:
        if not legs[n]["present"]:
            issues.append("%s absente" % n)
        elif legs[n]["issues"]:
            issues.append("%s: %s" % (n, "; ".join(legs[n]["issues"])))
    return {"mode": "session", "expected": expected, "expected_all": expected_all,
            "excluded": excluded, "legs": legs, "pools": pools, "arms": arms,
            "deltas": deltas, "decomposition": decomp, "verdict": verdict,
            "verdict_cout": verdict_cout, "n_required": nreq,
            "verdict_reasons": raisons, "issues": issues}


def build_arms(dir_a, dir_b, n_iter, block):
    la, lb = analyze_leg(dir_a), analyze_leg(dir_b)
    pools = {"A": la["values"], "B": lb["values"]}
    arms, deltas, decomp, verdict, raisons, nreq, verdict_cout = compare(
        pools, n_iter, block)
    legs = {la["leg"]: la, lb["leg"]: lb}
    issues = []
    for leg in (la, lb):
        if not leg["present"]:
            issues.append("%s absente (%s)" % (leg["leg"], leg["path"]))
        elif leg["issues"]:
            issues.append("%s: %s" % (leg["leg"], "; ".join(leg["issues"])))
    return {"mode": "arms", "expected": [la["leg"], lb["leg"]],
            "expected_all": [la["leg"], lb["leg"]], "excluded": [],
            "legs": legs, "pools": pools, "arms": arms,
            "deltas": deltas, "decomposition": decomp, "verdict": verdict,
            "verdict_cout": verdict_cout, "n_required": nreq,
            "verdict_reasons": raisons, "issues": issues,
            "arm_dirs": {"A": os.path.abspath(dir_a), "B": os.path.abspath(dir_b)}}


def _is_session_dir(path):
    try:
        subs = {n for n in os.listdir(path)
                if os.path.isdir(os.path.join(path, n))}
    except Exception:
        return False
    return bool(subs & set(ABBA)) or ("A" in subs and "B" in subs)


def discover_sessions(roots):
    """Sessions archivées sous `roots` (profondeur ≤2), triées, dédupliquées.

    Sautées : segments `fixtures` (jeux de test synthétiques, pas des archives).
    """
    found = set()
    sig_seen = set()
    for root in roots:
        if not root or not os.path.isdir(root):
            continue
        cands = [os.path.abspath(root)]
        try:
            lvl1 = [os.path.join(root, e) for e in sorted(os.listdir(root))]
        except Exception:
            lvl1 = []
        cands.extend(lvl1)
        for d in lvl1:
            try:
                cands.extend(os.path.join(d, e) for e in sorted(os.listdir(d)))
            except Exception:
                pass
        for path in cands:
            if "fixtures" in path.split(os.sep):
                continue
            if _is_session_dir(path):
                # Dédoublonnage : même signature de manches (md5 frames.bin)
                # sous deux racines → une seule entrée (premier chemin trié).
                sig = []
                ok = True
                hit = False
                for leg in list(ABBA) + list(SIMPLE):
                    fp = os.path.join(path, leg, "frames.bin")
                    if os.path.isfile(fp):
                        hit = True
                        try:
                            st = os.stat(fp)
                            sig.append("%s:%d:%d" % (leg, st.st_size,
                                                     int(st.st_mtime)))
                        except Exception:
                            ok = False
                key = tuple(sig) if (ok and hit) else None
                ap = os.path.abspath(path)
                if key is not None:
                    if key in sig_seen:
                        continue
                    sig_seen.add(key)
                found.add(ap)
    return sorted(found)


def build_all(roots, n_iter, block):
    """Tableau unique : une ligne par session archivée (aucun pool inter-session)."""
    rows = []
    for path in discover_sessions(roots):
        name = os.path.basename(path) or path
        try:
            res = build_session(path, n_iter, block, ())
        except Exception as exc:
            rows.append({"session": name, "path": path, "issues": [str(exc)],
                         "verdict_cout": "non concluant", "verdict": "non concluant"})
            continue
        dc = res["decomposition"]
        dm = res["deltas"]["ms_per_draw"]
        rows.append({
            "session": name, "path": path,
            "n_A": res["arms"]["A"]["ms_per_draw"]["n"],
            "n_B": res["arms"]["B"]["ms_per_draw"]["n"],
            "ms_per_draw_A": res["arms"]["A"]["ms_per_draw"]["mean"],
            "ms_per_draw_B": res["arms"]["B"]["ms_per_draw"]["mean"],
            "ms_per_draw_A_p50": res["arms"]["A"]["ms_per_draw"]["p50"],
            "ms_per_draw_B_p50": res["arms"]["B"]["ms_per_draw"]["p50"],
            "ms_per_draw_A_p95": res["arms"]["A"]["ms_per_draw"]["p95"],
            "ms_per_draw_B_p95": res["arms"]["B"]["ms_per_draw"]["p95"],
            "delta_ms": dm["delta"], "delta_pct": dm["delta_pct"],
            "ci95_ms": dm["ci95"],
            "effet_cout_ms": dc["effet_cout_ms"],
            "effet_nombre_ms": dc["effet_nombre_ms"],
            "residu_ms": dc["residu_ms"], "delta_draw_ms": dc["delta_draw_ms"],
            "n_5": (res.get("n_required") or {}).get("n_5"),
            "n_2": (res.get("n_required") or {}).get("n_2"),
            "verdict_cout": res.get("verdict_cout", NA),
            "verdict": res["verdict"], "issues": res["issues"]})
    return {"mode": "all", "roots": [os.path.abspath(r) for r in roots],
            "sessions": rows}


# -------------------------------------------------------------------- rendu

UNITS = {"ms_per_draw": "ms/draw", "us_per_draw": "µs/draw",
         "draws_per_image": "draws/image", "draw_ms": "ms/image"}


def fmt_ci(ci):
    if not ci:
        return NA
    return "[%s, %s]" % (fmt(ci[0]), fmt(ci[1]))


def describe_line(m, s):
    return ("%s : n=%s moy=%s σ=%s p50=%s p90=%s p95=%s p99=%s max=%s IC95 moy=%s"
            % (m, s["n"] if s["n"] is not None else NA, fmt(s["mean"]),
               fmt(s["sd"]), fmt(s["p50"]), fmt(s["p90"]), fmt(s["p95"]),
               fmt(s["p99"]), fmt(s["max"]), fmt_ci(s["mean_ci95"])))


def build_text(res, n_iter, block):
    out = []
    cmp_txt = ("Δ = pool B − pool A" if res["mode"] == "session"
               else "Δ = %s − %s" % (res["arm_dirs"]["B"], res["arm_dirs"]["A"]))
    if res.get("excluded"):
        cmp_txt += " (hors pool : %s)" % ", ".join(res["excluded"])
    out.append("coût par draw (ms/draw, µs/draw) — %s ; bootstrap blocs L=%d, %d itérations, graine fixe"
               % (cmp_txt, block, n_iter))
    out.append("fenêtre ly- +5,2..+62,2 s identique tous bras (repli span signalé).")
    for n in res["expected_all"]:
        leg = res["legs"][n]
        w = leg["window"]
        wtxt = ("fenêtre %s [%s..%s]" % (w["source"], fmt(w["lo"], 2), fmt(w["hi"], 2))
                if w else "fenêtre n/a")
        tag = " EXCLUE" if n in res.get("excluded", []) else ""
        out.append("%s %s%s | utilisables %s/%s images (draws=0 exclus : %s) | %s"
                   % (n, "ABSENTE" if not leg["present"] else "présente", tag,
                      leg["n_usable"] if leg["n_usable"] is not None else NA,
                      leg["n_records_window"] if leg["n_records_window"] is not None else NA,
                      leg["n_zero_draws"], wtxt))
        if leg["notes"]:
            out.append("  notes : " + "; ".join(leg["notes"]))
    for arm in ("A", "B"):
        out.append("bras %s :" % arm)
        for m in METRICS:
            out.append("  " + describe_line(m, res["arms"][arm][m]))
    out.append("Δ B−A par métrique :")
    for m in METRICS:
        dd = res["deltas"][m]
        out.append("  %s : Δ=%s %s (%s) IC95=%s — A %s vs B %s"
                   % (m, fmt_signed(dd["delta"]), UNITS[m], fmt_pct(dd["delta_pct"]),
                      fmt_ci(dd["ci95"]), fmt(dd["mean_A"]), fmt(dd["mean_B"])))
    dc = res["decomposition"]
    out.append("décomposition Δdraw (ms/image ; favorable au coût, résidu isolé) :")
    out.append("  effet coût %s ms + effet nombre %s ms + résidu %s ms = Δdraw effectif %s ms"
               % (fmt_signed(dc["effet_cout_ms"]), fmt_signed(dc["effet_nombre_ms"]),
                  fmt_signed(dc["residu_ms"]), fmt_signed(dc["delta_draw_ms"])))
    out.append("  (prédit c·n/1000 : A %s ms, B %s ms ; écart au résidu ci-dessus)"
               % (fmt(dc["pred_A_ms"]), fmt(dc["pred_B_ms"])))
    nr = res.get("n_required") or {}
    out.append("n requis ms/draw (images/bras, alpha 5 pct, puiss. 80 pct) : "
               "+-5 pct=%s +-2 pct=%s" % (nr.get("n_5") or NA, nr.get("n_2") or NA))
    out.append("verdict coût (ms/draw) : %s" % res.get("verdict_cout", NA))
    v = res["verdict"]
    if v == "non concluant":
        out.append("verdict : non concluant — " + "; ".join(res["verdict_reasons"] or ["n/a"]))
    else:
        out.append("verdict : %s" % v)
    if res["issues"]:
        out.append("problèmes : " + "; ".join(res["issues"]))
    return "\n".join(out)


def build_all_text(res, n_iter, block):
    out = ["ms/draw par session archivée — Δ = B−A ; bootstrap blocs L=%d, "
           "%d itérations ; n requis alpha 5 pct/puissance 80 pct."
           % (block, n_iter),
           "| session | n A/B | ms/draw A | ms/draw B | Δ % | IC95 Δ (ms/draw) | "
           "effet coût (ms) | effet nombre (ms) | n requis ±5 % | ±2 % | verdict coût |",
           "|---|---:|---:|---:|---:|---|---:|---:|---:|---:|---|"]
    for r in res["sessions"]:
        na = r.get("n_A") if r.get("n_A") is not None else NA
        nb = r.get("n_B") if r.get("n_B") is not None else NA
        out.append("| %s | %s/%s | %s | %s | %s | %s | %s | %s | %s | %s | %s |"
                   % (r["session"], na, nb, fmt(r.get("ms_per_draw_A"), 5),
                      fmt(r.get("ms_per_draw_B"), 5), fmt_pct(r.get("delta_pct")),
                      fmt_ci(r.get("ci95_ms")), fmt_signed(r.get("effet_cout_ms")),
                      fmt_signed(r.get("effet_nombre_ms")),
                      r.get("n_5") or NA, r.get("n_2") or NA,
                      r.get("verdict_cout", NA)))
    return "\n".join(out)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Coût par draw (µs/draw) par image depuis frames.bin : "
                    "distribution, Δ A vs B et décomposition coût vs nombre.")
    ap.add_argument("session", nargs="?", default=None,
                    help="dossier de session (A1/B1/B2/A2 ou A/B) ; inutile avec --arms")
    ap.add_argument("--arms", nargs=2, metavar=("DIR_A", "DIR_B"), default=None,
                    help="comparer deux manches choisies : Δ = DIR_B − DIR_A")
    ap.add_argument("--exclude", action="append", default=[], metavar="NOM",
                    help="écarter une manche du pool (répétable, ex. --exclude B2)")
    ap.add_argument("--all", nargs="*", metavar="ROOT", default=None,
                    help="sessions archivées sous ROOT… (défaut : xbox-proof) ; "
                         "tableau unique, un verdict coût par session")
    ap.add_argument("--json", action="store_true", help="sortie JSON au lieu du texte")
    ap.add_argument("--bootstrap", type=int, default=2000,
                    help="itérations bootstrap (défaut 2000)")
    ap.add_argument("--block", type=int, default=BLOCK,
                    help="longueur de bloc bootstrap (défaut 10)")
    args = ap.parse_args(argv)
    if args.all is not None:
        if args.session is not None or args.arms:
            ap.error("--all est exclusif de SESSION et --arms")
        if args.exclude:
            ap.error("--exclude est sans objet avec --all")
        roots = list(args.all) or list(DEFAULT_ALL_ROOTS)
        try:
            res_all = build_all(roots, max(0, args.bootstrap), max(1, args.block))
        except Exception as exc:  # jamais de traceback
            res_all = {"mode": "all", "roots": roots, "sessions": [],
                       "error": str(exc)}
        if args.json:
            print(json.dumps(dict(res_all, bootstrap={"iterations": max(0, args.bootstrap),
                                                       "block": max(1, args.block),
                                                       "seed": SEED}),
                             indent=2, ensure_ascii=False))
        else:
            print(build_all_text(res_all, max(0, args.bootstrap), max(1, args.block)))
            if res_all.get("error"):
                print("problèmes : %s" % res_all["error"])
        return 0
    if args.arms:
        if args.session is not None:
            ap.error("SESSION et --arms sont exclusifs")
        if args.exclude:
            ap.error("--exclude est sans objet avec --arms")
    elif not args.session:
        ap.error("il faut SESSION, --arms DIR_A DIR_B ou --all [ROOT…]")
    n_iter = max(0, args.bootstrap)
    block = max(1, args.block)
    try:
        if args.arms:
            res = build_arms(args.arms[0], args.arms[1], n_iter, block)
        else:
            res = build_session(args.session, n_iter, block, tuple(args.exclude))
    except Exception as exc:  # jamais de traceback
        res = None
        err = str(exc)
        if args.json:
            print(json.dumps({"verdict": "non concluant", "error": err,
                              "arms": {}, "deltas": {}, "decomposition": {}},
                             indent=2, ensure_ascii=False))
        else:
            print("coût par draw : n/a (%s)" % err)
            print("verdict : non concluant (%s)" % err)
        return 0

    if args.json:
        legs_json = {}
        for n, leg in res["legs"].items():
            legs_json[n] = {k: v for k, v in leg.items() if k != "values"}
            legs_json[n]["n_usable"] = leg["n_usable"]
        payload = {"mode": res["mode"], "arms_dirs": res.get("arm_dirs"),
                   "excluded": res.get("excluded", []),
                   "bootstrap": {"iterations": n_iter, "block": block, "seed": SEED},
                   "threshold_pct": COST_MIN_PCT,
                   "legs": legs_json, "arms": res["arms"], "deltas": res["deltas"],
                   "decomposition": res["decomposition"],
                   "verdict": res["verdict"], "verdict_cout": res.get("verdict_cout"),
                   "n_required": res.get("n_required"),
                   "verdict_reasons": res["verdict_reasons"],
                   "issues": res["issues"],
                   "text": build_text(res, n_iter, block)}
        print(json.dumps(payload, indent=2, ensure_ascii=False))
        return 0
    print(build_text(res, n_iter, block))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # filet ultime : n/a, jamais de traceback
        print("coût par draw : n/a (%s)" % exc)
        print("verdict : non concluant (%s)" % exc)
        sys.exit(0)
