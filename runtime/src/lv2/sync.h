#pragma once

#include <cstdint>

namespace lv2 {

int64_t event_flag_set_bits(uint32_t id, uint64_t bits);

/* The decision sys_semaphore_post makes, pulled out of the handler so a test can
 * drive the REAL code rather than a copy of it. Returns false when the post must
 * be refused with CELL_EBUSY. `value` is the current count, `n` the number to add,
 * `max` the ceiling the semaphore was created with.
 *
 * The arithmetic is int64_t on purpose: max may be INT32_MAX (create only rejects
 * max <= 0), and `value + n` in int32_t overflowed to INT32_MIN at a full
 * semaphore -- the guard then compared a negative number, passed, and the count
 * went negative, which makes every later wait block forever. */
inline bool semaphore_post_fits(int32_t value, int32_t n, int32_t max) {
    return static_cast<int64_t>(value) + n <= max;
}
int64_t event_flag_set_bits_traced(uint32_t id, uint64_t bits, uint32_t from_lr, const char* who);

}