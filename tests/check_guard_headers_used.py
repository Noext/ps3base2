#!/usr/bin/env python3
"""Every extracted extent decision must be USED by its handler, for that variable.

The extraction moved six sizes into headers and gave each one a test. That test proves
the HEADER is coherent; it says nothing about the handler.

Two ways a handler can drift away from its header:

  1. drop the range_mapped call -- the unguarded-count goes up, so the budget test catches
     it;
  2. keep the call but spell the size as a literal -- nothing caught this, which is the gap
     this test closes.

Each entry names the file, the variable guarded, the constant that guard must use, and
optionally the FUNCTION it lives in. The function matters: `p` in cellRtc is a date in
cellRtcSetTick and a u64 tick in cellRtcGetCurrentTick, so a file-wide check reports a
false positive -- the first version did exactly that.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HLE = ROOT / "runtime" / "src" / "hle"

# (file, variable guarded, constant the guard must use, function or None = whole file)
PAIRS = [
    ("cellImageDec.cpp", "src_ea", "pngdec::kSrcBytes", None),
    ("cellImageDec.cpp", "thread_in_ea", "pngdec::kThreadInParamBytes", None),
    ("cellOskDialog.cpp", "info", "oskfmt::kInputFieldInfoBytes", None),
    ("np.cpp", "pres", "nppresence::kPresenceBytes", None),
    ("cellVdec.cpp", "res", "vdecopen::kResBytes", None),
    ("cellVdec.cpp", "cb", "vdecopen::kCbBytes", None),
    ("cellRtc.cpp", "p", "rtcdt::kDateTimeBytes", "cellRtcSetTick"),
]

HLE_FUNC = re.compile(r"HLE_FUNC\(\s*\w+\s*,\s*(\w+)\s*\)")

fails = 0
checks = 0
for fname, var, const, only_in in PAIRS:
    path = HLE / fname
    if not path.exists():
        print("FAIL: %s does not exist" % fname)
        fails += 1
        continue
    text = path.read_text(errors="ignore")

    checks += 1
    if const not in text:
        print("FAIL: %s no longer uses %s -- the handler drifted from its header" % (fname, const))
        fails += 1

    literal = re.compile(r"range_mapped\s*\(\s*" + re.escape(var) + r"\s*,\s*(?:0x[0-9a-fA-F]+|\d+)\s*\)")
    checks += 1
    current = None
    for n, line in enumerate(text.splitlines(), 1):
        m = HLE_FUNC.search(line)
        if m:
            current = m.group(1)
        if only_in is not None and current != only_in:
            continue
        if literal.search(line):
            print("FAIL: %s:%d guards %s with a numeric literal instead of %s" % (fname, n, var, const))
            fails += 1

if fails:
    print("FAILED %d of %d checks" % (fails, checks))
    sys.exit(1)

print("ok: %d checks (%d guards tied to their header)" % (checks, len(PAIRS)))