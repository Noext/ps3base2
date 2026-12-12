#!/usr/bin/env python3
"""Extract GTA console-session performance metrics from a ps3base.log.

The tool is deliberately read-only: it never talks to the console and never
launches anything.  It parses the log formats emitted by ps3base/GOWA builds:

  I  15.370827 [ 3724] rsx: flip 1 (buffer 0) worst 0.0 ms, >50ms 0, ...
  I  16.546918 [ 3724] slowframe: present gap 580.2 ms: draw 517.2 ...
  I  20.000000 [ 3724] LVL 3 SPIKE 608MS/1F PIPE ...
  I  20.000000 [ 3724] rsx: renderer per frame: draw 6.45 ms ...
  I  20.000000 [ 3724] wgpu: submit(frame): enter
  I  20.000000 [ 3724] rsx: draw entered #200

Older / newer builds differ: a flip may be one line per frame (a counter is
still printed) or only a periodic summary carrying a cumulative counter.  Both
are handled; when a cumulative counter is present the number of flips is the
counter delta, not the number of summary lines.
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
from typing import Iterable, Optional

GEL_MS = 500.0          # a gap longer than this is a freeze
FREEZE_IGNORE_S = 2.0   # dt > 2 s is a freeze, not a useful FPS sample
EPS = 1e-9

# Timestamp prefixes seen in the wild.  The primary format is
# "I  15.370827 [ 3724] ..." (elapsed seconds, then pid).
RE_LOG_ELAPSED = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[\s*[0-9]+\s*\]")
RE_BRACKET_FLOAT = re.compile(r"^\[\s*([0-9]+(?:\.[0-9]+)?)\s*\]")
RE_T_SECONDS = re.compile(r"\bt=([0-9]+(?:\.[0-9]+)?)s\b")
RE_CLOCK = re.compile(r"^\s*\[?\s*([0-9]{2}):([0-9]{2}):([0-9]{2})(?:[.,]([0-9]{1,6}))?\b")

RE_RSX_FLIP = re.compile(r"\brsx:\s*flip\s+([0-9]+)\b", re.IGNORECASE)
RE_FRAME_FLIP = re.compile(r"\bframe:\s*flip\s+([0-9]+)\b", re.IGNORECASE)
RE_FLIP_LOOSE = re.compile(r"\bflip=rsx:\s*flip\s+([0-9]+)\b", re.IGNORECASE)
RE_WORST = re.compile(r"\bworst\s+([0-9]+(?:\.[0-9]+)?)\s*ms\b", re.IGNORECASE)
RE_BUFFER = re.compile(r"\(buffer\s+([0-9]+)\)", re.IGNORECASE)
RE_SLOWFRAME = re.compile(r"present gap\s+([0-9]+(?:\.[0-9]+)?)\s*ms", re.IGNORECASE)
RE_SPIKE = re.compile(
    r"\bSPIKE\s+([0-9]+(?:\.[0-9]+)?)\s*MS(?:\s*/\s*([0-9]+)\s*F)?",
    re.IGNORECASE,
)
RE_SUBMIT_ENTER = re.compile(r"submit\(frame\):\s*enter", re.IGNORECASE)
RE_DRAW_ENTERED = re.compile(r"draw entered", re.IGNORECASE)
RE_RENDERER = re.compile(r"rsx:\s*renderer\b", re.IGNORECASE)
RE_RENDERER_DRAW_MS = re.compile(
    r"renderer per frame:\s*draw\s+([0-9]+(?:\.[0-9]+)?)\s*ms", re.IGNORECASE
)
RE_DRAWS = re.compile(r"\bdraws\s+([0-9]+)\b", re.IGNORECASE)
# Extended metrics (windowed walk): drawprof2 micro-probes, vblank sonde
# aggregates and the slowframe draw breakdown.  Formats verified on real
# shots logs and docs/perf/evidence/xbox-frame-lines.md.
RE_DRAWPROF2 = re.compile(
    r"drawprof2:\s*renderer draw:\s*before mirror\s+([0-9]+(?:\.[0-9]+)?)\s*us,\s*"
    r"mirror\s+([0-9]+(?:\.[0-9]+)?)\s*us\s*\(per draw,\s*([0-9]+)\s*draws?\)",
    re.IGNORECASE,
)
RE_VBLANK_SONDE = re.compile(
    r"vblank sonde\s+5s:\s*n\s*=\s*([0-9]+)\s+flips\s*=\s*([0-9]+)\s+"
    r"vblanks/flip\s*=\s*([0-9]+(?:\.[0-9]+)?)",
    re.IGNORECASE,
)
RE_FIFO_BUSY = re.compile(r"rsx:\s*fifo 5s:\s*busy\s+(-?[0-9]+(?:\.[0-9]+)?)\s*%", re.IGNORECASE)
RE_SLOWFRAME_DRAW = re.compile(r"slowframe:.*?draw\s+([0-9]+(?:\.[0-9]+)?)", re.IGNORECASE)
RE_BUILD_ID = re.compile(r"\bbuild:\s*id\s+(\S+)", re.IGNORECASE)
RE_DEVICE_LOST = re.compile(r"DEVICE\s+LOST|device lost", re.IGNORECASE)
RE_VPAD_LY = re.compile(r"vpad file:\s*ly-", re.IGNORECASE)


@dataclass
class Flip:
    t: float
    counter: Optional[int]
    worst_ms: Optional[float]
    line_no: int
    buffer: Optional[int] = None


@dataclass
class Event:
    t: float
    ms: float
    source: str
    line_no: int
    detail: str = ""

    def as_dict(self) -> dict:
        return {
            "t_s": round(self.t, 6),
            "duration_ms": round(self.ms, 3),
            "source": self.source,
            "line": self.line_no,
            "detail": self.detail,
        }


@dataclass
class Scan:
    flips: list[Flip] = field(default_factory=list)
    frame_flips: list[Flip] = field(default_factory=list)
    spikes: list[Event] = field(default_factory=list)
    slowframes: list[Event] = field(default_factory=list)
    submits: list[float] = field(default_factory=list)
    draw_entered: list[float] = field(default_factory=list)
    renderer_lines: list[float] = field(default_factory=list)
    draw_ms: list[tuple[float, float]] = field(default_factory=list)
    slowframe_draw_ms: list[tuple[float, float]] = field(default_factory=list)
    draws_values: list[tuple[float, int, int, str]] = field(default_factory=list)
    drawprof2: list[tuple[float, float, float, int]] = field(default_factory=list)
    vblank_sondes: list[tuple[float, int, int, float]] = field(default_factory=list)
    fifo_busy: list[tuple[float, float]] = field(default_factory=list)
    build_id: Optional[str] = None
    device_lost: int = 0
    vpad_ly: list[float] = field(default_factory=list)
    warnings: list[str] = field(default_factory=list)
    untimed_relevant: int = 0

    def metric_timestamps(self) -> list[float]:
        out = [f.t for f in self.flips]
        out += [e.t for e in self.spikes]
        out += [e.t for e in self.slowframes]
        out += self.submits
        out += self.draw_entered
        out += self.renderer_lines
        out += [t for t, _, _ in self.draws_values]
        out += [t for t, _, _, _ in self.drawprof2]
        out += [t for t, _, _, _ in self.vblank_sondes]
        return out


def parse_timestamp(line: str) -> Optional[float]:
    """Return a timestamp in seconds, or None if the line has no usable one."""
    m = RE_LOG_ELAPSED.match(line)
    if m:
        return float(m.group(1))

    m = RE_T_SECONDS.search(line)
    if m:
        return float(m.group(1))

    m = RE_BRACKET_FLOAT.match(line)
    if m:
        return float(m.group(1))

    m = RE_CLOCK.search(line)
    if m:
        h, mi, s = int(m.group(1)), int(m.group(2)), int(m.group(3))
        frac = 0.0
        if m.group(4):
            frac = float("0." + m.group(4))
        return h * 3600.0 + mi * 60.0 + s + frac

    return None


def scan_log(path: str) -> Scan:
    scan = Scan()
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        for line_no, line in enumerate(fh, 1):
            t = parse_timestamp(line)
            relevant = False

            m = RE_RSX_FLIP.search(line) or RE_FLIP_LOOSE.search(line)
            if m:
                relevant = True
                if t is not None:
                    worst = RE_WORST.search(line)
                    buf = RE_BUFFER.search(line)
                    scan.flips.append(
                        Flip(
                            t=t,
                            counter=int(m.group(1)),
                            worst_ms=float(worst.group(1)) if worst else None,
                            line_no=line_no,
                            buffer=int(buf.group(1)) if buf else None,
                        )
                    )

            m = RE_FRAME_FLIP.search(line)
            if m:
                # Some builds emit a one-off "frame: flip N WxH nonblack ..."
                # diagnostic.  It is only a fallback: mixing it with the
                # rsx counter would double-count frames.
                relevant = True
                if t is not None:
                    scan.frame_flips.append(
                        Flip(t=t, counter=int(m.group(1)), worst_ms=None, line_no=line_no)
                    )

            m = RE_SPIKE.search(line)
            if m:
                relevant = True
                if t is not None:
                    detail = "frames=%s" % (m.group(2) if m.group(2) else "?")
                    scan.spikes.append(Event(t, float(m.group(1)), "spike", line_no, detail))

            m = RE_SLOWFRAME.search(line)
            if m:
                relevant = True
                if t is not None:
                    scan.slowframes.append(
                        Event(t, float(m.group(1)), "slowframe", line_no, "present gap")
                    )

            if RE_SUBMIT_ENTER.search(line):
                relevant = True
                if t is not None:
                    scan.submits.append(t)

            if RE_DRAW_ENTERED.search(line):
                relevant = True
                if t is not None:
                    scan.draw_entered.append(t)

            if RE_RENDERER.search(line):
                relevant = True
                if t is not None:
                    scan.renderer_lines.append(t)
                    dm = RE_RENDERER_DRAW_MS.search(line)
                    if dm:
                        scan.draw_ms.append((t, float(dm.group(1))))

            m = RE_DRAWPROF2.search(line)
            if m:
                relevant = True
                if t is not None:
                    scan.drawprof2.append(
                        (t, float(m.group(1)), float(m.group(2)), int(m.group(3)))
                    )

            m = RE_VBLANK_SONDE.search(line)
            if m:
                relevant = True
                if t is not None:
                    scan.vblank_sondes.append(
                        (t, int(m.group(1)), int(m.group(2)), float(m.group(3)))
                    )

            m = RE_FIFO_BUSY.search(line)
            if m:
                relevant = True
                if t is not None:
                    scan.fifo_busy.append((t, float(m.group(1))))

            m = RE_SLOWFRAME_DRAW.search(line)
            if m and t is not None:
                scan.slowframe_draw_ms.append((t, float(m.group(1))))

            m = RE_BUILD_ID.search(line)
            if m:
                scan.build_id = m.group(1)

            if RE_DEVICE_LOST.search(line):
                scan.device_lost += 1

            if RE_VPAD_LY.search(line) and t is not None:
                scan.vpad_ly.append(t)

            m = RE_DRAWS.search(line)
            if m:
                # "draws" appears as a per-frame count in slowframe lines and
                # as a cumulative counter in "wgpu: counters" lines.  Keep them
                # apart: summing a cumulative counter is meaningless.
                relevant = True
                if t is not None:
                    if "slowframe" in line:
                        kind = "per_frame"
                    elif "wgpu: counters" in line:
                        kind = "counter"
                    else:
                        kind = "other"
                    scan.draws_values.append((t, int(m.group(1)), line_no, kind))

            if relevant and t is None:
                scan.untimed_relevant += 1

    if scan.untimed_relevant:
        scan.warnings.append(
            "%d ligne(s) pertinente(s) sans timestamp exploitable ont ete ignorees"
            % scan.untimed_relevant
        )
    if not scan.flips and scan.frame_flips:
        scan.flips = scan.frame_flips
        scan.warnings.append(
            "aucune ligne 'rsx: flip'; repli sur %d ligne(s) 'frame: flip'"
            % len(scan.frame_flips)
        )
    if not scan.flips:
        scan.warnings.append("aucune ligne rsx: flip / frame: flip trouvee")
    return scan


def quantile(values: list[float], q: float) -> Optional[float]:
    """Type-7 (linear interpolation) quantile; None on empty input."""
    if not values:
        return None
    s = sorted(values)
    if len(s) == 1:
        return s[0]
    pos = q * (len(s) - 1)
    lo = int(math.floor(pos))
    hi = min(lo + 1, len(s) - 1)
    frac = pos - lo
    return s[lo] + frac * (s[hi] - s[lo])


def stats(values: list[float]) -> dict:
    """p50/p95/mean/min/max summary, all None-safe."""
    if not values:
        return {
            "n": 0,
            "p50": None,
            "p95": None,
            "mean": None,
            "min": None,
            "max": None,
        }
    return {
        "n": len(values),
        "p50": round(quantile(values, 0.50), 3),
        "p95": round(quantile(values, 0.95), 3),
        "mean": round(sum(values) / len(values), 3),
        "min": round(min(values), 3),
        "max": round(max(values), 3),
    }


def window_key(scan: Scan, start: float, end: float) -> Optional[float]:
    """Start of the walk window: explicit start, else last `ly-` injection.

    The protocol measures from ``t_inj + 5.20 s``; the user-facing --start
    already carries that offset, so here we just need the comparable key:
    the (rounded) requested start.  Falling back on the log's own last
    `vpad file: ly-` line + 5.20 s keeps single-log mode usable when the
    caller forgot --start/--end.
    """
    if start is not None:
        return round(start, 3)
    if scan.vpad_ly:
        return round(max(scan.vpad_ly) + 5.20, 3)
    return None


def resolve_window(
    scan: Scan,
    last: float,
    start: Optional[float],
    end: Optional[float],
    buffer: int = 0,
) -> tuple[float, float, bool]:
    """Return (start, end, explicit)."""
    # Anchor the default window on the last flip: trailing submit/housekeeping
    # lines after the game stops rendering must not eat the measurement.
    annotated = any(f.buffer is not None for f in scan.flips)
    if annotated:
        anchored = [f.t for f in scan.flips if f.buffer in (None, buffer)]
    else:
        anchored = [f.t for f in scan.flips]
    stamps = anchored or scan.metric_timestamps()
    if not stamps:
        raise SystemExit("aucun evenement horodate: impossible de definir une fenetre")

    data_start, data_end = min(stamps), max(stamps)
    if start is not None and end is not None:
        return start, end, True
    if start is not None:
        return start, start + last, True
    if end is not None:
        return end - last, end, True

    # Default: the last `last` seconds of rendering.
    lo = max(data_start, data_end - last)
    return lo, data_end, False


def in_window(t: float, start: float, end: float) -> bool:
    return (t + EPS) >= start and (t - EPS) <= end


def dedupe_events(events: Iterable[Event]) -> list[Event]:
    """Drop events that are the same freeze reported by two log sources.

    A slowframe and a flip summary "worst" describe the same hitch, but the
    summary is printed at the end of its block (up to several seconds later).
    Same duration (+-1 ms or 0.5 %) within 6 s is one event; slowframe wins.
    """
    priority = {"slowframe": 0, "flip_gap": 1, "flip_worst": 2}
    kept: list[Event] = []
    for ev in sorted(events, key=lambda e: (priority.get(e.source, 9), e.t, -e.ms)):
        duplicate = False
        for prev in kept:
            if abs(prev.t - ev.t) <= 6.0 and abs(prev.ms - ev.ms) <= max(
                1.0, 0.005 * max(prev.ms, ev.ms)
            ):
                duplicate = True
                break
        if not duplicate:
            kept.append(ev)
    return sorted(kept, key=lambda e: e.t)


def analyse(scan: Scan, start: float, end: float, buffer: int = 0) -> dict:
    annotated = any(f.buffer is not None for f in scan.flips)
    if annotated:
        flips = [
            f
            for f in scan.flips
            if in_window(f.t, start, end) and f.buffer in (None, buffer)
        ]
    else:
        flips = [f for f in scan.flips if in_window(f.t, start, end)]
    flips.sort(key=lambda f: f.t)

    buffer_note = None
    if annotated and not flips:
        buffer_note = "aucun flip pour le buffer %d dans la fenetre" % buffer

    spikes = [e for e in scan.spikes if in_window(e.t, start, end)]
    slowframes = [e for e in scan.slowframes if in_window(e.t, start, end)]
    submits = [t for t in scan.submits if in_window(t, start, end)]
    draw_entered = [t for t in scan.draw_entered if in_window(t, start, end)]
    renderer_lines = [t for t in scan.renderer_lines if in_window(t, start, end)]
    draw_ms = [ms for t, ms in scan.draw_ms if in_window(t, start, end)]
    draws_values = [v for v in scan.draws_values if in_window(v[0], start, end)]
    # slowframe draw breakdown is windowed by its own timestamp list
    sf_draw_ms = [ms for t, ms in scan.slowframe_draw_ms if in_window(t, start, end)]
    drawprof2_win = [p for p in scan.drawprof2 if in_window(p[0], start, end)]
    vblank_win = [p for p in scan.vblank_sondes if in_window(p[0], start, end)]
    fifo_win = [v for t, v in scan.fifo_busy if in_window(t, start, end)]
    clipped = []
    if not flips:
        clipped.append("aucun flip dans la fenetre")
    if buffer_note:
        clipped.append(buffer_note)
    if not submits:
        clipped.append("aucun submit(frame): enter dans la fenetre")

    # ---- flip counter / rate ------------------------------------------------
    has_counter = any(f.counter is not None for f in flips)
    flip_lines = len(flips)
    flips_count = 0
    counter_resets = 0
    if flip_lines >= 2:
        if has_counter and flips[0].counter is not None:
            prev_c = flips[0].counter
            for f in flips[1:]:
                c = f.counter
                if c is None:
                    flips_count += 1
                    continue
                if c >= prev_c:
                    flips_count += c - prev_c
                else:
                    # Counter restart (new process / buffer id).  Count the
                    # frames since zero, but never a negative delta.
                    counter_resets += 1
                    flips_count += c
                prev_c = c
            mode = "counter"
        else:
            # One line == one frame.  n lines bound n-1 intervals.
            flips_count = flip_lines - 1
            mode = "events"
    elif flip_lines == 1:
        flips_count = 1
        mode = "single"
    else:
        mode = "none"

    # ---- intervals: instantaneous FPS, freezes -----------------------------
    fps_samples: list[float] = []
    flip_gaps: list[Event] = []
    ignored_freeze_intervals = 0
    has_any_counter = any(f.counter is not None for f in flips)

    for a, b in zip(flips, flips[1:]):
        dt = b.t - a.t
        if dt <= 0:
            continue
        if has_any_counter and a.counter is not None and b.counter is not None:
            delta = b.counter - a.counter
            if delta < 0:
                delta = b.counter  # restart
        else:
            delta = 1

        if delta <= 0:
            continue

        spacing = dt / delta
        if spacing > GEL_MS / 1000.0 and (not has_any_counter or delta <= 1):
            # A true gap between two flip lines.  With a cumulative counter an
            # aggregate block can average >500 ms/frame, but the exact hitch is
            # recovered from the line's "worst" field below instead of being
            # invented as a whole-block freeze.
            flip_gaps.append(
                Event(
                    b.t,
                    dt * 1000.0,
                    "flip_gap",
                    b.line_no,
                    "dt=%.3f s, delta=%d" % (dt, delta),
                )
            )

        if spacing > FREEZE_IGNORE_S:
            ignored_freeze_intervals += 1
            continue

        fps_samples.append(delta / dt)

    # Per-frame flip intervals (ms) and derived vblank buckets.  Only
    # single-frame intervals (delta == 1) count as one frame; aggregate
    # counter blocks expand by their average spacing, recorded separately
    # as fps_samples above.  When no per-flip interval exists (pure
    # aggregate log) the block-average spacing is used and flagged.
    flip_intervals_ms: list[float] = []
    interval_source = "per_flip"
    for a, b in zip(flips, flips[1:]):
        dt = b.t - a.t
        if dt <= 0:
            continue
        if has_any_counter and a.counter is not None and b.counter is not None:
            delta = b.counter - a.counter
            if delta < 0:
                delta = b.counter
        else:
            delta = 1
        if delta <= 0:
            continue
        spacing_ms = (dt / delta) * 1000.0
        if spacing_ms > FREEZE_IGNORE_S * 1000.0:
            continue
        if delta == 1:
            flip_intervals_ms.append(spacing_ms)
    if not flip_intervals_ms and fps_samples:
        flip_intervals_ms = [1000.0 / f for f in fps_samples if f > 0]
        interval_source = "block_average"

    VB_MS = 1000.0 / 59.94  # NTSC vblank period the sonde reports against

    def _vb_bucket(interval_ms: float) -> int:
        return max(1, int(round(interval_ms / VB_MS)))

    vb_buckets = [_vb_bucket(v) for v in flip_intervals_ms]
    vb_dist: dict[str, int] = {}
    for b in vb_buckets:
        vb_dist[str(b)] = vb_dist.get(str(b), 0) + 1
    n_intervals = len(flip_intervals_ms)
    pct_2vb = (
        round(100.0 * sum(1 for b in vb_buckets if b == 2) / n_intervals, 2)
        if n_intervals
        else None
    )
    pct_3vb = (
        round(100.0 * sum(1 for b in vb_buckets if b == 3) / n_intervals, 2)
        if n_intervals
        else None
    )
    pct_1vb = (
        round(100.0 * sum(1 for b in vb_buckets if b == 1) / n_intervals, 2)
        if n_intervals
        else None
    )

    # Summary flip lines carry the worst frame of the block.  This recovers
    # 4-second hitches that no adjacent gap can show in aggregate logs.
    for f in flips:
        if f.worst_ms is not None and f.worst_ms > GEL_MS:
            flip_gaps.append(
                Event(f.t, f.worst_ms, "flip_worst", f.line_no, "worst du bloc")
            )

    # ---- freezes and spikes -------------------------------------------------
    slow_gaps = [e for e in slowframes if e.ms > GEL_MS]
    freeze_events = dedupe_events([e for e in slow_gaps] + flip_gaps)

    spike_events = list(spikes)
    spike_events += [
        Event(e.t, e.ms, "slowframe", e.line_no, "present gap > 500 ms")
        for e in slow_gaps
    ]
    spike_events.sort(key=lambda e: (e.t, -e.ms))
    spike_over = [e for e in spike_events if e.ms > GEL_MS]

    # ---- frames / draws -----------------------------------------------------
    per_frame_draws = [v[1] for v in draws_values if v[3] == "per_frame"]
    counter_draws = [v for v in draws_values if v[3] == "counter"]
    generic_draws = [v[1] for v in draws_values if v[3] == "other"]

    draws_sum = sum(per_frame_draws)
    draws_max = max(per_frame_draws, default=None)
    counter_delta = 0
    if counter_draws:
        prev = counter_draws[0][1]
        for _, value, _, _ in counter_draws[1:]:
            counter_delta += value - prev if value >= prev else value
            prev = value
    counter_last = counter_draws[-1][1] if counter_draws else None

    # Effective window is the flip span when flips exist; spike/gel-only logs
    # fall back to all metric events.
    if flips:
        eff_start = flips[0].t
        eff_end = flips[-1].t
    else:
        all_ts = (
            [e.t for e in spikes]
            + [e.t for e in slowframes]
            + submits
            + draw_entered
            + renderer_lines
            + [v[0] for v in draws_values]
        )
        eff_start = max(start, min(all_ts)) if all_ts else start
        eff_end = min(end, max(all_ts)) if all_ts else end
    eff_dur = max(0.0, eff_end - eff_start)

    if flips_count and eff_dur > 0:
        fps_avg = flips_count / eff_dur
    elif fps_samples:
        fps_avg = sum(fps_samples) / len(fps_samples)
    else:
        fps_avg = None

    fps = {
        "avg": round(fps_avg, 3) if fps_avg is not None else None,
        "min": round(min(fps_samples), 3) if fps_samples else None,
        "max": round(max(fps_samples), 3) if fps_samples else None,
        # time-weighted mean of per-interval fps (each interval weighted by
        # its duration) — differs from the plain sample mean when intervals
        # vary; falls back to the counter rate on aggregate-only logs.
        "time_weighted": round(
            fps_avg, 3
        )
        if fps_avg is not None
        else None,
        "flips": flips_count,
        "flip_lines": flip_lines,
        "samples": len(fps_samples),
        "mode": mode,
        "counter_resets": counter_resets,
        "ignored_freeze_intervals": ignored_freeze_intervals,
    }

    result = {
        "log": None,  # filled by caller
        "window": {
            "requested_start_s": round(start, 6),
            "requested_end_s": round(end, 6),
            "start_s": round(eff_start, 6),
            "end_s": round(eff_end, 6),
            "duration_s": round(eff_dur, 3),
            "requested_duration_s": round(max(0.0, end - start), 3),
        },
        "fps": fps,
        "buffer": buffer,
        "spikes": {
            "count": len(spike_over),
            "all_count": len(spike_events),
            "max_ms": round(max((e.ms for e in spike_events), default=0.0), 3)
            if spike_events
            else None,
            "over_500_count": len(spike_over),
            "events": [e.as_dict() for e in spike_over],
        },
        "freezes": {
            "count": len(freeze_events),
            "max_ms": round(max((e.ms for e in freeze_events), default=0.0), 3)
            if freeze_events
            else None,
            "total_ms": round(sum(e.ms for e in freeze_events), 3),
            "events": [e.as_dict() for e in freeze_events],
        },
        "frames": {
            "submit_enter": len(submits),
        },
        "draw_detail": {
            "renderer_ms": stats(draw_ms),
            "slowframe_ms": stats(sf_draw_ms),
            # combined population: prefer renderer lines, slowframe as filler
            "combined_ms": stats(draw_ms + sf_draw_ms),
            "drawprof2": {
                "n": len(drawprof2_win),
                "before_us_median": round(
                    quantile([p[1] for p in drawprof2_win], 0.5), 3
                )
                if drawprof2_win
                else None,
                "mirror_us_median": round(
                    quantile([p[2] for p in drawprof2_win], 0.5), 3
                )
                if drawprof2_win
                else None,
                "before_us_p50": round(
                    quantile([p[1] for p in drawprof2_win], 0.5), 3
                )
                if drawprof2_win
                else None,
                "mirror_us_p50": round(
                    quantile([p[2] for p in drawprof2_win], 0.5), 3
                )
                if drawprof2_win
                else None,
                "before_us": stats([p[1] for p in drawprof2_win]),
                "mirror_us": stats([p[2] for p in drawprof2_win]),
            },
        },
        "vblanks": {
            "sonde_n": len(vblank_win),
            "sonde_vblanks_per_flip_median": round(
                quantile([p[3] for p in vblank_win], 0.5), 3
            )
            if vblank_win
            else None,
            "sonde_vblanks_per_flip": stats([p[3] for p in vblank_win]),
            "flip_intervals_ms": stats(flip_intervals_ms),
            "flip_interval_p50_ms": round(quantile(flip_intervals_ms, 0.50), 3)
            if flip_intervals_ms
            else None,
            "flip_interval_p95_ms": round(quantile(flip_intervals_ms, 0.95), 3)
            if flip_intervals_ms
            else None,
            "interval_source": interval_source,
            "distribution": vb_dist,
            "intervals_n": n_intervals,
            "pct_1vb": pct_1vb,
            "pct_2vb": pct_2vb,
            "pct_3vb": pct_3vb,
            "vb_ms": round(VB_MS, 4),
        },
        "fifo": {
            "busy_pct": stats(fifo_win),
        },
        "build_id": scan.build_id,
        "device_lost": scan.device_lost,
        "walk_window": {
            "key_start_s": window_key(scan, start, end),
            "vpad_ly_last_s": round(max(scan.vpad_ly), 3) if scan.vpad_ly else None,
            "vpad_ly_n": len([t for t in scan.vpad_ly if in_window(t, start, end)]),
        },
        "draws": {
            "renderer_lines": len(renderer_lines),
            "draw_entered": len(draw_entered),
            "per_frame_sum": draws_sum,
            "per_frame_max": draws_max,
            "per_frame_avg": round(draws_sum / len(per_frame_draws), 3)
            if per_frame_draws
            else None,
            "per_frame_samples": len(per_frame_draws),
            "counter_delta": counter_delta,
            "counter_last": counter_last,
            "counter_samples": len(counter_draws),
            "other_sum": sum(generic_draws),
            "other_samples": len(generic_draws),
            "draw_ms_avg": round(sum(draw_ms) / len(draw_ms), 3) if draw_ms else None,
            "draw_ms_max": round(max(draw_ms), 3) if draw_ms else None,
        },
        "warnings": list(scan.warnings) + clipped,
    }
    return result


def fmt(value, digits=1) -> str:
    if value is None:
        return "—"
    if isinstance(value, float):
        return ("%%.%df" % digits) % value
    return str(value)


def markdown(result: dict) -> str:
    w = result["window"]
    fps = result["fps"]
    sp = result["spikes"]
    fz = result["freezes"]
    dr = result["draws"]
    lines = []
    lines.append("## Mesures console GTA — `%s`" % result.get("log", "?"))
    lines.append("")
    lines.append(
        "Fenêtre analysée : **%.3f → %.3f s** (%.3f s) — demandée : %.3f → %.3f s."
        % (
            w["start_s"],
            w["end_s"],
            w["duration_s"],
            w["requested_start_s"],
            w["requested_end_s"],
        )
    )
    lines.append("")
    lines.append("| Métrique | Valeur |")
    lines.append("|---|---:|")
    lines.append("| FPS moyen | %s |" % fmt(fps["avg"], 2))
    lines.append(
        "| FPS min / max | %s / %s |" % (fmt(fps["min"], 2), fmt(fps["max"], 2))
    )
    lines.append(
        "| Flips (lignes / frames) | %s / %s |"
        % (fmt(fps["flip_lines"]), fmt(fps["flips"]))
    )
    lines.append(
        "| SPIKE > 500 ms (n / max) | %s / %s ms |"
        % (fmt(sp["count"]), fmt(sp["max_ms"], 1))
    )
    lines.append(
        "| Gels > 500 ms (n / max / somme) | %s / %s ms / %s ms |"
        % (fmt(fz["count"]), fmt(fz["max_ms"], 1), fmt(fz["total_ms"], 1))
    )
    lines.append("| Frames (`submit enter`) | %s |" % fmt(result["frames"]["submit_enter"]))
    lines.append(
        "| Draws par frame (somme / max / n) | %s / %s / %s |"
        % (fmt(dr["per_frame_sum"]), fmt(dr["per_frame_max"]), fmt(dr["per_frame_samples"]))
    )
    lines.append(
        "| Draws cumulés (delta / dernier) | %s / %s |"
        % (fmt(dr["counter_delta"]), fmt(dr["counter_last"]))
    )
    lines.append(
        "| `rsx: renderer` (n / draw moy / max) | %s / %s / %s ms |"
        % (
            fmt(dr["renderer_lines"]),
            fmt(dr["draw_ms_avg"], 2),
            fmt(dr["draw_ms_max"], 2),
        )
    )
    lines.append("| `draw entered` | %s |" % fmt(dr["draw_entered"]))
    det = result.get("draw_detail", {})
    vb = result.get("vblanks", {})
    prof = det.get("drawprof2", {})
    if det.get("renderer_ms", {}).get("n"):
        r = det["renderer_ms"]
        lines.append(
            "| draw renderer (n/p50/p95/moy) | %s / %s / %s / %s ms |"
            % (fmt(r["n"]), fmt(r["p50"], 2), fmt(r["p95"], 2), fmt(r["mean"], 2))
        )
    if prof.get("n"):
        lines.append(
            "| drawprof2 before/mirror (µs/draw, médiane) | %s / %s (n=%s) |"
            % (
                fmt(prof.get("before_us_median"), 1),
                fmt(prof.get("mirror_us_median"), 1),
                fmt(prof.get("n")),
            )
        )
    if vb.get("sonde_n"):
        s = vb["sonde_vblanks_per_flip"]
        lines.append(
            "| vblanks/flip sonde (n/médiane/p95) | %s / %s / %s |"
            % (fmt(s["n"]), fmt(s["p50"], 2), fmt(s["p95"], 2))
        )
    if vb.get("intervals_n"):
        lines.append(
            "| intervalles flip (p50/p95 ms) | %s / %s ms (n=%s) |"
            % (
                fmt(vb.get("flip_interval_p50_ms"), 2),
                fmt(vb.get("flip_interval_p95_ms"), 2),
                fmt(vb.get("intervals_n")),
            )
        )
        lines.append(
            "| %% trames 1/2/3 vblanks | %s / %s / %s %% |"
            % (
                fmt(vb.get("pct_1vb"), 1),
                fmt(vb.get("pct_2vb"), 1),
                fmt(vb.get("pct_3vb"), 1),
            )
        )
    if result.get("device_lost"):
        lines.append("| DEVICE LOST | %s |" % fmt(result["device_lost"]))
    lines.append("")

    if fz["events"]:
        lines.append("### Gels > 500 ms")
        lines.append("")
        lines.append("| t (s) | durée (ms) | source |")
        lines.append("|---:|---:|---|")
        for ev in fz["events"]:
            lines.append(
                "| %.3f | %.1f | %s |" % (ev["t_s"], ev["duration_ms"], ev["source"])
            )
        lines.append("")

    if sp["events"]:
        lines.append("### SPIKE > 500 ms")
        lines.append("")
        lines.append("| t (s) | durée (ms) | source |")
        lines.append("|---:|---:|---|")
        for ev in sp["events"]:
            lines.append(
                "| %.3f | %.1f | %s |" % (ev["t_s"], ev["duration_ms"], ev["source"])
            )
        lines.append("")

    if result["warnings"]:
        lines.append("### Avertissements")
        lines.append("")
        for warning in result["warnings"]:
            lines.append("- %s" % warning)
        lines.append("")

    return "\n".join(lines).rstrip() + "\n"


def bootstrap_ci(
    a: list[float], b: list[float], fn, n_iter: int = 2000, seed: int = 42
) -> Optional[tuple[float, float]]:
    """95 % CI of ``fn(B) - fn(A)`` by independent resampling (percentile).

    Returns None when either sample is too small (< 5) to mean anything.
    """
    if len(a) < 5 or len(b) < 5:
        return None
    rng = random.Random(seed)
    diffs: list[float] = []
    na, nb = len(a), len(b)
    point = None
    try:
        point = float(fn(b)) - float(fn(a))
    except Exception:
        return None
    for _ in range(n_iter):
        sa = [a[rng.randrange(na)] for _ in range(na)]
        sb = [b[rng.randrange(nb)] for _ in range(nb)]
        try:
            diffs.append(float(fn(sb)) - float(fn(sa)))
        except Exception:
            continue
    if not diffs:
        return None
    lo = quantile(diffs, 0.025)
    hi = quantile(diffs, 0.975)
    if lo is None or hi is None:
        return None
    return (round(lo, 4), round(hi, 4))


def compare_results(a: dict, b: dict) -> dict:
    """Paired A/B comparison per XBOX-BINDLAYOUT-PROTOCOL §5.

    Deltas are B - A.  Criterion: adopted iff fps gain >= +2 % stable OR
    draw drops >= 0.5 ms, with 0 crash / DEVICE LOST and build-ids distinct.
    Comparability warnings: draws/flip mismatch > 10 %, duration mismatch
    > 20 %, missing vpad walk marker, equal build-ids, world/draws sanity.
    """
    warnings: list[str] = []

    def _g(res: dict, *keys):
        cur = res
        for k in keys:
            if not isinstance(cur, dict) or k not in cur:
                return None
            cur = cur[k]
        return cur

    fps_a = _g(a, "fps", "avg")
    fps_b = _g(b, "fps", "avg")
    draw_a = _g(a, "draw_detail", "renderer_ms", "p50")
    draw_b = _g(b, "draw_detail", "renderer_ms", "p50")
    if draw_a is None:
        draw_a = _g(a, "draws", "draw_ms_avg")
    if draw_b is None:
        draw_b = _g(b, "draws", "draw_ms_avg")
    mirror_a = _g(a, "draw_detail", "drawprof2", "mirror_us_median")
    mirror_b = _g(b, "draw_detail", "drawprof2", "mirror_us_median")
    before_a = _g(a, "draw_detail", "drawprof2", "before_us_median")
    before_b = _g(b, "draw_detail", "drawprof2", "before_us_median")
    vb_a = _g(a, "vblanks", "sonde_vblanks_per_flip_median")
    vb_b = _g(b, "vblanks", "sonde_vblanks_per_flip_median")
    if vb_a is None:
        vb_a = _g(a, "vblanks", "sonde_vblanks_per_flip", "p50")
    if vb_b is None:
        vb_b = _g(b, "vblanks", "sonde_vblanks_per_flip", "p50")

    def _delta(x, y):
        if x is None or y is None:
            return None
        return round(float(y) - float(x), 4)

    def _pct(x, y):
        if x is None or y is None or not float(x):
            return None
        return round(100.0 * (float(y) - float(x)) / float(x), 3)

    d_fps = _delta(fps_a, fps_b)
    d_fps_pct = _pct(fps_a, fps_b)
    d_draw = _delta(draw_a, draw_b)
    d_mirror = _delta(mirror_a, mirror_b)
    d_before = _delta(before_a, before_b)
    d_vb = _delta(vb_a, vb_b)

    # comparability -------------------------------------------------------
    dur_a = _g(a, "window", "duration_s")
    dur_b = _g(b, "window", "duration_s")
    if dur_a and dur_b and min(dur_a, dur_b) > 0:
        drift = abs(float(dur_a) - float(dur_b)) / min(float(dur_a), float(dur_b))
        if drift > 0.20:
            warnings.append(
                "durations effective divergentes >20 %% (A=%.2f s, B=%.2f s)"
                % (float(dur_a), float(dur_b))
            )
    draws_a = _g(a, "draws", "per_frame_avg")
    draws_b = _g(b, "draws", "per_frame_avg")
    flips_a = _g(a, "fps", "flips")
    flips_b = _g(b, "fps", "flips")
    for label, res in (("A", a), ("B", b)):
        if not _g(res, "walk_window", "vpad_ly_last_s"):
            warnings.append(
                "%s: aucune ligne 'vpad file: ly-' (fenetre de marche non prouvee)"
                % label
            )
    if draws_a and draws_b and float(draws_a) > 0:
        ratio = float(draws_b) / float(draws_a)
        if abs(ratio - 1.0) > 0.10:
            warnings.append(
                "draws/frame divergent >10 %% (A=%s, B=%s) — monde/trajet differents ?"
                % (draws_a, draws_b)
            )
    if flips_a and flips_b and dur_a and dur_b:
        # gross sanity: flips must be consistent with fps × duration
        pass
    bid_a, bid_b = a.get("build_id"), b.get("build_id")
    if bid_a and bid_b and bid_a == bid_b:
        warnings.append(
            "build-id identiques (%s) — A/B invalide, meme binaire des deux cotes"
            % bid_a
        )
    if not bid_a or not bid_b:
        warnings.append("build-id absent d'un cote — A/B a confirmer manuellement")
    lost = (a.get("device_lost") or 0) + (b.get("device_lost") or 0)
    if lost:
        warnings.append("DEVICE LOST detecte (%d occurrences) — rejet per protocole §5" % lost)

    # bootstrap CIs on per-window samples when available internally -------
    boot: dict[str, Optional[list]] = {}

    def _samples(res: dict, kind: str) -> list[float]:
        raw = res.get("_samples", {})
        return [float(v) for v in raw.get(kind, [])] if isinstance(raw, dict) else []

    for name, kind, fn in (
        ("draw_median", "draw_ms", lambda v: quantile(v, 0.5)),
        ("mirror_median", "mirror_us", lambda v: quantile(v, 0.5)),
        ("before_median", "before_us", lambda v: quantile(v, 0.5)),
        ("vblanks_median", "vblanks", lambda v: quantile(v, 0.5)),
    ):
        sa, sb = _samples(a, kind), _samples(b, kind)
        ci = bootstrap_ci(sa, sb, fn) if sa and sb else None
        boot[name] = list(ci) if ci else None

    same_world = not any(
        "draws/frame" in w or "durations" in w for w in warnings
    )

    # verdict -------------------------------------------------------------
    fps_gain_ok = d_fps_pct is not None and d_fps_pct >= 2.0
    draw_gain_ok = d_draw is not None and d_draw <= -0.5
    fps_degraded = d_fps_pct is not None and d_fps_pct <= -2.0
    draw_degraded = d_draw is not None and d_draw >= 0.5

    if lost:
        verdict = "rejete"
        reasons = ["crash / DEVICE LOST (%d)" % lost]
    elif bid_a and bid_b and bid_a == bid_b:
        verdict = "invalide"
        reasons = ["build-ids identiques (%s)" % bid_a]
    elif fps_gain_ok or draw_gain_ok:
        verdict = "adopte"
        reasons = []
        if fps_gain_ok:
            reasons.append("fps %+0.2f %% (>= +2 %%)" % d_fps_pct)
        if draw_gain_ok:
            reasons.append("draw %+.2f ms (<= -0,5 ms)" % d_draw)
    elif fps_degraded or draw_degraded:
        verdict = "rejete"
        reasons = ["degradation fps %+.2f %%, draw %+.2f ms" % (d_fps_pct or 0.0, d_draw or 0.0)]
    elif d_fps_pct is not None and d_draw is not None:
        verdict = "neutre"
        reasons = [
            "ecart sous les seuils (fps %+.2f %%, draw %+.2f ms)" % (d_fps_pct, d_draw)
        ]
    else:
        verdict = "indetermine"
        reasons = ["metriques manquantes (fps/draw) — pas de verdict"]
    if not same_world:
        reasons.append("fenetres non comparables — verdict a relire avec prudence")

    return {
        "verdict": verdict,
        "reasons": reasons,
        "comparable": same_world,
        "warnings": warnings,
        "delta": {
            "fps": d_fps,
            "fps_pct": d_fps_pct,
            "draw_median_ms": d_draw,
            "mirror_us_median": d_mirror,
            "before_us_median": d_before,
            "vblanks_per_flip": d_vb,
        },
        "a": {
            "fps": fps_a,
            "draw_median_ms": draw_a,
            "mirror_us_median": mirror_a,
            "before_us_median": before_a,
            "vblanks_per_flip": vb_a,
            "build_id": bid_a,
            "duration_s": dur_a,
            "draws_per_frame_avg": draws_a,
            "flips": flips_a,
        },
        "b": {
            "fps": fps_b,
            "draw_median_ms": draw_b,
            "mirror_us_median": mirror_b,
            "before_us_median": before_b,
            "vblanks_per_flip": vb_b,
            "build_id": bid_b,
            "duration_s": dur_b,
            "draws_per_frame_avg": draws_b,
            "flips": flips_b,
        },
        "bootstrap95": boot,
    }


def paired_markdown(comp: dict, a_log: str, b_log: str) -> str:
    d = comp["delta"]
    aa, bb = comp["a"], comp["b"]

    def _f(v, nd=2):
        return "—" if v is None else ("%%.%df" % nd) % float(v)

    def _s(v):
        return "—" if v is None else str(v)

    lines = []
    lines.append("## A/B apparié — A=`%s` B=`%s`" % (a_log, b_log))
    lines.append("")
    lines.append("**Verdict : %s** (%s)" % (comp["verdict"], "; ".join(comp["reasons"])))
    lines.append("")
    lines.append("| Métrique | A | B | Δ (B−A) |")
    lines.append("|---|---:|---:|---:|")
    lines.append(
        "| fps | %s | %s | %s (%s %%) |"
        % (_f(aa["fps"]), _f(bb["fps"]), _f(d["fps"]), _f(d["fps_pct"], 2))
    )
    lines.append(
        "| draw médian (ms) | %s | %s | %s |"
        % (_f(aa["draw_median_ms"]), _f(bb["draw_median_ms"]), _f(d["draw_median_ms"]))
    )
    lines.append(
        "| mirror médian (µs/draw) | %s | %s | %s |"
        % (
            _f(aa["mirror_us_median"], 1),
            _f(bb["mirror_us_median"], 1),
            _f(d["mirror_us_median"], 1),
        )
    )
    lines.append(
        "| before mirror (µs/draw) | %s | %s | %s |"
        % (
            _f(aa["before_us_median"], 1),
            _f(bb["before_us_median"], 1),
            _f(d["before_us_median"], 1),
        )
    )
    lines.append(
        "| vblanks/flip (sonde) | %s | %s | %s |"
        % (
            _f(aa["vblanks_per_flip"]),
            _f(bb["vblanks_per_flip"]),
            _f(d["vblanks_per_flip"]),
        )
    )
    lines.append(
        "| build-id | %s | %s | |" % (_s(aa["build_id"]), _s(bb["build_id"]))
    )
    lines.append(
        "| durée effective (s) | %s | %s | |"
        % (_f(aa["duration_s"], 1), _f(bb["duration_s"], 1))
    )
    lines.append("")
    boot = comp.get("bootstrap95", {})
    rows = [(k, v) for k, v in boot.items() if v]
    if rows:
        lines.append("### IC bootstrap 95 % (Δ B−A)")
        lines.append("")
        lines.append("| Métrique | IC95 |")
        lines.append("|---|---|")
        for k, v in rows:
            lines.append("| %s | [%s, %s] |" % (k, _f(v[0], 3), _f(v[1], 3)))
        lines.append("")
    if comp["warnings"]:
        lines.append("### Avertissements de comparabilité")
        lines.append("")
        for w in comp["warnings"]:
            lines.append("- %s" % w)
        lines.append("")
    return "\n".join(lines).rstrip() + "\n"


def main(argv: Optional[list[str]] = None) -> int:
    ap = argparse.ArgumentParser(
        description="Mesures FPS / spikes / gels / draws d'un ps3base.log (lecture seule)."
    )
    ap.add_argument(
        "log",
        nargs="?",
        help="chemin du ps3base.log (mode single) — omis en mode --paired",
    )
    ap.add_argument(
        "--paired",
        nargs=2,
        metavar=("A.log", "B.log"),
        help="comparaison appariee A (reference) vs B (candidat)",
    )
    ap.add_argument(
        "--window-seconds",
        type=float,
        default=None,
        metavar="S",
        help="duree commune des fenetres appariees (defaut: --last)",
    )
    ap.add_argument(
        "--last",
        "--window",
        dest="last",
        type=float,
        default=60.0,
        metavar="SECONDES",
        help="fenêtre des N dernières secondes (défaut : 60)",
    )
    ap.add_argument("--start", type=float, metavar="T", help="début explicite (s)")
    ap.add_argument("--end", type=float, metavar="T", help="fin explicite (s)")
    ap.add_argument(
        "--buffer",
        type=int,
        default=0,
        metavar="N",
        help="buffer de flip à mesurer (défaut : 0)",
    )
    ap.add_argument("--json", action="store_true", help="sortie JSON seule")
    ap.add_argument("--markdown", "--md", action="store_true", help="sortie Markdown seule")
    ap.add_argument("--out", metavar="FICHIER", help="écrit aussi le JSON dans ce fichier")
    args = ap.parse_args(argv)

    if args.start is not None and args.end is not None and args.end <= args.start:
        ap.error("--end doit être supérieur à --start")
    if args.last <= 0:
        ap.error("--last/--window doit être strictement positif")

    if args.paired:
        a_log, b_log = args.paired
        scan_a = scan_log(a_log)
        scan_b = scan_log(b_log)
        dur = args.window_seconds or args.last
        if dur <= 0:
            ap.error("--window-seconds doit être strictement positif")
        sa, ea, _ = resolve_window(scan_a, dur, args.start, args.end, args.buffer)
        sb, eb, _ = resolve_window(scan_b, dur, args.start, args.end, args.buffer)
        ra = analyse(scan_a, sa, ea, args.buffer)
        rb = analyse(scan_b, sb, eb, args.buffer)
        ra["log"] = a_log
        rb["log"] = b_log
        # raw samples for bootstrap (not part of the public JSON schema)
        for res, scan, s0, e0 in ((ra, scan_a, sa, ea), (rb, scan_b, sb, eb)):
            res["_samples"] = {
                "draw_ms": [
                    ms for t, ms in scan.draw_ms if in_window(t, s0, e0)
                ],
                "mirror_us": [
                    p[2] for p in scan.drawprof2 if in_window(p[0], s0, e0)
                ],
                "before_us": [
                    p[1] for p in scan.drawprof2 if in_window(p[0], s0, e0)
                ],
                "vblanks": [
                    p[3] for p in scan.vblank_sondes if in_window(p[0], s0, e0)
                ],
            }
        comp = compare_results(ra, rb)
        ra.pop("_samples", None)
        rb.pop("_samples", None)
        comp["a_log"] = a_log
        comp["b_log"] = b_log
        comp["window_seconds"] = dur
        comp["generated_at"] = _dt.datetime.now(_dt.timezone.utc).isoformat()
        payload = json.dumps(comp, ensure_ascii=False, indent=2)
        md = paired_markdown(comp, a_log, b_log)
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

    scan = scan_log(args.log)
    start, end, explicit = resolve_window(scan, args.last, args.start, args.end, args.buffer)
    result = analyse(scan, start, end, args.buffer)
    result["log"] = args.log
    result["generated_at"] = _dt.datetime.now(_dt.timezone.utc).isoformat()
    result["window"]["explicit"] = explicit
    result["_samples"] = {
        "draw_ms": [ms for t, ms in scan.draw_ms if in_window(t, start, end)],
        "mirror_us": [
            p[2] for p in scan.drawprof2 if in_window(p[0], start, end)
        ],
        "before_us": [
            p[1] for p in scan.drawprof2 if in_window(p[0], start, end)
        ],
        "vblanks": [
            p[3] for p in scan.vblank_sondes if in_window(p[0], start, end)
        ],
    }

    result.pop("_samples", None)
    if args.out:
        with open(args.out, "w", encoding="utf-8") as fh:
            json.dump(result, fh, ensure_ascii=False, indent=2)
            fh.write("\n")

    md = markdown(result)
    payload = json.dumps(result, ensure_ascii=False, indent=2)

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


if __name__ == "__main__":
    sys.exit(main())
