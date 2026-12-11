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

## The guard only looked one way (2026-12-05)

`tools/check-tests.sh` compared the executables on disk against what ctest knew
about, and failed on an unregistered binary. It did not check the reverse, and
the reverse is the quieter failure: a test **registered** with ctest whose binary
is absent is reported by ctest as `Not Run`, not as a failure. The suite still
prints a row for it, the headline count still looks healthy, and the test does
not run.

That is not hypothetical. It happened twice in one session:

- a stale build of `main` had six registered-but-unbuilt tests (`write_paths`,
  `lwmutex_create`, `start_gate`, `host_write_invalidation`, `cellAudio`,
  `cellfiber_contract`), and ctest reported `88% passed, 5 tests failed` where
  all five were `Not Run`;
- `write_paths` was given a `WORKING_DIRECTORY` that CMake does not create, so on
  a fresh tree it was `Not Run` again -- the fix for one dead check reintroduced
  another.

Both are now caught at the source: the guard walks the registered list and fails
on any test whose executable is missing, skipping the entries that are scripts
rather than binaries (`lift_stamp`, `crash_stack`, `ppu_dispatch_table`,
`ppu_seed_forms`, `ppu_run_extent_table`, `export_coverage`,
`export_coverage_gate`, `check_tests`).

### What proves it

```
sh tools/check-tests.sh build            -> clean, exit 0
mv build/cellfiber_contract /tmp/        -> FAIL, exit 1, names cellfiber_contract
ctest -R check_tests (binary hidden)     -> check_tests (Failed)
restore                                  -> 65/65, exit 0
```

### The same shape in the port repository

The port has three tests in `tests/` that no build compiled -- the runtime's
CMakeLists cannot see that repository, and `tools/build.sh` builds only the
`ps3base` target. Compiling them turned up two defects in the tests themselves:
`test_store_edges.cpp` printed `ok: 0 edge cases` (it counted failures, not
checks) and its failure message had no `%s`, so a failure never named the case;
`test_vp_decompiler.cpp` printed `decompiled 0 programs` -- a literal zero where
`%d` with `produced` belonged.

`tools/run-tests.sh` now builds and runs all three, and refuses an exit code of 0
from a test that reports no work: `ok: 0 `, `decompiled 0 programs` or `FAILED` in
the output fails the run. Verified by making `checks++` a no-op -- `1 test(s)
failed`, exit 1.
