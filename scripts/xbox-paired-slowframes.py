#!/usr/bin/env python3
"""Apparie les images lentes entre deux bras et localise le poste qui diffère.

Usage :
  xbox-paired-slowframes.py DIR_A DIR_B [--json] [--slow-ms 50]
      [--tol-ms 5] [--draws-tol-pct 10] [--min-pairs 3] [--bootstrap 2000]
  xbox-paired-slowframes.py --arms DIR_A DIR_B ...
  xbox-paired-slowframes.py --leg-a DIR_A --leg-b DIR_B ...

DIR_A / DIR_B sont des dossiers de manche (`frames.bin` GFRM1/GVBS1 +
`ps3base.log`, sinon `nav.log`), comme pour xbox-mechanism-verdict --arms.
Δ = B − A.

Contexte (SLOW-FRAME-SIGNATURE `fe025be7`) : à draws fixé, le résidu
`gap − draw` prend +11…+21 ms alors que `draw` n'explique que +1…+5 ms ;
la cause est dans `wait`/`submit`/`top1`, absents de `frames.bin`. Cet
outil apparie donc les images lentes des deux bras sur le TOTAL à charge
égale, puis compare poste par poste dans la même image.

Méthode :
  - Fenêtre marche `ly-` +5,2 → +62,2 s (convention xbox-mechanism-verdict) ;
    sans ly-, span observé, signalé.
  - Cohorte lente par bras : `total_ms > --slow-ms` (défaut 50), où
    `total_ms` = champ `framebudget` s'il est présent, sinon `gap`
    de frames.bin.
  - Appariement glouton 1-1 sans remise, par |Δtotal| croissant, sous
    contraintes : |Δtotal| ≤ --tol-ms (défaut 5) et `draws` comparable
    (|Δdraws| ≤ max(--draws-tol-abs, --draws-tol-pct % de max(draws)),
    défaut 10 %) quand les deux côtés ont `draws`.
  - Par paire, Δ (B−A) de `draw_ms`, `wait_ms`, `submit_ms`, `top1_ms`,
    `vb` (champs `framebudget`, joints à l'image ; `vb` retombe sur
    GVBS1 `nb_vb`), plus diagnostics `gap`, `total_ms`, `draws`,
    résidu `gap − draw`. Sortie : nombre de paires, Δ moyen et IC95
    bootstrap (percentiles) de chaque poste, et la conclusion
    « la différence est dans draw / wait / submit … ».
  - Jointure framebudget↔image : par indice si les comptes dans la
    fenêtre sont égaux, sinon plus proche timestamp (--join-tol-ms) ;
    framebudget trop sparse (<80 % des images) → ignoré, signalé.

Repli sans `framebudget` (aucune ligne des deux côtés) : comparaison
`gap`/`draw` (frames.bin) et résidu `gap − draw` seuls, avec mention
explicite que `wait` ne peut pas être attribué.

Conclusion (postes en ms uniquement ; `vb`/`draws` informatifs) :
significatif = IC95 exclut 0 et |Δ| ≥ 1 ms ; dominant si |Δ| ≥ 1,5× le
second significatif, sinon « mixte » ; aucun significatif → non concluant.

Tolérant : absent/corrompu → `n/a`, jamais de traceback. Stdlib uniquement.
"""

from __future__ import annotations

import argparse
import bisect
import json
import math
import os
import random
import re
import struct
import sys

NA = "n/a"
SEED = 20261213
DELTA_MIN_MS = 1.0     # |Δ| minimal pour « significatif » (ms), cf. verdict
DOMINANCE = 1.5        # |Δ dominant| ≥ 1,5 × |Δ second| sinon « mixte »
LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")
REC_SIZE = 80
GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")   # t, gap, draw, tex, ..., draws(I), ...
GVBS_REC = struct.Struct("<4q3q2Q2I")  # ... nb_vb@56, vb_seq@64 ...
MS_POSTES = ("draw_ms", "wait_ms", "submit_ms", "top1_ms")
FB_FLOATS = ("draw_ms", "wait_ms", "submit_ms", "top1_ms", "total_ms")
FB_INTS = ("vb", "draws")

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_LY = re.compile(
    r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_FB = re.compile(r"framebudget:\s")
RE_FB_FLOAT = {k: re.compile(r"\b%s=([0-9]+(?:\.[0-9]+)?)" % k) for k in FB_FLOATS}
RE_FB_FLOAT["top1_ms"] = re.compile(r"\btop1(?:_ms)?=([0-9]+(?:\.[0-9]+)?)")
RE_FB_INT = {
    "vb": re.compile(r"\b(?:nb_)?vb=(\d+)"),
    "draws": re.compile(r"\bdraws=(\d+)"),
}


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


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


def mean_of(vals):
    return None if not vals else round(sum(vals) / len(vals), 6)


def bootstrap_ci(deltas, n_iter, seed):
    """IC95 percentiles du Δ moyen apparié (rééchantillonnage des paires)."""
    if len(deltas) < 2 or n_iter < 20:
        return None
    rng = random.Random(seed)
    n = len(deltas)
    means = sorted(sum(deltas[rng.randrange(n)] for _ in range(n)) / n
                   for _ in range(n_iter))
    return [round(quantile(means, 0.025), 4), round(quantile(means, 0.975), 4)]


def ci_excludes_zero(ci):
    return ci is not None and (ci[0] > 0 or ci[1] < 0)


# ------------------------------------------------------------------- sources

def scan_log(path):
    """Fenêtre ly- + lignes framebudget (t, dict de champs)."""
    s = {"ly": [], "fb": []}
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
                for name in FB_FLOATS:
                    mm = RE_FB_FLOAT[name].search(line)
                    vals[name] = float(mm.group(1)) if mm else None
                for name in FB_INTS:
                    mm = RE_FB_INT[name].search(line)
                    vals[name] = int(mm.group(1)) if mm else None
                if any(v is not None for v in vals.values()):
                    s["fb"].append((t, vals))
    return s


def parse_frames_bin(path):
    """GFRM1 (+GVBS1 apparié cohérent) → records dicts bruts par image.

    records=None si en-tête absent/illisible ; [] si tronqué. Même
    logique d'appariement GVBS1 que xbox-spike-verdict.py.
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
    paired, gvbs = False, []
    if nblocks >= 2:
        ok, cand = True, []
        for i in range(0, nblocks - 1, 2):
            v = GVBS_REC.unpack(blocks[i + 1])
            t_now, t_flip, nb_vb, vb_seq = v[0], v[3], v[7], v[8]
            if t_now <= 0 or (t_flip != -1 and t_flip < t_now) or nb_vb > 10000:
                ok = False
                break
            cand.append((nb_vb, vb_seq, t_flip))
        if ok and cand and all(cand[i][1] <= cand[i + 1][1]
                               for i in range(len(cand) - 1)):
            paired, gvbs = True, cand
    notes.append("frames.bin GFRM1%s" % ("+GVBS1" if paired else ""))
    g_blocks = blocks[0::2] if paired else blocks
    recs, bad = [], 0
    for idx, blk in enumerate(g_blocks):
        row = GFRM_REC.unpack(blk)
        t, gap, draw = float(row[0]), float(row[1]), float(row[2])
        draws = int(row[13])
        if not (math.isfinite(t) and math.isfinite(gap)
                and math.isfinite(draw)) or gap < 0 or draw < 0:
            bad += 1
            continue
        nb_vb = gvbs[idx][0] if (paired and idx < len(gvbs)
                                 and gvbs[idx][2] != -1) else None
        recs.append({"t": t, "gap": gap, "draw_frames": draw,
                     "draws_frames": draws if draws > 0 else None,
                     "vb_gvbs": nb_vb})
    if bad:
        notes.append("%d enregistrement(s) non finis/négatifs exclus" % bad)
    return recs, notes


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


def join_fb(recs, fb_rows, join_tol_ms):
    """Joint les lignes framebudget (fenêtrées) aux images. Retourne
    (mode, notes) : index si comptes égaux, nearest sinon, sparse si
    le framebudget est trop épars pour être joint par image."""
    notes = []
    if not fb_rows:
        return "absent", notes
    if len(fb_rows) < 0.8 * max(1, len(recs)):
        return "sparse", ["framebudget trop sparse (%d lignes pour %d images) : ignoré"
                          % (len(fb_rows), len(recs))]
    if len(fb_rows) == len(recs):
        for rec, (_t, vals) in zip(recs, fb_rows):
            rec["fb"] = vals
        return "index", notes
    tol = join_tol_ms / 1000.0
    fb_ts = [t for t, _v in fb_rows]
    joined = 0
    for rec in recs:
        t = rec["t"]
        j = bisect.bisect_left(fb_ts, t)
        best, best_dt = None, None
        for k in (j - 1, j):
            if 0 <= k < len(fb_rows):
                dt = abs(fb_ts[k] - t)
                if best_dt is None or dt < best_dt:
                    best, best_dt = k, dt
        if best is not None and best_dt <= tol:
            rec["fb"] = fb_rows[best][1]
            joined += 1
    notes.append("framebudget joint au plus proche timestamp (%d/%d images, tol ±%.0f ms)"
                 % (joined, len(recs), join_tol_ms))
    return "nearest", notes


def load_leg(path, join_tol_ms):
    """Images fenêtrées d'une manche, framebudget joint si possible."""
    label = os.path.basename(os.path.abspath(path)) or "leg"
    d = {"leg": label, "path": os.path.abspath(path),
         "present": os.path.isdir(path), "window": None, "records": [],
         "fb_mode": "absent", "fb_rows_in_window": 0, "notes": [], "issues": []}
    if not d["present"]:
        d["issues"].append("dossier de manche absent")
        return d
    scans, ly_all, fb_all = {}, [], []
    for name in LOG_CANDIDATES:
        p = os.path.join(path, name)
        if os.path.isfile(p):
            scans[name] = scan_log(p)
    for s in scans.values():
        ly_all.extend(s["ly"])
        fb_all.extend(s["fb"])
    ly_all.sort(key=lambda x: x[0])
    fb_all.sort(key=lambda x: x[0])
    seen, fb_rows = set(), []
    for t, vals in fb_all:
        key = (round(t, 6),) + tuple(vals.get(k) for k in FB_FLOATS + FB_INTS)
        if key not in seen:
            seen.add(key)
            fb_rows.append((t, vals))

    recs, notes = [], []
    fpath = os.path.join(path, "frames.bin")
    if os.path.isfile(fpath):
        parsed, notes = parse_frames_bin(fpath)
        recs = parsed or []
    else:
        notes.append("frames.bin absent")
    d["notes"].extend(notes)

    window = leg_window(ly_all,
                        recs[0]["t"] if recs else (fb_rows[0][0] if fb_rows else None),
                        recs[-1]["t"] if recs else (fb_rows[-1][0] if fb_rows else None))
    d["window"] = window
    if window and "pas de ly-" in window["source"]:
        d["issues"].append("fenêtre = span observé (pas de ly-)")
    if window:
        recs = [r for r in recs if window["lo"] <= r["t"] <= window["hi"]]
        fb_win = [(t, v) for t, v in fb_rows if window["lo"] <= t <= window["hi"]]
    else:
        fb_win = fb_rows
        d["issues"].append("fenêtre indéterminable (ni ly-, ni données)")
    d["fb_rows_in_window"] = len(fb_win)
    mode, jnotes = join_fb(recs, fb_win, join_tol_ms)
    d["fb_mode"], d["notes"] = mode, d["notes"] + jnotes
    if not recs:
        d["issues"].append("aucune image frames.bin dans la fenêtre")
    for r in recs:
        r["fb"] = r.get("fb")
        r["total_ms"] = (r["fb"].get("total_ms")
                         if r["fb"] and r["fb"].get("total_ms") is not None
                         else r["gap"])
    d["records"] = recs
    return d


def frame_value(rec, poste):
    fb = rec.get("fb") or {}
    if poste == "draw_ms":
        if fb.get("draw_ms") is not None:
            return fb["draw_ms"]
        return rec["draw_frames"]
    if poste in ("wait_ms", "submit_ms", "top1_ms"):
        return fb.get(poste)
    if poste == "vb":
        if fb.get("vb") is not None:
            return fb["vb"]
        return rec.get("vb_gvbs")
    if poste == "gap":
        return rec["gap"]
    if poste == "total_ms":
        return rec["total_ms"]
    if poste == "draws":
        if fb.get("draws") is not None:
            return fb["draws"]
        return rec.get("draws_frames")
    if poste == "residuel":
        d = frame_value(rec, "draw_ms")
        return None if d is None else rec["gap"] - d
    return None


# --------------------------------------------------------------- appariement

def draws_compatible(da, db, tol_pct, tol_abs):
    if da is None or db is None:
        return True
    return abs(da - db) <= max(float(tol_abs), tol_pct / 100.0 * max(da, db))


def pair_slow(slow_a, slow_b, tol_ms, tol_pct, tol_abs):
    """Glouton 1-1 par |Δtotal| croissant (fenêtre ±tol par bisect)."""
    order_b = sorted(range(len(slow_b)), key=lambda j: slow_b[j]["total_ms"])
    totals_b = [slow_b[j]["total_ms"] for j in order_b]
    cands = []
    for i, ra in enumerate(slow_a):
        ta = ra["total_ms"]
        lo = bisect.bisect_left(totals_b, ta - tol_ms)
        hi = bisect.bisect_right(totals_b, ta + tol_ms)
        da = frame_value(ra, "draws")
        for k in range(lo, hi):
            rb = slow_b[order_b[k]]
            db = frame_value(rb, "draws")
            if not draws_compatible(da, db, tol_pct, tol_abs):
                continue
            ddraws = abs(da - db) if (da is not None and db is not None) else 0
            cands.append((abs(ta - rb["total_ms"]), ddraws, i, order_b[k]))
    cands.sort()
    used_a, used_b, pairs = set(), set(), []
    for _dt, _dd, i, j in cands:
        if i in used_a or j in used_b:
            continue
        used_a.add(i)
        used_b.add(j)
        pairs.append((slow_a[i], slow_b[j]))
    pairs.sort(key=lambda p: p[0]["t"])
    return pairs


def poste_stats(pairs, poste, n_iter, seed):
    deltas, a_vals, b_vals = [], [], []
    for ra, rb in pairs:
        va, vb = frame_value(ra, poste), frame_value(rb, poste)
        if va is None or vb is None:
            continue
        deltas.append(float(vb) - float(va))
        a_vals.append(float(va))
        b_vals.append(float(vb))
    return {"poste": poste, "n": len(deltas) or None,
            "delta_moyen_ms": rnd(mean_of(deltas)),
            "delta_moyen": rnd(mean_of(deltas)),
            "mean_a": rnd(mean_of(a_vals)), "mean_b": rnd(mean_of(b_vals)),
            "ci95": bootstrap_ci(deltas, n_iter, seed) if deltas else None,
            "_deltas": deltas}


def significant(stats):
    return (stats["delta_moyen_ms"] is not None
            and abs(stats["delta_moyen_ms"]) >= DELTA_MIN_MS
            and ci_excludes_zero(stats["ci95"]))


def build_conclusion(postes, mode, n_pairs, min_pairs):
    """Texte de conclusion + poste dominant. Mode repli sans framebudget :
    mention explicite que wait ne peut pas être attribué."""
    wait_attribuable = postes["wait_ms"]["n"] is not None
    if mode == "gap_draw_fallback":
        dr, res = postes["draw_ms"], postes["residuel"]
        if n_pairs < min_pairs:
            txt = ("non concluant — repli gap/draw (framebudget absent) : %d paire(s) "
                   "appariée(s) < --min-pairs=%d ; wait ne peut pas être attribué"
                   % (n_pairs, min_pairs))
            return txt, None, []
        if significant(res) and (dr["delta_moyen_ms"] is None
                                 or abs(res["delta_moyen_ms"]) >= abs(dr["delta_moyen_ms"])):
            txt = ("repli gap/draw (framebudget absent) : la différence attribuable "
                   "est le résidu gap−draw (Δ %s ms, IC95 %s) ; wait ne peut pas être "
                   "attribué (ni wait_ms, ni submit_ms, ni top1_ms dans frames.bin)"
                   % (fmt_signed(res["delta_moyen_ms"]), _fmt_ci(res["ci95"])))
            return txt, "residuel", ["residuel_gap_minus_draw"]
        if significant(dr):
            txt = ("repli gap/draw (framebudget absent) : la différence attribuable "
                   "est dans draw (Δ %s ms, IC95 %s) ; wait ne peut pas être attribué "
                   "(ni wait_ms, ni submit_ms, ni top1_ms dans frames.bin)"
                   % (fmt_signed(dr["delta_moyen_ms"]), _fmt_ci(dr["ci95"])))
            return txt, "draw_ms", ["draw_ms"]
        txt = ("repli gap/draw (framebudget absent) : ni draw ni le résidu ne "
               "ressortent (Δ draw %s ms, Δ résidu %s ms) ; wait ne peut pas être "
               "attribué (ni wait_ms, ni submit_ms, ni top1_ms dans frames.bin)"
               % (fmt_signed(dr["delta_moyen_ms"]), fmt_signed(res["delta_moyen_ms"])))
        return txt, None, []

    sig = [postes[p] for p in MS_POSTES if significant(postes[p])]
    sig.sort(key=lambda s: -abs(s["delta_moyen_ms"]))
    suffix = "" if wait_attribuable else \
        " ; wait ne peut pas être attribué (champ wait_ms absent)"
    if n_pairs < min_pairs:
        txt = ("non concluant — %d paire(s) appariée(s) < --min-pairs=%d%s"
               % (n_pairs, min_pairs, suffix))
        return txt, None, [s["poste"] for s in sig]
    if not sig:
        txt = ("non concluant — aucun poste ne ressort (|Δ| ≥ %.0f ms et IC95 "
               "excluant 0 requis)%s" % (DELTA_MIN_MS, suffix))
        return txt, None, []
    if len(sig) == 1 or abs(sig[0]["delta_moyen_ms"]) >= \
            DOMINANCE * abs(sig[1]["delta_moyen_ms"]):
        s = sig[0]
        txt = ("la différence est dans %s (Δ %s ms, IC95 %s, %d paires)%s"
               % (_short(s["poste"]), fmt_signed(s["delta_moyen_ms"]),
                  _fmt_ci(s["ci95"]), s["n"], suffix))
        return txt, s["poste"], [x["poste"] for x in sig]
    txt = ("la différence est mixte (%s Δ %s ms ; %s Δ %s ms, IC95 excluant 0 "
           "pour les deux)%s"
           % (_short(sig[0]["poste"]), fmt_signed(sig[0]["delta_moyen_ms"]),
              _short(sig[1]["poste"]), fmt_signed(sig[1]["delta_moyen_ms"]), suffix))
    return txt, "mixte", [x["poste"] for x in sig]


def _short(poste):
    return poste[:-3] if poste.endswith("_ms") else poste


def _fmt_ci(ci):
    return NA if not ci else "[%s, %s]" % (fmt(ci[0]), fmt(ci[1]))


# -------------------------------------------------------------------- analyse

def analyze(dir_a, dir_b, slow_ms, tol_ms, tol_pct, tol_abs,
            min_pairs, n_iter, join_tol_ms):
    leg_a = load_leg(dir_a, join_tol_ms)
    leg_b = load_leg(dir_b, join_tol_ms)
    slow_a = [r for r in leg_a["records"] if r["total_ms"] > slow_ms]
    slow_b = [r for r in leg_b["records"] if r["total_ms"] > slow_ms]
    pairs = pair_slow(slow_a, slow_b, tol_ms, tol_pct, tol_abs)

    has_fb = (leg_a["fb_mode"] in ("index", "nearest")
              and leg_b["fb_mode"] in ("index", "nearest"))
    mode = "framebudget" if has_fb else "gap_draw_fallback"
    postes = {}
    all_postes = MS_POSTES + ("vb", "gap", "total_ms", "draws", "residuel")
    for idx, poste in enumerate(all_postes):
        st = poste_stats(pairs, poste, n_iter, SEED + idx * 17)
        st.pop("_deltas", None)
        postes[poste] = st
    concl_txt, dominant, sig_postes = build_conclusion(
        postes, mode, len(pairs), min_pairs)
    match_key = ("total_ms (framebudget)"
                 if (leg_a["fb_mode"] in ("index", "nearest")
                     and leg_b["fb_mode"] in ("index", "nearest")
                     and any(r["fb"] and r["fb"].get("total_ms") is not None
                             for r in leg_a["records"] + leg_b["records"]))
                 else "gap (frames.bin ; total_ms absent ou framebudget non joint)")
    res = {
        "arms": {"A": dir_a, "B": dir_b},
        "labels": {"A": leg_a["leg"], "B": leg_b["leg"]},
        "params": {"slow_ms": slow_ms, "tol_ms": tol_ms,
                   "draws_tol_pct": tol_pct, "draws_tol_abs": tol_abs,
                   "min_pairs": min_pairs, "bootstrap": n_iter,
                   "jointure_tol_ms": join_tol_ms},
        "match_key": match_key, "mode": mode,
        "cohorts": {
            "A": {"images": len(leg_a["records"]), "slow_n": len(slow_a),
                  "window": leg_a["window"], "fb_mode": leg_a["fb_mode"],
                  "fb_rows_in_window": leg_a["fb_rows_in_window"],
                  "notes": leg_a["notes"], "issues": leg_a["issues"]},
            "B": {"images": len(leg_b["records"]), "slow_n": len(slow_b),
                  "window": leg_b["window"], "fb_mode": leg_b["fb_mode"],
                  "fb_rows_in_window": leg_b["fb_rows_in_window"],
                  "notes": leg_b["notes"], "issues": leg_b["issues"]}},
        "pairs": {"n": len(pairs),
                  "slow_unmatched_A": len(slow_a) - len(pairs),
                  "slow_unmatched_B": len(slow_b) - len(pairs)},
        "postes": postes,
        "conclusion": concl_txt, "dominant": dominant,
        "significant_postes": sig_postes,
    }
    return res


def render_text(res):
    p = res["params"]
    la, lb = res["labels"]["A"], res["labels"]["B"]
    ca, cb = res["cohorts"]["A"], res["cohorts"]["B"]
    lines = [
        "slow-frames appariées %s (A) vs %s (B) — Δ = B − A" % (la, lb),
        "clé d'appariement : %s à ±%s ms ; draws ±%s %% ; lente = total > %s ms"
        % (res["match_key"], fmt(p["tol_ms"], 1), fmt(p["draws_tol_pct"], 0),
           fmt(p["slow_ms"], 0)),
        "cohortes lentes : A %d/%d images, B %d/%d images (framebudget A=%s, B=%s)"
        % (ca["slow_n"], ca["images"], cb["slow_n"], cb["images"],
           ca["fb_mode"], cb["fb_mode"]),
        "paires appariées : %d (non appariées : A %d, B %d)"
        % (res["pairs"]["n"], res["pairs"]["slow_unmatched_A"],
           res["pairs"]["slow_unmatched_B"]),
        "",
        "| poste | n paires | Δ moyen (B−A) | IC95 Δ | moy A | moy B |",
        "|---|---:|---:|---|---:|---:|",
    ]
    for poste in ("draw_ms", "wait_ms", "submit_ms", "top1_ms", "vb",
                  "gap", "total_ms", "draws", "residuel"):
        s = res["postes"][poste]
        unit = "" if poste in ("vb", "draws") else " ms"
        lines.append("| %s | %s | %s%s | %s%s | %s | %s |" % (
            poste, s["n"] if s["n"] is not None else NA,
            fmt_signed(s["delta_moyen"]), unit,
            _fmt_ci(s["ci95"]), unit if s["ci95"] else "",
            fmt(s["mean_a"]), fmt(s["mean_b"])))
    lines.append("")
    lines.append("conclusion : " + res["conclusion"])
    for arm in ("A", "B"):
        c = res["cohorts"][arm]
        w = c["window"]
        wtxt = ("fenêtre [%s..%s] %s" % (fmt(w["lo"], 2), fmt(w["hi"], 2), w["source"])
                if w else "fenêtre n/a")
        extra = ""
        if c["notes"]:
            extra += " | notes : " + "; ".join(c["notes"])
        if c["issues"]:
            extra += " | problèmes : " + "; ".join(c["issues"])
        lines.append("%s %s%s" % (res["labels"][arm], wtxt, extra))
    return "\n".join(lines)


# --------------------------------------------------------------------- main

def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Apparie les images lentes entre deux bras (total ±tol, "
                    "draws comparable) et compare draw/wait/submit/top1/vb "
                    "poste par poste dans la même image.")
    ap.add_argument("dirs", nargs="*", metavar="DIR",
                    help="deux dossiers de manche (A B)")
    ap.add_argument("--arms", nargs=2, metavar=("DIR_A", "DIR_B"), default=None,
                    help="alias des deux dossiers positionnels")
    ap.add_argument("--leg-a", default=None, help="manche A")
    ap.add_argument("--leg-b", default=None, help="manche B")
    ap.add_argument("--json", action="store_true", help="sortie JSON")
    ap.add_argument("--slow-ms", type=float, default=50.0,
                    help="seuil de lenteur sur total_ms/gap (défaut 50)")
    ap.add_argument("--tol-ms", type=float, default=5.0,
                    help="tolérance |Δtotal| d'appariement (défaut 5)")
    ap.add_argument("--draws-tol-pct", type=float, default=10.0,
                    help="tolérance draws relative %% (défaut 10)")
    ap.add_argument("--draws-tol-abs", type=float, default=0.0,
                    help="tolérance draws absolue plancher (défaut 0)")
    ap.add_argument("--min-pairs", type=int, default=3,
                    help="paires minimales pour conclure (défaut 3)")
    ap.add_argument("--bootstrap", type=int, default=2000,
                    help="itérations bootstrap IC95 (défaut 2000)")
    ap.add_argument("--join-tol-ms", type=float, default=100.0,
                    help="tolérance de jointure framebudget nearest (défaut 100 ms)")
    args = ap.parse_args(argv)

    if args.arms:
        dir_a, dir_b = args.arms
    elif args.leg_a and args.leg_b:
        dir_a, dir_b = args.leg_a, args.leg_b
    elif len(args.dirs) == 2:
        dir_a, dir_b = args.dirs
    else:
        ap.error("il faut deux manches : DIR_A DIR_B, --arms DIR_A DIR_B "
                 "ou --leg-a/--leg-b")

    try:
        res = analyze(dir_a, dir_b, args.slow_ms, args.tol_ms,
                      args.draws_tol_pct, args.draws_tol_abs,
                      max(1, args.min_pairs), max(0, args.bootstrap),
                      args.join_tol_ms)
    except Exception as exc:  # tolérant : n/a, jamais de traceback
        res = {"arms": {"A": dir_a, "B": dir_b}, "labels": {"A": NA, "B": NA},
               "params": {}, "match_key": NA, "mode": "n/a",
               "cohorts": {"A": {"images": 0, "slow_n": 0, "window": None,
                                 "fb_mode": "n/a", "fb_rows_in_window": 0,
                                 "notes": [], "issues": [str(exc)]},
                           "B": {"images": 0, "slow_n": 0, "window": None,
                                 "fb_mode": "n/a", "fb_rows_in_window": 0,
                                 "notes": [], "issues": [str(exc)]}},
               "pairs": {"n": 0, "slow_unmatched_A": 0, "slow_unmatched_B": 0},
               "postes": {p: {"poste": p, "n": None, "delta_moyen_ms": None,
                              "delta_moyen": None, "mean_a": None,
                              "mean_b": None, "ci95": None}
                          for p in MS_POSTES + ("vb", "gap", "total_ms",
                                                "draws", "residuel")},
               "conclusion": "non concluant — n/a (%s)" % exc,
               "dominant": None, "significant_postes": []}

    if args.json:
        print(json.dumps(res, indent=2, ensure_ascii=False))
        return 0
    print(render_text(res))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # filet ultime : n/a, jamais de traceback
        print("slow-frames appariées : n/a (%s)" % exc)
        sys.exit(0)
