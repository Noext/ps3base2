# hooks.cpp list-table index arithmetic

## Bug

The list guard computed `table + count * 4` in `uint32_t`. A guest count of
`0x40000001` makes `count * 4 == 4`, so the address wraps back into the
mapped 32-bit guest window. `range_mapped()` then returns true and `read32()`
performs an unchecked host read at the wrong address.

## Proof

A standalone probe with `table = 0xd0000000` and that count printed:

```
wrapped sum = 0xd0000004
true address = 0x1d0000004 (past 4 GiB)
```

The old guard was therefore defeated by integer wrap. The fix promotes the
multiplication and addition to `uint64_t`, rejects addresses beyond 4 GiB,
then narrows only after the check.

## Verification

The list guard is instrumentation-only for Grove Street; the game still runs
at 24.47 fps on RADV with zero errors. The changed runtime builds cleanly.
