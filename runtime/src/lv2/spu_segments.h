#pragma once

#include <cstdint>

/* Whether a segment-table write fits inside the 4 GiB guest window.
 *
 * Both `_sys_spu_image_get_segments` and `sys_spu_thread_initialize` walk a
 * guest segment table with `base + i * 0x18` computed in uint32_t. With a base
 * near the top of the window and i >= 1 the sum wraps to a LOW, MAPPED address
 * while the true address is past 4 GiB. vm::write32 and vm::read32 do no bounds
 * check of their own, so the access lands in low guest memory -- corrupting it
 * silently instead of faulting.
 *
 * A test that restates this arithmetic locally passes with the bug reintroduced
 * in spu.cpp. That is why the decision lives here. */
namespace spu {

/* Each segment entry is 0x18 bytes. */
constexpr uint64_t kSegmentBytes = 0x18;

/* True when segment `index` of a table at `base` lies wholly inside the guest
 * window. Widened to uint64_t before the addition, which is the whole point. */
inline bool segment_fits(uint32_t base, uint32_t index) {
    const uint64_t entry = uint64_t(base) + uint64_t(index) * kSegmentBytes;
    return entry + kSegmentBytes <= 0x100000000ull;
}

/* The narrowed address, valid only when segment_fits() is true. */
inline uint32_t segment_address(uint32_t base, uint32_t index) {
    return static_cast<uint32_t>(uint64_t(base) + uint64_t(index) * kSegmentBytes);
}

}  // namespace spu
