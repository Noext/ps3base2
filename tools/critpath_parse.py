#!/usr/bin/env python3
"""Read a GOWA_CRITPATH recording and report PPU waits and SPU jobs.

Format (little endian), as written by runtime/src/critpath.cpp at 76ae9448:

    magic[8]           "CPATH3\\0\\0"
    double             tsc_hz (cycles per second, from calibrate())
    record*
        uint32 tag, uint32 thread_id
        tag 1: char name[40]                  -> 48 bytes total
        tag 2: uint32 count, Ev[count]        -> 12 + 48*count bytes

    Ev = uint64 t0, t1; uint32 a, b, c, d, e;
         uint8 type, kind, depth, pad; uint64 f;          (48 bytes)

The writer appends a record every 20 ms and fflush()es every 5 s, so a file
copied while the game is still running can end in the middle of a record.  The
parser keeps every complete event and reports the truncated tail on stderr.

Interpretation used here, from the same source:
  EV_FRAME (1)   main-thread frame marker, t0 = timestamp, a = frame number
  EV_WAIT  (2)   a PPU wait; t0/t1 cycles, kind = wait site, d = guest LR,
                 depth = nesting (0 = top level, the only one counted)
  EV_JOB   (5)   an SPU job; t0/t1 cycles, a = module/source address
  EV_FLIP  (7)   frame flip, used as a frame marker only if EV_FRAME is absent

Cycles are converted with the tsc_hz in the header.  "Share of frame" is the
summed interval between the first and last frame marker; SPU jobs can exceed
100 % because several SPUs run at once (printed as SPU-equivalents).
"""

import argparse
import collections
import json
import math
import os
import statistics
import struct
import sys
import tempfile

EV = struct.Struct("<QQIIIIIBBBBQ")
EV_SIZE = EV.size
assert EV_SIZE == 48

EV_FRAME, EV_WAIT, EV_SYSCALL, EV_JOB, EV_STORE, EV_FLIP, EV_KICK, EV_PUSH = 1, 2, 3, 5, 6, 7, 8, 9

KIND_NAMES = {
    0: "none", 1: "frame", 2: "counter", 3: "batch-finish", 4: "batch-add",
    5: "batch-kick", 6: "wws-list", 7: "edge-prev", 8: "graph-spin",
    9: "graph", 10: "rsx", 11: "wws-push", 12: "edge-guard",
    13: "k13", 14: "k14", 15: "k15",
}


def kind_name(k):
    return KIND_NAMES.get(k, "k%d" % k)


class Recording:
    def __init__(self, path):
        self.path = path
        self.names = {}
        self.events = collections.defaultdict(list)
        self.version = 0
        self.hz = 0.0
        self.truncated = False
        self.tail = 0
        with open(path, "rb") as f:
            blob = f.read()
        n = len(blob)
        if n < 16 or blob[:5] != b"CPATH" or blob[5:6] not in (b"1", b"2", b"3"):
            raise SystemExit("%s: not a CPATH1/2/3 recording" % path)
        self.version = int(blob[5:6])
        self.hz = struct.unpack_from("<d", blob, 8)[0]
        if not math.isfinite(self.hz) or self.hz <= 0:
            raise SystemExit("%s: invalid tsc_hz %r" % (path, self.hz))
        pos = 16
        while pos + 8 <= n:
            tag, rid = struct.unpack_from("<II", blob, pos)
            if tag == 1:
                if pos + 48 > n:
                    self.truncated = True
                    self.tail = n - pos
                    break
                raw = blob[pos + 8:pos + 48].split(b"\0", 1)[0]
                self.names[rid] = raw.decode("utf-8", "replace")
                pos += 48
            elif tag == 2:
                if pos + 12 > n:
                    self.truncated = True
                    self.tail = n - pos
                    break
                count = struct.unpack_from("<I", blob, pos + 8)[0]
                avail = (n - pos - 12) // EV_SIZE
                if count > avail:
                    self.truncated = True
                    count = avail
                    self.tail = n - (pos + 12 + count * EV_SIZE)
                if count:
                    start = pos + 12
                    end = start + count * EV_SIZE
                    self.events[rid].extend(EV.iter_unpack(blob[start:end]))
                pos += 12 + count * EV_SIZE
                if self.truncated:
                    break
            else:
                self.truncated = True
                self.tail = n - pos
                break

    def ms(self, cycles):
        return cycles * 1000.0 / self.hz

    def name(self, rid):
        return self.names.get(rid) or "rid%d" % rid

    def job_threads(self):
        return {rid for rid, evs in self.events.items() if any(e[7] == EV_JOB for e in evs)}

    def main_thread(self):
        frame_counts = collections.Counter()
        for rid, evs in self.events.items():
            frame_counts[rid] += sum(1 for e in evs if e[7] in (EV_FRAME, EV_FLIP))
        for rid, nm in self.names.items():
            if nm == "main_thread":
                return rid
        if frame_counts:
            return frame_counts.most_common(1)[0][0]
        non_job = [(len(evs), rid) for rid, evs in self.events.items() if rid not in self.job_threads()]
        return max(non_job)[1] if non_job else 0

    def frames(self, rid):
        markers = [e[0] for e in self.events.get(rid, ()) if e[7] in (EV_FRAME, EV_FLIP)]
        return sorted(set(markers))


def clipped(t0, t1, lo, hi):
    a, b = max(t0, lo), min(t1, hi)
    return b - a if b > a else 0


def analyse(rec, top):
    main = rec.main_thread()
    spu_rids = rec.job_threads()
    frames = rec.frames(main)
    total_events = sum(len(v) for v in rec.events.values())
    if len(frames) >= 2:
        lo, hi = frames[0], frames[-1]
        nframes = len(frames) - 1
    elif frames:
        lo = min(e[0] for v in rec.events.values() for e in v)
        hi = max(e[1] for v in rec.events.values() for e in v if e[1]) or lo + 1
        nframes = 1
    else:
        stamps = [(e[0], e[1]) for v in rec.events.values() for e in v]
        lo = min((a for a, _ in stamps), default=0)
        hi = max((b for _, b in stamps if b), default=lo + 1) or lo + 1
        nframes = 1
    span = hi - lo
    if span <= 0:
        span = 1
    frame_ms = rec.ms(span)
    avg_frame_ms = frame_ms / nframes

    # Top-level PPU waits, clipped to the frame window so the share is honest.
    sites = collections.defaultdict(lambda: [0, 0, set()])
    main_wait = 0
    ppu_wait = 0
    nwaits = 0
    for rid, evs in rec.events.items():
        if rid in spu_rids:
            continue
        for e in evs:
            t0, t1, a, b, c, d, _, etype, kind, depth, _, _ = e
            if etype != EV_WAIT or depth != 0 or t1 <= t0:
                continue
            dur = clipped(t0, t1, lo, hi)
            if not dur:
                continue
            lr = d
            key = (kind, lr)
            rec_site = sites[key]
            rec_site[0] += 1
            rec_site[1] += dur
            rec_site[2].add(rid)
            ppu_wait += dur
            nwaits += 1
            if rid == main:
                main_wait += dur

    site_rows = []
    for (kind, lr), (count, dur, rids) in sites.items():
        site_rows.append({
            "site": "%s@%08x" % (kind_name(kind), lr),
            "kind": kind_name(kind),
            "lr": "0x%08x" % lr,
            "threads": ", ".join(sorted(rec.name(r) for r in rids)),
            "count": count,
            "total_ms": rec.ms(dur),
            "per_frame_ms": rec.ms(dur) / nframes,
            "share": 100.0 * dur / span,
        })
    site_rows.sort(key=lambda r: -r["total_ms"])

    # SPU jobs: all of them for count/total/median, clipped for the frame share.
    jobs = []
    for rid in spu_rids:
        for e in rec.events.get(rid, ()):
            if e[7] == EV_JOB:
                jobs.append(e)
    walls = [max(0, e[1] - e[0]) for e in jobs]
    in_frame = [clipped(e[0], e[1], lo, hi) for e in jobs]
    job_total = sum(walls)
    job_in_frame = sum(in_frame)
    modules = collections.defaultdict(lambda: [0, 0])
    for e, w in zip(jobs, in_frame):
        mod = modules[e[2]]
        mod[0] += 1
        mod[1] += w
    module_rows = [
        {"module": "0x%08x" % m, "count": c, "in_frame_ms": rec.ms(w)}
        for m, (c, w) in sorted(modules.items(), key=lambda kv: -kv[1][1])
    ]

    return {
        "main": main,
        "spu_rids": sorted(spu_rids),
        "frames": {
            "markers": len(frames),
            "count": nframes,
            "span_ms": frame_ms,
            "avg_ms": avg_frame_ms,
            "fps": nframes * 1000.0 / frame_ms if frame_ms else 0.0,
        },
        "ppu_wait": {
            "count": nwaits,
            "total_ms": rec.ms(ppu_wait),
            "per_frame_ms": rec.ms(ppu_wait) / nframes,
            "share": 100.0 * ppu_wait / span,
            "sites": site_rows[:top],
        },
        "main_wait": {
            "total_ms": rec.ms(main_wait),
            "share": 100.0 * main_wait / span,
        },
        "spu_jobs": {
            "count": len(jobs),
            "total_ms": rec.ms(job_total),
            "mean_ms": rec.ms(job_total) / len(jobs) if jobs else 0.0,
            "median_ms": rec.ms(statistics.median(walls)) if walls else 0.0,
            "min_ms": rec.ms(min(walls)) if walls else 0.0,
            "max_ms": rec.ms(max(walls)) if walls else 0.0,
            "in_frame_count": sum(1 for w in in_frame if w),
            "in_frame_ms": rec.ms(job_in_frame),
            "share": 100.0 * job_in_frame / span,
            "spu_equiv": job_in_frame / span,
            "modules": module_rows[:8],
        },
        "threads": {str(rid): rec.name(rid) for rid in sorted(rec.events)},
        "total_events": total_events,
    }


def render(rec, res):
    f = res["frames"]
    w = res["ppu_wait"]
    j = res["spu_jobs"]
    out = []
    out.append("file      %s" % rec.path)
    out.append("format    CPATH%d, tsc %.6f GHz, %d threads, %d events" % (
        rec.version, rec.hz / 1e9, len(res["threads"]), res["total_events"]))
    if rec.truncated:
        out.append("warning   truncated tail (%d bytes unread), complete records kept" % rec.tail)
    out.append("frames    %d intervals over %.1f ms: %.2f ms/frame (%.1f fps), markers %d" % (
        f["count"], f["span_ms"], f["avg_ms"], f["fps"], f["markers"]))
    out.append("")
    out.append("PPU waits  %d top-level, %.1f ms total = %.2f ms/frame = %.1f %% of frame time" % (
        w["count"], w["total_ms"], w["per_frame_ms"], w["share"]))
    out.append("           main thread alone: %.1f ms = %.1f %% of frame time" % (
        res["main_wait"]["total_ms"], res["main_wait"]["share"]))
    out.append("  %-28s %8s %11s %11s %8s  %s" % ("site", "count", "total ms", "ms/frame", "%frame", "thread"))
    for r in w["sites"]:
        out.append("  %-28s %8d %11.2f %11.2f %8.1f  %s" % (
            r["site"], r["count"], r["total_ms"], r["per_frame_ms"], r["share"], r["threads"]))
    if not w["sites"]:
        out.append("  (none)")
    out.append("")
    out.append("SPU jobs   %d jobs, total wall %.1f ms, mean %.2f ms, median %.2f ms, min/max %.2f/%.2f ms" % (
        j["count"], j["total_ms"], j["mean_ms"], j["median_ms"], j["min_ms"], j["max_ms"]))
    out.append("           in frame window: %d jobs, %.1f ms = %.1f %% (%.2f SPU-equivalents)" % (
        j["in_frame_count"], j["in_frame_ms"], j["share"], j["spu_equiv"]))
    if j["modules"]:
        out.append("  %-12s %8s %11s" % ("module", "jobs", "in-frame ms"))
        for m in j["modules"]:
            out.append("  %-12s %8d %11.2f" % (m["module"], m["count"], m["in_frame_ms"]))
    return "\n".join(out)


def selftest():
    """Build a CPATH3 recording with known sums and check the report."""
    step = 16_666_667              # 60 Hz at 1 GHz
    n = 60
    hz = 1e9

    def ev(t0, t1, a=0, d=0, typ=EV_WAIT, kind=0, depth=0):
        return EV.pack(t0, t1, a, 0, 0, d, 0, typ, kind, depth, 0, 0)

    main, spu = [], []
    for i in range(n + 1):
        main.append(ev(i * step, i * step, a=i, typ=EV_FRAME))
    for i in range(n):
        t = i * step
        main.append(ev(t + 1_000_000, t + 3_000_000, a=0x9c7668, d=0x2d0258, kind=2))
        main.append(ev(t + 3_000_000, t + 3_500_000, d=0xdead, kind=3, depth=1))
        if i % 2 == 0:
            main.append(ev(t + 4_000_000, t + 5_000_000, a=0x1234, d=0x49b85c, kind=3))
        spu.append(ev(t + 2_000_000, t + 5_000_000, a=0x705680, typ=EV_JOB))
        spu.append(ev(t + 5_000_000, t + 6_000_000, a=0x737580, typ=EV_JOB))

    def rname(rid, name):
        return struct.pack("<II", 1, rid) + name.encode().ljust(40, b"\0")

    def revents(rid, evs):
        return struct.pack("<III", 2, rid, len(evs)) + b"".join(evs)

    blob = b"CPATH3\0\0" + struct.pack("<d", hz)
    blob += rname(0, "main_thread") + rname(1, "SPU 0 job")
    blob += revents(0, main) + revents(1, spu)
    with tempfile.NamedTemporaryFile(suffix=".bin", delete=False) as f:
        f.write(blob)
        path = f.name
    try:
        res = analyse(Recording(path), 10)
    finally:
        os.unlink(path)
    assert res["frames"]["markers"] == n + 1
    assert res["frames"]["count"] == n
    assert res["ppu_wait"]["count"] == 90
    assert abs(res["ppu_wait"]["total_ms"] - 150.0) < 1e-6
    assert abs(res["ppu_wait"]["share"] - 15.0) < 0.01
    assert res["ppu_wait"]["sites"][0]["site"] == "counter@002d0258"
    assert res["ppu_wait"]["sites"][0]["count"] == 60
    assert res["spu_jobs"]["count"] == 120
    assert abs(res["spu_jobs"]["median_ms"] - 2.0) < 1e-6
    assert abs(res["spu_jobs"]["share"] - 24.0) < 0.01
    print("selftest OK: 60 frames, 90 waits = 150 ms (15 %), 120 jobs = 240 ms (24 %)")


def main():
    ap = argparse.ArgumentParser(
        description="Report PPU waits and SPU jobs from a GOWA_CRITPATH recording.")
    ap.add_argument("path", nargs="?", help="critpath.bin, or a session directory containing it")
    ap.add_argument("--top", type=int, default=10, help="wait sites to print (default 10)")
    ap.add_argument("--json", action="store_true", help="also print the result as JSON")
    ap.add_argument("--selftest", action="store_true", help="build the synthetic recording and check the sums")
    args = ap.parse_args()
    if args.selftest:
        selftest()
        return
    if not args.path:
        ap.error("path is required unless --selftest is used")
    path = args.path
    if os.path.isdir(path):
        path = os.path.join(path, "critpath.bin")
    rec = Recording(path)
    res = analyse(rec, max(1, args.top))
    print(render(rec, res))
    if args.json:
        print(json.dumps(res, indent=2, sort_keys=True))


if __name__ == "__main__":
    try:
        main()
    except BrokenPipeError:
        sys.exit(0)
