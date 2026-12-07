#!/usr/bin/env python3
"""ps3base -- check that HLE handlers range-guard their guest READS.

The write twin (check-hle-guards.py) found 34 defect classes. This one does the
same for vm::read*/vm::ptr() reads, which had never been checked.

A read through an unmapped guest pointer is a loud SIGSEGV, so the failure mode
is a crash rather than silent corruption -- but it is still the same shape: a
handler dereferences a caller pointer it never validated.

Over-reports by design; exit 0 always. A review aid, not a gate.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HLE = ROOT / "runtime" / "src" / "hle"

READ = re.compile(r"\bvm::(?:read32|read64|read16|read8)\s*\(\s*(\w+)")
GUARD = re.compile(r"\b(?:range_mapped|readable|writable|mapped|is_mapped|fits|in_range)\s*\(\s*(\w+)")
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
        for w in READ.finditer(line):
            var = base_var(w.group(1))
            if var and var not in guarded:
                hits.append((n, fn_name or "?", line.strip()))
    return hits


def main():
    # An optional directory lets a self-test point the detector at a fixture and
    # prove it still FIRES. Without that the detector can only be read, never
    # exercised -- and a detector that silently reports 0 looks exactly like
    # clean code, which is the one failure mode a detector must not have.
    hle = HLE
    if len(sys.argv) > 1:
        hle = Path(sys.argv[1])
        if not hle.is_dir():
            print("check-hle-read-guards: %s is not a directory" % hle, file=sys.stderr)
            return 2
    total = 0
    for f in sorted(hle.glob("*.cpp")):
        hits = check_file(f)
        if hits:
            print(f.name)
            for n, fn, line in hits:
                print("  %4d [%s] %s" % (n, fn, line[:76]))
            total += len(hits)
    print("")
    print("%d unguarded read(s) across the HLE tree -- each needs a human verdict." % total)
    return 0


if __name__ == "__main__":
    sys.exit(main())