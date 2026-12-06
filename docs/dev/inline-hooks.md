# Inline hooks: the emitter could only hook a function entry

## What was measured

`set_hook_flag()` accepted any address inside an image text segment, because
`hook_flag_for()` returns a valid byte for any address there. But the codegen emits its
flag test ONCE PER FUNCTION, at `f.entry`, and nowhere else
(`recomp/ppu/codegen.py`):

```python
out.append(f"    if (ppu::hook_flags[{self.image_index}][0x{f.entry - self.text_lo >> 2:x}]) [[unlikely]] {{")
out.append(f"        ppu::hook_call(ctx, base, 0x{f.entry:x}, {name}_body);")
```

So a mid-function hook sets a flag no generated code ever reads. Measured:

| address | what it is | `hook_flags[0][...]` present |
|---|---|---|
| 0x19944 | a working hook | yes (0x25d1) |
| 0x21c114 | a function entry | yes (0x82fc5) |
| 0x21c178 | an `add_guard` site | **no** |
| 0x2d0258 | the fps_unlock patch | **no** |
| 0x39ea58 | the mip patch | **no** |
| 0x41c480 | the edge-list patch | **no** |
| 0x397540 | the post-pass patch | **no** |

All four patches and all **23** `add_guard` sites are mid-function. At runtime with
`PS3BASE_GAME_HOOKS=1` the native job system announces "sites 1" and then reports
`0 jobs, sites 0/0` for the whole run: it never receives a single job.

## What was refuted

- My first check used `addr >> 2` instead of `(addr - text_lo) >> 2` and reported the flag
  absent for everything, including a hook known to work. The formula was wrong, not the
  hook. With the right formula, 40 of the first 40 table entries have their flag.
- Moving one patch to its entry (`0x2d0258` -> `0x2d01e8`) made it ACCEPTED (dead-hook
  warnings 30 -> 29), which proves the mechanism works when the address is right. It is
  not a repair: hooking the entry changes the semantics, because the patch would run
  before the whole body instead of at the intended instruction.

## What proves it

`recomp/ppu/codegen.py` now takes an `inline_hooks` set and emits, immediately before a
listed instruction, the same flag test with the same index formula, calling
`ppu::hook_inline`. `tests/test_inline_hook_codegen.py` pins it:

```
ok: 7 checks
```

and disarming the emit (`if False and pc in self.inline_hooks`) gives

```
FAIL: listed site emits hook_inline
FAIL: exactly one inline test
FAIL: inline index is (addr - text_lo) >> 2 [0x2]
FAILED 3 of 7 checks
```

so the test is not vacuous.

## Consequence

The four patches are listed in `INLINE_HOOK_SITES` and will be emitted on the next lift.
Until a tree is re-lifted with this lifter, the guard added earlier still reports them as
dead -- which is correct for the trees that exist today.

The 23 `add_guard` sites are NOT in the list: each needs its own decision about whether
an inline hook at that instruction is what was meant, and several are jobsys internals
whose correct placement is not obvious from the address alone.
## Two defects found in the fix itself

**1. The emitted C++ did not compile.** While cleaning up the emit I removed every
`out.append("    }")` in the block, and one belonged to the ENTRY hook wrapper, not to the
new code. The wrapper came out missing its closing brace -- on every function of every
image, at the next lift. All ten text checks passed.

The test now COMPILES the emitted code (`g++ -std=c++20 -fsyntax-only` against the real
headers). Removing the brace again fails exactly that check. Checking the text of
generated code is not checking the code.

**2. A site in a gap was silently skipped.** Selection tested only whether an address
fell inside a function SPAN, but the emitter iterates decoded instructions. A site
between them was inside the span, not an instruction, and produced no hook and no
warning. Selection now requires membership in the function instruction set. All four
real patches survive: each is 4-byte aligned within its function run.

Test: 11 checks.

## Verified end to end on real data

The selection now warns when a site is not an instruction of any lifted function.

This is the first time the feature has actually run. `setup.py` invokes codegen with
`cwd=ROOT`, so lifting through it uses the PARENT checkout's `codegen.py`, which predates
inline hooks -- two lifts ran and emitted nothing before I noticed. Running the worktree
codegen directly produces, in `/tmp/lift-direct/gta_028.cpp:4599`:

```c
if (ppu::hook_flags[0][0xb0016] && ppu::hook_inline(ctx, base, 0x2d0258)) {}
```

inside `f_002d01e8`, with 0xb0016 = (0x2d0258 - 0x10200) >> 2. All four sites emit; a
standalone check confirms each lands in its function instruction set:

```
0x39ea58 in f_39ea2c   0x41c480 in f_41be68
0x2d0258 in f_2d01e8   0x397540 in f_3973d8
```

Two mistakes of mine this round, both caught: I grepped `ppu/*.cpp` when codegen writes
directly into the out dir, and concluded the feature emitted nothing; and I lifted twice
through `setup.py` before noticing `cwd=ROOT` makes it use the other checkout's lifter.

## The chain, and where it stops

Checking the whole path rather than each part found one more gap: install_patches()
armed the flag and stored the guard but never set ppu::hook_inline_impl, so the
generated test called hook_inline(), got false, and the guard was never invoked. The
same trap add_guard() already guards against for hook_impl. Fixed.

After that, each link was measured separately:

| link | measured |
|---|---|
| flag armed | set_hook_flag returns 1 for all four patches |
| test emitted | /tmp/lift-direct/gta_028.cpp:4599 |
| hook_inline dispatchable | installed in both install_patches and add_guard |
| the instruction executes | NO -- a probe before each of the four emitted tests |
  never fired in 60 s, with the run healthy (50 flips, 0 errors) |

So the port side is now correct end to end, and the remaining absence is a property of
the game: 0x39ea58, 0x41c480, 0x2d0258 and 0x397540 are cold paths here -- mip
eviction, edge lists and post-pass keys are reached only in situations a 60 s run does
not enter. Saying a hook does nothing without this measurement would have been
another unverified claim.
