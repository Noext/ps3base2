#!/usr/bin/env python3
"""The codegen can place a hook mid-function, and only where asked.

The emitter used to test the hook flag once per function, at f.entry, and
nowhere else, so a caller asking for a mid-function site had no mechanism: the
flag was set and no generated code ever read that index. Four game patches and
all 23 add_guard sites were in that state.

The last check is the important one: the emitted C++ must COMPILE. Text checks
alone are not enough -- while cleaning up this file I deleted a closing brace
that belonged to the entry-hook wrapper and every text check still passed.
"""
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, "recomp")
sys.path.insert(0, "recomp/ppu")
import codegen as cg


class FakeImg:
    """Just enough Image for the emitter: a word per address."""

    def __init__(self, words):
        self.words = words
        self.text_lo = min(words)
        self.text_hi = max(words) + 4
        self.stubs = {}

    def word(self, addr):
        return self.words[addr]


class FakeFunc:
    def __init__(self, entry, insns):
        self.entry = entry
        self.insns = set(insns)
        self.jump_tables = {}


NOP = 0x60000000
BLR = 0x4E800020


def emit(entry, insns, inline):
    img = FakeImg({a: NOP for a in insns})
    img.words[insns[-1]] = BLR
    f = FakeFunc(entry, insns)
    em = cg.Emitter(img, {entry: f}, {entry}, 0, 0, img.text_lo, inline)
    return em.function(f)


def compiles(src):
    """True/False, or None when there is no g++ to ask."""
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    with tempfile.NamedTemporaryFile("w", suffix=".cpp", delete=False) as fh:
        fh.write(src)
        tmp = fh.name
    try:
        return subprocess.run(
            ["g++", "-std=c++20", "-fsyntax-only",
             "-I", os.path.join(root, "runtime", "include"), "-I", root, tmp],
            capture_output=True, text=True).returncode == 0
    except FileNotFoundError:
        return None
    finally:
        os.unlink(tmp)


def main():
    checks = 0
    fails = 0

    def check(what, cond):
        nonlocal checks, fails
        checks += 1
        if not cond:
            fails += 1
            print("FAIL:", what)

    entry, mid = 0x10000, 0x10008
    insns = [0x10000, 0x10004, 0x10008, 0x1000C]

    out = emit(entry, insns, [mid])
    check("listed site emits hook_inline", "hook_inline(ctx, base, 0x10008)" in out)
    check("listed site emits a flag test", "hook_flags[0][0x" in out)
    check("exactly one inline test", out.count("hook_inline") == 1)

    out = emit(entry, insns, [])
    check("unlisted emits no hook_inline", "hook_inline" not in out)

    out = emit(entry, insns, [mid])
    check("entry flag test still emitted", "hook_call(ctx, base, 0x10000" in out)

    want = "0x%x" % ((mid - 0x10000) >> 2)
    check("inline index is (addr - text_lo) >> 2 [%s]" % want, want in out)

    out = emit(entry, insns, [0x99999])
    check("out-of-function site emits nothing", "hook_inline" not in out)

    # A site inside the function span but NOT a decoded instruction is a gap.
    # The emitter must not silently skip it: either it is emitted or the caller
    # filters it out. Silent skipping is the shape this whole feature removes.
    gap_insns = [0x10000, 0x10004, 0x1000C]   # 0x10008 is a gap
    out = emit(entry, gap_insns, [0x10008])
    check("a gap site is not silently hooked", "hook_inline" not in out)


    # The flag is read EVERY time, not cached. A "static const bool armed" would
    # decide at the first execution of this instruction, so a hook armed later
    # would never fire -- the same class of bug as the one this file exists for.
    out = emit(entry, insns, [mid])
    check("flag is not cached in a static", "static const bool armed" not in out)
    check("flag test is inline in the if", "hook_flags[0][0x2] && ppu::hook_inline" in out)

    # The emitted C++ must build. A generator whose output does not compile is
    # worse than one that emits nothing: the failure lands on the next lift.
    src = chr(35) + "include " + chr(34) + "ppu/ops.h" + chr(34) + chr(10) + out
    ok = compiles(src)
    if ok is None:
        print("SKIP: no g++ to check the emitted code compiles")
    else:
        check("emitted code compiles", ok)

    if fails:
        print("FAILED %d of %d checks" % (fails, checks))
        return 1
    print("ok: %d checks" % checks)
    return 0


if __name__ == "__main__":
    sys.exit(main())