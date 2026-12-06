#!/usr/bin/env python3
"""The codegen can place a hook mid-function, and only where asked.

The emitter used to test the hook flag once per function, at f.entry, and
nowhere else, so a caller asking for a mid-function site had no mechanism: the
flag was set and no generated code ever read that index. Four game patches and
all 23 add_guard sites were in that state.

This checks the fix without a full lift: a site listed in inline_hooks gets a
flag test immediately before its instruction, and a site that is not listed does
not.
"""
import sys

sys.path.insert(0, "recomp")
sys.path.insert(0, "recomp/ppu")
import codegen as cg


class FakeImg:
    """Just enough Image for the emitter: a word per address."""

    def __init__(self, words):
        self.words = words
        self.text_lo = min(words)
        self.text_hi = max(words) + 4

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

    # 6. The flag is read EVERY time, not cached. A "static const bool armed"
    # would decide at the first execution of this instruction, so a hook armed
    # later would never fire. That is the same class of bug as the one this
    # whole file exists for, one layer down, and I wrote it once already.
    out = emit(entry, insns, [mid])
    check("flag is not cached in a static", "static const bool armed" not in out)
    check("flag test is inline in the if", "hook_flags[0][0x2] && ppu::hook_inline" in out)


    if fails:
        print("FAILED %d of %d checks" % (fails, checks))
        return 1
    print("ok: %d checks" % checks)
    return 0


if __name__ == "__main__":
    sys.exit(main())