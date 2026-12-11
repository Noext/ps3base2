# sys_time_get_system_time returned a hardcoded 0; three handlers were missing from the spec table

## What was wrong

Two findings from the same mechanical audit that found the `prx.cpp` defects: rank every handler file by
how many reference citations it carries, then read the ones with zero.

1. **`sys_time_get_system_time` (149) returned a hardcoded `0`** -- a fake success asserting the system
   time is exactly the epoch, a value the console can never report. A caller that trusts it gets a time
   that never moves. The runtime already had the correct clock: `lv2::system_time_us()`, the same one the
   start gate's 5000 us budget and cellAudio's timestamps use.
2. **Three implemented handlers were absent from the spec table** (149, 462, 988), so `spec_name()`
   returned null for them and an ENOSYS log would print `?` instead of a name.

## What was measured

- The comparison of implemented numbers against the spec table. **Trap**: `comm` requires LEXICOGRAPHIC
  sort; both lists were numerically sorted, so the first run reported 13 false positives. Sorted with
  plain `sort` first, the true answer is 3.
- `sys_time_get_current_time` (145) was suspected of a 1000x unit error in its second field and
  **refuted by probe**: the field is nanoseconds, and the code writes 972,742,400 against a true
  972,742,459 -- correct, truncated to the 100 ns the system clock gives. Left alone.

## What proves the fix

`ninja` clean; full suite **58/58 (100%)**; `check-tests.sh` clean at 58 registered; `check-tree.sh`
clean. Game unchanged: **24.49 fps on RADV, zero errors**. Both changes are latent for this title (0
calls in 85 s), so the frame rate is the same by construction.

## What is deliberately NOT claimed

The unit of 149's return value is marked **ASSUMPTION** (microseconds, per the start-gate note's
attribution to refs/rpcs3 timers.hpp:11). No reference in this checkout settles it directly.

## 2026-12-11 -- the table went stale behind two implemented handlers

`sys_fs_fget_block_size` (821) and `sys_fs_get_block_size` (822) are registered in
`runtime/src/lv2/fs.cpp:708-735`, but the checked-in table still said
`implemented = 0` for both, so the figure `tests/lv2_enosys.cpp` prints was two short:
193 of 454 instead of 195.

The generator is not at fault. `implemented()` matches
`(?:LV2_|MMAPPER_)SYSCALL\(\s*<num>\s*,` against every `.c`/`.cpp` in
`runtime/src/lv2`, and `fs.cpp` has exactly that registration; re-deriving the flags
from this tree turns both into `1`. What is missing is any check that the checked-in
artifact still agrees with the tree, so a handler added after the last generation
leaves its row stale.

Regenerating whole is **not** a fix here. The three rows added by hand in `7dea6374`
(`149`, `462`, `988`) are not in the spec this checkout can reach, so a run of
`tools/lv2/gen_syscall_table.py` deletes them: it parses 451 rows and would emit 451.
The `refs` symlink points at `/root/Dev/ps3base/refs`, which does not exist; the copy
used for that measurement was `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/lv2/lv2.cpp`.

So the two rows were flipped by hand, and the table remains an artifact that is
patched in place wherever it and the tree disagree, until a check derives
`implemented` from the tree and fails on a mismatch (it needs no spec: the numbers
are already in the file).
