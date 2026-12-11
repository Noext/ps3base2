#include "runtime/rtc_datetime.h"
#include "common.h"

/* cellRtc: real-time clock. The title calls these while setting up a world and
 * takes an unimplemented one as a fatal condition, so they return real values
 * rather than zeros.
 * Reference: refs/rpcs3/rpcs3/Emu/Cell/Modules/cellRtc.cpp, cellRtc.h:25.
 *
 * CellRtcDateTime is seven fields, all big-endian:
 *   u16 year, month, day, hour, minute, second; u32 microsecond   (18 bytes)
 * CellRtcTick is one big-endian u64 counted in microseconds since 0001-01-01.
 */

#include <ctime>

namespace hle {

namespace {

constexpr uint64_t RTC_MAGIC_OFFSET = 62135596800000000ull;  /* 1970-01-01 in ticks */

/* The guard lives in the function that writes, both here and in fill_now: a composed
 * writer is still a writer, and the detector cannot see a guard one call frame up. */
bool write_date(uint32_t p, const std::tm& tm, uint32_t usec) {
    if (!vm::range_mapped(p, rtcdt::kDateTimeBytes)) return false;
    vm::write16(p + rtcdt::kYearOffset, static_cast<uint16_t>(tm.tm_year + 1900));
    vm::write16(p + rtcdt::kYearOffset + 2, static_cast<uint16_t>(tm.tm_mon + 1));
    vm::write16(p + rtcdt::kYearOffset + 4, static_cast<uint16_t>(tm.tm_mday));
    vm::write16(p + rtcdt::kYearOffset + 6, static_cast<uint16_t>(tm.tm_hour));
    vm::write16(p + rtcdt::kYearOffset + 8, static_cast<uint16_t>(tm.tm_min));
    vm::write16(p + rtcdt::kYearOffset + 10, static_cast<uint16_t>(tm.tm_sec));
    vm::write32(p + rtcdt::kMicrosecondOffset, usec);
    return true;
}

/* localtime, portably. The UCRT spells it localtime_s with the arguments
 * swapped and has no localtime_r; POSIX has the opposite. Both call sites in
 * this file go through here so the pair cannot drift. */
bool local_time(std::time_t t, std::tm& out) {
#ifdef _WIN32
    return localtime_s(&out, &t) == 0;
#else
    return localtime_r(&t, &out) != nullptr;
#endif
}

bool fill_now(uint32_t p) {
    /* The guard belongs HERE, not at the two call sites: a guard at every caller is a
     * convention the next caller breaks. Returns false when the caller structure does
     * not span what we write. */
    if (!vm::range_mapped(p, rtcdt::kDateTimeBytes)) return false;
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
    local_time(t, tm);
    return write_date(p, tm, 0);
    return true;
}

uint64_t now_ticks() {
    return static_cast<uint64_t>(std::time(nullptr)) * 1000000ull + RTC_MAGIC_OFFSET;
}

}  // namespace

HLE_FUNC(cellRtc, cellRtcGetCurrentClockLocalTime) {
    const uint32_t p = a32(ctx, 0);
    if (!p) return ret(ctx, static_cast<int32_t>(0x80010602));
    if (!fill_now(p)) return ret(ctx, static_cast<int32_t>(0x80010602));
    ret(ctx, 0);
}

HLE_FUNC(cellRtc, cellRtcGetCurrentClock) {
    const uint32_t p = a32(ctx, 0);
    if (!p) return ret(ctx, static_cast<int32_t>(0x80010602));
    if (!fill_now(p)) return ret(ctx, static_cast<int32_t>(0x80010602));
    ret(ctx, 0);
}

HLE_FUNC(cellRtc, cellRtcGetCurrentTick) {
    const uint32_t p = a32(ctx, 0);
    if (!p || !vm::range_mapped(p, 8)) return ret(ctx, static_cast<int32_t>(0x80010602));
    vm::write64(p, now_ticks());
    ret(ctx, 0);
}

HLE_FUNC(cellRtc, cellRtcSetTick) {
    const uint32_t p = a32(ctx, 0);
    const uint32_t src = a32(ctx, 1);
    if (!p || !src || !vm::range_mapped(p, rtcdt::kDateTimeBytes) || !vm::range_mapped(src, 8))
        return ret(ctx, static_cast<int32_t>(0x80010602));
    const uint64_t ticks = vm::read64(src);
    const std::time_t secs = static_cast<std::time_t>((ticks - RTC_MAGIC_OFFSET) / 1000000ull);
    std::tm tm{};
    local_time(secs, tm);
    if (!write_date(p, tm, static_cast<uint32_t>(ticks % 1000000ull))) return ret(ctx, static_cast<int32_t>(0x80010602));
    ret(ctx, 0);
}

HLE_FUNC(cellRtc, cellRtcGetDayOfWeek) {
    /* Signature: (s32 year, s32 month, s32 day) -> 0..6, Sunday is 0. */
    const int year = static_cast<int32_t>(a32(ctx, 0));
    const int month = static_cast<int32_t>(a32(ctx, 1));
    const int day = static_cast<int32_t>(a32(ctx, 2));
    if (month < 1 || month > 12 || day < 1 || day > 31)
        return ret(ctx, static_cast<int32_t>(0x80010602));
    std::tm tm{};
    tm.tm_year = year - 1900;
    tm.tm_mon = month - 1;
    tm.tm_mday = day;
    tm.tm_hour = 12;
    const std::time_t t = mktime(&tm);
    ret(ctx, static_cast<int64_t>(t == -1 ? 0 : std::localtime(&t)->tm_wday));
}

}  // namespace hle
