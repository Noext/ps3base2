#include "runtime/rtc_datetime.h"
#include "common.h"

/* cellRtc: real-time clock. The title calls these while setting up a world and
 * takes an unimplemented one as a fatal condition, so they return real values
 * rather than zeros.
 * Reference: refs/rpcs3/rpcs3/Emu/Cell/Modules/cellRtc.cpp, cellRtc.h:25.
 *
 * CellRtcDateTime is seven fields, all big-endian:
 *   u16 year, month, day, hour, minute, second; u32 microsecond   (16 bytes)
 * CellRtcTick is one big-endian u64 counted in microseconds since 0001-01-01.
 */

#include <ctime>

/* MinGW has no POSIX timegm/gmtime_r: it declares _mkgmtime and gmtime_s
 * instead, and the first UWP configure died on exactly these three symbols
 * (cellRtc.cpp:142, :164, :168). The semantics are the same -- UTC, no host
 * timezone, no locale. */
#if defined(_WIN32)
#  define timegm _mkgmtime
static inline std::tm* gmtime_r(const std::time_t* t, std::tm* out) {
    return gmtime_s(out, t) == 0 ? out : nullptr;
}
#endif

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
    if (!p || !vm::range_mapped(p, 16)) return ret(ctx, static_cast<int32_t>(0x80010602));
    if (!fill_now(p)) return ret(ctx, static_cast<int32_t>(0x80010602));
    ret(ctx, 0);
}

HLE_FUNC(cellRtc, cellRtcGetCurrentClock) {
    const uint32_t p = a32(ctx, 0);
    if (!p || !vm::range_mapped(p, 16)) return ret(ctx, static_cast<int32_t>(0x80010602));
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

/* cellRtcGetTime_t( const CellRtcTick* tick, time_t* pTime ) and
 * cellRtcSetTime_t( CellRtcTick* tick, time_t time ).
 * Fiche scan/rtc-impl.md : 1 tick = 1 microseconde, epoque 0001-01-01, et
 * MAGIC = 62135596800000000 separate the Unix epoch from it. Both were absent,
 * so the loader answered r3 = 0 (CELL_OK) without writing the caller's value --
 * a title asking the time got its own uninitialised word back. */
HLE_FUNC(cellRtc, cellRtcGetTime_t) {
    const uint32_t tick_ea = a32(ctx, 0), out = a32(ctx, 1);
    if (!tick_ea || !out || !vm::range_mapped(tick_ea, 8) || !vm::range_mapped(out, 8))
        return ret(ctx, static_cast<int32_t>(0x80010601));
    const uint64_t ticks = vm::read64(tick_ea);
    /* Before the Unix epoch the difference is negative; clamp at zero rather
     * than wrap a 64-bit subtraction into a huge time_t. */
    const uint64_t secs = ticks > RTC_MAGIC_OFFSET ? (ticks - RTC_MAGIC_OFFSET) / 1000000ull : 0;
    vm::write64(out, secs);
    ret(ctx, 0);
}

HLE_FUNC(cellRtc, cellRtcSetTime_t) {
    const uint32_t tick_ea = a32(ctx, 0);
    const uint64_t time = a64(ctx, 1);
    if (!tick_ea || !vm::range_mapped(tick_ea, 8)) return ret(ctx, static_cast<int32_t>(0x80010601));
    vm::write64(tick_ea, RTC_MAGIC_OFFSET + time * 1000000ull);
    ret(ctx, 0);
}

/* cellRtcGetTick( const CellRtcDateTime* pDate, CellRtcTick* pTick ) and
 * cellRtcConvertUtcToLocalTime( s32 iTimeZone, const CellRtcDateTime* pUtc,
 *                               CellRtcDateTime* pLocal ).
 * Fiche scan/rtc-impl.md : 1 tick = 1 us depuis 0001-01-01, et iTimeZone est un
 * decalage en MINUTES (540 = JST, 60/120 = CET/CEST), pas un nom de fuseau.
 * GetTick passait par la branche non resolue : r3=0 sans ecrire la sortie. */
HLE_FUNC(cellRtc, cellRtcGetTick) {
    const uint32_t date = a32(ctx, 0), tick_ea = a32(ctx, 1);
    if (!date || !tick_ea || !vm::range_mapped(date, 16) || !vm::range_mapped(tick_ea, 8))
        return ret(ctx, static_cast<int32_t>(0x80010601));
    std::tm tm{};
    tm.tm_year = static_cast<int>(vm::read16(date + 0) - 1900);
    tm.tm_mon = static_cast<int>(vm::read16(date + 2) - 1);
    tm.tm_mday = static_cast<int>(vm::read16(date + 4));
    tm.tm_hour = static_cast<int>(vm::read16(date + 6));
    tm.tm_min = static_cast<int>(vm::read16(date + 8));
    tm.tm_sec = static_cast<int>(vm::read16(date + 10));
    const std::time_t secs = timegm(&tm);   /* UTC, no host timezone involved */
    if (secs == static_cast<std::time_t>(-1)) return ret(ctx, static_cast<int32_t>(0x80010601));
    const uint64_t ticks =
        RTC_MAGIC_OFFSET + static_cast<uint64_t>(secs) * 1000000ull + vm::read32(date + 12);
    vm::write64(tick_ea, ticks);
    ret(ctx, 0);
}

HLE_FUNC(cellRtc, cellRtcConvertUtcToLocalTime) {
    const int32_t tz_minutes = s32(ctx, 0);
    const uint32_t utc = a32(ctx, 1), local = a32(ctx, 2);
    if (!utc || !local || !vm::range_mapped(utc, 16) || !vm::range_mapped(local, 16))
        return ret(ctx, static_cast<int32_t>(0x80010601));
    /* The offset is minutes: add it to the seconds field arithmetic through a
     * tick, so day/month rollover is the calendar's job rather than ours. */
    std::tm tm{};
    tm.tm_year = static_cast<int>(vm::read16(utc + 0) - 1900);
    tm.tm_mon = static_cast<int>(vm::read16(utc + 2) - 1);
    tm.tm_mday = static_cast<int>(vm::read16(utc + 4));
    tm.tm_hour = static_cast<int>(vm::read16(utc + 6));
    tm.tm_min = static_cast<int>(vm::read16(utc + 8));
    tm.tm_sec = static_cast<int>(vm::read16(utc + 10));
    std::time_t secs = timegm(&tm);
    if (secs == static_cast<std::time_t>(-1)) return ret(ctx, static_cast<int32_t>(0x80010601));
    secs += static_cast<std::time_t>(tz_minutes) * 60;
    std::tm out{};
    gmtime_r(&secs, &out);
    vm::write16(local + 0, static_cast<uint16_t>(out.tm_year + 1900));
    vm::write16(local + 2, static_cast<uint16_t>(out.tm_mon + 1));
    vm::write16(local + 4, static_cast<uint16_t>(out.tm_mday));
    vm::write16(local + 6, static_cast<uint16_t>(out.tm_hour));
    vm::write16(local + 8, static_cast<uint16_t>(out.tm_min));
    vm::write16(local + 10, static_cast<uint16_t>(out.tm_sec));
    vm::write32(local + 12, vm::read32(utc + 12));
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
