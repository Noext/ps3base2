# The commit_if merge test restated the loop; and a real overflow found while fixing it

## What was wrong with the test

`tests/commit_if_merge.cpp` said so in its own comment: *"Kept in sync by hand: the test is the
specification the fix has to satisfy."* It restated the merge loop rather than calling it, so a regression
in `reservation.cpp` could not fail it.

## What was fixed

`rsv::merge_bytes(dst, expected, data, size)` in `runtime/include/runtime/merge_bytes.h`. `commit_if` calls
it and the test calls it.

The test now allocates buffers of **exactly `size` bytes with no slack**, and the target is built with
`-fsanitize=address,undefined`. Without both, the failure this test exists for -- a read one past the end --
would stay inside the allocation and pass.

## What proves it

The 8-byte tail overread was reintroduced in the real loop. AddressSanitizer caught it **in the real
function**:

```
ERROR: AddressSanitizer: heap-buffer-overflow
READ of size 8 at 0x502000000051
    #1 rsv::merge_bytes(...) runtime/include/runtime/merge_bytes.h:37:9
    #2 main tests/commit_if_merge.cpp:44:34
```

Restored: `commit_if_merge: 0 failures`. Suite **64/64 (100%)**.

## A real defect found while doing this

Auditing which tests touch product code turned up `critpath.cpp:318`, which still had the guest-index
overflow the test was supposed to be protecting against:

```cpp
if (hdr && vm::range_mapped(hdr + 64 + idx * 16, 16)) {
```

`hdr + 64 + idx * 16` is `uint32_t`. With a large `idx` it wraps back into mapped space while the true
address is past 4 GiB, and `list_min` reads without checking. Fixed by computing the entry address in 64
bits and bounding it before narrowing.

`edge_consumer.cpp` was already correct -- it carries the same fix with a comment saying so. Only
`critpath.cpp` had been missed.

**The lesson:** the test that restated the loop named the three sites it was protecting, and one of them
was still broken. A test that cannot fail is also a test that stops you looking.
