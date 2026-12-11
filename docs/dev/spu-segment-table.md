# The SPU segment table wrapped to low guest memory

## What was wrong

Two handlers walk a guest-supplied segment table with the entry address computed in `uint32_t`:

```cpp
uint32_t e = out + i * 0x18;    // _sys_spu_image_get_segments
uint32_t e = segs + i * 0x18;   // sys_spu_thread_initialize
```

With a base near the top of the window and `i >= 1` the sum wraps **down** into mapped space while the true
address is past 4 GiB. `vm::write32` and `vm::read32` do no bounds check of their own, so the access lands in
low guest memory: the runtime **corrupts data it can still see** rather than faulting. Measured:

```
out = 0xFFFFFFF0
i=0  e=0xfffffff0  ok
i=1  e=0x00000008  true 0x100000008  <-- WRAPPED into low memory
i=2  e=0x00000020  true 0x100000020  <-- WRAPPED into low memory
```

This is the same class as the four `range_mapped` sites fixed earlier, and it is the fourth distinct file to
carry it.

## What was fixed

`spu::segment_fits(base, index)` and `spu::segment_address(base, index)` in `runtime/src/lv2/spu_segments.h`.
Both handlers call them. The address is computed in `uint64_t` and the whole entry is bounded before it is
narrowed.

## What proves it

The wrap was reintroduced in the real function and the test caught it:

```
FAIL segment 1 at a base near the top is refused
FAIL segment 2 there is refused
FAIL a full 32-segment table past 4 GiB is refused
FAIL and the real check refuses it
spu_segments: 4 failures
```

Restored: 0 failures. Clean build `cfg=0`, `build=0`, zero errors; **65/65 tests pass**; game **24.51 fps**,
zero errors.

## Scope, stated honestly

**This title never calls the SPU** -- 0 calls in 85 s, no `cellSpurs` imports -- so this defect was latent here
and the frame rate could not have moved. It is **not** latent for the other title that shares this runtime,
which is why it is fixed rather than noted.

`spu.cpp` was the last handler file with zero reference citations, and the audit method (rank by citations,
read the ones with none) has now been applied to every file it can reach.
