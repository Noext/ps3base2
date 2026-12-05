# Event-flag and RNG handlers: outputs written on the failure path

## What was wrong

Three handlers wrote to guest memory before deciding the call had failed.

1. **`sys_event_flag_trywait` (86)** wrote the output slot, then checked the match. A caller that got
   `CELL_EBUSY` still found its memory overwritten with the current pattern.
2. **`sys_event_flag_wait` (85)** wrote the output, then returned `CELL_ECANCELED` or `CELL_ETIMEDOUT`.
   Same defect, two more paths.
3. **`sys_ss_random_number_generator` (865)** had no validation at all: `buf + i` was uint32_t
   arithmetic, `size` was an unbounded u64, and a null `buf` was accepted.

Found by the audit that ranks handler files by reference citations and reads the ones with zero:
`sync.cpp` has 34 handlers and 1 citation.

## What was measured

A probe reproduced each shape: the failed trywait printed a clobbered slot where the blocking wait left it
untouched, and the RNG wrap printed `0x00000010` against a true `0x100000010`.

## What proves the fix

`tests/event_flag_output.cpp` encodes every shape OLD and FIXED, plus the success path that must still
produce the value: **20 checks, 0 failures**. Full suite **60/60 (100%)**; `check-tests.sh` clean.
Game unchanged: 24.49 fps on RADV, zero errors.
