#!/usr/bin/env python3
"""Mesure canonique de la cadence de soumission wgpu depuis ps3base.log.

Methode : intervalles entre lignes `wgpu: submit(frame): enter`, sur les
`--window` dernieres secondes du journal (defaut 180), donc a partir du
dernier evenement present dans le fichier.

    xbox-submit-intervals.py <ps3base.log> [--window 180] [--json]

Sortie texte (une ligne) ou JSON : n, fps, p50, p95, p99, %<=33,4 ms,
%>=50 ms, %>=60 ms, >=50/min, >=60/min, max gap (ms).
"""
from __future__ import annotations

import argparse
import json
import re
import sys

# Ligne vue dans les journaux xbox : "I   3.234220 [18676] wgpu: submit(frame): enter"
# Les variantes d'espaces / de niveau / de tid absent sont tolerees.
ENTER_RE = re.compile(r"wgpu:\s*submit\s*\(\s*frame\s*\)\s*:\s*enter", re.IGNORECASE)
NUM_RE = re.compile(r"^[+-]?\d+(?:\.\d+)?$")
BRACKET_RE = re.compile(r"^\[[^\]]*\]$")
LEVELS = {"V", "D", "I", "W", "E", "F", "T", "TRACE", "DEBUG", "INFO", "WARN", "ERROR"}


def parse_ts(line: str) -> float | None:
    """Premier jeton numerique de la ligne (le niveau eventuel est saute)."""
    for tok in line.split():
        if tok in LEVELS:
            continue
        if BRACKET_RE.match(tok):
            continue
        if NUM_RE.match(tok):
            return float(tok)
        # "12.345[18676]" ou "12.345:" colles
        m = re.match(r"^(\d+(?:\.\d+)?)[^\d.]", tok)
        if m:
            return float(m.group(1))
        return None
    return None


def percentile(sorted_vals: list[float], q: float) -> float:
    if not sorted_vals:
        return float("nan")
    pos = (len(sorted_vals) - 1) * q
    lo = int(pos)
    hi = min(lo + 1, len(sorted_vals) - 1)
    frac = pos - lo
    return sorted_vals[lo] * (1.0 - frac) + sorted_vals[hi] * frac


def measure(path: str, window: float = 180.0) -> dict:
    stamps: list[float] = []
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            if not ENTER_RE.search(line):
                continue
            ts = parse_ts(line)
            if ts is not None:
                stamps.append(ts)

    res = {
        "file": path,
        "window_s": window,
        "n_lines": len(stamps),
        "n": 0,
        "span_s": 0.0,
        "fps": None,
        "p50_ms": None,
        "p95_ms": None,
        "p99_ms": None,
        "le_33_4_pct": None,
        "ge_50_pct": None,
        "ge_60_pct": None,
        "ge_50_per_min": None,
        "ge_60_per_min": None,
        "max_gap_ms": None,
    }
    if len(stamps) < 2:
        return res

    last = stamps[-1]
    sel = [t for t in stamps if t >= last - window]
    if len(sel) < 2:
        return res

    gaps = [(b - a) * 1000.0 for a, b in zip(sel, sel[1:])]
    gaps.sort()
    n = len(sel)
    span = sel[-1] - sel[0]
    total = len(gaps)
    minutes = span / 60.0 if span > 0 else 0.0

    def rate(th: float) -> float | None:
        if minutes <= 0:
            return None
        return sum(1 for g in gaps if g >= th) / minutes

    res.update(
        n=n,
        span_s=round(span, 3),
        fps=round((n - 1) / span, 3) if span > 0 else None,
        p50_ms=round(percentile(gaps, 0.50), 1),
        p95_ms=round(percentile(gaps, 0.95), 1),
        p99_ms=round(percentile(gaps, 0.99), 1),
        le_33_4_pct=round(100.0 * sum(1 for g in gaps if g <= 33.4) / total, 1),
        ge_50_pct=round(100.0 * sum(1 for g in gaps if g >= 50.0) / total, 1),
        ge_60_pct=round(100.0 * sum(1 for g in gaps if g >= 60.0) / total, 1),
        ge_50_per_min=round(rate(50.0), 1) if rate(50.0) is not None else None,
        ge_60_per_min=round(rate(60.0), 1) if rate(60.0) is not None else None,
        max_gap_ms=round(gaps[-1], 1),
    )
    return res


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("log", help="chemin du ps3base.log")
    ap.add_argument("--window", type=float, default=180.0, help="fenetre en secondes (defaut 180)")
    ap.add_argument("--json", action="store_true", help="sortie JSON")
    args = ap.parse_args(argv)

    try:
        res = measure(args.log, args.window)
    except OSError as exc:
        print(f"erreur: {exc}", file=sys.stderr)
        return 2

    if args.json:
        print(json.dumps(res, indent=2, ensure_ascii=False))
        return 0

    if not res["n"]:
        print(
            f"{args.log}: aucun intervalle exploitable "
            f"({res['n_lines']} lignes submit(frame): enter, fenetre {args.window:g} s)"
        )
        return 1

    print(
        f"n={res['n']} fps={res['fps']:.1f} "
        f"p50={res['p50_ms']:.1f} p95={res['p95_ms']:.1f} p99={res['p99_ms']:.1f} ms "
        f"<=33.4={res['le_33_4_pct']:.1f}% "
        f">=50={res['ge_50_per_min']:.1f}/min ({res['ge_50_pct']:.1f}%) "
        f">=60={res['ge_60_per_min']:.1f}/min ({res['ge_60_pct']:.1f}%) "
        f"max={res['max_gap_ms']:.1f} ms "
        f"[fenetre {res['span_s']:.1f} s sur {res['window_s']:g} s]"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
