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
* Matched sub-windows (``--match-draws PCT``, default 10): the effective
  walk window is cut into full sub-windows (``--match-chunk-s``, default
  5 s); per chunk, flips/draws come from linear interpolation of the
  cumulative counters (drawprof2, else ``counters:`` draws).  A/B chunks
  are paired by maximum bipartite matching on
  ``|draws/flip(B) - draws/flip(A)| <= PCT % * draws/flip(A)`` (adjacency
  ordered by temporal proximity).  Headline verdict, deltas and coverage
  are then computed on the retained pairs only (raw-window numbers are
  kept as ``*_raw``); zero retained pairs => verdict ``invalide``
  (blocking).  ``--match-draws 0`` disables matching.
* Frame-aligned (``--align-frames N``, const 1200, ``0`` = off, exclusive
  with ``--match-draws``): from the flip-counter series, take the first
  N frames after the ``ly-`` injection instant in each leg (counter
  interpolated at the anchor), fps = N / elapsed, full inter-flip
  distribution (p50/p95/p99/max, % <=16.7 / <=33.4 / 33.4-50 / >=50 ms).
  draws/flip becomes information only (no invalidity gate); validity
  requires only N frames present on both sides and a coherent covered
  duration.  On aggregated logs (delta=60 blocks) intervals are block
  spacings expanded per frame (flagged ``block_average_expanded``).

Deliberate non-choices: no buffer filtering, no freeze-ignore
thresholds beyond the window, no dedupe.  Known consequence:
on aggregate-counter logs (``rsx: flip`` every ~60 frames) the interval
p50/p95 are block averages, not per-frame intervals -- see the doc.

Stdout is Markdown; ``--json`` prints JSON; ``--out`` also writes JSON.
Bootstrap: percentile CI (95 %) of the difference of the chosen statistic,
resampling flips/drawprof2 lines + re-deriving the counter rate for fps.
"""

from __future__ import annotations

import argparse
import bisect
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
RE_SUBMIT_ENTER = re.compile(r"submit\(frame\):\s*enter")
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
    submits: list = field(default_factory=list)      # t of wgpu: submit(frame): enter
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

            if RE_SUBMIT_ENTER.search(line):
                if t is not None:
                    lg.submits.append(t)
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


def per_image_from_blocks(flips):
    """Per-image >=50/>100 ms tail: plain SUM of the per-block counters.

    The ``>50ms``/``>100ms`` fields of each ``rsx: flip`` summary line are
    counts *inside that ~60-flip block*, not cumulative counters (verified
    on real logs: values fall back to 0 constantly; differencing would
    invent/hide images).  ``flips`` here is the windowed list of
    (t, counter, worst, over50, over100) tuples; percentages divide by the
    counter-derived frame delta of the same window.  None counts when no
    block carries the fields (never invented).
    """
    if not flips:
        return {"ge50_count": None, "ge100_count": None, "ge50_pct": None,
                "ge100_pct": None, "n_frames": 0, "n_blocks": 0,
                "source": "per-block counters (absent)"}
    n_frames = sum(d for _, d, _ in flip_intervals(flips))
    ge50 = sum(f[3] for f in flips)
    ge100 = sum(f[4] for f in flips)
    return {
        "ge50_count": ge50, "ge100_count": ge100,
        "ge50_pct": round(100.0 * ge50 / n_frames, 3) if n_frames else None,
        "ge100_pct": round(100.0 * ge100 / n_frames, 3) if n_frames else None,
        "n_frames": n_frames, "n_blocks": len(flips),
        "source": "rsx: flip per-block counters (sum)",
    }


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
    # Per-image tail (sum of the per-block >50ms/>100ms counters, see
    # per_image_from_blocks): the verdict-by-image input next to fps.
    per_image = per_image_from_blocks(flips)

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
        "per_image": per_image,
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


def _interp(series, t):
    """Linear interpolation of a cumulative (t, value) series at t."""
    if not series:
        return None
    if t <= series[0][0]:
        return float(series[0][1])
    if t >= series[-1][0]:
        return float(series[-1][1])
    i = bisect.bisect_right([s[0] for s in series], t) - 1
    t0, c0 = series[i]
    t1, c1 = series[i + 1]
    if t1 <= t0:
        return float(c0)
    return float(c0) + (float(c1) - float(c0)) * (t - t0) / (t1 - t0)


def _chunks(lg: Log, start, end, chunk_s):
    """Full sub-windows of chunk_s inside [start, end] with interpolated
    flips/draws.  Returns (chunks, total_draws, total_flips, source) where
    draws come from drawprof2 cumulative counters, falling back to the
    ``counters: draws`` series."""
    if start is None or end is None or chunk_s <= 0:
        return [], 0.0, 0.0, "none"
    flips = [(t, c) for t, c, *_ in lg.flips]
    draws_series = [(t, cum) for t, _, _, cum in lg.drawprof2]
    dsrc = "drawprof2"
    if len(draws_series) < 2:
        draws_series = [(t, d) for t, d, _ in lg.counters]
        dsrc = "counters"
    if len(flips) < 2 or len(draws_series) < 2:
        return [], 0.0, 0.0, dsrc
    total_d = _interp(draws_series, end) - _interp(draws_series, start)
    total_f = _interp(flips, end) - _interp(flips, start)
    n = int((end - start) / chunk_s)
    out = []
    for i in range(n):
        t0, t1 = start + i * chunk_s, start + (i + 1) * chunk_s
        df = _interp(flips, t1) - _interp(flips, t0)
        dd = _interp(draws_series, t1) - _interp(draws_series, t0)
        out.append(dict(index=i, t0=round(t0, 6), t1=round(t1, 6),
                        duration_s=chunk_s, flips=round(df, 3),
                        draws=round(dd, 3),
                        fps=round(df / chunk_s, 4) if df > 0 else None,
                        draws_per_flip=round(dd / df, 4) if df > 0 else None))
    return out, round(total_d, 3), round(total_f, 3), dsrc


def _max_matching(adj, n_b):
    """Kuhn augmenting-path maximum bipartite matching.

    adj[i] = list of B indices compatible with A chunk i (preference
    order matters only for which maximal matching is found)."""
    match_b = [-1] * n_b

    def try_k(u, seen):
        for v in adj[u]:
            if seen[v]:
                continue
            seen[v] = True
            if match_b[v] < 0 or try_k(match_b[v], seen):
                match_b[v] = u
                return True
        return False

    for u in range(len(adj)):
        try_k(u, [False] * n_b)
    pairs = [(u, v) for v, u in enumerate(match_b) if u >= 0]
    return sorted(pairs)


def match_draws(a: dict, b: dict, pct_draws, chunk_s=5.0, lg_a=None, lg_b=None):
    """Pair A/B sub-windows whose draws/flip differ by <= pct (%), keeping
    maximal coverage; aggregate fps weighted by sub-window duration.

    Returns (matched_block_or_None, fps_a, fps_b) with fps_* None when no
    pair survives.  ``a``/``b`` are analyse() dicts; ``lg_a``/``lg_b`` are
    the full scanned Logs (preferred: interpolation across chunk edges
    straddling flip lines), falling back to the windowed _raw series."""
    if not pct_draws or pct_draws <= 0:
        return None, None, None
    def series_of(lg, res):
        if lg is not None:
            return lg
        raw = res.get("_raw") or {}
        fake = Log("")
        fake.flips = list(raw.get("flips") or [])
        fake.drawprof2 = list(raw.get("drawprof2") or [])
        fake.counters = list(raw.get("counters") or [])
        return fake
    wa, wb = a["window"], b["window"]
    ca, ta, fa, sa = _chunks(series_of(lg_a, a), wa["start_s"], wa["end_s"], chunk_s)
    cb, tb, fb, sb = _chunks(series_of(lg_b, b), wb["start_s"], wb["end_s"], chunk_s)
    adj = []
    for x in ca:
        row = []
        if x["draws_per_flip"]:
            for j, y in enumerate(cb):
                if not y["draws_per_flip"]:
                    continue
                if abs(y["draws_per_flip"] - x["draws_per_flip"]) \
                        <= pct_draws / 100.0 * x["draws_per_flip"]:
                    row.append(j)
            row.sort(key=lambda j: (abs(cb[j]["index"] - x["index"]),
                                    abs(cb[j]["draws_per_flip"]
                                        - x["draws_per_flip"])))
        adj.append(row)
    pairs = _max_matching(adj, len(cb)) if ca and cb else []
    tot_a_dur = sum(ca[i]["duration_s"] for i, _ in pairs)
    tot_b_dur = sum(cb[j]["duration_s"] for _, j in pairs)
    cov_a = (100.0 * tot_a_dur / wa["duration_s"]) if wa["duration_s"] else None
    cov_b = (100.0 * tot_b_dur / wb["duration_s"]) if wb["duration_s"] else None
    block = {
        "enabled": True, "pct": pct_draws, "chunk_s": chunk_s,
        "draws_source": "%s/%s" % (sa, sb),
        "a_chunks_n": len(ca), "b_chunks_n": len(cb),
        "pairs_n": len(pairs),
        "pairs": [{"a_index": i, "b_index": j,
                   "a_t0_s": ca[i]["t0"], "a_t1_s": ca[i]["t1"],
                   "b_t0_s": cb[j]["t0"], "b_t1_s": cb[j]["t1"],
                   "a_draws_per_flip": ca[i]["draws_per_flip"],
                   "b_draws_per_flip": cb[j]["draws_per_flip"],
                   "draws_per_flip_delta_pct": round(
                       100.0 * (cb[j]["draws_per_flip"] - ca[i]["draws_per_flip"])
                       / ca[i]["draws_per_flip"], 3)
                   if ca[i]["draws_per_flip"] and cb[j]["draws_per_flip"] else None,
                   "a_fps": ca[i]["fps"], "b_fps": cb[j]["fps"]}
                  for i, j in pairs],
        "coverage_pct": {
            "a": round(cov_a, 3) if cov_a is not None else None,
            "b": round(cov_b, 3) if cov_b is not None else None,
            "a_retained_s": round(tot_a_dur, 3),
            "b_retained_s": round(tot_b_dur, 3),
            "a_total_s": wa["duration_s"], "b_total_s": wb["duration_s"],
        },
        "a_chunks": ca, "b_chunks": cb,
        "total": {
            "a_draws": ta, "a_flips": fa,
            "a_draws_per_flip": round(ta / fa, 4) if fa else None,
            "b_draws": tb, "b_flips": fb,
            "b_draws_per_flip": round(tb / fb, 4) if fb else None,
        },
    }
    if not pairs:
        block.update({"fps_a": None, "fps_b": None, "fps_pct": None,
                      "verdict_matched": "invalide"})
        return block, None, None
    fa_p = sum(ca[i]["flips"] for i, _ in pairs)
    fb_p = sum(cb[j]["flips"] for _, j in pairs)
    fps_a = fa_p / tot_a_dur if tot_a_dur else None
    fps_b = fb_p / tot_b_dur if tot_b_dur else None
    fps_pct_v = pct(fps_a, fps_b)
    if fps_pct_v is not None and fps_pct_v >= 2.0:
        vm = "adopte"
    elif fps_pct_v is not None and fps_pct_v <= -2.0:
        vm = "rejete"
    elif fps_pct_v is not None:
        vm = "neutre"
    else:
        vm = "indetermine"
    block.update({
        "fps_a": round(fps_a, 4) if fps_a is not None else None,
        "fps_b": round(fps_b, 4) if fps_b is not None else None,
        "fps_pct": fps_pct_v, "verdict_matched": vm,
        "mean_pct_fps": round(sum(100.0 * (cb[j]["fps"] - ca[i]["fps"])
                                   / ca[i]["fps"]
                                   for i, j in pairs
                                   if ca[i]["fps"] and cb[j]["fps"] is not None)
                              / len(pairs), 3) if pairs else None,
    })
    return block, block["fps_a"], block["fps_b"]


def _interp_series_t(series, t):
    """(t, counter) series -> counter at t (linear, clamped at ends)."""
    if not series:
        return None
    if t <= series[0][0]:
        return float(series[0][1])
    if t >= series[-1][0]:
        return float(series[-1][1])
    ts = [s[0] for s in series]
    i = bisect.bisect_right(ts, t) - 1
    t0, c0 = series[i]
    t1, c1 = series[i + 1]
    if t1 <= t0:
        return float(c0)
    return float(c0) + (float(c1) - float(c0)) * (t - t0) / (t1 - t0)


def _interp_series_c(series, c):
    """(t, counter) series -> t at counter c (linear, clamped at ends)."""
    if not series:
        return None
    if c <= series[0][1]:
        return float(series[0][0])
    if c >= series[-1][1]:
        return float(series[-1][0])
    cs = [s[1] for s in series]
    i = bisect.bisect_right(cs, c) - 1
    t0, c0 = series[i]
    t1, c1 = series[i + 1]
    if c1 <= c0:
        return float(t0)
    return float(t0) + (float(t1) - float(t0)) * (c - c0) / (c1 - c0)


def _frame_series(lg: Log):
    """Per-frame (t, counter) series for align mode.

    Preferred: the ``rsx: flip`` counter (t, counter) -- on aggregate logs
    it arrives in blocks (e.g. delta=60) and alignment interpolates the
    counter; the block spacing is then expanded per frame and flagged.
    Fallback (no flips at all): ``submit(frame): enter`` timestamps as
    consecutive counters 0..n-1 (one line == one frame)."""
    if len(lg.flips) >= 2:
        series = [(t, float(c)) for t, c, *_ in lg.flips]
        # restart guard: drop non-increasing steps (same rule as elsewhere)
        clean = [series[0]]
        for t, c in series[1:]:
            if c > clean[-1][1] and t > clean[-1][0]:
                clean.append((t, c))
        if len(clean) >= 2:
            return clean, "rsx_flip_counter"
    if len(lg.frame_flips) >= 2:
        series = [(t, float(c)) for t, c in lg.frame_flips]
        clean = [series[0]]
        for t, c in series[1:]:
            if c > clean[-1][1] and t > clean[-1][0]:
                clean.append((t, c))
        if len(clean) >= 2:
            return clean, "frame_flip_counter"
    if len(lg.submits) >= 2:
        return [(float(t), float(i)) for i, t in enumerate(lg.submits)], "submit_enter"
    return [], "none"


def align_frames(lg: Log, n_frames: int):
    """First N frames after the last ``ly-`` injection (anchor: the mark
    line time + its ``at`` offset; fallback: first flip/submit time).

    Returns (block, ok, reason).  ``block`` always describes what was
    found (n_available, covered duration, ...) even when ``ok`` is False.
    Intervals: for the counter series, each step's spacing dt/dcounter
    expanded once per frame of the step (block_average_expanded when any
    step delta > 1, else per_frame); for submit_enter, consecutive diffs.
    """
    block = {"enabled": True, "n_target": n_frames, "n_intervals": 0,
             "fps": None, "duration_s": None, "n_frames": 0,
             "source": "none", "interval_source": None,
             "dist": None, "draws_per_flip": None, "covers_walk": None,
             "t_start_s": None, "t_end_s": None, "c_start": None,
             "counter_span": None, "step_delta_max": None,
             "n_blocks": 0, "n_available": 0, "injection_t_s": None}
    if not lg.ly_marks:
        return block, False, "aucune injection ly- (ancre introuvable)"
    t_line, at_s, _for_s = lg.ly_marks[-1]
    anchor = t_line + at_s
    block["injection_t_s"] = round(anchor, 6)
    series, src = _frame_series(lg)
    block["source"] = src
    if len(series) < 2:
        return block, False, "aucune serie de frames exploitable (flips/submits)"
    c0 = _interp_series_t(series, anchor)
    available = series[-1][1] - c0 if c0 is not None else 0.0
    block["n_available"] = int(available)
    block["counter_span"] = round(series[-1][1] - series[0][1], 3)
    if available < n_frames:
        return block, False, ("frames insuffisantes apres ly-: %d < %d demandees"
                              % (int(available), n_frames))
    t0 = _interp_series_c(series, c0)
    t1 = _interp_series_c(series, c0 + n_frames)
    if t0 is None or t1 is None or t1 <= t0:
        return block, False, "duree couverte incoherente (t_fin <= t_debut)"
    # steps overlapping [c0, c0+N)
    ivs = []
    max_delta = 0
    n_blocks = 0
    for (ta, ca), (tb, cb) in zip(series, series[1:]):
        if cb <= c0 or ca >= c0 + n_frames:
            continue
        lo = max(ca, c0)
        hi = min(cb, c0 + n_frames)
        if hi <= lo:
            continue
        frac = (hi - lo) / (cb - ca)  # partial step: pro-rate its span
        span_s = (tb - ta) * frac
        per = span_s / (cb - ca) * 1000.0  # ms per frame inside the step
        k = int(round(hi - lo))
        ivs.extend([per] * k)
        max_delta = max(max_delta, int(round(cb - ca)))
        n_blocks += 1
    if len(ivs) < max(2, n_frames - 2):
        return block, False, "intervalles reconstruits insuffisants (%d)" % len(ivs)
    srt = sorted(ivs)
    n_iv = len(ivs)
    def pct_of(cond):
        return round(100.0 * sum(1 for v in ivs if cond(v)) / n_iv, 3) if n_iv else None
    dist = {
        "n": n_iv,
        "p50": round(quantile(srt, 0.50), 3), "p95": round(quantile(srt, 0.95), 3),
        "p99": round(quantile(srt, 0.99), 3), "max": round(max(ivs), 3),
        "pct_le_16_7": pct_of(lambda v: v <= 16.7),
        "pct_le_33_4": pct_of(lambda v: v <= 33.4),
        "pct_33_4_50": pct_of(lambda v: 33.4 < v < 50.0),
        "pct_ge_50": pct_of(lambda v: v >= 50.0),
    }
    # draws/flip over the same aligned span: information only, never a gate.
    dpf = None
    dseries = [(t, float(c)) for t, _, _, c in lg.drawprof2]
    if len(dseries) >= 2:
        d0 = _interp_series_t(dseries, t0)
        d1 = _interp_series_t(dseries, t1)
        if d0 is not None and d1 is not None and d1 > d0:
            dpf = round((d1 - d0) / n_frames, 4)
    if dpf is None and len(lg.counters) >= 2:
        cseries = [(t, float(d)) for t, d, _ in lg.counters]
        d0 = _interp_series_t(cseries, t0)
        d1 = _interp_series_t(cseries, t1)
        if d0 is not None and d1 is not None and d1 > d0:
            dpf = round((d1 - d0) / n_frames, 4)
    dur = t1 - t0
    block.update({
        "n_frames": n_frames, "n_intervals": n_iv,
        "fps": round(n_frames / dur, 4), "duration_s": round(dur, 3),
        "t_start_s": round(t0, 6), "t_end_s": round(t1, 6),
        "c_start": round(c0, 3), "counter_span": round(series[-1][1] - series[0][1], 3),
        "step_delta_max": max_delta if max_delta else None,
        "n_blocks": n_blocks,
        "interval_source": "block_average_expanded" if max_delta > 1 else "per_frame",
        "dist": dist, "draws_per_flip": dpf,
        "covers_walk": bool(dur > 0),
    })
    return block, True, ""


def delta(a, b):
    if a is None or b is None:
        return None
    return round(float(b) - float(a), 4)


def pct(a, b):
    if a is None or b is None or not float(a):
        return None
    return round(100.0 * (float(b) - float(a)) / float(a), 3)


def compare(a: dict, b: dict, boot_n: int = 1000,
            match_pct: float = 10.0, match_chunk_s: float = 5.0,
            lg_a=None, lg_b=None, align_n: int = 0) -> dict:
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
            warnings.append("durees effectives divergentes >20 %% (A=%.2f s, B=%.2f s)" % (da, db))
    ca, cb = a["draws_counter"]["delta"], b["draws_counter"]["delta"]
    fa, fb = a["fps"]["flips_delta"], b["fps"]["flips_delta"]
    # draws/flip is a comparability CONTROL (displayed, alert at 25 %) --
    # no longer an invalidity gate (supervisor decision, VERDICT-PAR-IMAGE).
    dpf_pct = None
    if ca and cb and fa and fb:
        ratio = (cb / fb) / (ca / fa)
        dpf_pct = round(100.0 * (ratio - 1.0), 3)
        if abs(ratio - 1.0) > 0.25:
            warnings.append("ALERTE draws/flip >25 %% (ratio %.3f, ecart %s %%) "
                            "-- scene peu comparable, verdict a relire" % (ratio, dpf_pct))
    # per-image tail (sum of per-block counters, see per_image_from_blocks)
    pa, pb = a.get("per_image") or {}, b.get("per_image") or {}
    ge50_a, ge50_b = pa.get("ge50_pct"), pb.get("ge50_pct")
    ge50_delta_pct = None  # relative change of the >=50 ms rate, B vs A
    if ge50_a is not None and ge50_b is not None:
        if ge50_a > 0:
            ge50_delta_pct = round(100.0 * (ge50_b - ge50_a) / ge50_a, 3)
        elif ge50_b == 0:
            ge50_delta_pct = 0.0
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

    # Matched sub-windows (--match-draws): headline verdict/deltas are the
    # paired ones; raw-window numbers are kept only as *_raw context.
    matched, fps_a_m, fps_b_m = match_draws(a, b, match_pct, match_chunk_s, lg_a, lg_b)
    # 0 paire appariee n'invalide plus (décision superviseur) : seulement
    # une note informative ; les deltas appariés ne remplacent plus les
    # deltas bruts (fps_weighted reste la fenêtre brute, l'apparié reste
    # annexe en match_draws).
    matched_invalid = False
    if matched and matched.get("pairs_n") == 0:
        warnings.append("aucune paire appariee draws/flip <= %s %% sur les "
                        "fenetres brutes — appariement annexe vide, verdict "
                        "par image inchangé" % match_pct)
    raw_verdict = None
    if d_fps_w_pct is not None and d_fps_w_pct >= 2.0:
        raw_verdict = "adopte"
    elif d_fps_w_pct is not None and d_fps_w_pct <= -2.0:
        raw_verdict = "rejete"
    elif d_fps_w_pct is not None:
        raw_verdict = "neutre"

    # Frame-aligned mode (--align-frames): headline verdict/deltas are the
    # N-aligned ones; draws/flip over the aligned span is info only.
    aligned = None
    align_invalid = False
    align_reason = ""
    fps_a_al = fps_b_al = None
    if align_n:
        ba, oka, ra = align_frames(lg_a, align_n) if lg_a is not None else (
            None, False, "log A non fourni")
        bb, okb, rb = align_frames(lg_b, align_n) if lg_b is not None else (
            None, False, "log B non fourni")
        aligned = {"enabled": True, "n_target": align_n, "a": ba, "b": bb,
                   "ok_a": bool(oka), "ok_b": bool(okb)}
        if oka and okb:
            fps_a_al, fps_b_al = ba["fps"], bb["fps"]
            aligned.update({
                "fps_a": fps_a_al, "fps_b": fps_b_al,
                "fps_pct": pct(fps_a_al, fps_b_al),
                "duration_a_s": ba["duration_s"], "duration_b_s": bb["duration_s"],
                "draws_per_flip_a": ba["draws_per_flip"],
                "draws_per_flip_b": bb["draws_per_flip"],
                "draws_per_flip_pct": pct(ba["draws_per_flip"], bb["draws_per_flip"]),
            })
            if aligned["fps_pct"] is not None and aligned["fps_pct"] >= 2.0:
                aligned["verdict_aligned"] = "adopte"
            elif aligned["fps_pct"] is not None and aligned["fps_pct"] <= -2.0:
                aligned["verdict_aligned"] = "rejete"
            elif aligned["fps_pct"] is not None:
                aligned["verdict_aligned"] = "neutre"
            else:
                aligned["verdict_aligned"] = "indetermine"
            # aligné = annexe informative (fps_weighted reste brut pour
            # le verdict par image, cf. bloc verdict ci-dessous)
        else:
            align_invalid = True
            align_reason = "; ".join(x for x in (("A: " + ra) if not oka else "",
                                                  ("B: " + rb) if not okb else "") if x)
            aligned.update({"fps_a": None, "fps_b": None, "fps_pct": None,
                            "verdict_aligned": "invalide", "reason": align_reason})
            # pas d'écrasement : l'alignement refusé reste annexe ; seul
            # un alignement explicitement demandé (--align-frames N avec
            # --match-draws 0) rend le verdict invalide (voir cascade).

    # Verdict PAR IMAGE (docs/perf/VERDICT-PAR-IMAGE.md): `gain prouve` iff
    # fps +>=5 % paired (IC95 excludes 0) AND >=50 ms rate -30 % relative
    # (or 0 both sides); `neutre`/`perte` otherwise; `invalide` on build-id /
    # DEVICE LOST / insufficient N.  draws/flip is an alert only (25 %).
    # fps here is the raw-window weighted rate (paired CI comes from the
    # bootstrap on flip lines); the matched/aligned fps stays in its blocks.
    fps_pct_raw = pct(a["fps"]["weighted"], b["fps"]["weighted"])
    ci_fps = (boot.get("fps_weighted") or {}).get("ci95")
    ci_excl0 = bool(ci_fps) and fps_pct_raw is not None and fps_pct_raw > 0 \
        and ci_fps[0] > 0.0
    ge50_ok = (ge50_delta_pct is not None and ge50_delta_pct <= -30.0) \
        or (ge50_a == 0 and ge50_b == 0)
    fps_gain = bool(fps_pct_raw is not None and fps_pct_raw >= 5.0 and ci_excl0)
    n_min = min((a.get("per_image") or {}).get("n_frames") or 0,
                (b.get("per_image") or {}).get("n_frames") or 0)
    lost_dev = (a["errors"].get("device_lost") or 0) \
        + (b["errors"].get("device_lost") or 0)
    verdict = "indetermine"
    reasons = []
    if lost_dev:
        verdict, reasons = "invalide", ["DEVICE LOST detecte (%d) — invalide" % lost_dev]
    elif errs:
        verdict, reasons = "rejete", ["crash/erreur detecte (%d)" % errs]
    elif bid_a and bid_b and bid_a == bid_b:
        verdict, reasons = "invalide", ["build-ids identiques (%s)" % bid_a]
    elif align_invalid:
        verdict, reasons = "invalide", [
            "alignement %d frames impossible (%s) — invalide"
            % (align_n, align_reason)]
    elif n_min < 300:
        verdict, reasons = "invalide", [
            "N frames insuffisant (%d < 300) — invalide" % n_min]
    elif fps_gain and ge50_ok:
        verdict = "gain prouve"
        reasons = ["fps brute %+.2f %% (>=+5 %%, IC95 [%s] exclut 0) et "
                   "taux >=50 ms %s %% -> %s %% (%s %% relatif)"
                   % (fps_pct_raw, "%.3f, %.3f" % tuple(ci_fps),
                      fmt(ge50_a, 2), fmt(ge50_b, 2), fmt(ge50_delta_pct, 1))]
    elif fps_pct_raw is not None and fps_pct_raw < 0:
        verdict, reasons = "perte", [
            "fps brute %+.2f %% < 0, taux >=50 ms %s %% -> %s %%"
            % (fps_pct_raw, fmt(ge50_a, 2), fmt(ge50_b, 2))]
    else:
        verdict, reasons = "neutre", [
            "fps brute %s %%, taux >=50 ms %s %% -> %s %% (%s %% relatif) — "
            "seuils gain prouve non reunis (fps>=+5 %% IC95 exclut 0 et "
            ">=50 ms -30 %% relatif ou 0 des deux cotes)"
            % (fmt(fps_pct_raw, 2), fmt(ge50_a, 2), fmt(ge50_b, 2),
               fmt(ge50_delta_pct, 1))]
    if aligned and aligned.get("ok_a") and aligned.get("ok_b"):
        reasons.append("fps aligne (%d frames) A=%.3f B=%.3f (%+.2f %%, "
                       "durees %.2f/%.2f s, draws/flip info A=%s B=%s)"
                       % (align_n, fps_a_al or 0.0, fps_b_al or 0.0,
                          d_fps_w_pct if d_fps_w_pct is not None else 0.0,
                          (aligned.get("duration_a_s") or 0.0),
                          (aligned.get("duration_b_s") or 0.0),
                          fmt(aligned.get("draws_per_flip_a"), 1),
                          fmt(aligned.get("draws_per_flip_b"), 1)))
    elif matched and matched.get("pairs_n"):
        reasons.append("fps apparie A=%.3f B=%.3f (%+.2f %%, %d paires, "
                       "couverture A=%.1f %% B=%.1f %%)"
                       % (fps_a_m, fps_b_m, d_fps_w_pct, matched["pairs_n"],
                          matched["coverage_pct"]["a"] or 0.0,
                          matched["coverage_pct"]["b"] or 0.0))

    return {
        "tool": "xbox_ab_crosscheck.py (analyseur independant, 2e methode)",
        "verdict_crosscheck": verdict,
        "verdict_raw": raw_verdict,
        "verdict_matched": (matched or {}).get("verdict_matched"),
        "verdict_aligned": (aligned or {}).get("verdict_aligned") if aligned else None,
        "reasons": reasons,
        # draws/flip is a comparability CONTROL only (alert at 25 %,
        # never an invalidity gate any more).
        "comparable": (not align_invalid and not lost_dev),
        "control_draws_per_flip_pct": dpf_pct,
        "warnings": warnings,
        "match_draws": matched,
        "align_frames": aligned,
        "per_image_delta": {
            "ge50_pct_a": ge50_a, "ge50_pct_b": ge50_b,
            "ge50_delta_relative_pct": ge50_delta_pct,
            "ge100_pct_a": pa.get("ge100_pct"), "ge100_pct_b": pb.get("ge100_pct"),
        },
        "delta": {
            "fps_weighted": d_fps_w, "fps_weighted_pct": d_fps_w_pct,
            "fps_median_interval": d_fps_med,
            "mirror_p50_w_us": d_mirror, "before_p50_w_us": d_before,
            "vblanks_per_flip_weighted": d_vb,
            "fps_weighted_raw": delta(a["fps"]["weighted"], b["fps"]["weighted"]),
            "fps_weighted_raw_pct": pct(a["fps"]["weighted"], b["fps"]["weighted"]),
        },
        "bootstrap95": boot,
        "a": {k: a[k] for k in ("build_id", "window", "fps", "flip_intervals_ms", "vblanks", "drawprof2", "ledger", "slowframes", "errors", "per_image")},
        "b": {k: b[k] for k in ("build_id", "window", "fps", "flip_intervals_ms", "vblanks", "drawprof2", "ledger", "slowframes", "errors", "per_image")},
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
    pia, pib = (aa.get("per_image") or {}), (bb.get("per_image") or {})
    lines.append("| images >=50 ms (somme blocs, %%) | %s (%s %%) | %s (%s %%) | %s %% relatif |" % (
        pia.get("ge50_count"), fmt(pia.get("ge50_pct"), 2),
        pib.get("ge50_count"), fmt(pib.get("ge50_pct"), 2),
        fmt((comp.get("per_image_delta") or {}).get("ge50_delta_relative_pct"), 1)))
    lines.append("| images >100 ms (somme blocs, %%) | %s (%s %%) | %s (%s %%) | |" % (
        pia.get("ge100_count"), fmt(pia.get("ge100_pct"), 2),
        pib.get("ge100_count"), fmt(pib.get("ge100_pct"), 2)))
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
    m = comp.get("match_draws") or {}
    if m.get("enabled"):
        lines.append("### Sous-fenêtres appariées (draws/flip <= %s %%)" % m.get("pct"))
        lines.append("")
        lines.append("| | A | B |")
        lines.append("|---|---:|---:|")
        lines.append("| paires retenues | %s / %s sous-fenêtres | %s / %s sous-fenêtres |"
                     % (m.get("pairs_n"), m.get("a_chunks_n"),
                        m.get("pairs_n"), m.get("b_chunks_n")))
        cov = m.get("coverage_pct") or {}
        lines.append("| couverture | %.1f %% (%.1f/%.1f s) | %.1f %% (%.1f/%.1f s) |"
                     % (cov.get("a") or 0.0, cov.get("a_retained_s") or 0.0,
                        cov.get("a_total_s") or 0.0, cov.get("b") or 0.0,
                        cov.get("b_retained_s") or 0.0, cov.get("b_total_s") or 0.0))
        lines.append("| fps apparié (pondéré) | %s | %s |"
                     % (fmt(m.get("fps_a"), 3), fmt(m.get("fps_b"), 3)))
        lines.append("| verdict apparié | **%s** (brut : %s) | |"
                     % (m.get("verdict_matched") or comp["verdict_crosscheck"],
                        comp.get("verdict_raw") or "—"))
        lines.append("")
        if m.get("pairs"):
            lines.append("| paire (A#→B#) | draws/flip A | draws/flip B | Δ % | fps A | fps B |")
            lines.append("|---|---:|---:|---:|---:|---:|")
            for p in m["pairs"]:
                lines.append("| #%s→#%s | %s | %s | %s | %s | %s |"
                             % (p["a_index"], p["b_index"],
                                fmt(p["a_draws_per_flip"], 1), fmt(p["b_draws_per_flip"], 1),
                                fmt(p["draws_per_flip_delta_pct"], 2),
                                fmt(p["a_fps"], 2), fmt(p["b_fps"], 2)))
            lines.append("")
    al = comp.get("align_frames") or {}
    if al.get("enabled"):
        lines.append("### Alignement par frames (N=%s, dès ly-)" % al.get("n_target"))
        lines.append("")
        for lab, key in (("A", "a"), ("B", "b")):
            blk = al.get(key) or {}
            dst = blk.get("dist") or {}
            lines.append("- %s : fps=%s sur %.3f s (%s frames, %s) ; "
                         "p50/p95/p99/max=%s/%s/%s/%s ms ; "
                         "%% ≤16,7=%s ≤33,4=%s 33,4–50=%s ≥50=%s ; draws/flip(info)=%s"
                         % (lab, fmt(blk.get("fps"), 3), blk.get("duration_s") or 0.0,
                            blk.get("n_frames"), blk.get("interval_source") or "—",
                            fmt(dst.get("p50")), fmt(dst.get("p95")),
                            fmt(dst.get("p99")), fmt(dst.get("max")),
                            fmt(dst.get("pct_le_16_7"), 1), fmt(dst.get("pct_le_33_4"), 1),
                            fmt(dst.get("pct_33_4_50"), 1), fmt(dst.get("pct_ge_50"), 1),
                            fmt(blk.get("draws_per_flip"), 1)))
        lines.append("- Δfps aligné : **%s %%** (brut : %s) — verdict aligné %s"
                     % (fmt(al.get("fps_pct"), 2),
                        fmt(pct(comp["a"]["fps"]["weighted"], comp["b"]["fps"]["weighted"]), 2),
                        al.get("verdict_aligned") or comp["verdict_crosscheck"]))
        if al.get("reason"):
            lines.append("- alignement refusé : %s" % al["reason"])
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
        "| images >=50 ms (somme blocs) | %s (%s %%) |" % (
            (res.get("per_image") or {}).get("ge50_count"),
            fmt((res.get("per_image") or {}).get("ge50_pct"), 2)),
        "| images >100 ms (somme blocs) | %s (%s %%) |" % (
            (res.get("per_image") or {}).get("ge100_count"),
            fmt((res.get("per_image") or {}).get("ge100_pct"), 2)),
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


ALIGN_DEFAULT = 1200


def _align_parser_type(s):
    try:
        v = int(s)
    except ValueError:
        raise argparse.ArgumentTypeError("--align-frames attend un entier")
    if v < 0:
        raise argparse.ArgumentTypeError("--align-frames doit etre >= 0")
    return v


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Cross-check indépendant A/B Xbox (lecture seule).")
    ap.add_argument("log", nargs="?", help="ps3base.log unique (mode single)")
    ap.add_argument("--paired", nargs=2, metavar=("A.log", "B.log"), help="A (référence) vs B (candidat)")
    ap.add_argument("--json", action="store_true", help="JSON seul")
    ap.add_argument("--markdown", "--md", action="store_true", help="Markdown seul")
    ap.add_argument("--out", metavar="FICHIER", help="écrit aussi le JSON dans ce fichier")
    ap.add_argument("--bootstrap", type=int, default=1000, metavar="N", help="itérations bootstrap (défaut 1000)")
    ap.add_argument("--match-draws", type=float, default=None, metavar="PCT",
                    help="appariement sous-fenêtres draws/flip <= PCT %% "
                         "(défaut 10 hors alignement ; 0 = désactivé)")
    ap.add_argument("--match-chunk-s", type=float, default=5.0, metavar="S",
                    help="taille des sous-fenêtres en s (défaut 5)")
    ap.add_argument("--align-frames", type=_align_parser_type, default=None, metavar="N",
                    help="alignement par frames : N premières frames après ly- "
                         "(défaut 1200 en --paired ; 0 = désactivé ; exclusif "
                         "avec --match-draws actif explicite)")
    args = ap.parse_args(argv)

    align_explicit = args.align_frames is not None
    align_n = ALIGN_DEFAULT if not align_explicit else args.align_frames
    if align_explicit and align_n and args.match_draws not in (None, 0):
        ap.error("--align-frames (N=%d) et --match-draws (PCT=%s) sont exclusifs : "
                 "passer --match-draws 0 pour aligner, ou --align-frames 0 pour apparier"
                 % (align_n, args.match_draws))
    # En --paired, l'alignement est le défaut ; --match-draws explicite
    # (ex. scripts de session) bascule sur l'appariement historique.
    if args.match_draws is None:
        args.match_draws = 0.0 if align_n else 10.0
    elif align_n and not align_explicit:
        align_n = 0  # --match-draws explicite sans align : mode historique

    if args.paired:
        a_log, b_log = args.paired
        try:
            lg_a, lg_b = scan(a_log), scan(b_log)
        except FileNotFoundError as e:
            print("erreur: log introuvable: %s" % e.filename, file=sys.stderr)
            return 2
        if align_n:
            # refus propre (exit 2, sans traceback) si un côté est trop court
            probes = []
            for lg in (lg_a, lg_b):
                blk, ok, reason = align_frames(lg, align_n)
                probes.append((blk, ok, reason))
            if not all(ok for _, ok, _ in probes):
                parts = []
                for lab, (blk, ok, reason) in zip("AB", probes):
                    if not ok:
                        parts.append("%s: %s (disponibles=%s, source=%s)"
                                     % (lab, reason, blk.get("n_available"),
                                        blk.get("source")))
                print("erreur: alignement refuse (%s)" % "; ".join(parts), file=sys.stderr)
                return 2
        ra, rb = analyse(lg_a), analyse(lg_b)
        comp = compare(ra, rb, boot_n=args.bootstrap,
                       match_pct=args.match_draws, match_chunk_s=args.match_chunk_s,
                       lg_a=lg_a, lg_b=lg_b, align_n=align_n)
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
