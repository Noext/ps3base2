#!/usr/bin/env python3
"""Second, independent Xbox A/B log analyser (cross-check).

Purpose: re-derive the A/B verdict from two ``ps3base.log`` files with a
method that is deliberately *different* from ``scripts/xbox-metrics.py``,
so agreement/disagreement is meaningful evidence rather than the same
computed twice.  Read-only: never talks to the console, never launches
anything.

Method (independent choices, all documented in docs/perf/XBOX-CROSSCHECK.md):

* Walk window: anchored on the log's own last ``vpad file: ly-`` marker
  (``t_inj + 5.20 s`` .. ``t_inj + 62.20 s``), truncated to the available
  flip span.  No ``--window-seconds``/5 s sonde slicing for the headline
  numbers (the sonde's own 5 s aggregates are still read, as data).
* FPS: duration-weighted counter rate, i.e. ``flips / effective_duration``
  where the effective duration is the *flip-line span* inside the window,
  plus the median of the per-block interval rates as a robust companion.
  xbox-metrics instead reports a time-weighted mean of per-interval FPS
  samples; the two coincide only when intervals are uniform.
* Flip intervals: per-block average spacing ``dt / delta_counter``
  (xbox-metrics expands only delta==1 intervals into the p50/p95 and falls
  back to block averages otherwise).  vblank buckets by nearest multiple of
  the 59.94 Hz period (16.683 ms), min 1.
* drawprof2: draw-count-weighted p50/p95 (each line stands for its own
  ``draws`` population; the counter is cumulative, so the weight is the
  increment since the previous line, first line = its value).  xbox-metrics
  takes an unweighted median over emitted lines.
* slowframes: counted *as emitted* (no cross-source de-duplication).
* Errors: DEVICE LOST, crash/assert/segfault markers, in-window only.

Deliberate non-choices: no 5 s sub-windows, no buffer filtering, no
freeze-ignore thresholds beyond the window, no dedupe.  Known consequence:
on aggregate-counter logs (``rsx: flip`` every ~60 frames) the interval
p50/p95 are block averages, not per-frame intervals -- see the doc.

Stdout is Markdown; ``--json`` prints JSON; ``--out`` also writes JSON.
Bootstrap: percentile CI (95 %) of the difference of the chosen statistic,
resampling flips/drawprof2 lines + re-deriving the counter rate for fps.
"""

from __future__ import annotations

import argparse
import datetime as _dt
import json
import math
import random
import re
import sys
from dataclasses import dataclass, field

# --- constants (independent of xbox-metrics.py) ------------------------------
VB_MS = 1000.0 / 59.94          # NTSC vblank period the sonde reports against
WALK_SETTLE_S = 5.20            # nav settle after the ly- injection
WALK_LEN_S = 62.20              # ly-@0.20:62 => window end offset
EPS = 1e-9

# --- line formats (verified on docs/perf/evidence/* extracts) ----------------
RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[\s*[0-9]+\s*\]")
RE_BUILD = re.compile(r"\bbuild:\s*id\s+(\S+)")
RE_LY = re.compile(r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_FLIP = re.compile(r"rsx:\s*flip\s+([0-9]+)\s*\(buffer\s+([0-9]+)\)\s*worst\s+([0-9]+(?:\.[0-9]+)?)\s*ms,\s*>50ms\s+([0-9]+),\s*>100ms\s+([0-9]+)")
RE_FRAME_FLIP = re.compile(r"\bframe:\s*flip\s+([0-9]+)\s+[0-9]+x[0-9]+")
RE_DRAWPROF2 = re.compile(
    r"drawprof2:\s*renderer draw:\s*before mirror\s+([0-9]+(?:\.[0-9]+)?)\s*us,\s*"
    r"mirror\s+([0-9]+(?:\.[0-9]+)?)\s*us\s*\(per draw,\s*([0-9]+)\s*draws?\)",
    re.IGNORECASE,
)
RE_LEDGER = re.compile(
    r"ledger:\s*window\s+([0-9]+(?:\.[0-9]+)?)\s*ms\s*for\s+([0-9]+)\s*draws\s*\|\s*"
    r"in draw\s+([0-9]+(?:\.[0-9]+)?)\s*ms\s*\(([0-9]+(?:\.[0-9]+)?)%\)\s*=\s*"
    r"pre\s+([0-9]+(?:\.[0-9]+)?)\s*\([^)]*\)\s*\+\s*prof\s+([0-9]+(?:\.[0-9]+)?)\s*\([^)]*\)\s*\+\s*"
    r"tail\s+([0-9]+(?:\.[0-9]+)?)\s*\([^)]*\)\s*\+\s*post\s+([0-9]+(?:\.[0-9]+)?)\s*\([^)]*\)\s*\+\s*"
    r"chunkpost\s+([0-9]+(?:\.[0-9]+)?)\s*\|\s*outside draw\s+([0-9]+(?:\.[0-9]+)?)\s*ms\s*\(([0-9]+(?:\.[0-9]+)?)%\)",
    re.IGNORECASE,
)
RE_COUNTERS = re.compile(r"wgpu:\s*counters:\s*draws\s+([0-9]+)\b.*?frame\s+([0-9]+)", re.IGNORECASE)
RE_SONDE = re.compile(
    r"vblank sonde\s+5s:\s*n\s*=\s*([0-9]+)\s+flips\s*=\s*([0-9]+)\s+"
    r"vblanks/flip\s*=\s*([0-9]+(?:\.[0-9]+)?)\s+intervalle ms min\s+([0-9]+(?:\.[0-9]+)?)\s+"
    r"moy\s+([0-9]+(?:\.[0-9]+)?)\s+max\s+([0-9]+(?:\.[0-9]+)?)",
    re.IGNORECASE,
)
RE_RENDERER = re.compile(r"renderer per frame:\s*draw\s+([0-9]+(?:\.[0-9]+)?)\s*ms", re.IGNORECASE)
RE_SLOWFRAME = re.compile(
    r"slowframe:\s*present gap\s+([0-9]+(?:\.[0-9]+)?)\s*ms:\s*draw\s+([0-9]+(?:\.[0-9]+)?).*?draws\s+([0-9]+)",
    re.IGNORECASE,
)
RE_SPIKE = re.compile(r"\bSPIKE\s+([0-9]+(?:\.[0-9]+)?)\s*MS\b", re.IGNORECASE)
RE_ERR = re.compile(
    r"DEVICE\s+LOST|device lost|segmentation fault|segfault|SIGSEGV|SIGABRT|"
    r"assertion .* failed|assert failed|\bCRASH\b|fatal error",
    re.IGNORECASE,
)


@dataclass
class Log:
    path: str
    flips: list = field(default_factory=list)        # (t, counter, worst_ms, over50, over100)
    frame_flips: list = field(default_factory=list)  # (t, counter)
    drawprof2: list = field(default_factory=list)    # (t, before_us, mirror_us, cum_draws)
    ledger: list = field(default_factory=list)       # dicts
    counters: list = field(default_factory=list)     # (t, draws_cum, frame)
    sondes: list = field(default_factory=list)       # (t, n, flips, vb_per_flip, imin, imoy, imax)
    renderer: list = field(default_factory=list)     # (t, draw_ms)
    slowframes: list = field(default_factory=list)   # (t, gap_ms, draw_ms, draws)
    spikes: list = field(default_factory=list)       # (t, ms)
    errors: list = field(default_factory=list)       # (t, marker)
    build_id: object = None
    ly_marks: list = field(default_factory=list)     # (t_line, at_s, for_s)


def scan(path: str) -> Log:
    lg = Log(path)
    prev_draws = 0
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            mt = RE_TS.match(line)
            t = float(mt.group(1)) if mt else None

            mb = RE_BUILD.search(line)
            if mb and lg.build_id is None:
                lg.build_id = mb.group(1)

            ml = RE_LY.search(line)
            if ml and t is not None:
                lg.ly_marks.append((t, float(ml.group(1)), float(ml.group(2))))
                continue

            mf = RE_FLIP.search(line)
            if mf and t is not None:
                lg.flips.append((t, int(mf.group(1)), float(mf.group(3)),
                                 int(mf.group(4)), int(mf.group(5))))
                continue

            mff = RE_FRAME_FLIP.search(line)
            if mff and t is not None:
                lg.frame_flips.append((t, int(mff.group(1))))
                continue

            md = RE_DRAWPROF2.search(line)
            if md and t is not None:
                cum = int(md.group(3))
                lg.drawprof2.append((t, float(md.group(1)), float(md.group(2)), cum))
                prev_draws = cum
                continue

            mle = RE_LEDGER.search(line)
            if mle and t is not None:
                lg.ledger.append(dict(
                    t=t, window_ms=float(mle.group(1)), draws=int(mle.group(2)),
                    in_draw_ms=float(mle.group(3)), in_draw_pct=float(mle.group(4)),
                    pre=float(mle.group(5)), prof=float(mle.group(6)),
                    tail=float(mle.group(7)), post=float(mle.group(8)),
                    chunkpost=float(mle.group(9)), outside_ms=float(mle.group(10)),
                    outside_pct=float(mle.group(11)),
                ))
                continue

            mc = RE_COUNTERS.search(line)
            if mc and t is not None:
                lg.counters.append((t, int(mc.group(1)), int(mc.group(2))))
                continue

            ms = RE_SONDE.search(line)
            if ms and t is not None:
                lg.sondes.append((t, int(ms.group(1)), int(ms.group(2)),
                                  float(ms.group(3)), float(ms.group(4)),
                                  float(ms.group(5)), float(ms.group(6))))
                continue

            mr = RE_RENDERER.search(line)
            if mr:
                if t is not None:
                    lg.renderer.append((t, float(mr.group(1))))
                continue

            mslow = RE_SLOWFRAME.search(line)
            if mslow:
                if t is not None:
                    lg.slowframes.append((t, float(mslow.group(1)),
                                          float(mslow.group(2)), int(mslow.group(3))))
                continue

            msp = RE_SPIKE.search(line)
            if msp and t is not None:
                lg.spikes.append((t, float(msp.group(1))))
                continue

            me = RE_ERR.search(line)
            if me and t is not None:
                lg.errors.append((t, me.group(0)))
    return lg


def quantile(sorted_vals: list, q: float):
    """Type-7 linear-interpolation quantile (same def. as xbox-metrics)."""
    n = len(sorted_vals)
    if n == 0:
        return None
    if n == 1:
        return sorted_vals[0]
    pos = q * (n - 1)
    lo = int(math.floor(pos))
    hi = min(lo + 1, n - 1)
    frac = pos - lo
    return sorted_vals[lo] + frac * (sorted_vals[hi] - sorted_vals[lo])


def wquantile(pairs: list, q: float):
    """Weighted quantile: pairs = [(value, weight)], weight = population.

    Grows the cumulative weight and linearly interpolates inside the bin
    that crosses q * W.  Returns None when total weight is zero.
    """
    good = [(v, w) for v, w in pairs if w and w > 0]
    if not good:
        return None
    good.sort()
    total = sum(w for _, w in good)
    target = q * total
    acc = 0.0
    prev_v = good[0][0]
    for v, w in good:
        if acc + w >= target:
            if w <= 0:
                return v
            frac = (target - acc) / w
            return prev_v + frac * (v - prev_v)
        acc += w
        prev_v = v
    return good[-1][0]


def flip_intervals(flips: list) -> list:
    """Per-block intervals [(spacing_ms, delta, rate_fps)] from counter lines.

    spacing = dt / delta where delta is the counter difference (restart
    guarded: a decrease counts as frames since zero).  Blocks with
    delta <= 0 or dt <= 0 are dropped.
    """
    out = []
    for (ta, ca, *_), (tb, cb, *_) in zip(flips, flips[1:]):
        dt = tb - ta
        delta = cb - ca
        if delta < 0:
            delta = cb
        if dt <= 0 or delta <= 0:
            continue
        out.append((dt / delta * 1000.0, delta, delta / dt))
    return out


def vb_bucket(ms: float) -> int:
    return max(1, int(round(ms / VB_MS)))


def walk_window(lg: Log):
    """Return (start, end, source) or (None, None, 'none').

    Source priority: last ``ly-`` marker (t_inj + 5.20 .. t_inj + 62.20,
    using the marker's own ``at``/``for`` values when present), else the
    flip span, else no window.
    """
    if lg.ly_marks:
        t_line, at_s, for_s = lg.ly_marks[-1]
        return t_line + at_s + 5.0, t_line + at_s + for_s, "ly- marker"
    if lg.flips:
        return lg.flips[0][0], lg.flips[-1][0], "flip span (no ly-)"
    return None, None, "none"


def analyse(lg: Log) -> dict:
    start, end, src = walk_window(lg)
    # Effective window: intersect with the flip span actually observed.
    if lg.flips and start is not None:
        eff_start = max(start, lg.flips[0][0])
        eff_end = min(end, lg.flips[-1][0])
        if eff_end <= eff_start:  # degenerate: fall back to requested span
            eff_start, eff_end = start, end
    elif start is not None:
        eff_start, eff_end = start, end
    else:
        eff_start = eff_end = 0.0
    duration = max(0.0, eff_end - eff_start)

    def win(seq, key=None):
        if start is None:
            return list(seq)
        if key is None:
            key = lambda x: x[0]
        return [x for x in seq if eff_start - EPS <= key(x) <= eff_end + EPS]

    flips = win(lg.flips)
    intervals = flip_intervals(flips)
    spacings = [s for s, _, _ in intervals]
    rates = [r for _, _, r in intervals]
    n_flips_delta = sum(d for _, d, _ in intervals)
    # Counter-derived flip count (first counter if only one line).
    counter_flips = (flips[-1][1] - flips[0][1]) if len(flips) >= 2 else (flips[0][1] if flips else 0)
    if counter_flips < 0:
        counter_flips = flips[-1][1] if flips else 0

    fps_weighted = (n_flips_delta / duration) if duration > 0 and n_flips_delta else None
    fps_median = quantile(sorted(rates), 0.5) if rates else None

    buckets = [vb_bucket(s) for s in spacings]
    n_int = len(buckets)
    def pct(k):
        return round(100.0 * sum(1 for b in buckets if b == k) / n_int, 2) if n_int else None

    # drawprof2: draw-count weights (increment of the cumulative counter)
    dp_win = win(lg.drawprof2)
    def dp_weights(rows):
        out, prev = [], 0
        for _, _, _, cum in rows:
            w = cum - prev
            if w < 0:
                w = cum
            out.append(max(w, 0))
            prev = cum
        return out
    wts = dp_weights(dp_win)
    before_pairs = list(zip([p[1] for p in dp_win], wts))
    mirror_pairs = list(zip([p[2] for p in dp_win], wts))

    # sonde vblanks/flip: flip-count weighted mean + median of lines
    sonde_win = win(lg.sondes)
    vb_weighted = (sum(p[2] * p[3] for p in sonde_win) / sum(p[2] for p in sonde_win)
                   if sonde_win and sum(p[2] for p in sonde_win) else None)

    # ledger: per-draw means (population-weighted by 'for N draws')
    led_win = win(lg.ledger, key=lambda d: d["t"])
    led_draws = sum(x["draws"] for x in led_win)
    def led_mean(key):
        return (sum(x[key] * x["draws"] for x in led_win) / led_draws) if led_draws else None

    slow_win = [(t, gap, draw, dr) for (t, gap, draw, dr) in win(lg.slowframes)]
    counters_win = win(lg.counters)

    return {
        "log": lg.path,
        "build_id": lg.build_id,
        "window": {
            "source": src,
            "start_s": round(eff_start, 6) if start is not None else None,
            "end_s": round(eff_end, 6) if start is not None else None,
            "duration_s": round(duration, 3),
            "requested_start_s": round(start, 6) if start is not None else None,
            "requested_end_s": round(end, 6) if start is not None else None,
        },
        "fps": {
            "weighted": round(fps_weighted, 4) if fps_weighted is not None else None,
            "median_interval": round(fps_median, 4) if fps_median is not None else None,
            "flips_delta": n_flips_delta,
            "counter_flips": counter_flips,
            "flip_lines": len(flips),
            "intervals_n": len(intervals),
            "duration_s": round(duration, 3),
        },
        "flip_intervals_ms": {
            "n": len(spacings),
            "p50": round(quantile(sorted(spacings), 0.5), 3) if spacings else None,
            "p95": round(quantile(sorted(spacings), 0.95), 3) if spacings else None,
            "mean": round(sum(spacings) / len(spacings), 3) if spacings else None,
        },
        "vblanks": {
            "flip_weighted_mean": round(vb_weighted, 4) if vb_weighted is not None else None,
            "sonde_lines": len(sonde_win),
            "sonde_flips": sum(p[2] for p in sonde_win),
            "pct_1vb": pct(1), "pct_2vb": pct(2), "pct_3vb": pct(3),
        },
        "drawprof2": {
            "lines": len(dp_win),
            "draws_weighted": sum(wts),
            "before_us": {
                "p50_w": round(wquantile(before_pairs, 0.5), 3) if before_pairs else None,
                "p95_w": round(wquantile(before_pairs, 0.95), 3) if before_pairs else None,
                "median_lines": round(quantile(sorted(p[1] for p in dp_win), 0.5), 3) if dp_win else None,
            },
            "mirror_us": {
                "p50_w": round(wquantile(mirror_pairs, 0.5), 3) if mirror_pairs else None,
                "p95_w": round(wquantile(mirror_pairs, 0.95), 3) if mirror_pairs else None,
                "median_lines": round(quantile(sorted(p[2] for p in dp_win), 0.5), 3) if dp_win else None,
            },
        },
        "ledger": {
            "lines": len(led_win),
            "draws": led_draws,
            "window_ms_wmean": round(led_mean("window_ms"), 3) if led_draws else None,
            "in_draw_ms_wmean": round(led_mean("in_draw_ms"), 3) if led_draws else None,
            "in_draw_pct_wmean": round(led_mean("in_draw_pct"), 3) if led_draws else None,
            "outside_ms_wmean": round(led_mean("outside_ms"), 3) if led_draws else None,
        },
        "draws_counter": {
            "lines": len(counters_win),
            "first": counters_win[0][1] if counters_win else None,
            "last": counters_win[-1][1] if counters_win else None,
            "delta": (counters_win[-1][1] - counters_win[0][1]) if len(counters_win) >= 2 else 0,
        },
        "renderer_draw_ms": {
            "n": len(win(lg.renderer)),
            "p50": round(quantile(sorted(v for _, v in win(lg.renderer)), 0.5), 3) if win(lg.renderer) else None,
            "p95": round(quantile(sorted(v for _, v in win(lg.renderer)), 0.95), 3) if win(lg.renderer) else None,
        },
        "slowframes": {
            "n": len(slow_win),
            "over_500ms": sum(1 for _, g, _, _ in slow_win if g > 500.0),
            "max_gap_ms": round(max((g for _, g, _, _ in slow_win), default=0.0), 1) if slow_win else None,
            "events": [{"t_s": t, "gap_ms": g, "draw_ms": d, "draws": dr}
                       for t, g, d, dr in slow_win if g > 500.0],
        },
        "spikes": {"n": len(win(lg.spikes)), "over_500ms": sum(1 for _, m in win(lg.spikes) if m > 500.0)},
        "errors": {
            "n": len(win(lg.errors)),
            "device_lost": sum(1 for _, m in win(lg.errors) if "device" in m.lower()),
            "events": [{"t_s": t, "marker": m} for t, m in win(lg.errors)],
        },
        "frame_flip_lines": len(win(lg.frame_flips)),
        "_raw": {
            "flips": flips,
            "drawprof2": dp_win,
            "sondes": sonde_win,
        },
    }


def fps_of(flips: list, duration: float):
    if not flips or duration <= 0:
        return None
    iv = flip_intervals(flips)
    tot = sum(d for _, d, _ in iv)
    return tot / duration if tot else None


def bootstrap(a: dict, b: dict, stat: str, n_iter: int = 1000, seed: int = 20261212):
    """Percentile 95 % CI of stat(B) - stat(A), independent resampling.

    fps: resample flip *lines* (with replacement, sorted by t) and re-derive
    the counter rate over the same effective duration.
    drawprof2: resample lines with their draw-count weights.
    Returns ((lo, hi), point) or (None, point).
    """
    rng = random.Random(seed)
    def point(res):
        if stat == "fps_weighted":
            v = res["fps"]["weighted"]
            return float(v) if v is not None else None
        if stat == "mirror_p50_w":
            v = res["drawprof2"]["mirror_us"]["p50_w"]
            return float(v) if v is not None else None
        if stat == "before_p50_w":
            v = res["drawprof2"]["before_us"]["p50_w"]
            return float(v) if v is not None else None
        return None

    pa, pb = point(a), point(b)
    if pa is None or pb is None:
        return None, (None if pa is None or pb is None else pb - pa)

    diffs = []
    for _ in range(n_iter):
        vals = []
        ok = True
        for res in (a, b):
            raw = res["_raw"]
            if stat == "fps_weighted":
                lines = raw["flips"]
                if len(lines) < 5:
                    ok = False
                    break
                sample = sorted(lines[rng.randrange(len(lines))] for _ in range(len(lines)))
                v = fps_of(sample, res["fps"]["duration_s"])
            else:
                rows = raw["drawprof2"]
                if len(rows) < 5:
                    ok = False
                    break
                idx = [rng.randrange(len(rows)) for _ in range(len(rows))]
                sample = [rows[i] for i in idx]
                # rebuild weights from the resampled cumulative counters
                wts, prev, pairs_b, pairs_m = [], 0, [], []
                for _, before, mirror, cum in sample:
                    w = cum - prev
                    if w < 0:
                        w = cum
                    wts.append(max(w, 0))
                    prev = cum
                key = 1 if stat == "before_p50_w" else 2
                pairs = [(sample[i][key], wts[i]) for i in range(len(sample))]
                v = wquantile(pairs, 0.5)
            if v is None:
                ok = False
                break
            vals.append(float(v))
        if ok and len(vals) == 2:
            diffs.append(vals[1] - vals[0])
    if len(diffs) < 100:
        return None, round(pb - pa, 4)
    s = sorted(diffs)
    return [round(quantile(s, 0.025), 4), round(quantile(s, 0.975), 4)], round(pb - pa, 4)


def delta(a, b):
    if a is None or b is None:
        return None
    return round(float(b) - float(a), 4)


def pct(a, b):
    if a is None or b is None or not float(a):
        return None
    return round(100.0 * (float(b) - float(a)) / float(a), 3)


def compare(a: dict, b: dict, boot_n: int = 1000) -> dict:
    warnings = []
    bid_a, bid_b = a.get("build_id"), b.get("build_id")
    if bid_a and bid_b and bid_a == bid_b:
        warnings.append("build-id identiques (%s) — A/B invalide" % bid_a)
    if not bid_a or not bid_b:
        warnings.append("build-id absent d'un cote — A/B a confirmer manuellement")
    if a["window"]["source"] == "none" or b["window"]["source"] == "none":
        warnings.append("fenetre de marche introuvable (ni ly- ni flips) d'un cote")
    elif "flip span" in a["window"]["source"] or "flip span" in b["window"]["source"]:
        warnings.append("fenetre repli sur l'etendue des flips (pas de marqueur ly-)")
    da, db = a["window"]["duration_s"], b["window"]["duration_s"]
    if da and db and min(da, db) > 0:
        if abs(da - db) / min(da, db) > 0.20:
            warnings.append("durees effectives divergentes >20 % (A=%.2f s, B=%.2f s)" % (da, db))
    ca, cb = a["draws_counter"]["delta"], b["draws_counter"]["delta"]
    fa, fb = a["fps"]["flips_delta"], b["fps"]["flips_delta"]
    if ca and cb and fa and fb:
        ratio = (cb / fb) / (ca / fa)
        if abs(ratio - 1.0) > 0.10:
            warnings.append("draws/flip divergent >10 % (ratio %.3f) — monde/trajet differents ?" % ratio)
    errs = a["errors"]["n"] + b["errors"]["n"]
    if errs:
        warnings.append("%d ligne(s) d'erreur/crash detectee(s) dans la fenetre" % errs)

    d_fps_w = delta(a["fps"]["weighted"], b["fps"]["weighted"])
    d_fps_w_pct = pct(a["fps"]["weighted"], b["fps"]["weighted"])
    d_fps_med = delta(a["fps"]["median_interval"], b["fps"]["median_interval"])
    d_mirror = delta(a["drawprof2"]["mirror_us"]["p50_w"], b["drawprof2"]["mirror_us"]["p50_w"])
    d_before = delta(a["drawprof2"]["before_us"]["p50_w"], b["drawprof2"]["before_us"]["p50_w"])
    d_vb = delta(a["vblanks"]["flip_weighted_mean"], b["vblanks"]["flip_weighted_mean"])

    boot = {}
    for stat in ("fps_weighted", "mirror_p50_w", "before_p50_w"):
        ci, pt = bootstrap(a, b, stat, n_iter=boot_n)
        boot[stat] = {"delta": pt if pt is not None else delta(
            a["fps"]["weighted"] if stat == "fps_weighted" else a["drawprof2"]["mirror_us"]["p50_w"],
            b["fps"]["weighted"] if stat == "fps_weighted" else b["drawprof2"]["mirror_us"]["p50_w"]),
            "ci95": ci}

    # Cross-check verdict: same thresholds as the protocol (fps >= +2 % or
    # mirror drop) but applied to the *independent* weighted statistics.
    verdict = "indetermine"
    reasons = []
    if errs:
        verdict, reasons = "rejete", ["crash/erreur detecte (%d)" % errs]
    elif bid_a and bid_b and bid_a == bid_b:
        verdict, reasons = "invalide", ["build-ids identiques (%s)" % bid_a]
    elif d_fps_w_pct is not None and d_fps_w_pct >= 2.0:
        verdict, reasons = "adopte", ["fps pondere %+0.2f %% (>= +2 %%)" % d_fps_w_pct]
    elif d_fps_w_pct is not None and d_fps_w_pct <= -2.0:
        verdict, reasons = "rejete", ["fps pondere %+0.2f %% (<= -2 %%)" % d_fps_w_pct]
    elif d_fps_w_pct is not None:
        verdict, reasons = "neutre", ["ecart fps pondere sous le seuil (%+.2f %%)" % d_fps_w_pct]
    else:
        reasons = ["pas de fps pondere des deux cotes"]

    return {
        "tool": "xbox_ab_crosscheck.py (analyseur independant, 2e methode)",
        "verdict_crosscheck": verdict,
        "reasons": reasons,
        "comparable": not any("divergent" in w for w in warnings),
        "warnings": warnings,
        "delta": {
            "fps_weighted": d_fps_w, "fps_weighted_pct": d_fps_w_pct,
            "fps_median_interval": d_fps_med,
            "mirror_p50_w_us": d_mirror, "before_p50_w_us": d_before,
            "vblanks_per_flip_weighted": d_vb,
        },
        "bootstrap95": boot,
        "a": {k: a[k] for k in ("build_id", "window", "fps", "flip_intervals_ms", "vblanks", "drawprof2", "ledger", "slowframes", "errors")},
        "b": {k: b[k] for k in ("build_id", "window", "fps", "flip_intervals_ms", "vblanks", "drawprof2", "ledger", "slowframes", "errors")},
    }


def fmt(v, nd=2):
    return "—" if v is None else ("%%.%df" % nd) % float(v)


def markdown(comp: dict, a_log: str, b_log: str) -> str:
    aa, bb, d = comp["a"], comp["b"], comp["delta"]
    lines = []
    lines.append("## Cross-check indépendant — A=`%s` B=`%s`" % (a_log, b_log))
    lines.append("")
    lines.append("**Verdict cross-check : %s** (%s)" % (comp["verdict_crosscheck"], "; ".join(comp["reasons"])))
    lines.append("")
    lines.append("| Métrique | A | B | Δ (B−A) |")
    lines.append("|---|---:|---:|---:|")
    lines.append("| fps pondéré par durée | %s | %s | %s (%s %%) |" % (
        fmt(aa["fps"]["weighted"], 3), fmt(bb["fps"]["weighted"], 3),
        fmt(d["fps_weighted"], 3), fmt(d["fps_weighted_pct"], 2)))
    lines.append("| fps médian d'intervalle | %s | %s | %s |" % (
        fmt(aa["fps"]["median_interval"], 3), fmt(bb["fps"]["median_interval"], 3),
        fmt(d["fps_median_interval"], 3)))
    lines.append("| intervalles flip p50/p95 (ms) | %s / %s | %s / %s | |" % (
        fmt(aa["flip_intervals_ms"]["p50"]), fmt(aa["flip_intervals_ms"]["p95"]),
        fmt(bb["flip_intervals_ms"]["p50"]), fmt(bb["flip_intervals_ms"]["p95"])))
    lines.append("| vblanks/flip (pondéré flips) | %s | %s | %s |" % (
        fmt(aa["vblanks"]["flip_weighted_mean"], 3), fmt(bb["vblanks"]["flip_weighted_mean"], 3),
        fmt(d["vblanks_per_flip_weighted"], 3)))
    lines.append("| %% 1/2/3 vb | %s / %s / %s | %s / %s / %s | |" % (
        fmt(aa["vblanks"]["pct_1vb"], 1), fmt(aa["vblanks"]["pct_2vb"], 1), fmt(aa["vblanks"]["pct_3vb"], 1),
        fmt(bb["vblanks"]["pct_1vb"], 1), fmt(bb["vblanks"]["pct_2vb"], 1), fmt(bb["vblanks"]["pct_3vb"], 1)))
    lines.append("| mirror p50 pond. draws (µs) | %s | %s | %s |" % (
        fmt(aa["drawprof2"]["mirror_us"]["p50_w"], 1), fmt(bb["drawprof2"]["mirror_us"]["p50_w"], 1),
        fmt(d["mirror_p50_w_us"], 1)))
    lines.append("| before p50 pond. draws (µs) | %s | %s | %s |" % (
        fmt(aa["drawprof2"]["before_us"]["p50_w"], 1), fmt(bb["drawprof2"]["before_us"]["p50_w"], 1),
        fmt(d["before_p50_w_us"], 1)))
    lines.append("| slowframes >500 ms | %s | %s | |" % (
        aa["slowframes"]["over_500ms"], bb["slowframes"]["over_500ms"]))
    lines.append("| erreurs/crash | %s | %s | |" % (aa["errors"]["n"], bb["errors"]["n"]))
    lines.append("| build-id | %s | %s | |" % (aa["build_id"] or "—", bb["build_id"] or "—"))
    lines.append("")
    boot = comp.get("bootstrap95", {})
    rows = [(k, v) for k, v in boot.items() if v.get("ci95")]
    if rows:
        lines.append("### IC bootstrap 95 % (Δ B−A)")
        lines.append("")
        lines.append("| Métrique | IC95 |")
        lines.append("|---|---|")
        for k, v in rows:
            lines.append("| %s | [%s, %s] |" % (k, fmt(v["ci95"][0], 3), fmt(v["ci95"][1], 3)))
        lines.append("")
    if comp["warnings"]:
        lines.append("### Avertissements")
        lines.append("")
        for w in comp["warnings"]:
            lines.append("- %s" % w)
        lines.append("")
    return "\n".join(lines).rstrip() + "\n"


def single_md(res: dict) -> str:
    f = res["fps"]
    lines = [
        "## Cross-check (log unique) — `%s`" % res["log"],
        "",
        "Fenêtre (%s) : %s → %s s (%.3f s)" % (
            res["window"]["source"], fmt(res["window"]["start_s"], 3),
            fmt(res["window"]["end_s"], 3), res["window"]["duration_s"]),
        "",
        "| Métrique | Valeur |",
        "|---|---:|",
        "| fps pondéré (flips/durée) | %s |" % fmt(f["weighted"], 3),
        "| fps médian d'intervalle | %s |" % fmt(f["median_interval"], 3),
        "| flips (compteur / lignes) | %s / %s |" % (f["flips_delta"], f["flip_lines"]),
        "| intervalles p50/p95 (ms) | %s / %s |" % (
            fmt(res["flip_intervals_ms"]["p50"]), fmt(res["flip_intervals_ms"]["p95"])),
        "| vblanks/flip pondéré | %s |" % fmt(res["vblanks"]["flip_weighted_mean"], 3),
        "| %% 1/2/3 vb | %s / %s / %s |" % (
            fmt(res["vblanks"]["pct_1vb"], 1), fmt(res["vblanks"]["pct_2vb"], 1), fmt(res["vblanks"]["pct_3vb"], 1)),
        "| mirror p50 pond. (µs) | %s |" % fmt(res["drawprof2"]["mirror_us"]["p50_w"], 1),
        "| before p50 pond. (µs) | %s |" % fmt(res["drawprof2"]["before_us"]["p50_w"], 1),
        "| slowframes >500 ms | %s |" % res["slowframes"]["over_500ms"],
        "| erreurs/crash | %s |" % res["errors"]["n"],
        "",
    ]
    return "\n".join(lines) + "\n"


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Cross-check indépendant A/B Xbox (lecture seule).")
    ap.add_argument("log", nargs="?", help="ps3base.log unique (mode single)")
    ap.add_argument("--paired", nargs=2, metavar=("A.log", "B.log"), help="A (référence) vs B (candidat)")
    ap.add_argument("--json", action="store_true", help="JSON seul")
    ap.add_argument("--markdown", "--md", action="store_true", help="Markdown seul")
    ap.add_argument("--out", metavar="FICHIER", help="écrit aussi le JSON dans ce fichier")
    ap.add_argument("--bootstrap", type=int, default=1000, metavar="N", help="itérations bootstrap (défaut 1000)")
    args = ap.parse_args(argv)

    if args.paired:
        a_log, b_log = args.paired
        ra, rb = analyse(scan(a_log)), analyse(scan(b_log))
        comp = compare(ra, rb, boot_n=args.bootstrap)
        for res in (ra, rb):
            res.pop("_raw", None)
        comp["a_log"], comp["b_log"] = a_log, b_log
        comp["generated_at"] = _dt.datetime.now(_dt.timezone.utc).isoformat()
        payload = json.dumps(comp, ensure_ascii=False, indent=2)
        md = markdown(comp, a_log, b_log)
        if args.out:
            with open(args.out, "w", encoding="utf-8") as fh:
                fh.write(payload + "\n")
        if args.json:
            print(payload)
        elif args.markdown:
            print(md, end="")
        else:
            print(md, end="")
            print()
            print("```json")
            print(payload)
            print("```")
        return 0

    if not args.log:
        ap.error("un log est requis hors mode --paired")
    res = analyse(scan(args.log))
    res.pop("_raw", None)
    res["generated_at"] = _dt.datetime.now(_dt.timezone.utc).isoformat()
    payload = json.dumps(res, ensure_ascii=False, indent=2)
    if args.out:
        with open(args.out, "w", encoding="utf-8") as fh:
            fh.write(payload + "\n")
    if args.json:
        print(payload)
    elif args.markdown:
        print(single_md(res), end="")
    else:
        print(single_md(res), end="")
        print("```json")
        print(payload)
        print("```")
    return 0


if __name__ == "__main__":
    sys.exit(main())
