# cellVdecGetPicture: the destination decision, extracted so a test can drive it

## What was wrong

The previous round fixed three defects in `cellVdecGetPicture` (a null destination returned `CELL_OK`
having delivered nothing; `buf + n` unchecked; a `size_t` length truncated into `pgw::write`'s `uint32_t`)
but the test that pinned them **restated the arithmetic locally**. Reverting the guards in the handler left
the test green.

## What was fixed

`vdec::destination_ok(buf, n)` in `runtime/include/runtime/vdec_dest.h`. The handler calls it and the test
calls it, so the test drives the real code.

## What proves it

All three guards were removed from the real function and the test caught it:

```
FAIL a null destination is refused
FAIL a null destination is refused even at size 0
FAIL a destination past 4 GiB is refused
FAIL one byte more is refused
FAIL a length over 4 GiB is refused
vdec_dest: 5 failures
```

Restored: `vdec_dest: 0 failures`. Full suite **64/64 (100%)**; `check-tests.sh` clean at 64 registered.
Game unchanged: **24.51 fps** on RADV, zero errors.

## The pattern, now applied three times

`semaphore_post_fits`, `range_fits`, `destination_ok`: each is a decision pulled out of a handler so a test
can call it. Each was verified by reintroducing the defect it guards. **A test that has never failed is a
test you have not tested.**

Still decorative: `prx_load_list`, `event_tryreceive`, `event_flag_output`. Their shared range check is now
real; their own handler bodies are not.
