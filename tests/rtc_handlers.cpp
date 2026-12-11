/* ps3base -- cellRtc: the tick arithmetic and the time_t pair.
 *
 * Fiche docs/conformite/scan/rtc-impl.md: 1 tick = 1 microsecond since
 * 0001-01-01, MAGIC = 62135596800000000 marks the Unix epoch, and iTimeZone is
 * a MINUTE offset (540 = JST, 60/120 = CET/CEST), not a timezone name.
 *
 * These four handlers were absent (or, for GetTime_t/SetTime_t, just added
 * without a test): the import used to answer r3 = 0 without writing the caller's
 * value, so a title read its own uninitialised word as the time.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../runtime/src/hle/cellRtc.cpp"

namespace {
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
}

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
}

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {
int64_t call(ppu::Context& ctx, void (*fn)(ppu::Context&, uint8_t*), uint64_t a0 = 0,
             uint64_t a1 = 0, uint64_t a2 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}
uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }

constexpr uint64_t MAGIC = 62135596800000000ull;   /* 1970-01-01 in ticks */

void put_date(uint32_t ea, uint16_t y, uint16_t mo, uint16_t d, uint16_t h, uint16_t mi, uint16_t s,
              uint32_t us) {
    vm::write16(ea + 0, y);
    vm::write16(ea + 2, mo);
    vm::write16(ea + 4, d);
    vm::write16(ea + 6, h);
    vm::write16(ea + 8, mi);
    vm::write16(ea + 10, s);
    vm::write32(ea + 12, us);
}
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    const uint32_t date = vm::alloc(vm::Region::Stack, 0x20, 0x10);
    const uint32_t local = vm::alloc(vm::Region::Stack, 0x20, 0x10);
    const uint32_t tick = vm::alloc(vm::Region::Stack, 0x20, 0x8);
    const uint32_t t = vm::alloc(vm::Region::Stack, 0x20, 0x8);
    CHECK(date && local && tick && t, "guest memory allocated");

    /* ---- GetTick: 1970-01-01 is exactly MAGIC ---------------------------- */
    put_date(date, 1970, 1, 1, 0, 0, 0, 0);
    vm::write64(tick, 0);
    CHECK(low32(call(ctx, hle::hle_cellRtc_cellRtcGetTick, date, tick)) == 0, "GetTick -> CELL_OK");
    CHECK(vm::read64(tick) == MAGIC, "1970-01-01T00:00:00 is exactly MAGIC ticks");

    put_date(date, 1970, 1, 2, 0, 0, 0, 0);
    CHECK(low32(call(ctx, hle::hle_cellRtc_cellRtcGetTick, date, tick)) == 0, "GetTick(next day)");
    CHECK(vm::read64(tick) == MAGIC + 86400000000ull, "one day is 86400 s in microseconds");

    /* the microsecond field is carried through */
    put_date(date, 1970, 1, 1, 0, 0, 0, 123456);
    CHECK(low32(call(ctx, hle::hle_cellRtc_cellRtcGetTick, date, tick)) == 0, "GetTick(us)");
    CHECK(vm::read64(tick) == MAGIC + 123456ull, "the microsecond field reaches the tick");

    /* ---- SetTime_t / GetTime_t round-trip -------------------------------- */
    vm::write64(tick, 0);
    CHECK(low32(call(ctx, hle::hle_cellRtc_cellRtcSetTime_t, tick, 86400)) == 0,
          "SetTime_t(86400) -> CELL_OK");
    CHECK(vm::read64(tick) == MAGIC + 86400ull * 1000000ull, "SetTime_t adds the epoch offset");
    vm::write64(t, 0xDEADBEEF);
    CHECK(low32(call(ctx, hle::hle_cellRtc_cellRtcGetTime_t, tick, t)) == 0,
          "GetTime_t -> CELL_OK");
    CHECK(vm::read64(t) == 86400, "GetTime_t returns the same seconds");

    /* before the Unix epoch the answer is 0, not a wrapped 64-bit value */
    vm::write64(tick, MAGIC / 2);
    CHECK(low32(call(ctx, hle::hle_cellRtc_cellRtcGetTime_t, tick, t)) == 0,
          "GetTime_t before 1970 -> CELL_OK");
    CHECK(vm::read64(t) == 0, "a tick before the epoch answers 0, not a huge time_t");

    /* ---- ConvertUtcToLocalTime: the offset is MINUTES -------------------- */
    put_date(date, 2020, 6, 15, 12, 0, 0, 0);
    pgw::fill(local, 0, 0x20);
    CHECK(low32(call(ctx, hle::hle_cellRtc_cellRtcConvertUtcToLocalTime, 120 /*CEST*/, date, local)) == 0,
          "ConvertUtcToLocalTime(+120) -> CELL_OK");
    CHECK(vm::read16(local + 6) == 14, "+120 minutes moves 12:00 to 14:00");
    CHECK(vm::read16(local + 4) == 15, "the day does not roll over");

    put_date(date, 2020, 6, 15, 23, 30, 0, 0);
    CHECK(low32(call(ctx, hle::hle_cellRtc_cellRtcConvertUtcToLocalTime, 60, date, local)) == 0,
          "ConvertUtcToLocalTime(+60) at 23:30 -> CELL_OK");
    CHECK(vm::read16(local + 4) == 16 && vm::read16(local + 6) == 0,
          "23:30 + 60 minutes rolls to the NEXT day at 00:30");

    std::printf("rtc_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
