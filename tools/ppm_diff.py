#!/usr/bin/env python3
"""Compare two PPM images (pixel proof for perf-draws replays).

Prints dimensions, FNV-1a (64-bit) hash of each file's pixel bytes, the number
of differing pixels, max/mean absolute per-channel error, and the fraction of
differing pixels. Exit code 0 means "identical within the configured
thresholds", 1 means "different beyond the thresholds", 2 means a usage or
IO error (missing file, bad header, size mismatch).

Images must be binary P6 PPMs with maxval 255 (what the wgpu backend's
capture_ppm writes). ASCII P3 and 16-bit (maxval > 255) files are rejected
rather than silently misread.

Thresholds (--max-diff-pct, --max-error, --mean-error) default to strict:
0 differing pixels allowed. A run of the SAME binary twice must give
identical files (hash equal, 0 differing pixels); base-vs-combined runs on
the same capture are expected to be identical too, unless the optimisation
intentionally changes rendering, in which case use a documented threshold.

Usage:
  python3 tools/ppm_diff.py A.ppm B.ppm [--max-diff-pct 0] [--max-error 0]
                                       [--mean-error 0]
Memory is capped by the caller (ulimit -v 2000000 recommended); a 1280x720
PPM is ~2.7 MB, so the whole comparison fits in a few tens of MB.
"""

import argparse
import sys

FNV_OFFSET = 14695981039346656037
FNV_PRIME = 1099511628211
MASK64 = (1 << 64) - 1


def fnv1a(data: bytes) -> int:
    h = FNV_OFFSET
    for b in data:
        h = ((h ^ b) * FNV_PRIME) & MASK64
    return h


def read_ppm(path):
    """Return (width, height, rgb_bytes). Raises ValueError on bad input."""
    with open(path, "rb") as f:
        raw = f.read()
    # Tokenise the header: magic, width, height, maxval. '#' starts a comment
    # that runs to end-of-line (allowed anywhere whitespace is).
    tokens = []
    i = 0
    n = len(raw)
    while len(tokens) < 4:
        while i < n:
            c = raw[i:i + 1]
            if c in (b" ", b"\t", b"\r", b"\n"):
                i += 1
            elif c == b"#":
                while i < n and raw[i:i + 1] not in (b"\n", b"\r"):
                    i += 1
            else:
                break
        if i >= n:
            raise ValueError("truncated PPM header in %s" % path)
        start = i
        while i < n and raw[i:i + 1] not in (b" ", b"\t", b"\r", b"\n", b"#"):
            i += 1
        tokens.append(raw[start:i])
    # Exactly one whitespace byte separates maxval from the raster.
    if i >= n:
        raise ValueError("truncated PPM in %s" % path)
    i += 1
    magic, w_s, h_s, maxval_s = tokens
    if magic != b"P6":
        raise ValueError("%s: not a binary P6 PPM (got %r); convert first" % (path, magic))
    try:
        w, h, maxval = int(w_s), int(h_s), int(maxval_s)
    except ValueError:
        raise ValueError("%s: non-numeric PPM header %r" % (path, tokens))
    if maxval != 255:
        raise ValueError("%s: maxval %d unsupported (only 255)" % (path, maxval))
    need = w * h * 3
    rgb = raw[i:i + need]
    if len(rgb) < need:
        raise ValueError("%s: raster too short (%d < %d bytes)" % (path, len(rgb), need))
    if len(raw) > i + need:
        raise ValueError("%s: %d trailing bytes after raster" % (path, len(raw) - i - need))
    return w, h, rgb


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("a", help="first PPM (reference)")
    ap.add_argument("b", help="second PPM (candidate)")
    ap.add_argument("--max-diff-pct", type=float, default=0.0,
                    help="max allowed %% of pixels differing (default 0)")
    ap.add_argument("--max-error", type=int, default=0,
                    help="max allowed per-channel absolute error (default 0)")
    ap.add_argument("--mean-error", type=float, default=0.0,
                    help="max allowed mean per-channel absolute error (default 0)")
    args = ap.parse_args(argv)

    try:
        wa, ha, ra = read_ppm(args.a)
        wb, hb, rb = read_ppm(args.b)
    except (OSError, ValueError) as e:
        print("ppm_diff: error: %s" % e, file=sys.stderr)
        return 2

    print("A: %s (%dx%d)" % (args.a, wa, ha))
    print("B: %s (%dx%d)" % (args.b, wb, hb))
    print("hash A: fnv1a64=%016x (%d bytes)" % (fnv1a(ra), len(ra)))
    print("hash B: fnv1a64=%016x (%d bytes)" % (fnv1a(rb), len(rb)))
    if (wa, ha) != (wb, hb):
        print("ppm_diff: dimension mismatch %dx%d vs %dx%d" % (wa, ha, wb, hb),
              file=sys.stderr)
        return 2

    npix = wa * ha
    diff_px = 0
    max_err = 0
    err_sum = 0
    for i in range(0, len(ra), 3):
        d0 = abs(ra[i] - rb[i])
        d1 = abs(ra[i + 1] - rb[i + 1])
        d2 = abs(ra[i + 2] - rb[i + 2])
        if d0 or d1 or d2:
            diff_px += 1
        m = d0
        if d1 > m:
            m = d1
        if d2 > m:
            m = d2
        if m > max_err:
            max_err = m
        err_sum += d0 + d1 + d2
    mean_err = err_sum / float(len(ra)) if ra else 0.0
    diff_pct = 100.0 * diff_px / float(npix) if npix else 0.0

    print("differing pixels: %d/%d (%.4f%%)" % (diff_px, npix, diff_pct))
    print("max per-channel error: %d" % max_err)
    print("mean per-channel error: %.6f" % mean_err)

    ok = (diff_pct <= args.max_diff_pct and max_err <= args.max_error
          and mean_err <= args.mean_error)
    print("verdict: %s (thresholds: max-diff-pct %.4f%%, max-error %d, mean-error %.6f)"
          % ("IDENTICAL" if diff_px == 0 else ("PASS" if ok else "FAIL"),
             args.max_diff_pct, args.max_error, args.mean_error))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
