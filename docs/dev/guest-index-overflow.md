# Guest index arithmetic wrapped before the bounds check

## Bug

Three places compute a guest address from a guest-supplied index and only then
ask `range_mapped()` whether it is safe. In `uint32_t` that arithmetic wraps, so
the guard inspects a small, mapped address while the real address is past 4 GiB.
`vm::read32`/`vm::read64` do no bounds check of their own, so the guard is the
only defence and the arithmetic before it has to be right.

| site | expression | why it wraps |
|---|---|---|
| `hooks.cpp` | `table + count * 4` | `count = 0x40000001` makes `count * 4 == 4` |
| `critpath.cpp` | `c.c + 64 + c.b * 16` | `c.b` is guest r4; `0x10000000 * 16` overflows |
| `edge_consumer.cpp` | `j.arr + 8 * j.index` | `j.arr` is a guest word, `0xfffffff8` wraps |

`hooks.cpp` was fixed earlier (docs/dev/hooks-list-guard.md); this change covers
the other two.

## Proof

A probe printed both results before and after:

```
critpath: c.b=0x10000000 c.c=0x10000000 -> uint32 result 0x10000040
          true value 0x110000040, wraps: YES
edge_consumer: arr=0xfffffff8 8*index=524280 -> 0x0007fff0
          true value past 4 GiB, wraps: YES
```

`tests/guest_index_overflow.cpp` encodes each shape in its old and fixed form
and asserts that the old form's guard says "mapped" while the fixed form's says
no. It also checks a real index (c.b = 7) is still accepted, so the fix does not
break the legitimate path.

## Verification

`guest_index_overflow`: 0 failures. The game runs at 24.50 fps on RADV with zero
errors. Both `critpath` and `edge_consumer` guards are instrumentation-only for
this title, so behaviour is unchanged; the fix matters if either ever evaluates
a hostile index.
