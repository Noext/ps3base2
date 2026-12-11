/* ps3base -- the extent of a CellRtcDateTime, as a decision a test can drive.
 *
 * fill_now writes sixteen bytes in seven stores. The only guard lives in its two
 * callers, which is the shape this tree has already paid for once: a guard at every
 * call site is not a guard, it is a convention that the next caller breaks. The guard
 * belongs in the function that writes.
 *
 * Layout:
 *   +0x0 u16 year   +0x2 u16 month  +0x4 u16 day
 *   +0x6 u16 hour   +0x8 u16 minute +0xA u16 second
 *   +0xC u32 microsecond
 */
#ifndef PS3BASE_RUNTIME_RTC_DATETIME_H
#define PS3BASE_RUNTIME_RTC_DATETIME_H

#include <cstdint>

namespace rtcdt {

constexpr uint32_t kYearOffset = 0x0;
constexpr uint32_t kMicrosecondOffset = 0xC;
constexpr uint32_t kMicrosecondWidth = 4;

/* The structure ends after the microsecond word. */
constexpr uint32_t kDateTimeBytes = kMicrosecondOffset + kMicrosecondWidth;

inline bool date_time_fits(uint32_t mapped_bytes) { return mapped_bytes >= kDateTimeBytes; }

}  // namespace rtcdt

#endif