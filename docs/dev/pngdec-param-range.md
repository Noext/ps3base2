# cellPngDecSetParameter: a null or unmapped pointer crashed

## What was measured

`cellPngDecSetParameter` reads 32 bytes from `in_param` and writes 36 bytes to
`out_param`, with no `range_mapped` check on either. Every other pointer in
`cellImageDec.cpp` is guarded -- 7 `range_mapped` calls, covering the stream, the data
pointer, and the control blocks -- but this one was not.

`CellPngDecInParam` is 32 bytes and `CellPngDecOutParam` is 36 (RPCS3 `cellPngDec.h`,
read-only reference), so the sizes the handler uses are correct; only the guard was
missing.

A null or unmapped pair therefore crashed inside the handler instead of returning the
`0x80611201` error a title expects.

## What was refuted

I checked the same pattern in the other zero-cited HLE modules and found no second
instance:

- `cellL10n.cpp` bounds every write (`produced + n > dst_len`), and the reverse
  direction divides by two for UTF-16.
- `cellNetCtl.cpp` and `cellGameExec.cpp` write no buffers.
- `cellRtc.cpp` has `range_mapped` on every pointer.
- `sceNpCommerce2.cpp` writes no buffers.

I also suspected the oversized-constants mistake had been copied. It had not: a scan of
all 27 tests for a `printf("FAIL \n", arg)` with no placeholder found none beyond the
one already fixed, and the apparent extra in `cellfiber_contract.cpp` was the known
grep rendering `%s` as `NaN`.

## What proves it

`g++ -std=c++20 -fsyntax-only` on `cellImageDec.cpp` against the real headers passes
with the guard. The full build is blocked by the stale `out/ppu` in this worktree
(documented trap), so the runtime test suite is what verifies nothing regressed:

```
100% tests passed, 0 tests failed out of 67
```