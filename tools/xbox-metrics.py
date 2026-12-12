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
    draws_values: list[tuple[float, int, int, str]] = field(default_factory=list)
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


def main(argv: Optional[list[str]] = None) -> int:
    ap = argparse.ArgumentParser(
        description="Mesures FPS / spikes / gels / draws d'un ps3base.log (lecture seule)."
    )
    ap.add_argument("log", help="chemin du ps3base.log")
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

    scan = scan_log(args.log)
    start, end, explicit = resolve_window(scan, args.last, args.start, args.end, args.buffer)
    result = analyse(scan, start, end, args.buffer)
    result["log"] = args.log
    result["generated_at"] = _dt.datetime.now(_dt.timezone.utc).isoformat()
    result["window"]["explicit"] = explicit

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
