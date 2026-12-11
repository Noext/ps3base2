#pragma once

#include <cstdint>

/* "Does this guest range fit inside the 4 GiB guest window?"
 *
 * Four handlers now ask this question, and every one of them got it wrong the
 * same way: the arithmetic was done in uint32_t, so a base near the top of the
 * window plus a size wrapped back into mapped space while the true address was
 * past 4 GiB -- and the accessors (vm::read32, pgw::write, rsv::store_range) do
 * not bounds-check. The guard then inspected a small, mapped address and the
 * access went wherever it liked.
 *
 * The check is a function, not a line repeated four times, for one reason: a
 * test can call it. A test that restates the arithmetic locally passes with the
 * bug reintroduced in the handler -- it documents the fix without protecting
 * it. That happened here, and the extraction is the correction.
 *
 * Both operands are widened to uint64_t before the addition, which is the whole
 * point: `uint64_t(base) + size` cannot wrap for any uint32_t base and any
 * size_t size that a caller could pass. */
namespace guest {

/* The guest address space is 4 GiB wide. */
constexpr uint64_t kWindow = 0x100000000ull;

/* True when [base, base + size) lies inside the guest window. A zero size is
 * always in range, including at base 0: nothing is accessed. */
inline bool range_fits(uint32_t base, uint64_t size) {
    return uint64_t(base) + size <= kWindow;
}

/* True when the range fits AND the base is non-null. Use this where a null
 * destination is an argument error rather than a legal no-op. */
inline bool range_fits_nonnull(uint32_t base, uint64_t size) {
    return base != 0 && range_fits(base, size);
}

}  // namespace guest
