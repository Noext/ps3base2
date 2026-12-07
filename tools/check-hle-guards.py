#!/usr/bin/env python3
"""ps3base -- check that HLE handlers range-guard their guest writes.

Six defects in this codebase were the same shape: a handler wrote to a caller
pointer guarded only by a null check, while a sibling in the same file used
vm::range_mapped. vm::write32 goes through rsv::store_range, which memcpy-s
through vm::ptr(addr) with no bounds check, so an unmapped pointer is a fault.

This tool flags every vm::write*/pgw::write*/pgw::fill call in runtime/src/hle
whose base pointer has no range_mapped/readable guard EARLIER IN THE SAME
FUNCTION. It over-reports by design: a guard on a different line than the write
is still a guard, but a guard in a DIFFERENT function is not. Every hit needs a
human to decide.

Exit 0 always -- it is a review aid, not a gate. The gate is the human who
reads the output.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HLE = ROOT / "runtime" / "src" / "hle"

WRITE = re.compile(r"\b(?:vm|pgw)::(?:write32|write64|write16|write8|write|fill)\s*\(\s*(\w+)")
GUARD = re.compile(r"\b(?:range_mapped|readable|writable|mapped|fits|in_range)\s*\(\s*(\w+)")
# Several HLE files wrap range_mapped in a one-line helper (cellKb and
# cellSysutil call it mapped(), audio_hle.h and voice_hle.h call it readable()).
# Counting only the literal name missed every write those wrappers guard, and
# that was most of the false positives. A guard by any name is still a guard.
# It still cannot see a guard in a DIFFERENT function, so it over-reports in
# the direction that is safe: a human decides.
FUNC = re.compile(r"^HLE_FUNC\((\w+),\s*(\w+)\)")


def base_var(arg):
    m = re.match(r"(\w+)", arg)
    return m.group(1) if m else None


def check_file(path):
    hits = []
    fn_name = None
    guarded = set()
    for n, line in enumerate(path.read_text(errors="ignore").splitlines(), 1):
        m = FUNC.match(line)
        if m:
            fn_name = m.group(2)
            guarded = set()
        for g in GUARD.finditer(line):
            guarded.add(g.group(1))
        for w in WRITE.finditer(line):
            var = base_var(w.group(1))
            if var and var not in guarded:
                hits.append((n, fn_name or "?", line.strip()))
    return hits


def main():
    # An optional directory lets the self-test point the detector at a fixture and
    # prove it still FIRES. A detector that silently reports 0 unguarded writes is
    # indistinguishable from clean code, and this one is the write twin of the read
    # detector that had to learn the same lesson.
    hle = HLE
    if len(sys.argv) > 1:
        hle = Path(sys.argv[1])
        if not hle.is_dir():
            print("check-hle-guards: %s is not a directory" % hle, file=sys.stderr)
            return 2
    total = 0
    # Recursive on purpose: passing runtime/src used to scan only that directory's own .cpp
    # files, quietly skipping runtime/src/hle -- 7 sites instead of 56, and neither number
    # said what it covered. Same defect check-figures.py had over docs/dev/.
    for f in sorted(hle.rglob("*.cpp")):
        hits = check_file(f)
        if hits:
            print(f.name)
            for n, fn, line in hits:
                print("  %4d [%s] %s" % (n, fn, line[:76]))
            total += len(hits)
    print("")
    print("%d unguarded write(s) across the HLE tree -- each needs a human verdict." % total)
    return 0


if __name__ == "__main__":
    sys.exit(main())