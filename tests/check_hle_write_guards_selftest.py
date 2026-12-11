#!/usr/bin/env python3
"""The HLE write-guard detector must actually fire.

The twin of check_hle_read_guards_selftest.py, and for the same reason. This
detector found thirty-four defect classes and was itself untested: no reference in
tests/, no add_test. A detector that silently reports zero unguarded writes is
indistinguishable from clean code, which is the one failure mode a detector must
not have.

Both directions are checked, because a detector that flags everything is as
useless as one that flags nothing.
"""
import pathlib
import subprocess
import sys
import tempfile

TOOL = pathlib.Path(__file__).resolve().parent.parent / "tools" / "check-hle-guards.py"

UNGARDED = """
HLE_FUNC(cellFixture, unguarded_write) {
    const uint32_t out = a32(ctx, 0);
    vm::write32(out, 1);
    ret(ctx, 0);
}
"""

GUARDED = """
HLE_FUNC(cellFixture, guarded_write) {
    const uint32_t out = a32(ctx, 0);
    if (!vm::range_mapped(out, 4)) return ret(ctx, 1);
    vm::write32(out, 1);
    ret(ctx, 0);
}
"""

checks = 0
fails = 0


def check(name, ok, detail=""):
    global checks, fails
    checks += 1
    if not ok:
        fails += 1
        print("FAIL: %s %s" % (name, detail))


def run(path):
    r = subprocess.run([sys.executable, str(TOOL), str(path)], capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


with tempfile.TemporaryDirectory() as d:
    p = pathlib.Path(d)

    (p / "a.cpp").write_text(UNGARDED)
    code, out = run(p)
    check("unguarded fixture is detected", "1 unguarded write" in out, out.strip()[-90:])

    (p / "a.cpp").write_text(GUARDED)
    code, out = run(p)
    check("guarded fixture is not flagged", "0 unguarded write" in out, out.strip()[-90:])

    (p / "a.cpp").write_text(UNGARDED)
    (p / "b.cpp").write_text(UNGARDED)
    code, out = run(p)
    check("two files give two hits", "2 unguarded write" in out, out.strip()[-90:])

    code, out = run(p / "does-not-exist")
    check("a missing directory is an error, not a clean report", code == 2, "code=%d" % code)

print(("ok: %d checks" % checks) if not fails else ("FAILED %d of %d checks" % (fails, checks)))
sys.exit(1 if fails else 0)