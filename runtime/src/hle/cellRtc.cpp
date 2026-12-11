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

namespace hle {

namespace {

constexpr uint64_t RTC_MAGIC_OFFSET = 62135596800000000ull;  /* 1970-01-01 in ticks */

void fill_now(uint32_t p) {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    vm::write16(p + 0, static_cast<uint16_t>(tm.tm_year + 1900));
    vm::write16(p + 2, static_cast<uint16_t>(tm.tm_mon + 1));
    vm::write16(p + 4, static_cast<uint16_t>(tm.tm_mday));
    vm::write16(p + 6, static_cast<uint16_t>(tm.tm_hour));
    vm::write16(p + 8, static_cast<uint16_t>(tm.tm_min));
    vm::write16(p + 10, static_cast<uint16_t>(tm.tm_sec));
    vm::write32(p + 12, 0);
}

uint64_t now_ticks() {
    return static_cast<uint64_t>(std::time(nullptr)) * 1000000ull + RTC_MAGIC_OFFSET;
}

}  // namespace

HLE_FUNC(cellRtc, cellRtcGetCurrentClockLocalTime) {
    const uint32_t p = a32(ctx, 0);
    if (!p || !vm::range_mapped(p, 16)) return ret(ctx, static_cast<int32_t>(0x80010508));
    fill_now(p);
    ret(ctx, 0);
}

HLE_FUNC(cellRtc, cellRtcGetCurrentClock) {
    const uint32_t p = a32(ctx, 0);
    if (!p || !vm::range_mapped(p, 16)) return ret(ctx, static_cast<int32_t>(0x80010508));
    fill_now(p);
    ret(ctx, 0);
}

HLE_FUNC(cellRtc, cellRtcGetCurrentTick) {
    const uint32_t p = a32(ctx, 0);
    if (!p || !vm::range_mapped(p, 8)) return ret(ctx, static_cast<int32_t>(0x80010508));
    vm::write64(p, now_ticks());
    ret(ctx, 0);
}

HLE_FUNC(cellRtc, cellRtcSetTick) {
    const uint32_t p = a32(ctx, 0);
    const uint32_t src = a32(ctx, 1);
    if (!p || !src || !vm::range_mapped(p, 16) || !vm::range_mapped(src, 8))
        return ret(ctx, static_cast<int32_t>(0x80010508));
    const uint64_t ticks = vm::read64(src);
    const std::time_t secs = static_cast<std::time_t>((ticks - RTC_MAGIC_OFFSET) / 1000000ull);
    std::tm tm{};
    localtime_r(&secs, &tm);
    vm::write16(p + 0, static_cast<uint16_t>(tm.tm_year + 1900));
    vm::write16(p + 2, static_cast<uint16_t>(tm.tm_mon + 1));
    vm::write16(p + 4, static_cast<uint16_t>(tm.tm_mday));
    vm::write16(p + 6, static_cast<uint16_t>(tm.tm_hour));
    vm::write16(p + 8, static_cast<uint16_t>(tm.tm_min));
    vm::write16(p + 10, static_cast<uint16_t>(tm.tm_sec));
    vm::write32(p + 12, static_cast<uint32_t>(ticks % 1000000ull));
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
        return ret(ctx, static_cast<int32_t>(0x80010502));
    std::tm tm{};
    tm.tm_year = year - 1900;
    tm.tm_mon = month - 1;
    tm.tm_mday = day;
    tm.tm_hour = 12;
    const std::time_t t = mktime(&tm);
    ret(ctx, static_cast<int64_t>(t == -1 ? 0 : std::localtime(&t)->tm_wday));
}

}  // namespace hle
