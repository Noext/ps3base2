# sys_event_queue_tryreceive: a fake success, an index wrap, and two unvalidated pointers

## What was wrong

Three defects in one handler, all of the guest-index class this runtime has been bitten by before:

1. **A negative `size` returned `CELL_OK` having received nothing.** `for (n = 0; n < size; n++)` does not
   iterate for `size < 0`, so the handler reported success. Forbidden by the "never a fake success" rule.
2. **`arr + n * 32` was computed in `uint32_t`.** With `arr = 0xffffffe0` and a large `n` the address
   wrapped back into mapped space while the true address was past 4 GiB, and `vm::write64` does not
   bounds-check.
3. **Neither `arr` nor `number` was validated at all.**

Found by continuing the audit that found the `prx.cpp` and `process.cpp` defects: rank handler files by
reference citations, then read the ones with zero. `event.cpp` has 11 handlers and 0 citations.

## What was measured

A standalone probe reproduced all three: the negative size printed "returns CELL_OK having received
nothing", the wrap printed `0xffffffe0` against a true `0x1ffffffe0`, and the unvalidated `number` write is
visible in the source with no guard.

## What proves the fix

`tests/event_tryreceive.cpp` encodes each shape OLD and FIXED, plus a legitimate call that must still pass
(including a zero-size call, which needs no array). **0 failures.**

`ninja` clean; full suite **59/59 (100%)**; `check-tests.sh` clean at 59 registered. Game unchanged:
**24.48 fps on RADV, zero errors**. Latent for this title: 0 calls in 85 s.
