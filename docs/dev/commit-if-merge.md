# The commit_if merge could read past `size`

## What was wrong

`rsv::commit_if` merges the caller's data into guest memory 8 bytes at a time:

```c
for (uint32_t i = 0; i < size; i += 8) {
    std::memcpy(&want, data + i, 8);
    std::memcpy(&was, expected + i, 8);
    if (want == was) continue;
    for (uint32_t b = 0; b < 8; b++)
        if (data[i + b] != expected[i + b]) dst[i + b] = data[i + b];
}
```

With `size` not a multiple of 8 the last iteration reads `[size, size+7)` out of
both source buffers. All nine callers in this tree pass `size = 128`, so the loop
was safe **by luck, not by construction** -- a new caller with any other size
would read out of bounds with no warning.

## What was measured

Reproduced with the exact loop in isolation, buffers sized to exactly `size` = 20,
under AddressSanitizer:

```
ERROR: AddressSanitizer: heap-buffer-overflow
0x503000000087 is located 0 bytes after 20-byte region
#0 merge_old(unsigned char*, unsigned char const*, unsigned char const*, unsigned int)
```

A first attempt at the probe reported nothing: the compiler removed the merge
because its result was dead. The probe was rewritten to accumulate what it
writes, and then the overflow appeared. **A negative result from a probe whose
effect can be optimized away is not a result.**

## What proves the fix

The 8-byte body stops at the last whole word and the tail is merged byte by
byte, so nothing is read past `size`. `tests/commit_if_merge.cpp` checks every
size from 0 to 64 against a byte-wise reference and, under ASan, proves the
reads stay in bounds: **0 failures, no report at any size**.

All seven reservation tests still pass under ASan+UBSan, and the game is
unchanged: 24.47 fps on RADV, zero errors.
