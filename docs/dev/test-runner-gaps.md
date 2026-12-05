# Five tests were built but never run; two targets could not build at all

## What was wrong

`ctest -N` listed **47** tests. The build tree held **48** executables. The gap
was two separate defects:

1. **Five real tests had `add_executable` but no `add_test`**: `pipeline_key`,
   `wgsl_map`, `command_ring`, `audio_ring`, `pipeline_cache`. They compiled and
   nobody ran them. `command_ring` is the one that would have caught the
   `CommandRing::push` overflow.
2. **`spu_live` and `sysutil` could not build**, so `ninja` failed and their
   checks never ran:
   - `sysutil` used the relative include dir `runtime/include`, which resolves
     against the build directory; under an out-of-tree build its sources cannot
     find `runtime/regions.h`.
   - `tests/spu_bench/bench.cpp` still referenced `t.stalled[tag]`,
     `t.tag_stat_count` and `st.lsa/list/remaining`. All three were renamed when
     the MFC stall state moved into `ListStallTable`/`ListCursor` and the tag
     status into `TagState`. The file had not been compiled since.
   - `spu_live` also linked the runtime objects, which call stb_image, without
     the `stb_image_impl.cpp` source or the `third_party/stb` include dir.

## What proves the fix

```
ninja        -> clean, no errors
ctest -j 4   -> 100% tests passed, 0 tests failed out of 55
```

55 registered tests, all passing, up from 43 that anyone could actually run at
the start of this work. `pipeline_cost` is deliberately **not** registered: it is
a benchmark whose exit code is its verdict, so registering it would make ctest
red by design.

`command_ring` now runs under ctest and passes -- it is the regression test for
the heap overflow fixed earlier in this branch.

The game is unchanged: 24.49 fps on RADV, zero errors.

## The lesson, third time

Section 7.5: three tests were never *compiled*. Section 7.12: two targets never
*linked*. This one: five tests were built but never *registered*. Each time the
suite looked green because the missing check was not in the list. The count of
registered tests is now checked against the count of executables, which is the
mechanical form of that check.
