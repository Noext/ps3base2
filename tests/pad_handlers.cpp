/* ps3base -- the cellPad handlers, through the handler itself.
 *
 * audit/pad.md: three of these were missing entirely and answered r3 = 0 with
 * the caller's structure untouched; GetInfo left 648 bytes of garbage and an
 * uninitialised now_connect, which a title loops on at boot. The header-level
 * test (tests/sysio.cpp) cannot see any of that: it drives PadState, not the
 * handler and not the guest buffer.
 *
 * Properties checked here, against scan/pad-remaining.json:
 *   1. GetInfo zeroes 648 bytes, reports the RAW max_connect, and a real
 *      now_connect; the bytes past the 124-byte header are zero, not garbage;
 *   2. GetCapabilityInfo zeroes 128 bytes and puts the mask in info[0] ONLY;
 *   3. InfoPressMode / InfoSensorMode answer 1 for a standard pad, and
 *      NO_DEVICE for a port past the clamped max;
 *   4. a port >= 127 is INVALID_PARAMETER everywhere.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../runtime/src/hle/cellPad.cpp"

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

/* The host pad: this test never presses anything, so an empty poll is right. */
namespace host {
void poll_pad(uint16_t* buttons) {
    if (buttons) buttons[0] = buttons[1] = 0;
}
}

/* The services cellPad.cpp reaches for that a handler test must not pull in. */
namespace loader {
ProcessInfo g_process{};
}
namespace ppu {
uint64_t timebase() { return 0; }
}
namespace hle {
namespace msgdialog {
void on_pad(const uint16_t*) {}
}
}

/* The pad hotkey drives the diagnostic overlay, which lives in its own
 * translation unit. This test does not link it: these four symbols are the
 * whole surface cellPad.cpp uses, and stubbing them keeps the test about the
 * pad bytes rather than about the overlay's state machine. */
namespace gpu::overlay {
int g_test_level = 0;
int level() { return g_test_level; }
void cycle_level() { g_test_level = (g_test_level + 1) & 3; }
bool persist() { return true; }
bool fps_enabled() { return g_test_level != 0; }
}  // namespace gpu::overlay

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
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    const uint32_t info = vm::alloc(vm::Region::Stack, 0x400, 0x10);
    const uint32_t cap = vm::alloc(vm::Region::Stack, 0x200, 0x10);
    CHECK(info && cap, "guest memory for the two structures");

    CHECK(low32(call(ctx, hle::hle_sys_io_cellPadInit, 2)) == 0, "cellPadInit(2) -> CELL_OK");

    /* ---- 1. GetInfo: 648 bytes, raw max_connect, real now_connect ------- */
    {
        std::memset(vm::ptr(info), 0xEE, 0x400);   /* garbage everywhere */
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadGetInfo, info)) == 0, "GetInfo -> CELL_OK");
        CHECK(vm::read32(info + 0) == 2, "max_connect is the RAW value asked for (2)");
        CHECK(vm::read32(info + 4) == 1, "now_connect counts the one reported pad");
        CHECK(vm::read32(info + 8) == 1, "system_info is 0x1");
        CHECK(vm::read32(info + hle::sysio::PAD_INFO2_PORT_STATUS) != 0, "port 0 is reported connected");
        /* past the 124-byte header the console's memset leaves zeros */
        CHECK(vm::read32(info + 124) == 0, "byte 124 and beyond are zeroed, not garbage");
        CHECK(vm::read32(info + 640) == 0, "the tail of the 648 is zeroed");
    }

    /* ---- 2. GetCapabilityInfo: mask in info[0] only --------------------- */
    {
        std::memset(vm::ptr(cap), 0xEE, 0x200);
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadGetCapabilityInfo, 0, cap)) == 0,
              "GetCapabilityInfo -> CELL_OK");
        CHECK(vm::read32(cap) != 0, "info[0] carries the capability mask");
        CHECK(vm::read32(cap + 4) == 0, "info[1] is zero, not the caller's garbage");
        CHECK(vm::read32(cap + 124) == 0, "the last word of the 128 is zero");
    }

    /* ---- 2b. GetDataExtra: the ordinary read plus the BD/CEC words ------- */
    {
        const uint32_t data = vm::alloc(vm::Region::Stack, 0x100, 0x10);
        const uint32_t devtype = vm::alloc(vm::Region::Stack, 0x10, 0x10);
        std::memset(vm::ptr(data), 0xEE, 0x100);
        vm::write32(devtype, 0xDEADBEEF);
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadGetDataExtra, 0, devtype, data)) == 0,
              "GetDataExtra -> CELL_OK");
        CHECK(vm::read32(devtype) == hle::sysio::PAD_DEV_TYPE_STANDARD,
              "device_type is CELL_PAD_DEV_TYPE_STANDARD, not the caller's seed");
        CHECK(vm::read16(data + 4 + 24 * 2) == 0 && vm::read16(data + 4 + 25 * 2) == 0,
              "the two BD/CEC words are zeroed");
        CHECK(vm::read16(data + 4 + 1 * 2) != 0,
              "the ordinary button block is filled, so the read really happened");
    }

    /* ---- 2c. PeriphGetInfo: 180 bytes, six arrays, pclass zero ----------- */
    {
        const uint32_t pi = vm::alloc(vm::Region::Stack, 0x200, 0x10);
        std::memset(vm::ptr(pi), 0xEE, 0x200);
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadPeriphGetInfo, pi)) == 0,
              "PeriphGetInfo -> CELL_OK");
        CHECK(vm::read32(pi + 0) == 2, "max_connect is the RAW value (2)");
        CHECK(vm::read32(pi + 4) == 1, "now_connect counts the reported pad");
        CHECK(vm::read32(pi + 8) == 0, "system_info is 0, not 1: 1 means a pad is intercepted");
        CHECK(vm::read32(pi + hle::sysio::PAD_PERIPH_PCLASS_TYPE) == 0,
              "pclass_type[0] (offset 124) is zero for a standard pad");
        CHECK(vm::read32(pi + 179 - 3) == 0, "the tail of the 180 bytes is zeroed");
    }

    /* ---- 2d. PeriphGetData: 140 bytes, pclass zero, port rule 7 ---------- */
    {
        const uint32_t pd = vm::alloc(vm::Region::Stack, 0x100, 0x10);
        std::memset(vm::ptr(pd), 0xEE, 0x100);
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadPeriphGetData, 0, pd)) == 0,
              "PeriphGetData(0) -> CELL_OK");
        CHECK(vm::read32(pd + 0) == 0 && vm::read32(pd + 4) == 0,
              "pclass_type and pclass_profile are zero for a standard pad");
        CHECK(vm::read32(pd + 8) == 8, "the embedded CellPadData carries len 8 (no press mode)");
        /* the stricter port rule of this function: 7 is INVALID_PARAMETER, not
         * NO_DEVICE, because the reference tests against 7 here and 127 in
         * GetData */
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadPeriphGetData, 7, pd)) ==
                  static_cast<uint32_t>(hle::sysio::PAD_ERROR_INVALID_PARAMETER),
              "PeriphGetData(7) is INVALID_PARAMETER (the port rule is 7, not 127)");
    }

    /* ---- 2d-bis. `len == 0`: what a disconnected port answers, and what a
     * connected one never reports ---------------------------------------------
     *
     * docs/conformite/01-ecarts.md 7.1 lists CELL_PAD_LEN_NO_CHANGE (0) among
     * the lengths a console reports: RPCS3 returns it for a pad whose buttons
     * did not change (refs/.../cellPad.cpp:556-565), and sysio_hle.h:455-470
     * says in writing that this runtime does not reproduce it. That deviation
     * had no test, so nothing stopped the length selection from being "fixed"
     * into a 0 by the next edit. Both directions are pinned here.
     *
     * (a) A PORT WITH NO PAD. cellPadInit(2) reports one pad, on port 0
     *     (PadState::connected); port 1 is inside the range and has no device,
     *     so the answer is not_an_error(NO_DEVICE) = 0x80121107 and the caller's
     *     CellPadData is not written at all -- the reference returns before it
     *     fills the structure (:721). A caller that seeded len = 0 still reads
     *     0 afterwards: that is the only sense in which "len is 0" is
     *     observable here, and it means "nothing was reported", never "nothing
     *     changed".
     *
     * (b) THE PORT WITH THE HOST PAD. A neutral frame reports a well-formed 8,
     *     never 0, with the header word and the zeroed tail that go with it;
     *     PRESS_ON gives 20 and SENSOR_ON 24. This is the deliberate deviation
     *     stated as a property of the handler, not only of PadState. */
    {
        const uint32_t gd = vm::alloc(vm::Region::Stack, 0x100, 0x10);

        /* (a) the port with no pad behind it */
        std::memset(vm::ptr(gd), 0, 0x100);
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadGetData, 1, gd)) ==
                  static_cast<uint32_t>(hle::sysio::PAD_ERROR_NO_DEVICE),
              "GetData(port 1, no pad there) -> not_an_error(NO_DEVICE) 0x80121107");
        CHECK(vm::read32(gd) == 0,
              "the refused read leaves len at 0: no report was made, nothing changed");
        std::memset(vm::ptr(gd), 0xEE, 0x100);
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadGetData, 1, gd)) ==
                  static_cast<uint32_t>(hle::sysio::PAD_ERROR_NO_DEVICE),
              "the same NO_DEVICE on a buffer seeded with 0xEE");
        CHECK(vm::read32(gd) == 0xEEEEEEEEu && vm::read16(gd + 4) == 0xEEEEu,
              "and not one byte of the CellPadData is written (the reference returns before writing)");
        CHECK(vm::read32(gd + 4 + 63 * 2) == 0xEEEEEEEEu,
              "including the last word of the 132-byte structure");

        /* (b) the port with the host pad on it */
        CHECK(hle::sysio::PadState::data_len(0) == hle::sysio::PAD_LEN_CHANGE_DEFAULT,
              "no port setting selects CELL_PAD_LEN_CHANGE_DEFAULT (8)");
        CHECK(hle::sysio::PadState::data_len(0) != hle::sysio::PAD_LEN_NO_CHANGE,
              "the deliberate deviation: PAD_LEN_NO_CHANGE (0) is defined and never returned");
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadGetData, 0, gd)) == 0,
              "GetData(port 0) -> CELL_OK");
        CHECK(vm::read32(gd) == 8, "a neutral frame reports len 8, not 0");
        CHECK(vm::read16(gd + 4 + 1 * 2) == ((0x7u << 4) | 4u),
              "button[1] is the header word (0x7 << 4) | min(len / 2, 15) = 0x74");
        CHECK(vm::read16(gd + 4 + 4 * 2) == 0x80 && vm::read16(gd + 4 + 7 * 2) == 0x80,
              "the two sticks rest at 0x80 in the words that are reported");
        CHECK(vm::read16(gd + 4 + 8 * 2) == 0 && vm::read16(gd + 4 + 31 * 2) == 0,
              "every word past len is zeroed, not the caller's 0xEE");

        /* The length follows the setting, and the header word repeats it;
         * SENSOR_ON wins when both bits are set. */
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadSetPortSetting, 0,
                         hle::sysio::PAD_SETTING_PRESS_ON)) == 0,
              "SetPortSetting(0, PRESS_ON) -> CELL_OK");
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadGetData, 0, gd)) == 0 &&
                  vm::read32(gd) == 20,
              "PRESS_ON reports len 20");
        CHECK(vm::read16(gd + 4 + 1 * 2) == ((0x7u << 4) | 10u),
              "and the header word becomes 0x7A");
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadSetPortSetting, 0,
                         hle::sysio::PAD_SETTING_PRESS_ON |
                             hle::sysio::PAD_SETTING_SENSOR_ON)) == 0,
              "SetPortSetting(0, PRESS_ON | SENSOR_ON) -> CELL_OK");
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadGetData, 0, gd)) == 0 &&
                  vm::read32(gd) == 24,
              "SENSOR_ON wins and reports len 24");
        CHECK(vm::read16(gd + 4 + 1 * 2) == ((0x7u << 4) | 12u),
              "and the header word becomes 0x7C");
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadSetPortSetting, 0, 0)) == 0,
              "SetPortSetting(0, 0) restores the default");
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadGetData, 0, gd)) == 0 &&
                  vm::read32(gd) == 8,
              "and the next read is back to len 8");
    }

    /* ---- 2e. RawData validates and writes nothing; the IIR filter clamps -- */
    {
        const uint32_t raw = vm::alloc(vm::Region::Stack, 0x100, 0x10);
        std::memset(vm::ptr(raw), 0xEE, 0x100);
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadGetRawData, 0, raw)) == 0,
              "GetRawData(port 0) -> CELL_OK");
        CHECK(vm::read32(raw) == 0xEEEEEEEEu,
              "GetRawData writes NOTHING -- the reference's memcpy is commented out");
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadGetRawData, 0, 0)) ==
                  static_cast<uint32_t>(hle::sysio::PAD_ERROR_INVALID_PARAMETER),
              "GetRawData with a null buffer is INVALID_PARAMETER");
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadFilterIIRInit, 0, 0)) ==
                  static_cast<uint32_t>(hle::sysio::PADFILTER_ERROR_INVALID_PARAMETER),
              "FilterIIRInit(NULL) is PADFILTER INVALID_PARAMETER (0x80121401)");
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadFilterIIRFilter, 0, 5000)) == 1023,
              "FilterIIRFilter clamps 5000 to 1023");
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadFilterIIRFilter, 0, 300)) == 300,
              "and passes 300 through");
    }

    /* ---- 2f. the four LDD entries: no slot, no handle -------------------- */
    {
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadLddRegisterController)) ==
                  static_cast<uint32_t>(hle::sysio::PAD_ERROR_TOO_MANY_DEVICES),
              "LddRegisterController -> TOO_MANY_DEVICES (0x80121109), no free LDD slot");
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadLddGetPortNo, 0)) ==
                  static_cast<uint32_t>(hle::sysio::PAD_ERROR_FATAL),
              "LddGetPortNo(0) -> FATAL: handle 0 is not an LDD pad");
        /* the other three answer NO_DEVICE on the reference, and validate their
         * arguments FIRST -- (0,0) is an argument error, not a missing device */
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadLddDataInsert, 0, 0)) ==
                  static_cast<uint32_t>(hle::sysio::PAD_ERROR_INVALID_PARAMETER),
              "LddDataInsert(0, NULL) -> INVALID_PARAMETER (argument checked first)");
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadLddUnregisterController, 0)) ==
                  static_cast<uint32_t>(hle::sysio::PAD_ERROR_NO_DEVICE),
              "LddUnregisterController(0) -> NO_DEVICE (the reference's answer)");
        CHECK(low32(call(ctx, hle::hle_sys_io_cellPadLddUnregisterController, -1)) ==
                  static_cast<uint32_t>(hle::sysio::PAD_ERROR_INVALID_PARAMETER),
              "LddUnregisterController(-1) -> INVALID_PARAMETER");
    }

    /* ---- 3. InfoPressMode / InfoSensorMode answer 1 for a standard pad -- */
    CHECK(low32(call(ctx, hle::hle_sys_io_cellPadInfoPressMode, 0)) == 1,
          "InfoPressMode(port 0) -> 1");
    CHECK(low32(call(ctx, hle::hle_sys_io_cellPadInfoSensorMode, 0)) == 1,
          "InfoSensorMode(port 0) -> 1");
    CHECK(low32(call(ctx, hle::hle_sys_io_cellPadInfoPressMode, 1)) == 0x80121107u,
          "a port past max_connect is NO_DEVICE");
    CHECK(low32(call(ctx, hle::hle_sys_io_cellPadInfoPressMode, 127)) == static_cast<uint32_t>(hle::sysio::PAD_ERROR_INVALID_PARAMETER),
          "port 127 is INVALID_PARAMETER");
    CHECK(low32(call(ctx, hle::hle_sys_io_cellPadGetCapabilityInfo, 127, cap)) == static_cast<uint32_t>(hle::sysio::PAD_ERROR_INVALID_PARAMETER),
          "GetCapabilityInfo(127) is INVALID_PARAMETER");

    std::printf("pad_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
