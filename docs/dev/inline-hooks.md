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