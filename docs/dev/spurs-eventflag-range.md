# cellSpurs: two EventFlag getters read and wrote past the boundary

## What was measured

`cellSpursEventFlagGetDirection` and `cellSpursEventFlagGetClearMode` took `flag` and `out`,
checked only that both were non-null, then read `flag[EF_DIRECTION]` / `flag[EF_CLEAR_MODE]`
and wrote 4 bytes to `out`.

The sibling handlers in the **same family** guard both:

```
if (!vm::range_mapped(flag, EF_GUEST_SIZE) || !vm::range_mapped(bits_p, 2))
    return ret(ctx, SPURS_TASK_ERROR_PERM);   /* Wait / TryWait */
```

and the EventFlag **initialiser** guards `flag` with `range_mapped(flag, EF_GUEST_SIZE)` too.
So the pattern was established twice over in the same file, and these two were missed.

## Why this one matters more than the others

`cellSpurs` is the **most-cited module in the lifted tree**: 492 citations, against 30 for
`cellSaveData` and 12 for `sceNpTrophy`. A defect here is far more likely to be reached by a
title than the latent ones in the zero-cited modules.

I cannot say these two are reached: I did not measure which of the 492 citations call them.
What I can assert is that the module is heavily used and the guard was missing.

## What proves it

`g++ -std=c++20 -fsyntax-only` on `cellSpurs.cpp` against the real headers passes with both
guards. `ctest` 67/67.

## Method note

My scanner reported 13 "unguarded" writes in this file and only 2 were real. The other 11
were covered by a `range_mapped` on a **different line** -- `flag` is guarded once at the top
of the initialiser and every later write to it is safe. A per-line scan over-reports; the
defect is only real when the guard is missing on the path that reaches the write.