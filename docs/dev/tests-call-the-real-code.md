# The handler tests were decorative: they restated the code instead of calling it

## What was wrong

Five tests added over the previous rounds encoded the bug and the fix **as local copies of the arithmetic**:

```cpp
bool old_in_bounds(uint32_t buf, size_t n) { (void)buf; (void)n; return true; }
bool fixed_in_bounds(uint32_t buf, size_t n) { return uint64_t(buf) + n <= 0x100000000ull; }
```

Neither function is the one the handler calls. **Proven, not argued**: reverting the fix in
`runtime/src/lv2/sync.cpp` -- putting the `int32_t` overflow back into the real handler -- left
`semaphore_post` reporting `0 failures`. The test documented the fix without protecting it.

That is the same defect this project has chased since the dead-test audits, one layer further in: a check
that cannot fail is not a check.

## What was fixed

Two extractions, so the tests drive the real code:

- **`lv2::semaphore_post_fits(value, n, max)`** in `runtime/src/lv2/sync.h`. The handler calls it; the test
  calls it. Reverting it to `int32_t` now produces **3 failures**.
- **`guest::range_fits(base, size)` / `range_fits_nonnull`** in `runtime/include/runtime/guest_range.h`.
  Four handlers now share it (`prx.cpp`, `event.cpp`, `process.cpp`, `cellVdec.cpp`) instead of each
  repeating the 64-bit bound. Reverting it to `uint32_t` produces **6 failures**.

The second extraction is the better one: it removes a duplicated check *and* makes it testable. Four
handlers had the same guard written four times, which is why four of them had the same bug.

## What proves it

Each regression was reintroduced deliberately and the test caught it:

| reintroduced | test result |
|---|---|
| `int32_t` in `semaphore_post_fits` | `semaphore_post: 3 failures` |
| `uint32_t` in `range_fits` | `guest_range: 6 failures` |

With the real code in place: **63/63 (100%)**, `check-tests.sh` clean at 63 registered. Game unchanged:
**24.52 fps** on RADV, zero errors.

## What is still decorative

`prx_load_list`, `event_tryreceive`, `event_flag_output` and `vdec_get_picture` still restate their
arithmetic locally. They now have a real test covering the shared range check, which is the part that was
wrong in all four, but their own handler bodies remain untested. Recorded rather than hidden.
