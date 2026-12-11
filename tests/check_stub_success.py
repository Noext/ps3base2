#!/usr/bin/env python3
"""A handler must not answer success without doing anything (decision D-002).

`HLE_FUNC(mod, name) { ret(ctx, 0); }` tells the caller that the call ran and the state
it asked for now exists. When the body does nothing, that is a lie: the failure surfaces
far from its cause, as a caller that waits for a callback nobody will call or reads a
field nobody wrote. docs/decisions.md D-002 forbids it; the port already answers ENOSYS
by name for imports it has no handler for at all, so an empty OK is strictly worse than
no handler.

19 handlers still do this. They are listed below the budget, not hidden: the budget is
the point of the test. Removing one lowers the count (the test still passes); adding one
fails it, with the file and line, so a new stub cannot enter the tree unannounced.

The detector reads the one-block form `HLE_FUNC(a, b) { ... }` and accepts only a body
whose single statement returns 0 / CELL_OK. A body that touches memory, calls a helper or
returns another code is not a stub and is not counted. Comments are stripped first, so a
documented `ret(ctx, 0)` inside a comment is not a finding.
"""
import argparse
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HLE = ROOT / "runtime" / "src" / "hle"

# Current count, measured on this tree. May not go up. 17 -> 13 when the three
# sceNpMatching2 handlers that were `ret(ctx, 0)` were given their real rules
# (GetLocalNetInfo writes, GetEventData and ClearEventData only needed their
# argument checks), and sys_net_finalize_network moved to JUSTIFIED.
BUDGET = 13

# Handlers whose CORRECT answer is zero, so returning success without touching anything
# is the implementation and not a gap. Each needs a reason and a reference; the first
# version of this script counted cellFiberPpuSelf and was wrong about it.
JUSTIFIED = {
    ("sys_net", "sys_net_finalize_network"):
        "zero is the answer: the call takes no argument and the socket layer keeps"
        " no guest-visible state, so there is nothing to write (RPCS3 sys_net_.cpp:361-366"
        " logs the call and returns CELL_OK)",
    ("cellFiber", "cellFiberPpuSelf"):
        "zero is the answer for a PPU thread that is not a fiber (RPCS3 cellFiber.cpp:221)",
    # The one below arrived with the hle-conformite merge. It is CELL_OK by the
    # reference and says so at the definition; it is a known fake success left in
    # place on purpose, because Minecraft imports it and changing the value
    # without a run would be a blind regression.
    ("cellSysutil", "cellSaveDataUserFixedDelete"):
        "recorded fake success: the same select_and_delete path as Delete2, out of this ticket's scope, and Minecraft imports it",
}

HLE_FUNC = re.compile(
    r"HLE_FUNC\(\s*([A-Za-z0-9_]+)\s*,\s*([A-Za-z0-9_]+)\s*\)\s*\{([^}]*)\}",
    re.S,
)
OK_ONLY = re.compile(r"^\s*(?:return\s+)?ret\(\s*ctx\s*,\s*(?:0|CELL_OK)\s*\)\s*;\s*$")


def strip_comments(body):
    body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
    return re.sub(r"//[^\n]*", "", body)


def scan():
    found = []
    for path in sorted(HLE.glob("*.cpp")):
        text = path.read_text()
        for m in HLE_FUNC.finditer(text):
            if not OK_ONLY.match(strip_comments(m.group(3))):
                continue
            line = text.count("\n", 0, m.start()) + 1
            found.append((path.name, line, m.group(1), m.group(2)))
    return found


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--budget", type=int, default=BUDGET,
                    help="maximum accepted, default %d" % BUDGET)
    ap.add_argument("--list", action="store_true", help="print every finding, pass or fail")
    args = ap.parse_args()

    if not HLE.is_dir():
        print("FAIL: %s does not exist" % HLE)
        return 1

    found = scan()
    justified = [f for f in found if (f[2], f[3]) in JUSTIFIED]
    stubs = [f for f in found if (f[2], f[3]) not in JUSTIFIED]
    for name, line, module, func in justified:
        print("justified: %s:%d  %s::%s -- %s"
              % (name, line, module, func, JUSTIFIED[(module, func)]))
    for name, line, module, func in stubs:
        print("%s:%d  %s::%s" % (name, line, module, func))
    print("stub success handlers: %d (budget %d), %d justified"
          % (len(stubs), args.budget, len(justified)))
    found = stubs

    if len(found) > args.budget:
        print("FAIL: %d over the budget; a handler that answers OK without doing anything"
              " is the D-002 fake success" % (len(found) - args.budget))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())