/* ps3base -- the named refusals of cellAdec, and cellUsbd's console answers.
 *
 * audit/etat-preuves.md listed these modules among the weakest proofs in the
 * branch: their refusals had no test that ran them. cellUsbd's nine are no longer
 * refusals -- scan/usbd-impl.md measured the console's answers with an empty bus
 * in fw/4.91/libusbd.prx, and the section below pins them. The refusal itself is the
 * contract here -- a title that reaches one must see a defined error AND the
 * name in the log, and must not be handed a half-written structure -- so the
 * test pins three things per export:
 *
 *   - the code is CELL_ENOSYS (0x80010003), not CELL_OK and not a member of the
 *     module's own error space (inventing one is the cellSpurs mistake);
 *   - the export is registered under the module name the imports carry;
 *   - the caller's buffer is untouched: a refusal must not write anything.
 *
 * No game data, no guest code: a real guest buffer, filled with a known byte.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../runtime/src/hle/cellUsbd.cpp"
#include "../runtime/src/hle/cellAdec.cpp"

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
constexpr uint32_t TEST_ENOSYS = 0x80010003u;   /* TEST_ENOSYS is an errno macro */

uint32_t call(const char* module, const char* name, ppu::Context& ctx, uint64_t a0, uint64_t a1,
              uint64_t a2, uint64_t a3) {
    auto it = test_registry().find(std::string(module) + "::" + name);
    if (it == test_registry().end()) return 0xFFFFFFFFu;
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    ctx.gpr[6] = a3;
    it->second(ctx, nullptr);
    return static_cast<uint32_t>(ctx.gpr[3]);
}

bool untouched(uint32_t ea, uint32_t n) {
    for (uint32_t i = 0; i < n; i++)
        if (vm::ptr(ea)[i] != 0xEE) return false;
    return true;
}

struct Case {
    const char* module;
    const char* name;
    /** the argument slots a real caller fills, so the refusal is exercised with
     *  plausible pointers rather than four zeroes */
    uint64_t args[4];
};

/* Every export the two modules refuse. A caller with real arguments: the
 * refusal must not depend on them being null. */
const Case kCases[] = {
    {"cellAdec", "cellAdecQueryAttr", {0x1000, 0x2000, 0, 0}},
    {"cellAdec", "cellAdecOpen", {0x1000, 0x2000, 0x3000, 0x4000}},
    {"cellAdec", "cellAdecOpenEx", {0x1000, 0x2000, 0x3000, 0}},
    {"cellAdec", "cellAdecOpenExt", {0x1000, 0x2000, 0x3000, 0}},
    {"cellAdec", "cellAdecClose", {0x1000, 0, 0, 0}},
    {"cellAdec", "cellAdecStartSeq", {0x1000, 0x2000, 0x3000, 0}},
    {"cellAdec", "cellAdecEndSeq", {0x1000, 0, 0, 0}},
    {"cellAdec", "cellAdecDecodeAu", {0x1000, 0x2000, 0, 0}},
    {"cellAdec", "cellAdecGetPcm", {0x1000, 0, 0, 0}},
    {"cellAdec", "cellAdecGetPcmItem", {0x1000, 0x2000, 0, 0}},
};
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    const uint32_t buf = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    CHECK(buf != 0, "guest memory allocated");

    for (const Case& c : kCases) {
        std::memset(vm::ptr(buf), 0xEE, 0x100);
        /* Point every argument at the buffer when it is non-zero, so a handler
         * that writes through an argument would be caught. */
        uint64_t args[4];
        for (int i = 0; i < 4; i++) args[i] = c.args[i] ? buf : 0;

        const uint32_t r = call(c.module, c.name, ctx, args[0], args[1], args[2], args[3]);
        checks++;
        if (r != TEST_ENOSYS) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s::%s answered 0x%08x, not CELL_ENOSYS\n", c.module,
                         c.name, r);
        }
        checks++;
        if (!untouched(buf, 0x100)) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s::%s wrote into the caller's buffer\n", c.module,
                         c.name);
        }
    }

    /* --- cellUsbd: the console's answers with an empty bus --------------
     * scan/usbd-impl.md measured these in fw/4.91/libusbd.prx. None of them is
     * a refusal any more: an empty device table makes the lookup fail before any
     * syscall, so the codes are the console's own. */
    {
        const uint32_t b = buf;
        CHECK(call("cellUsbd", "cellUsbdOpenPipe", ctx, b, 0, 0, 0) == 0x80110001u,
              "every entry point but Scan answers NOT_INITIALIZED before Init");
        CHECK(call("cellUsbd", "cellUsbdScanStaticDescriptor", ctx, b, b, b, 0) == 0,
              "ScanStaticDescriptor answers 0 even before Init: it is not gated");
        CHECK(call("cellUsbd", "cellUsbdInit", ctx, 0, 0, 0, 0) == 0, "cellUsbdInit -> CELL_OK");
        CHECK(call("cellUsbd", "cellUsbdInit", ctx, 0, 0, 0, 0) == 0x80110002u,
              "a second Init -> ALREADY_INITIALIZED (0x80110002)");

        CHECK(call("cellUsbd", "cellUsbdOpenPipe", ctx, b, 0, 0, 0) == 0x8011000au,
              "OpenPipe on an empty bus -> DEVICE_NOT_FOUND (0x8011000a)");
        CHECK(call("cellUsbd", "cellUsbdSetPrivateData", ctx, b, b, 0, 0) == 0x8011000au,
              "SetPrivateData -> DEVICE_NOT_FOUND");
        CHECK(call("cellUsbd", "cellUsbdClosePipe", ctx, b, 0, 0, 0) == 0x8011000du,
              "ClosePipe -> PIPE_NOT_FOUND (0x8011000d)");
        /* The pipe is looked up BEFORE the setup buffer. */
        CHECK(call("cellUsbd", "cellUsbdControlTransfer", ctx, 0, 0, 0, 0) == 0x8011000du,
              "ControlTransfer with every pointer null is still PIPE_NOT_FOUND");
        CHECK(call("cellUsbd", "cellUsbdInterruptTransfer", ctx, b, b, b, 8) == 0x8011000du,
              "InterruptTransfer -> PIPE_NOT_FOUND");
        /* Scan is the ONE export without the init gate: its stub returns 0 with
         * the flag clear, measured at 0x380 -> 0x3a8. */
        CHECK(call("cellUsbd", "cellUsbdScanStaticDescriptor", ctx, b, b, b, 0) == 0,
              "ScanStaticDescriptor is the one CELL_OK of the lot");
        CHECK(call("cellUsbd", "cellUsbdUnregisterExtraLdd", ctx, b, 0, 0, 0) == 0x80110009u,
              "UnregisterExtraLdd -> LDD_NOT_FOUND (0x80110009)");
        CHECK(call("cellUsbd", "cellUsbdSetThreadPriority2", ctx, 2, 1, 3, 0) == 0x80110004u,
              "SetThreadPriority2(2, 1, 3): arg2 <= arg1 -> INVALID_ARGUMENT (0x80110004)");
        CHECK(call("cellUsbd", "cellUsbdSetThreadPriority2", ctx, 1, 2, 0, 0) == 0x80110004u,
              "SetThreadPriority2(1, 2, 0): arg2 >= arg3 -> INVALID_ARGUMENT, the second comparison");
        CHECK(call("cellUsbd", "cellUsbdSetThreadPriority2", ctx, 1, 2, 3, 0) == TEST_ENOSYS,
              "past both comparisons the target threads do not exist -> CELL_ENOSYS, not 0");
        CHECK(call("cellUsbd", "cellUsbdRegisterExtraLdd", ctx, b, 0, 0, 0) == TEST_ENOSYS,
              "RegisterExtraLdd stays a refusal: sc 559 is absent here");
        /* ... but its ARGUMENT is validated first, as the firmware does: a null
         * ldd is INVALID_ARGUMENT, not ENOSYS (audit/usbd-refus.md). */
        CHECK(call("cellUsbd", "cellUsbdRegisterExtraLdd", ctx, 0, 0, 0, 0) == 0x80110004u,
              "a null ldd -> INVALID_ARGUMENT (0x80110004) before the missing syscall");

        CHECK(call("cellUsbd", "cellUsbdEnd", ctx, 0, 0, 0, 0) == 0, "cellUsbdEnd -> CELL_OK");
        CHECK(call("cellUsbd", "cellUsbdOpenPipe", ctx, b, 0, 0, 0) == 0x80110001u,
              "after End the gate closes again");
    }

    std::printf("refusal_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
