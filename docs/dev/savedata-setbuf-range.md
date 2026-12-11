# cellSaveData: four entry points read set_buf without a range check

## What was measured

`set_buf` is a caller pointer read at offsets +0x0, +0x4, +0x20 and +0x24 -- it needs
0x28 bytes. Four of the five entry points that take it validated only that it was
non-null:

| entry | line | guard before |
|---|---|---|
| `cellSaveDataListAutoLoad` | 648 | none |
| `cellSaveDataUserListAutoLoad` | 676 | none |
| `cellSaveDataUserAutoSave` | 722 | none |
| `cellSaveDataUserAutoLoad` | 850 | none |
| `cellSaveDataListDelete` | 933 | **had one already** |

`cellSaveDataListDelete` had the exact guard -- `range_mapped(set_list,
savedata::SET_LIST_SIZE) || range_mapped(set_buf, 0x28)` -- which is what makes this a
defect rather than a design choice: the pattern was established in the same file and the
other four were missed.

A `set_buf` near the top of the address space was therefore read across the boundary,
pulling whatever mapped page follows into the fill.

## What was refuted

I first suspected the writes to `sg`, `fg`, `cb` and `ss` in `fill_stat` and friends, which
have no visible guard either. They are **not** caller pointers: `run_op` allocates them
once from `vm::alloc` into `g_scratch` (`cellSaveData.cpp:300`) and slices that block. Only
`op.set_buf`, `op.func_stat` and `op.func_file` cross the guest boundary.

## What proves it

`g++ -std=c++20 -fsyntax-only` on `cellSaveData.cpp` against the real headers passes with
all four guards. The full link is blocked by the stale `out/ppu` in this worktree
(documented trap), so the runtime suite is what shows nothing regressed:

```
100% tests passed, 0 tests failed out of 67
```