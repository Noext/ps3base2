/* ps3base -- cellMic, the nine exports ssx imports, through the handlers.
 *
 * Fiche /tmp/opencode/fiches/mic-impl.md. Contract checked here, one CHECK per
 * clause:
 *
 *   Init/End are software: Init -> CELL_OK, a second Init -> ALREADY_INIT
 *   (0x80140101), End -> CELL_OK, End without Init -> NOT_INIT (0x80140103).
 *   Every device call with no slot registered -> DEVICE_NOT_FOUND (0x8014010e),
 *   and the caller's buffer keeps every byte (the error comes before any write).
 *   GetSignalState/SetSignalAttr test the POINTER before init: with a null
 *   value before Init they answer PARAM (0x80140104), not NOT_INIT.
 *   Read(0, NULL, n) without a device is DEVICE_NOT_FOUND, not 0: the null
 *   check is after the device check (fiche 8.4, trap 1).
 *   IsAttached answers the device table -- 0 without a microphone, for any
 *   dev_num and with or without Init -- where RPCS3 returns a constant 1.
 *   Every error leaves r3 as a sign-extended 32-bit code.
 *   All nine are registered under the module the imports name: "cellMic".
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

/* In the tree this line is ../runtime/src/hle/cellMic.cpp, as in
 * tests/mouse_handlers.cpp; here both files sit in /tmp/opencode/work/mic. */
#include "cellMic.cpp"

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

constexpr uint32_t ALREADY_INIT = 0x80140101u;
constexpr uint32_t NOT_INIT = 0x80140103u;
constexpr uint32_t PARAM = 0x80140104u;
constexpr uint32_t DEVICE_NOT_FOUND = 0x8014010eu;
constexpr uint32_t SEED = 0xEEEEEEEEu;
/* An address in the top 64 KiB of the guest space: outside every region vm
 * maps, so range_mapped is false and a write there would fault. */
constexpr uint32_t UNMAPPED = 0xFFFF0000u;
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx{};
    const uint32_t buf = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t value = vm::alloc(vm::Region::Stack, 0x10, 0x10);
    CHECK(buf && value, "guest memory allocated");

    /* ---- before Init: init is the first check of six handlers ------------- */
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicOpen, 0, 48000)) == NOT_INIT,
          "cellMicOpen before Init -> NOT_INIT");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicClose, 0)) == NOT_INIT,
          "cellMicClose before Init -> NOT_INIT");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicStart, 0)) == NOT_INIT,
          "cellMicStart before Init -> NOT_INIT");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicRead, 0, buf, 256)) == NOT_INIT,
          "cellMicRead before Init -> NOT_INIT");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicGetSignalState, 0, 0, value)) == NOT_INIT,
          "cellMicGetSignalState before Init -> NOT_INIT");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicSetSignalAttr, 0, 0, value)) == NOT_INIT,
          "cellMicSetSignalAttr before Init -> NOT_INIT");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicEnd)) == NOT_INIT,
          "cellMicEnd without Init -> NOT_INIT");

    /* The pointer is checked before init in these two (:1161-1162, :1137). */
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicGetSignalState, 0, 0, 0)) == PARAM,
          "GetSignalState(null value) before Init -> PARAM, not NOT_INIT");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicSetSignalAttr, 0, 0, 0)) == PARAM,
          "SetSignalAttr(null value) before Init -> PARAM, not NOT_INIT");

    /* IsAttached consults neither init nor dev_num in the reference, and here
     * only the device table: no slot, so 0 before Init too. */
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicIsAttached, 0)) == 0,
          "IsAttached(0) before Init -> 0: a console has no attached microphone");

    /* ---- Init ------------------------------------------------------------- */
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicInit)) == 0, "cellMicInit -> CELL_OK");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicInit)) == ALREADY_INIT,
          "cellMicInit twice -> ALREADY_INIT (0x80140101)");

    /* ---- a console with no microphone: no slot is registered -------------- */
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicOpen, 0, 48000)) == DEVICE_NOT_FOUND,
          "cellMicOpen(0) -> DEVICE_NOT_FOUND (0x8014010e)");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicOpen, 8, 48000)) == DEVICE_NOT_FOUND,
          "cellMicOpen(8) -> DEVICE_NOT_FOUND: 8 is outside CELL_MAX_MICS");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicOpen, static_cast<uint32_t>(-1), 48000)) ==
              DEVICE_NOT_FOUND,
          "cellMicOpen(-1) -> DEVICE_NOT_FOUND, not a slot read out of bounds");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicClose, 0)) == DEVICE_NOT_FOUND,
          "cellMicClose(0) -> DEVICE_NOT_FOUND, not NOT_OPEN (the slot does not exist)");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicStart, 0)) == DEVICE_NOT_FOUND,
          "cellMicStart(0) -> DEVICE_NOT_FOUND");

    /* Read, and its non-write contract. */
    std::memset(vm::ptr(buf), 0xEE, 0x100);
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicRead, 0, buf, 256)) == DEVICE_NOT_FOUND,
          "cellMicRead(0) -> DEVICE_NOT_FOUND, not a byte count");
    CHECK(vm::read32(buf) == SEED,
          "cellMicRead wrote nothing: the caller's buffer keeps its bytes");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicRead, 0, 0, 256)) == DEVICE_NOT_FOUND,
          "cellMicRead(0, NULL, 256) -> DEVICE_NOT_FOUND: the null check is after the device check");

    /* GetSignalState / SetSignalAttr: no device, and not one byte written. */
    std::memset(vm::ptr(value), 0xEE, 0x10);
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicGetSignalState, 0, 0, value)) ==
              DEVICE_NOT_FOUND,
          "GetSignalState(0) -> DEVICE_NOT_FOUND");
    CHECK(vm::read32(value) == SEED,
          "GetSignalState wrote nothing on the DEVICE_NOT_FOUND path");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicGetSignalState, 200, 0, value)) ==
              DEVICE_NOT_FOUND,
          "GetSignalState(200) -> DEVICE_NOT_FOUND");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicSetSignalAttr, 0, 0, value)) ==
              DEVICE_NOT_FOUND,
          "SetSignalAttr(0) -> DEVICE_NOT_FOUND");
    CHECK(vm::read32(value) == SEED,
          "SetSignalAttr wrote nothing: the reference stores no signal attribute either");
    /* Deviation documented in cellMic.cpp: a non-null but unmapped value is
     * PARAM here, where the reference would fault dereferencing it. */
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicGetSignalState, 0, 0, UNMAPPED)) == PARAM,
          "GetSignalState(unmapped value) -> PARAM, no fault");

    /* IsAttached: 0 for every dev_num, no Init needed, no state invented. */
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicIsAttached, 0)) == 0, "IsAttached(0) -> 0");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicIsAttached, 200)) == 0,
          "IsAttached(200) -> 0: no constant 1 for a slot that does not exist");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicIsAttached, static_cast<uint32_t>(-7))) == 0,
          "IsAttached(-7) -> 0");

    /* Sign extension: an error is a 32-bit code sign-extended into r3. */
    call(ctx, hle::hle_cellMic_cellMicOpen, 0, 48000);
    CHECK(ctx.gpr[3] == 0xFFFFFFFF8014010Eull,
          "DEVICE_NOT_FOUND is sign-extended in r3 (0xffffffff8014010e)");

    /* ---- End, and the second Init after End ------------------------------- */
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicEnd)) == 0, "cellMicEnd -> CELL_OK");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicEnd)) == NOT_INIT,
          "cellMicEnd twice -> NOT_INIT");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicOpen, 0, 48000)) == NOT_INIT,
          "cellMicOpen after End -> NOT_INIT");
    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicInit)) == 0,
          "cellMicInit after End -> CELL_OK (the pair is reusable)");

    /* ---- registration: the module the imports name, and all nine ---------- */
    static const char* const names[] = {
        "cellMicInit",       "cellMicEnd",          "cellMicOpen",
        "cellMicClose",      "cellMicIsAttached",   "cellMicStart",
        "cellMicRead",       "cellMicGetSignalState", "cellMicSetSignalAttr",
    };
    for (const char* n : names) {
        CHECK(test_registry().count(std::string("cellMic::") + n) == 1,
              "registered under module cellMic (the imports' module name)");
    }

    std::printf("mic_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
