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
