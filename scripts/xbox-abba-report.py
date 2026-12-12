#!/usr/bin/env python3
"""Rapport ABBA une page (protocole superviseur) — lecture seule, tolérant.

Usage : xbox-abba-report.py DOSSIER_ABBA [--json] [--reference-ref FPS]
        DOSSIER_ABBA contient A1/ B1/ B2/ A2/ (tolère aussi A/ B/ seul).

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
import os
import random
import re
import sys

NA = "n/a"
LEGS = ("A1", "B1", "B2", "A2")
VB_MS = 1000.0 / 59.94
MIN_FLIPS = 300          # manche inexploitable < 300 flips fenêtre
MIN_BLOCKS = 8           # IC bootstrap : blocs appariés minimum
DRIFT_MAX_PCT = 4.0      # dérive fps invalide au-delà (%)
REF_ALERT_PCT = 5.0      # référence anormale au-delà (%)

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
    """Mono-passe tolérante : flips-blocs, sondes, compteurs, erreurs."""
    s = {"build_id": None, "flips": [], "sondes": [], "counters": [],
         "slow": [], "lost": 0, "ly": []}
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
            if RE_LOST.search(line):
                s["lost"] += 1
    return s


def leg_findings(root, leg):
    """Métriques d'une manche ; tout absent → None (affiché n/a)."""
    legdir = os.path.join(root, leg)
    d = {"leg": leg, "present": os.path.isdir(legdir),
         "build_id": None, "md5": None, "flips": None, "fps": None,
         "ge50": None, "ge50_pct": None, "ge100": None, "worst_ms": None,
         "vblanks_per_flip": None, "pct_3vb": None, "draws_per_flip": None,
         "device_lost": 0, "blocks": []}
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

    result = {
        "root": os.path.basename(os.path.abspath(root)), "legs": legs,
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
    lines.append("| Manche | build-id | md5 | flips | fps | ≥50 ms (n, %) | "
                 "≥100 ms | worst (ms) | vblanks/flip | % 3 vb | draws/flip* |")
    lines.append("|---|---|---|---:|---:|---|---:|---:|---:|---:|---:|")
    for leg in LEGS:
        d = legs[leg]
        lines.append("| %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |" % (
            leg, d["build_id"] or NA,
            (d["md5"][:8] if d["md5"] else NA), d["flips"] if d["flips"] is not None else NA,
            fmt(d["fps"]), ge50s(leg),
            d["ge100"] if d["ge100"] is not None else NA,
            fmt(d["worst_ms"], 1), fmt(d["vblanks_per_flip"], 2),
            fmt(d["pct_3vb"], 1), fmt(d["draws_per_flip"], 0)))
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
