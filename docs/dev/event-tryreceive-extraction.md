# sys_event_queue_tryreceive: the guards extracted, and a test that corrected me

## What was wrong

The previous round fixed three defects in `sys_event_queue_tryreceive` (a negative `size` returned CELL_OK
having received nothing; `arr + n * 32` wrapped in uint32_t; neither `arr` nor `number` validated) but the
test that pinned them **restated the arithmetic locally**. Reverting the guards in the handler left the test
green.

## What was fixed

`lv2::event_tryreceive_check(size, arr, number)` in `runtime/src/lv2/event.h`, returning 0 when the call may
proceed or the SCE error to return. The handler calls it and the test calls it.

## What it proved, including against me

Removing the `size < 0` and wrap guards from the real function produced **3 failures**:

```
FAIL a negative size is refused (the old code returned CELL_OK)
FAIL an array past 4 GiB is refused
FAIL two events there would cross 4 GiB and are refused
```

And the real function **corrected my test**: I had written that one 32-byte event at `0xffffffe0` must be
refused. It must not -- `[0xffffffe0, 0x100000000)` is exactly the last 32 bytes of the window, which is in
range. The test now asserts acceptance there and refusal for two events, which is the true boundary.

That is the value of driving the real code: a restated copy would have agreed with my mistake.

## What proves the fix

`event_tryreceive: 0 failures`. Full suite **64/64 (100%)**; `check-tests.sh` clean at 64 registered. Game
unchanged: **24.49 fps** on RADV, zero errors.

## Five decisions now extracted

`semaphore_post_fits`, `event_flag_writes_output`, `guest::range_fits`, `vdec::destination_ok`,
`event_tryreceive_check`. Each was verified by reintroducing its defect: 3, 5, 6, 5 and 3 failures.

Still decorative: `prx_load_list`.
