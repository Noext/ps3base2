/* ps3base -- the guest system clock, as a decision a test can drive.
 *
 * sys_time_get_system_time returned a hardcoded 0. That is a fake success: it asserts the
 * system time is exactly the epoch, a value the console can never report, and a caller that
 * computes an interval gets zero every time. The fix routes it to the runtime's own clock --
 * but the clock's arithmetic lived inside the .cpp and could not be tested.
 *
 * The timebase runs at 80 MHz, and the guest clock starts one second past zero so that a
 * caller treating 0 as 'never set' still sees a live value.
 */
#ifndef PS3BASE_RUNTIME_LV2_CLOCK_H
#define PS3BASE_RUNTIME_LV2_CLOCK_H

#include <cstdint>

namespace lv2clock {

constexpr uint64_t kTimebaseHz = 80000000ull;
constexpr uint64_t kDivisor = kTimebaseHz / 1000000ull;   /* ticks per microsecond */
constexpr uint64_t kEpochUs = 1000000ull;                  /* the clock starts at one second */

/* Microseconds since start, as the guest sees them. Monotone in `now` when `start` is fixed. */
inline uint64_t from_timebase(uint64_t now, uint64_t start) {
    return (now - start) / kDivisor + kEpochUs;
}

}  // namespace lv2clock

#endif