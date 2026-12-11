# _sys_prx_load_module_list: a fake success and an index wrap

## What was wrong

Two defects in one handler, found by reading the audit I had already run: `prx.cpp` cites **zero**
references while the rest of the runtime cites `refs/rpcs3`, and the handler had no validation on its
guest-supplied `count`.

1. **A negative count returned CELL_OK.** The loop `for (i = 0; i < count; i++)` does not iterate for
   `count < 0`, so the handler returned CELL_OK having loaded nothing. The caller is told its modules are
   in when they are not -- exactly what the repository's "never a fake success" rule forbids.
2. **The index arithmetic wrapped.** `list + i * 8` and `ids + i * 4` were computed in uint32_t. With
   `list = 0xfffffff8` and `i = 0x20000000`, the address wrapped back to `0xfffffff8` while the true
   address was past 4 GiB, and `vm::read64` does not bounds-check.

## What was measured

A standalone probe reproduced both shapes: the negative count printed "returns CELL_OK having done
nothing", and the wrap printed `list+i*8 = 0xfffffff8` with the true address past 4 GiB.

## What proves the fix

`tests/prx_load_list.cpp` encodes both shapes in OLD and FIXED form, plus a legitimate small list that
must still pass. 0 failures. `ninja` clean; full suite **57/57 (100%)**; `check-tests.sh` clean at 57
registered. The game is unchanged: 24.48 fps on RADV, zero errors.

This is the same guest-index class as `hooks.cpp`, `critpath.cpp` and `edge_consumer.cpp`, found by
re-reading an audit I had already run rather than by a new sanitizer sweep.
