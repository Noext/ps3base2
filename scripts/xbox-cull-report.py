#!/usr/bin/env python3
"""Rapport de l'experience « cull » : draws retires, bande de contenu, modele.

Usage :
  xbox-cull-report.py CULL.log --ref-log REF.log [options]
  xbox-cull-report.py --selftest

CULL.log est le `ps3base.log` du run culling (build CULL25, hors fidelite).
Il contient une ligne par image, ecrite en fin de trame :

  cull: skipped=275 of 1100 (25.0%) verts=20000

`skipped` = draws retires (N), `of` = draws de l'image (M), `verts` = SOMME
DES SOMMETS DES DRAWS RETIRES (pas le total de l'image). Le format accepte en
plus un champ optionnel `verts_total=N` (ou `--verts-total`), seul moyen de
calculer le pourcentage de sommets retires : le journal actuel ne donne pas le
total, la borne sure `<= k/M` est alors affichee.

Reference : un run sans cull (typiquement `stackop`), lu comme
`xbox-verdict.py --content-band` : `wgpu: submit(frame): enter` donne les
images, la courbe cumulee `drawprof2 ... per draw, N draws` (completee par
`chunk`) est interpolee a chaque image. La bande de reference est 950-1150 ;
celle du cull est 0,75 x plus basse (712-862), puisque 25 % des draws sont
retires. Comparer deux bandes identiques est une erreur de lecture.

Sortie : distribution de N, M, M-N et du pourcentage ; controle du % reel
(+-2 pts de 25 par defaut) ; p50 brut et p50 dans la bande pour les deux runs ;
ecart mesure contre ecart predit par le modele de trame
(`frame = 5,4 + 0,0199*draws + 0,70*us_draw + famine`, soit -5,7 ms a -25 %) ;
verdict `modele confirme` (|erreur| <= 1,5 ms), `modele faux` au-dela,
`ininterprétable` (bande vide ou < 20 % d'images retenues).

Stdlib uniquement. Lecture seule, aucun run, aucune console, aucun build.
Codes : 0 rapport produit, 1 donnees illisibles, 2 ininterprétable.
"""

from __future__ import annotations

import argparse
import bisect
import json
import os
import re
import sys
import tempfile
from pathlib import Path

DEFAULT_BAND = (712.0, 862.0)
DEFAULT_REF_BAND = (950.0, 1150.0)
DEFAULT_WINDOW = 180.0
DEFAULT_EXPECT_PCT = 25.0
DEFAULT_PCT_TOL = 2.0
MODEL_MS_PER_DRAW = 0.0199
MODEL_NOMINAL_25 = -5.7
DEFAULT_TOL_MS = 1.5
DEFAULT_MIN_KEPT_PCT = 20.0

LEVELS = {"V", "D", "I", "W", "E", "F", "T", "TRACE", "DEBUG", "INFO", "WARN",
          "ERROR"}
NUM_RE = re.compile(r"^[+-]?\d+(?:\.\d+)?$")
BRACKET_RE = re.compile(r"^\[[^\]]*\]$")
BUILD_RE = re.compile(r"build:\s*id\b", re.IGNORECASE)
ENTER_RE = re.compile(r"wgpu:\s*submit\s*\(\s*frame\s*\)\s*:\s*enter",
                      re.IGNORECASE)
DRAWPROF2_RE = re.compile(r"per draw,\s*(\d+)\s+draws\)")
CHUNK_RE = re.compile(
    r"chunk\s+(\d+):\s*(\d+)\s+draws in ([0-9.]+)\s*ms\s*\(([0-9.]+)\s*ms/draw\)")
CULL_RE = re.compile(
    # Le logger prefixe deja le canal : le build CULL25 ecrit en realite
    # "cull: cull: skipped=..." (canal + message). Les deux formes sont lues,
    # la forme simple restant celle documentee et celle des futurs builds.
    r"cull:(?:\s*cull:)?\s*skipped=(\d+)\s+of\s+(\d+)\s+\(([0-9.]+)\s*%\)\s+verts=(\d+)"
    r"(?:\s+verts_total=(\d+))?")
FRACTION_RE = re.compile(r"cull:.*?\bfraction=([0-9.]+)\s*%")


class DataError(Exception):
    """Journal absent, vide ou sans ligne exploitable."""


def parse_ts(line: str):
    """Premier nombre nu de la ligne (le temps), en sautant niveau et [tid]."""
    for tok in line.split():
        if tok in LEVELS or BRACKET_RE.match(tok):
            continue
        if NUM_RE.match(tok):
            return float(tok)
        m = re.match(r"^(\d+(?:\.\d+)?)[^\d.]", tok)
        if m:
            return float(m.group(1))
    return None


def percentile(vals, q):
    if not vals:
        return None
    pos = (len(vals) - 1) * q
    lo = int(pos)
    hi = min(lo + 1, len(vals) - 1)
    frac = pos - lo
    return vals[lo] * (1.0 - frac) + vals[hi] * frac


def dist(vals, digits=0):
    """n, moyenne, p10/p50/p90 d'une serie, arrondis pour l'affichage."""
    if not vals:
        return {"n": 0, "mean": None, "p10": None, "p50": None, "p90": None}
    s = sorted(vals)
    def r(x):
        return None if x is None else round(x, digits)
    return {"n": len(s), "mean": r(sum(s) / len(s)),
            "p10": r(percentile(s, 0.10)), "p50": r(percentile(s, 0.50)),
            "p90": r(percentile(s, 0.90))}


def parse_band(text):
    m = re.match(r"^\s*([0-9]+(?:\.[0-9]+)?)\s*[-:]\s*([0-9]+(?:\.[0-9]+)?)\s*$",
                 text)
    if not m:
        raise ValueError(f"bande invalide: {text!r} (attendu LOW-HIGH)")
    lo, hi = float(m.group(1)), float(m.group(2))
    return (lo, hi) if lo <= hi else (hi, lo)


def band_arg(text):
    try:
        return parse_band(text)
    except ValueError as exc:
        raise argparse.ArgumentTypeError(str(exc)) from None


# ------------------------------------------------------------------- lecture

def read_cull(path):
    """[(ts, n, m, pct_logged, verts, verts_total|None)] + fraction figee.

    Ne garde que le dernier run (le log est ouvert en append) et la derniere
    occurrence d'une reprise d'horodatage.
    """
    recs = []
    fraction = None
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            if BUILD_RE.search(line):
                recs.clear()
                fraction = None
                continue
            if "cull:" not in line:
                continue
            m = CULL_RE.search(line)
            if m:
                ts = parse_ts(line)
                if ts is None:
                    continue
                if recs and ts < recs[-1][0] - 1.0:
                    recs.clear()
                total = int(m.group(5)) if m.group(5) else None
                recs.append((ts, int(m.group(1)), int(m.group(2)),
                             float(m.group(3)), int(m.group(4)), total))
                continue
            m = FRACTION_RE.search(line)
            if m and fraction is None:
                fraction = float(m.group(1))
    if not recs:
        raise DataError(f"aucune ligne 'cull: skipped=... of ...' dans {path}")
    return recs, fraction


def read_ref_stream(path):
    """(frames, courbe, chunks) du dernier run, comme xbox-verdict.py.

    frames : timestamps des `submit(frame): enter`.
    courbe : [(t, draws cumules)] des `drawprof2`, completee par les `chunk`.
    """
    frames, curve, chunks = [], [], []

    def cut():
        frames.clear()
        curve.clear()
        chunks.clear()

    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            if BUILD_RE.search(line):
                if frames or curve or chunks:
                    cut()
                continue
            if "submit" in line:
                if ENTER_RE.search(line):
                    ts = parse_ts(line)
                    if ts is not None:
                        if frames and ts < frames[-1] - 1.0:
                            cut()
                        frames.append(ts)
                continue
            if "drawprof2" in line:
                m = DRAWPROF2_RE.search(line)
                if m:
                    ts = parse_ts(line)
                    if ts is not None:
                        if curve and int(m.group(1)) < curve[-1][1]:
                            cut()
                        curve.append((ts, int(m.group(1))))
                continue
            if "chunk" in line:
                m = CHUNK_RE.search(line)
                if m:
                    ts = parse_ts(line)
                    if ts is not None:
                        chunks.append((ts, int(m.group(1)), int(m.group(2)),
                                       float(m.group(3))))
    if not curve and chunks:
        curve = [(t, (idx + 1) * n) for (t, idx, n, _ms) in chunks]
    return frames, curve, chunks


def cum_at(curve):
    ct = [c[0] for c in curve]
    cv = [c[1] for c in curve]

    def cum(t):
        i = bisect.bisect_left(ct, t)
        if i <= 0 or i >= len(ct):
            return None
        t0, t1 = ct[i - 1], ct[i]
        c0, c1 = cv[i - 1], cv[i]
        if t1 <= t0:
            return None
        return c0 + (c1 - c0) * (t - t0) / (t1 - t0)

    return cum


def ref_images(path, window):
    """[(i, draws, duree_ms)] par image, sur la fenetre finale."""
    frames, curve, _chunks = read_ref_stream(path)
    if len(frames) < 3 or len(curve) < 2:
        raise DataError(f"courbe draws/image absente ou trop courte dans {path}")
    cum = cum_at(curve)
    last = frames[-1]
    marks = []
    for i, t in enumerate(frames):
        c = cum(t)
        marks.append((i, t, c))
    out = []
    for k in range(1, len(marks)):
        i, t, c = marks[k]
        _pi, pt, pc = marks[k - 1]
        if t < last - window:
            continue
        if c is None or pc is None or c < pc:
            continue
        dt = t - pt
        if dt <= 0:
            continue
        out.append((i, c - pc, dt * 1000.0))
    if not out:
        raise DataError(f"aucune image exploitable dans la fenetre de {path}")
    return out


# ------------------------------------------------------------------ analyse

def band_stats(rows, band):
    """rows = [(draws, duree_ms)] : p50 brut + p50 dans la bande."""
    durs = [d for _v, d in rows]
    kept = [(v, d) for (v, d) in rows if band[0] <= v <= band[1]]
    return {
        "band": [band[0], band[1]],
        "rows": len(rows),
        "kept": len(kept),
        "kept_pct": round(100.0 * len(kept) / len(rows), 1) if rows else 0.0,
        "p50_raw_ms": round(percentile(sorted(durs), 0.50), 1) if durs else None,
        "p50_band_ms": (round(percentile(sorted([d for _v, d in kept]), 0.50), 1)
                        if kept else None),
        "draws_p50_band": (round(percentile(sorted([v for v, _d in kept]), 0.50), 0)
                           if kept else None),
    }


def visual_cost(recs, verts_total=None):
    """Sommets retires : distribution et pourcentage (si un total est connu)."""
    if not recs or any(r[4] <= 0 for r in recs):
        return {"available": False}
    verts = [r[4] for r in recs]
    # Le total n'est pas dans le format courant : seuls les champs explicites
    # `verts_total=` ou l'option --verts-total permettent un pourcentage exact.
    totals = [r[5] for r in recs if r[5]]
    pct_series = None
    if totals and len(totals) == len(recs):
        pct_series = [100.0 * v / t for v, t in zip(verts, totals) if t > 0]
    elif verts_total and verts_total > 0:
        pct_series = [100.0 * v / verts_total for v in verts]
    # Borne sure : les N draws retires sont les plus petits, donc
    # sommets_retires / sommets_total <= N/M, image par image.
    bound = max((100.0 * r[1] / r[2] for r in recs if r[2] > 0), default=None)
    n_sum = sum(r[1] for r in recs)
    return {
        "available": True,
        "removed_per_image": dist(verts),
        "removed_per_draw": round(sum(verts) / n_sum, 1) if n_sum else None,
        "pct_removed": (round(percentile(sorted(pct_series), 0.50), 1)
                        if pct_series else None),
        "pct_bound": round(bound, 1) if bound is not None else None,
        "total_source": ("journal" if pct_series and totals
                         else ("--verts-total" if verts_total else None)),
    }


def analyse(cull_path, ref_path=None, band=DEFAULT_BAND,
            ref_band=DEFAULT_REF_BAND, window=DEFAULT_WINDOW,
            expect_pct=DEFAULT_EXPECT_PCT, pct_tol=DEFAULT_PCT_TOL,
            verts_total=None, tol_ms=DEFAULT_TOL_MS,
            min_kept=DEFAULT_MIN_KEPT_PCT):
    recs, fraction = read_cull(cull_path)
    last = recs[-1][0]
    recs = [r for r in recs if r[0] >= last - window]
    if len(recs) < 2:
        raise DataError("moins de deux images cull dans la fenetre")

    n = [r[1] for r in recs]
    m = [r[2] for r in recs]
    after = [r[2] - r[1] for r in recs]
    pcts = [100.0 * r[1] / r[2] if r[2] else 0.0 for r in recs]
    pct_med = percentile(sorted(pcts), 0.50) or 0.0
    pct_agg = 100.0 * sum(n) / sum(m) if sum(m) else 0.0
    pct_ok = (abs(pct_med - expect_pct) <= pct_tol
              and abs(pct_agg - expect_pct) <= pct_tol)

    rows = []
    for prev, cur in zip(recs, recs[1:]):
        dt = cur[0] - prev[0]
        if dt <= 0:
            continue
        rows.append((cur[2] - cur[1], dt * 1000.0))
    if not rows:
        raise DataError("aucune duree d'image exploitable")

    cull_band = band_stats(rows, band)
    out = {
        "window_s": window,
        "cull": {
            "path": str(cull_path),
            "images": len(recs),
            "span_s": round(recs[-1][0] - recs[0][0], 3),
            "fraction_logged": fraction,
            "n": dist(n), "m": dist(m), "after": dist(after),
            "pct": dist(pcts, 1),
            "pct_median": round(pct_med, 2),
            "pct_aggregate": round(pct_agg, 2),
            "expect_pct": expect_pct, "pct_tol": pct_tol, "pct_ok": pct_ok,
            **cull_band,
        },
        "visual": visual_cost(recs, verts_total),
        "ref": None,
        "compare": None,
    }

    if ref_path is None:
        return out

    ref_rows_all = ref_images(ref_path, window)
    ref_rows = [(v, d) for (_i, v, d) in ref_rows_all]
    ref_band_stats = band_stats(ref_rows, ref_band)
    ref = {
        "path": str(ref_path),
        "images": len(ref_rows),
        "draws": dist([v for v, _d in ref_rows]),
        **ref_band_stats,
    }
    out["ref"] = ref

    reason = None
    if cull_band["kept"] == 0 or ref_band_stats["kept"] == 0:
        reason = "bande vide"
    elif (cull_band["kept_pct"] < min_kept
          or ref_band_stats["kept_pct"] < min_kept):
        reason = f"moins de {min_kept:.0f} % d'images retenues"
    if reason:
        out["compare"] = {"verdict": "ininterprétable", "reason": reason,
                          "measured_ms": None, "predicted_ms": None,
                          "error_ms": None}
        return out

    measured = cull_band["p50_band_ms"] - ref_band_stats["p50_band_ms"]
    ddraw = ref_band_stats["draws_p50_band"] - cull_band["draws_p50_band"]
    predicted = -MODEL_MS_PER_DRAW * ddraw
    err = measured - predicted
    verdict = ("modele confirme" if abs(err) <= tol_ms else "modele faux")
    out["compare"] = {
        "measured_ms": round(measured, 2),
        "predicted_ms": round(predicted, 2),
        "predicted_nominal_25_ms": MODEL_NOMINAL_25,
        "draws_delta": ddraw,
        "ms_per_draw": MODEL_MS_PER_DRAW,
        "error_ms": round(err, 2),
        "tol_ms": tol_ms,
        "verdict": verdict,
        "reason": None,
    }
    return out


# ------------------------------------------------------------------ affichage

def f(v, fmt="{:.0f}", suffix=""):
    if v is None:
        return "n/a"
    return fmt.format(v) + suffix


def dline(label, d, fmt="{:.0f}"):
    return (f"  {label:<13} p10 {f(d['p10'], fmt):>10}  "
            f"p50 {f(d['p50'], fmt):>10}  p90 {f(d['p90'], fmt):>10}")


def render(res):
    c = res["cull"]
    W = []
    W.append(f"CULL  {c['path']}  (fenetre {res['window_s']:.0f} s, "
             f"{c['images']} images, {c['span_s']:.1f} s)")
    if c["fraction_logged"] is not None:
        W.append(f"  fraction annoncee par le build : {c['fraction_logged']:.2f} %")
    W.append(dline("draws N", c["n"]))
    W.append(dline("draws M", c["m"]))
    W.append(dline("apres M-N", c["after"]))
    W.append(dline("pourcentage", c["pct"], "{:.1f}") + " %")
    state = "conforme" if c["pct_ok"] else "HORS TOLERANCE"
    W.append(f"  pourcentage reel : mediane {c['pct_median']:.2f} %, "
             f"agrege {c['pct_aggregate']:.2f} % "
             f"(attendu {c['expect_pct']:.0f} +-{c['pct_tol']:.0f} : {state})")

    v = res["visual"]
    if v.get("available"):
        d = v["removed_per_image"]
        line = (f"  cout visuel : sommets retires/image p10 {f(d['p10'])}  "
                f"p50 {f(d['p50'])}  p90 {f(d['p90'])}")
        if v["pct_removed"] is not None:
            line += f"  -> {v['pct_removed']:.1f} % des sommets"
        elif v["pct_bound"] is not None:
            line += (f"  -> <= {v['pct_bound']:.1f} % des sommets "
                     f"(total absent du journal)")
        W.append(line)
        if v["removed_per_draw"] is not None:
            W.append(f"    {v['removed_per_draw']:.1f} sommets par draw retire")
    else:
        W.append("  cout visuel : pas de compteur verts= dans ce journal")

    W.append(f"  bande {c['band'][0]:.0f}-{c['band'][1]:.0f} : {c['kept']}/"
             f"{c['rows']} images ({c['kept_pct']:.1f} %), "
             f"draws p50 {f(c['draws_p50_band'])}")
    W.append(f"  p50 brut {f(c['p50_raw_ms'], '{:.1f}')} ms  |  "
             f"p50 bande {f(c['p50_band_ms'], '{:.1f}')} ms")

    r = res["ref"]
    if r is not None:
        W.append("")
        W.append(f"REF   {r['path']}  ({r['images']} images)")
        W.append(dline("draws/image", r["draws"]))
        W.append(f"  bande {r['band'][0]:.0f}-{r['band'][1]:.0f} : {r['kept']}/"
                 f"{r['rows']} images ({r['kept_pct']:.1f} %), "
                 f"draws p50 {f(r['draws_p50_band'])}")
        W.append(f"  p50 brut {f(r['p50_raw_ms'], '{:.1f}')} ms  |  "
                 f"p50 bande {f(r['p50_band_ms'], '{:.1f}')} ms")

    cmp_ = res["compare"]
    if cmp_ is not None:
        W.append("")
        W.append("COMPARAISON (cull - reference, p50 dans la bande)")
        if cmp_["verdict"] == "ininterprétable":
            W.append(f"  -> ininterprétable : {cmp_['reason']}")
        else:
            W.append(f"  ecart mesure   : {cmp_['measured_ms']:+.1f} ms")
            W.append(f"  ecart predit   : {cmp_['predicted_ms']:+.1f} ms "
                     f"(-{cmp_['ms_per_draw']:.4f} x {cmp_['draws_delta']:+.0f} draws ; "
                     f"nominal {cmp_['predicted_nominal_25_ms']:+.1f} a -25 %)")
            W.append(f"  erreur         : {cmp_['error_ms']:+.1f} ms "
                     f"(tolerance +-{cmp_['tol_ms']:.1f})")
            W.append(f"  -> {cmp_['verdict']}")
    return "\n".join(W)


# ------------------------------------------------------------------ selftest

def _write(path, lines):
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def _fake_ref(path, n_img=200, draws=1100, dt=0.040):
    lines = ["I   0.000000 [    1] build: id selftest-ref"]
    cum = 0
    for i in range(n_img):
        t = 10.0 + i * dt
        cum += draws
        lines.append(f"I   {t:.6f} [    1] drawprof2: renderer draw: before "
                     f"mirror 10 us, mirror 10 us (per draw, {cum} draws)")
        lines.append(f"I   {t:.6f} [    1] wgpu: submit(frame): enter")
    _write(path, lines)


def _fake_cull(path, n_img=200, m=1100, n=275, dt=0.034525,
               verts=20000, verts_total=None, band_draws=None):
    lines = ["I   0.000000 [    1] build: id selftest-cull",
             "I   0.010000 [    1] cull: EXPERIENCE HORS FIDELITE active "
             "min_verts=0 max_draws=0 fraction=25.00%"]
    for i in range(n_img):
        t = 10.0 + (i + 1) * dt
        after = band_draws if band_draws is not None else m - n
        nn = m - after
        extra = f" verts_total={verts_total}" if verts_total else ""
        lines.append(f"I   {t:.6f} [    1] cull: skipped={nn} of {m} "
                     f"({100.0 * nn / m:.1f}%) verts={verts}{extra}")
    _write(path, lines)


def selftest():
    checks = []

    def check(name, cond, detail=""):
        checks.append((name, bool(cond), detail))

    tmp = tempfile.mkdtemp(prefix="cull-report-selftest-",
                           dir=(os.environ.get("TMPDIR") or "/tmp/opencode")
                           if os.path.isdir(os.environ.get("TMPDIR") or
                                            "/tmp/opencode") else None)
    try:
        ref = Path(tmp) / "ref.log"
        cull = Path(tmp) / "cull.log"
        _fake_ref(ref)
        _fake_cull(cull)

        res = analyse(cull, ref)
        c = res["cull"]
        check("N p50 = 275", c["n"]["p50"] == 275, c["n"])
        check("M p50 = 1100", c["m"]["p50"] == 1100, c["m"])
        check("M-N p50 = 825", c["after"]["p50"] == 825, c["after"])
        check("pourcentage median 25", abs(c["pct_median"] - 25.0) < 0.1,
              c["pct_median"])
        check("pourcentage conforme", c["pct_ok"] is True)
        check("bande cull garde 199/199", c["kept"] == 199 and c["kept_pct"] == 100.0,
              (c["kept"], c["kept_pct"]))
        check("p50 bande cull 34.5 ms", abs(c["p50_band_ms"] - 34.5) < 0.1,
              c["p50_band_ms"])
        check("ref draws p50 1100", res["ref"]["draws"]["p50"] == 1100,
              res["ref"]["draws"])
        check("p50 bande ref 40.0 ms", abs(res["ref"]["p50_band_ms"] - 40.0) < 0.1,
              res["ref"]["p50_band_ms"])
        cmp_ = res["compare"]
        check("ecart mesure -5.5 ms", abs(cmp_["measured_ms"] - (-5.5)) < 0.1,
              cmp_["measured_ms"])
        check("ecart predit -5.5 ms", abs(cmp_["predicted_ms"] - (-5.5)) < 0.1,
              cmp_["predicted_ms"])
        check("verdict modele confirme", cmp_["verdict"] == "modele confirme", cmp_)
        check("sommets retires p50", res["visual"]["removed_per_image"]["p50"] == 20000,
              res["visual"])
        check("borne sommets <= 25 %", res["visual"]["pct_bound"] == 25.0,
              res["visual"]["pct_bound"])

        # Total explicite : le pourcentage de sommets devient exact.
        vt = Path(tmp) / "cull-total.log"
        _fake_cull(vt, verts=20000, verts_total=80000)
        rv = analyse(vt, ref)
        check("pct sommets = 25 % avec verts_total",
              abs(rv["visual"]["pct_removed"] - 25.0) < 0.1, rv["visual"])

        # Le build CULL25 ecrit "cull: cull: skipped=" (canal + message).
        dbl = Path(tmp) / "cull-double.log"
        dbl.write_text(cull.read_text(encoding="utf-8").replace(
            "cull: skipped=", "cull: cull: skipped="), encoding="utf-8")
        rd = analyse(dbl, ref)
        check("prefixe cull double lu",
              rd["cull"]["n"]["p50"] == 275
              and rd["compare"]["verdict"] == "modele confirme",
              (rd["cull"]["n"], rd["compare"]))

        # Hors bande : rien de retenu -> ininterprétable et rc 2.
        empty = Path(tmp) / "cull-empty.log"
        _fake_cull(empty, band_draws=1100)
        re_ = analyse(empty, ref)
        check("bande vide -> ininterprétable",
              re_["compare"]["verdict"] == "ininterprétable", re_["compare"])

        # Pourcentage non conforme : signale, sans casser la lecture.
        off = Path(tmp) / "cull-off.log"
        _fake_cull(off, n=200, dt=0.034525)
        ro = analyse(off, ref)
        check("25 % non tenu -> pct_ok faux", ro["cull"]["pct_ok"] is False,
              ro["cull"]["pct_median"])
    finally:
        for p in Path(tmp).glob("*"):
            p.unlink(missing_ok=True)
        try:
            Path(tmp).rmdir()
        except OSError:
            pass

    bad = 0
    for name, ok, detail in checks:
        print(("ok   - " if ok else "FAIL - ") + name +
              ("" if ok else f"  [{detail}]"))
        bad += 0 if ok else 1
    print(f"selftest: {len(checks) - bad}/{len(checks)} OK")
    return 0 if bad == 0 else 1


# ---------------------------------------------------------------------- main

def main(argv=None):
    p = argparse.ArgumentParser(
        description="Rapport d'un run cull : bande de contenu et modele de trame.")
    p.add_argument("log", nargs="?", help="ps3base.log du run culling")
    p.add_argument("--ref-log", help="ps3base.log du run de reference (stackop)")
    p.add_argument("--band", type=band_arg, default=DEFAULT_BAND,
                   help="bande draws/image du cull (defaut 712-862)")
    p.add_argument("--ref-band", type=band_arg, default=DEFAULT_REF_BAND,
                   help="bande draws/image de la reference (defaut 950-1150)")
    p.add_argument("--window", type=float, default=DEFAULT_WINDOW,
                   help="fenetre finale en secondes (defaut 180)")
    p.add_argument("--expect-pct", type=float, default=DEFAULT_EXPECT_PCT,
                   help="pourcentage de draws attendu (defaut 25)")
    p.add_argument("--pct-tol", type=float, default=DEFAULT_PCT_TOL,
                   help="tolerance en points de pourcentage (defaut 2)")
    p.add_argument("--verts-total", type=int, default=None,
                   help="total de sommets par image, si absent du journal")
    p.add_argument("--tol-ms", type=float, default=DEFAULT_TOL_MS,
                   help="tolerance du verdict en ms (defaut 1.5)")
    p.add_argument("--min-kept", type=float, default=DEFAULT_MIN_KEPT_PCT,
                   help="pourcentage minimal d'images retenues (defaut 20)")
    p.add_argument("--json", action="store_true", help="sortie JSON unique")
    p.add_argument("--selftest", action="store_true",
                   help="deux journaux synthetiques (reference 1100, cull 825)")
    args = p.parse_args(argv)

    if args.selftest:
        return selftest()
    if not args.log:
        p.error("LOG requis (ou --selftest)")

    try:
        res = analyse(args.log, args.ref_log, args.band, args.ref_band,
                      args.window, args.expect_pct, args.pct_tol,
                      args.verts_total, args.tol_ms, args.min_kept)
    except (OSError, DataError) as exc:
        print(f"xbox-cull-report: {exc}", file=sys.stderr)
        return 1

    if args.json:
        print(json.dumps(res, ensure_ascii=False, indent=2))
    else:
        print(render(res))

    cmp_ = res.get("compare")
    if cmp_ and cmp_["verdict"] == "ininterprétable":
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
