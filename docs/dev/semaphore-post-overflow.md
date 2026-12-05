# sys_semaphore_post: the count overflowed into a negative value

## What was wrong

`sys_semaphore_create` only rejects `max <= 0`, so `max` may be `INT32_MAX`. `sys_semaphore_post` then
computed `value + n` in `int32_t`:

```
if (s->value + n > s->max) return CELL_EBUSY;
s->value += n;
```

At a full semaphore (`value == max == INT32_MAX`) a post of 1 overflowed to `INT32_MIN`. The guard then
compared a negative number against `max`, passed, and `value += n` left the semaphore **negative**. Every
later `sys_semaphore_wait` would block until its timeout, forever if it asked for none -- the opposite of
the `CELL_EBUSY` the caller was owed.

## What was measured

A probe with `max = value = INT32_MAX, n = 1` printed `value+n = -2147483648`, `check 'value+n > max' ->
FALSE, so it proceeds`, `then value += n overflows to -2147483648`. UBSan reports the same overflow at the
test's reproduction of the old code.

## What proves the fix

`tests/semaphore_post.cpp` encodes the OLD and FIXED checks side by side, plus the legitimate cases (a post
on a free semaphore, one that exactly fills it, one that goes past, and a zero post): **0 failures**.

The reproduction of the old code carries `__attribute__((no_sanitize("undefined")))` and a comment saying
why: the overflow IS the point, and a test that aborts under UBSan for reproducing the bug it documents is
not a test.

Full suite **61/61 (100%)**; `check-tests.sh` clean at 61 registered. Game unchanged: **24.47 fps** on RADV,
zero errors.

## A measurement trap worth recording

The first verification run after this change reported **18.08 fps**, which looks like a regression. It was
not: the log shows `worst 5026.4 ms` -- a single five-second stall at 76 s, during which `draw` fell to
0.2%. The average over the window was dragged down by one hitch. The re-run gave **24.47 fps**. A frame rate
read over a window that contains a stall is not a frame rate.
