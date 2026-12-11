#!/usr/bin/env python3
"""The HLE read-guard detector must actually fire.

A detector that silently reports 0 unguarded reads looks exactly like clean code.
That is the one failure mode a detector must not have, and this tree has paid for
the same shape four times already: tests that were never compiled, never linked,
never registered, and never called the real code. The two detectors themselves
were untested until now.

Point the detector at a fixture and require that it FIRES on the unguarded one and
stays quiet on the guarded one. Both directions, because a detector that flags
everything is as useless as one that flags nothing.
"""
import pathlib
import subprocess
import sys
import tempfile

TOOL = pathlib.Path(__file__).resolve().parent.parent / "tools" / "check-hle-read-guards.py"

UNGARDED = """
HLE_FUNC(cellFixture, unguarded_read) {
    const uint32_t out = a32(ctx, 0);
    const uint32_t v = vm::read32(out);
    ret(ctx, 0);
}
"""

GUARDED = """
HLE_FUNC(cellFixture, guarded_read) {
    const uint32_t out = a32(ctx, 0);
    if (!vm::range_mapped(out, 4)) return ret(ctx, 1);
    const uint32_t v = vm::read32(out);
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
    check("unguarded fixture is detected", "1 unguarded read" in out, out.strip()[-90:])

    (p / "a.cpp").write_text(GUARDED)
    code, out = run(p)
    check("guarded fixture is not flagged", "0 unguarded read" in out, out.strip()[-90:])

    (p / "a.cpp").write_text(UNGARDED)
    (p / "b.cpp").write_text(UNGARDED)
    code, out = run(p)
    check("two files give two hits", "2 unguarded read" in out, out.strip()[-90:])

    code, out = run(p / "does-not-exist")
    check("a missing directory is an error, not a clean report", code == 2, "code=%d" % code)

print(("ok: %d checks" % checks) if not fails else ("FAILED %d of %d checks" % (fails, checks)))
sys.exit(1 if fails else 0)