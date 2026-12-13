#!/usr/bin/env python3
"""Rapport ABBA une page (protocole superviseur) — lecture seule, tolérant.

Usage : xbox-abba-report.py DOSSIER_ABBA [--json] [--reference-ref FPS]
        DOSSIER_ABBA contient A1/ B1/ B2/ A2/ (tolère aussi A/ B/ seul).

En tête : les 3 lignes standard vb (`% ≥3 vb` puis `% ≥4 vb` par bras,
Δ B−A en points avec IC95 de Newcombe, verdict vb ;
docs/perf/VERDICT-VB.md), sources par manche : log `framebudget: vb=N`
(exact), GVBS1 apparié (exact), sinon `round(gap/16,6667 ms)` estimé.
Δ refusé si les sources diffèrent entre bras ou si n poolé < 100/bras.

Par manche (fenêtre `ly-`+5,20..+62,20, sinon span des flips) :
  build-id, md5, flips, fps, images ≥50 ms et % (somme des compteurs
  `>50ms` PAR BLOC de 60 flips — pas cumulatifs), images ≥100 ms,
  worst, vblanks/flip, % 3 vb, draws/flip (informatif).
Agrégation : A=(A1+A2)/2, B=(B1+B2)/2 ; dérive |A1−A2|, |B1−B2|
(invalide si >4 %) ; IC bootstrap 95 % sur les blocs appariés si
disponible ; verdict gain prouvé / neutre / perte / invalide.
Contrôle référence : fps(A1/A2) >5 % sous la médiane des sessions de
référence connues (--reference-ref, sinon dossier `ref-median.json`
ou env XBOX_REF_MEDIAN_FPS) → alerte, mesure non concluante.
Absent → `n/a`, jamais de traceback. Stdlib uniquement.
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
LEGS = ("A1", "B1", "B2", "A2")
VB_MS = 1000.0 / 59.94
VB_MS60 = 1000.0 / 60.0   # période de référence des vb estimés (round)
MIN_FLIPS = 300          # manche inexploitable < 300 flips fenêtre
MIN_BLOCKS = 8           # IC bootstrap : blocs appariés minimum
DRIFT_MAX_PCT = 4.0      # dérive fps invalide au-delà (%)
REF_ALERT_PCT = 5.0      # référence anormale au-delà (%)
Z95 = 1.959963984540054
MIN_POOL_VB = 100         # effectif poolé minimal/bras pour un Δ vb

GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")
GVBS_REC = struct.Struct("<4q3q2Q2I")
REC_SIZE = 80

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_BUILD = re.compile(r"\bbuild:\s*id\s+(\S+)")
RE_LY = re.compile(r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_FLIP = re.compile(
    r"rsx:\s*flip\s+([0-9]+)\s*\(buffer\s+([0-9]+)\)\s*worst\s+"
    r"([0-9]+(?:\.[0-9]+)?)\s*ms,\s*>50ms\s+([0-9]+),\s*>100ms\s+([0-9]+)")
RE_FLIP_LOOSE = re.compile(r"\brsx:\s*flip\s+(\d+)", re.I)
RE_SONDE = re.compile(
    r"vblank sonde.*?flips\s*=\s*([0-9]+)\s+vblanks/flip\s*=\s*([0-9]+(?:\.[0-9]+)?)")
RE_SLOW = re.compile(r"slowframe:.*?present gap\s+([0-9]+(?:\.[0-9]+)?)\s*ms", re.I)
RE_LOST = re.compile(r"DEVICE\s+LOST|device lost|crash:\s*signal|segfault", re.I)
RE_MD5 = re.compile(r"\b[0-9a-f]{32}\b")
RE_COUNTERS = re.compile(r"counters:\s*draws\s+(\d+).*?\bframe\s+(\d+)")
RE_FB_VB = re.compile(r"framebudget:\s*f=(\d+).*?\bvb=(\d+)\s+total_ms=")


def read_text(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as fh:
            return fh.read()
    except Exception:
        return ""


def load_json(path):
    try:
        with open(path, encoding="utf-8") as fh:
            d = json.load(fh)
        return d if isinstance(d, dict) else None
    except Exception:
        return None


def median(vals):
    v = sorted(vals)
    n = len(v)
    if not n:
        return None
    return v[n // 2] if n % 2 else 0.5 * (v[n // 2 - 1] + v[n // 2])


def quantile(vals, q):
    if not vals:
        return None
    s = sorted(vals)
    if len(s) == 1:
        return s[0]
    pos = q * (len(s) - 1)
    lo = int(pos)
    hi = min(lo + 1, len(s) - 1)
    return s[lo] + (pos - lo) * (s[hi] - s[lo])


def scan_log(path):
    """Mono-passe tolérante : flips-blocs, sondes, compteurs, erreurs, vb=."""
    s = {"build_id": None, "flips": [], "sondes": [], "counters": [],
         "slow": [], "lost": 0, "ly": [], "fb_vb": []}
    if not path or not os.path.isfile(path):
        return s
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return s
    with fh:
        for line in fh:
            if s["build_id"] is None:
                m = RE_BUILD.search(line)
                if m:
                    s["build_id"] = m.group(1).strip()
            m = RE_TS.match(line)
            t = float(m.group(1)) if m else None
            if t is None:
                continue
            ml = RE_LY.search(line)
            if ml:
                s["ly"].append((t, float(ml.group(1)), float(ml.group(2))))
                continue
            mf = RE_FLIP.search(line)
            if mf:
                s["flips"].append((t, int(mf.group(1)), float(mf.group(3)),
                                    int(mf.group(4)), int(mf.group(5))))
                continue
            if RE_FLIP_LOOSE.search(line):
                m2 = RE_FLIP_LOOSE.search(line)
                s["flips"].append((t, int(m2.group(1)), None, None, None))
                continue
            ms = RE_SONDE.search(line)
            if ms:
                s["sondes"].append((t, int(ms.group(1)), float(ms.group(2))))
                continue
            mc = RE_COUNTERS.search(line)
            if mc:
                s["counters"].append((t, int(mc.group(1))))
                continue
            msw = RE_SLOW.search(line)
            if msw:
                s["slow"].append((t, float(msw.group(1))))
            mf2 = RE_FB_VB.search(line)
            if mf2:
                s["fb_vb"].append((t, int(mf2.group(1)), int(mf2.group(2))))
            if RE_LOST.search(line):
                s["lost"] += 1
    return s


def parse_frames_vb(path):
    """[(t, gap, nb_vb|None)] + paired depuis frames.bin GFRM1 (+GVBS1 si cohérent).

    Même logique d'appariement que xbox-spike-verdict.py.
    """
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except Exception:
        return [], False
    if len(data) < 8 or data[:8] != GFRM_MAGIC:
        return [], False
    body = data[8:]
    nblocks = len(body) // REC_SIZE
    if nblocks < 2:
        return [], False
    blocks = [body[i * REC_SIZE:(i + 1) * REC_SIZE] for i in range(nblocks)]
    paired, gvbs = False, []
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
    g_blocks = blocks[0::2] if paired else blocks
    recs = []
    for idx, blk in enumerate(g_blocks):
        row = GFRM_REC.unpack(blk)
        t, gap = float(row[0]), float(row[1])
        if not (math.isfinite(t) and math.isfinite(gap)) or gap < 0:
            continue
        nb_vb = None
        if paired and idx < len(gvbs) and gvbs[idx][2] != -1:
            nb_vb = gvbs[idx][0]
        recs.append((t, gap, nb_vb))
    return recs, paired


def leg_findings(root, leg):
    """Métriques d'une manche ; tout absent → None (affiché n/a)."""
    legdir = os.path.join(root, leg)
    d = {"leg": leg, "present": os.path.isdir(legdir),
         "build_id": None, "md5": None, "flips": None, "fps": None,
         "ge50": None, "ge50_pct": None, "ge100": None, "worst_ms": None,
         "vblanks_per_flip": None, "pct_3vb": None, "draws_per_flip": None,
         "device_lost": 0, "blocks": [],
         "vb_source": None, "vb_exact": False, "vb_n": None,
         "vb_ge3": None, "vb_ge4": None, "vb_window": None}
    if not d["present"]:
        return d
    # md5 déployé
    m = RE_MD5.search(read_text(os.path.join(legdir, "share-md5.txt")))
    if m:
        d["md5"] = m.group(0)
    else:
        slog = read_text(os.path.join(root, "session.log"))
        m = re.search(r"manche\s+%s\b[^\n]*?md5=([0-9a-f]{32})" % re.escape(leg), slog)
        if m:
            d["md5"] = m.group(1)
    # log : ps3base.log sinon nav.log
    logp = os.path.join(legdir, "ps3base.log")
    if not os.path.isfile(logp):
        for alt in ("nav.log",):
            if os.path.isfile(os.path.join(legdir, alt)):
                logp = os.path.join(legdir, alt)
                break
    s = scan_log(logp)
    if s["build_id"]:
        d["build_id"] = s["build_id"]
    d["device_lost"] = s["lost"]
    flips = s["flips"]
    if not flips:
        return d
    # fenêtre marche : dernière injection ly- (+5,20..+62,20), sinon span
    if s["ly"]:
        t_line, at_s, for_s = s["ly"][-1]
        lo, hi = t_line + at_s + 5.0, t_line + at_s + for_s
    else:
        lo, hi = flips[0][0], flips[-1][0]
    # fenêtre effective ∩ span observé (bornes incluses)
    lo, hi = max(lo, flips[0][0]), min(hi, flips[-1][0])
    if hi <= lo:
        return d
    win = [f for f in flips if lo <= f[0] <= hi]
    # blocs de transition i−1→i (i s'indice dans win) ; le compteur du
    # bloc d'arrivée appartient à l'intervalle, jamais cumulatif.
    blocks, intervals = [], []
    for (t0, c0, _w0, _a0, _b0), (t1, c1, w1, a1, b1) in zip(win, win[1:]):
        delta = c1 - c0
        if delta < 0:
            delta = c1
        if delta <= 0 or t1 <= t0:
            continue
        spacing = (t1 - t0) / delta * 1000.0
        blocks.append((t1, delta, spacing, a1, b1, w1))
        intervals.append(spacing)
    total_flips = sum(b[1] for b in blocks)
    if total_flips:
        d["flips"] = total_flips
    span = win[-1][0] - win[0][0] if len(win) >= 2 else 0.0
    if total_flips and span > 0:
        d["fps"] = round(total_flips / span, 3)
    if blocks:
        d["ge50"] = sum(b[3] for b in blocks if b[3] is not None) if \
            any(b[3] is not None for b in blocks) else None
        d["ge100"] = sum(b[4] for b in blocks if b[4] is not None) if \
            any(b[4] is not None for b in blocks) else None
        ws = [b[5] for b in blocks if b[5] is not None]
        d["worst_ms"] = round(max(ws), 1) if ws else None
        if d["ge50"] is not None and total_flips:
            d["ge50_pct"] = round(100.0 * d["ge50"] / total_flips, 3)
        d["blocks"] = [{"t": b[0], "delta": b[1], "spacing_ms": round(b[2], 3),
                        "ge50": b[3], "ge100": b[4], "worst_ms": b[5]}
                       for b in blocks]
    # vblanks/flip : sonde pondérée par flips ; % 3 vb : intervalles/bloc
    sond = [x for x in s["sondes"] if lo <= x[0] <= hi]
    if sond and sum(x[1] for x in sond) > 0:
        d["vblanks_per_flip"] = round(
            sum(x[1] * x[2] for x in sond) / sum(x[1] for x in sond), 3)
    if intervals:
        d["pct_3vb"] = round(100.0 * sum(
            1 for v in intervals
            if max(1, int(round(v / VB_MS))) == 3) / len(intervals), 2)
    # draws/flip (informatif) : delta compteurs fenêtre / flips fenêtre
    ctr = [(t, c) for t, c in s["counters"] if lo <= t <= hi]
    if len(ctr) >= 2 and total_flips:
        d["draws_per_flip"] = round((ctr[-1][1] - ctr[0][1]) / total_flips, 1)
    # --- vb par image (fenêtre de la manche) : log > GVBS1 > gap estimé
    d["vb_window"] = [round(lo, 3), round(hi, 3)]
    fb_rows = [(t, vb) for (t, _f, vb) in sorted(s.get("fb_vb", []))
               if lo <= t <= hi]
    fpath = os.path.join(legdir, "frames.bin")
    frec, fpaired = ([], False)
    if os.path.isfile(fpath):
        frec, fpaired = parse_frames_vb(fpath)
    vb_rows = None
    if fb_rows:
        vb_rows, d["vb_source"], d["vb_exact"] = fb_rows, "log", True
    elif fpaired and frec:
        r = [(t, nb) for (t, _g, nb) in frec
             if nb is not None and lo <= t <= hi]
        if r:
            vb_rows, d["vb_source"], d["vb_exact"] = r, "gvbs", True
    if vb_rows is None and frec:
        r = [(t, int(round(g / VB_MS60))) for (t, g, _nb) in frec
             if lo <= t <= hi]
        if r:
            vb_rows, d["vb_source"], d["vb_exact"] = r, "gap", False
    if vb_rows:
        d["vb_n"] = len(vb_rows)
        d["vb_ge3"] = sum(1 for _t, vb in vb_rows if vb >= 3)
        d["vb_ge4"] = sum(1 for _t, vb in vb_rows if vb >= 4)
    return d


def pct_delta(a, b):
    if a is None or b is None or not a:
        return None
    return round(abs(b - a) / abs(a) * 100.0, 3)


def bootstrap_ci_fps(legs_ab, n_iter=2000, seed=20261212):
    """IC 95 % de Δfps (B−A en %) par bootstrap sur blocs appariés.

    Blocs appariés = blocs de transition alignés par rang dans chaque
    manche (A1+A2 blocs vs B1+B2 blocs). Rééchantillonnage indépendant
    des deux côtés ; fps = flips/span recalculé sur l'échantillon.
    Retourne (ic_fps_pct, ic_p50_ms, n_pairs) ou (None, None, n)."""
    def pool(names):
        rows = []
        for n in names:
            rows += legs_ab[n]["blocks"]
        return rows

    a_rows, b_rows = pool(("A1", "A2")), pool(("B1", "B2"))
    na, nb = min(len(a_rows), len(b_rows)), None
    n_pairs = min(len(a_rows), len(b_rows))
    if n_pairs < MIN_BLOCKS:
        return None, None, n_pairs

    def fps_of(rows):
        fl = sum(r["delta"] for r in rows)
        sp = sum(r["spacing_ms"] * r["delta"] / 1000.0 for r in rows)
        return fl / sp if fl and sp > 0 else None

    def p50_of(rows):
        return quantile([r["spacing_ms"] for r in rows], 0.5)

    pa, pb = fps_of(a_rows), fps_of(b_rows)
    if not pa or not pb:
        return None, None, n_pairs
    rng = random.Random(seed)
    diffs_fps, diffs_p50 = [], []
    for _ in range(n_iter):
        sa = [a_rows[rng.randrange(len(a_rows))] for _ in range(len(a_rows))]
        sb = [b_rows[rng.randrange(len(b_rows))] for _ in range(len(b_rows))]
        fa, fb = fps_of(sa), fps_of(sb)
        if fa and fb and fa > 0:
            diffs_fps.append(100.0 * (fb - fa) / fa)
        qa, qb = p50_of(sa), p50_of(sb)
        if qa is not None and qb is not None:
            diffs_p50.append(qb - qa)
    if len(diffs_fps) < 100:
        return None, None, n_pairs
    ic_fps = [round(quantile(diffs_fps, 0.025), 2),
              round(quantile(diffs_fps, 0.975), 2)]
    ic_p50 = ([round(quantile(diffs_p50, 0.025), 2),
               round(quantile(diffs_p50, 0.975), 2)] if diffs_p50 else None)
    return ic_fps, ic_p50, n_pairs


def mean2(x, y):
    return round((x + y) / 2.0, 3) if x is not None and y is not None else None


def reference_median(root, cli_value):
    """Médiane fps des sessions de référence connues, si déclarée."""
    if cli_value is not None:
        return float(cli_value), "--reference-ref"
    env = os.environ.get("XBOX_REF_MEDIAN_FPS")
    if env:
        try:
            return float(env), "env XBOX_REF_MEDIAN_FPS"
        except Exception:
            pass
    for name in ("ref-median.json", "reference-median.json"):
        d = load_json(os.path.join(root, name))
        if d:
            for k in ("median_fps", "fps_median", "ref_fps", "fps"):
                if isinstance(d.get(k), (int, float)):
                    return float(d[k]), name
            vals = d.get("sessions_fps") or d.get("fps")
            if isinstance(vals, list) and vals:
                nums = [float(v) for v in vals if isinstance(v, (int, float))]
                if nums:
                    return float(median(nums)), name
    return None, NA


def verdict(legs, agg, drift, ic_fps, ic_ge50_ok, ref_alerts, reasons_out):
    """Verdict superviseur ; `invalide` prime sur tout le reste."""
    reasons = []
    for leg in LEGS:
        d = legs[leg]
        if not d["present"]:
            reasons.append("%s absent" % leg)
        elif d["device_lost"]:
            reasons.append("%s: DEVICE LOST/crash (%d)" % (leg, d["device_lost"]))
        elif d["flips"] is None or d["flips"] < MIN_FLIPS:
            reasons.append("%s: N insuffisant (%s flips < %d)"
                           % (leg, d["flips"] if d["flips"] is not None else NA,
                              MIN_FLIPS))
    a_ids = {legs[n]["build_id"] for n in ("A1", "A2") if legs[n]["build_id"]}
    b_ids = {legs[n]["build_id"] for n in ("B1", "B2") if legs[n]["build_id"]}
    if a_ids and b_ids and a_ids == b_ids:
        reasons.append("build-ids identiques A/B (%s)" % sorted(a_ids)[0])
    if len(a_ids) > 1:
        reasons.append("build-ids A divergents (%s)" % ", ".join(sorted(a_ids)))
    if len(b_ids) > 1:
        reasons.append("build-ids B divergents (%s)" % ", ".join(sorted(b_ids)))
    if drift["A"] is not None and drift["A"] > DRIFT_MAX_PCT:
        reasons.append("dérive A |A1−A2| %.2f %% > %.0f %%" % (drift["A"], DRIFT_MAX_PCT))
    if drift["B"] is not None and drift["B"] > DRIFT_MAX_PCT:
        reasons.append("dérive B |B1−B2| %.2f %% > %.0f %%" % (drift["B"], DRIFT_MAX_PCT))
    reasons_out.extend(reasons)
    if reasons:
        return "invalide"
    dfps = agg["delta_fps_pct"]
    if dfps is None:
        return "invalide" if reasons else "neutre"
    contains0 = ic_fps is not None and ic_fps[0] <= 0 <= ic_fps[1]
    if dfps >= 5.0 and not contains0 and ic_ge50_ok:
        return "gain prouvé"
    if dfps <= -5.0 and not contains0:
        return "perte"
    return "neutre"


def fmt(v, nd=2):
    return NA if v is None else ("%%.%df" % nd) % float(v)


# --- lignes vb standard (docs/perf/VERDICT-VB.md) -------------------------

def _wilson(k, n, z=Z95):
    if not n:
        return None
    p = k / n
    denom = 1.0 + z * z / n
    centre = (p + z * z / (2.0 * n)) / denom
    half = z * math.sqrt(p * (1.0 - p) / n + z * z / (4.0 * n * n)) / denom
    return (max(0.0, centre - half), min(1.0, centre + half))


def _newcombe(k_a, n_a, k_b, n_b, z=Z95):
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


def vb_pool_leg(legs, names):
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


def vb_compare_pools(pa, pb):
    if not pa["n"] or not pb["n"]:
        return False, "bras sans vb exploitable", None, None
    if not ((pa["exact"] and pb["exact"]) or pa["source_id"] == pb["source_id"]):
        return False, ("sources incomparables (%s vs %s) — Δ refusé"
                       % (pa["source_id"], pb["source_id"])), None, None
    if pa["n"] < MIN_POOL_VB or pb["n"] < MIN_POOL_VB:
        return True, ("effectif poolé insuffisant (%d vs %d < %d/bras)"
                      % (pa["n"], pb["n"], MIN_POOL_VB)), None, None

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


def vb_head_lines_abba(legs):
    """3 lignes vb standard depuis les legs A1/B1/B2/A2 ; (None, None) si aucun vb."""
    pa = vb_pool_leg(legs, ("A1", "A2"))
    pb = vb_pool_leg(legs, ("B1", "B2"))
    if not pa["n"] and not pb["n"]:
        return None, None
    wins = [legs[n].get("vb_window") for n in LEGS if legs.get(n) and legs[n].get("vb_n")]
    wtxt = ("fenêtre marche [%s..%s] (par manche)" % (fmt(wins[0][0], 2), fmt(wins[0][1], 2))
            if wins and wins[0] else "fenêtre marche (par manche)")
    sa = "source=%s" % (pa["source_id"] or "n/a") if pa["exact"] else "source=estimée"
    sb = "source=%s" % (pb["source_id"] or "n/a") if pb["exact"] else "source=estimée"
    _c, raison, d3, d4 = vb_compare_pools(pa, pb)
    l1 = ("vb : ≥3 vb A=%s vs B=%s%s [%s vs %s] ; %s, nA=%d nB=%d"
          % (_vpct(pa["ge3"], pa["n"]), _vpct(pb["ge3"], pb["n"]),
             _vdiff_txt(d3), sa, sb, wtxt, pa["n"], pb["n"]))
    l2 = ("vb : ≥4 vb A=%s vs B=%s%s [%s vs %s] ; %s, nA=%d nB=%d"
          % (_vpct(pa["ge4"], pa["n"]), _vpct(pb["ge4"], pb["n"]),
             _vdiff_txt(d4), sa, sb, wtxt, pa["n"], pb["n"]))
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
              "window": wtxt}
    return [l1, l2, l3], detail


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Rapport ABBA une page (lecture seule, tolérant).")
    ap.add_argument("root", help="dossier ABBA (A1/ B1/ B2/ A2/)")
    ap.add_argument("--json", action="store_true", help="sortie JSON au lieu du markdown")
    ap.add_argument("--reference-ref", type=float, default=None,
                    help="médiane fps des sessions de référence connues")
    ap.add_argument("--bootstrap", type=int, default=2000,
                    help="itérations bootstrap (défaut 2000)")
    args = ap.parse_args(argv)
    root = args.root
    if not os.path.isdir(root):
        print("dossier ABBA introuvable : %s" % root, file=sys.stderr)
        return 2

    legs = {leg: leg_findings(root, leg) for leg in LEGS}
    drift = {"A": pct_delta(legs["A1"]["fps"], legs["A2"]["fps"]),
             "B": pct_delta(legs["B1"]["fps"], legs["B2"]["fps"])}
    agg_a_fps, agg_b_fps = mean2(legs["A1"]["fps"], legs["A2"]["fps"]), \
        mean2(legs["B1"]["fps"], legs["B2"]["fps"])
    agg_a_ge50, agg_b_ge50 = mean2(legs["A1"]["ge50_pct"], legs["A2"]["ge50_pct"]), \
        mean2(legs["B1"]["ge50_pct"], legs["B2"]["ge50_pct"])
    delta_fps_pct = (round(100.0 * (agg_b_fps - agg_a_fps) / agg_a_fps, 3)
                     if agg_a_fps and agg_b_fps is not None else None)
    # %≥50 : baisse ≥30 % OU 0 des deux côtés (cas limite compté gagné)
    if agg_a_ge50 is not None and agg_b_ge50 is not None:
        if agg_a_ge50 == 0 and agg_b_ge50 == 0:
            ge50_ok, ge50_rel = True, None
        else:
            ge50_rel = round(100.0 * (agg_a_ge50 - agg_b_ge50) / agg_a_ge50, 3) \
                if agg_a_ge50 > 0 else None
            ge50_ok = ge50_rel is not None and ge50_rel >= 30.0
    else:
        ge50_ok, ge50_rel = False, None

    ref_med, ref_src = reference_median(root, args.reference_ref)
    ref_alerts = []
    if ref_med:
        for leg in ("A1", "A2"):
            f = legs[leg]["fps"]
            if f is not None and ref_med and f < 0.95 * ref_med:
                ref_alerts.append(
                    "%s fps %.2f >%.0f %% sous la médiane de référence "
                    "%.2f (%s) — manche de référence anormale, "
                    "mesure non concluante" % (leg, f, REF_ALERT_PCT, ref_med, ref_src))

    ic_fps, ic_p50, n_pairs = bootstrap_ci_fps(legs, n_iter=max(0, args.bootstrap)) \
        if args.bootstrap > 0 else (None, None, 0)
    reasons = []
    label = verdict(legs, {"delta_fps_pct": delta_fps_pct}, drift, ic_fps,
                    ge50_ok, ref_alerts, reasons)
    if ref_alerts:
        reasons.extend(ref_alerts)
        if label == "gain prouvé":
            label = "neutre"  # mesure non concluante : pas de gain prouvé
    if not reasons:
        if delta_fps_pct is None:
            reasons.append("Δfps inconnu (manche sans fps exploitable)")
        elif label == "gain prouvé":
            reasons.append("Δfps %+.2f %% ≥ 5 %%, IC95 %s ne contient pas 0, "
                           "%%≥50 %s" % (delta_fps_pct,
                                         "[%.2f, %.2f]" % tuple(ic_fps) if ic_fps else NA,
                                         "en baisse ≥30 %%" if ge50_rel is not None
                                         else "0 des deux côtés"))
        elif label == "perte":
            reasons.append("Δfps %+.2f %% ≤ −5 %%" % delta_fps_pct)
        else:
            reasons.append("Δfps %s sous les seuils (IC95 %s)"
                           % (fmt(delta_fps_pct), "[%.2f, %.2f]" % tuple(ic_fps)
                              if ic_fps else NA))

    vb_head, vb_detail = vb_head_lines_abba(legs)

    result = {
        "root": os.path.basename(os.path.abspath(root)), "legs": legs,
        "vb_lines": vb_head, "vb": vb_detail,
        "aggregation": {"A_fps": agg_a_fps, "B_fps": agg_b_fps,
                        "A_ge50_pct": agg_a_ge50, "B_ge50_pct": agg_b_ge50,
                        "delta_fps_pct": delta_fps_pct, "delta_ge50_pct_rel": ge50_rel,
                        "ge50_down_30pct_or_zero": ge50_ok},
        "drift_pct": drift,
        "bootstrap95": {"delta_fps_pct": ic_fps, "delta_p50_ms": ic_p50,
                        "block_pairs_n": n_pairs,
                        "iterations": args.bootstrap if args.bootstrap > 0 else 0},
        "reference": {"median_fps": ref_med, "source": ref_src, "alerts": ref_alerts},
        "verdict": {"label": label, "reasons": reasons},
    }

    if args.json:
        print(json.dumps(result, indent=2, ensure_ascii=False))
        return 0

    def ge50s(leg):
        d = legs[leg]
        c = "%s (%s%%)" % (d["ge50"] if d["ge50"] is not None else NA,
                           fmt(d["ge50_pct"], 2))
        return c

    lines = ["# Rapport ABBA — `%s`" % result["root"], ""]
    if vb_head:
        lines.extend(vb_head)
        lines.append("")
    lines.append("| Manche | build-id | md5 | flips | fps | ≥50 ms (n, %) | "
                 "≥100 ms | worst (ms) | vblanks/flip | % 3 vb | % ≥3 vb | % ≥4 vb | draws/flip* |")
    lines.append("|---|---|---|---:|---:|---|---:|---:|---:|---:|---:|---:|---:|")
    for leg in LEGS:
        d = legs[leg]
        def _vbcell(key):
            if d.get("vb_n") and d.get(key) is not None:
                return "%.1f%% (%d/%d)" % (100.0 * d[key] / d["vb_n"], d[key], d["vb_n"])
            return NA
        lines.append("| %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |" % (
            leg, d["build_id"] or NA,
            (d["md5"][:8] if d["md5"] else NA), d["flips"] if d["flips"] is not None else NA,
            fmt(d["fps"]), ge50s(leg),
            d["ge100"] if d["ge100"] is not None else NA,
            fmt(d["worst_ms"], 1), fmt(d["vblanks_per_flip"], 2),
            fmt(d["pct_3vb"], 1), _vbcell("vb_ge3"), _vbcell("vb_ge4"),
            fmt(d["draws_per_flip"], 0)))
    lines.append("")
    lines.append("- A=(A1+A2)/2 fps **%s**, %%≥50 **%s** ; B=(B1+B2)/2 fps **%s**, %%≥50 **%s**"
                 % (fmt(agg_a_fps), fmt(agg_a_ge50), fmt(agg_b_fps), fmt(agg_b_ge50)))
    lines.append("- Δfps B−A **%s %%** ; Δ%%≥50 rel. **%s** ; dérive A **%s %%**, B **%s %%** (>%.0f %% = invalide)"
                 % (fmt(delta_fps_pct), fmt(ge50_rel), fmt(drift["A"]), fmt(drift["B"]),
                    DRIFT_MAX_PCT))
    lines.append("- IC95 bootstrap Δfps %% : **%s** (Δp50 ms : %s) — blocs appariés n=%s"
                 % ("[%.2f, %.2f]" % tuple(ic_fps) if ic_fps else NA,
                    "[%.2f, %.2f]" % tuple(ic_p50) if ic_p50 else NA, n_pairs))
    if ref_med:
        lines.append("- Référence : médiane fps %.2f (%s)%s"
                     % (ref_med, ref_src,
                        "".join(" ; " + a for a in ref_alerts)))
    lines.append("- **Verdict : %s** — %s" % (label, "; ".join(reasons)))
    lines.append("- *draws/flip informatif, ne décide pas du verdict.")
    print("\n".join(lines))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # jamais de traceback sur logs absents/corrompus
        print("n/a (%s)" % exc)
        sys.exit(0)
