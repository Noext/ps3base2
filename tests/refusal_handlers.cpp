/* ps3base -- the named refusals of cellUsbd and cellAdec, exercised.
 *
 * audit/etat-preuves.md lists these two modules among the weakest proofs in the
 * branch: 19 refusals with no test that runs them. The refusal itself is the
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
    {"cellUsbd", "cellUsbdOpenPipe", {0x1000, 0x2000, 0, 0}},
    {"cellUsbd", "cellUsbdClosePipe", {0x1000, 0, 0, 0}},
    {"cellUsbd", "cellUsbdControlTransfer", {0x1000, 0x2000, 0x3000, 0}},
    {"cellUsbd", "cellUsbdInterruptTransfer", {0x1000, 0x2000, 0x3000, 8}},
    {"cellUsbd", "cellUsbdSetPrivateData", {0x1000, 0x2000, 0, 0}},
    {"cellUsbd", "cellUsbdScanStaticDescriptor", {0x1000, 0x2000, 0x3000, 0}},
    {"cellUsbd", "cellUsbdRegisterExtraLdd", {0x1000, 0, 0, 0}},
    {"cellUsbd", "cellUsbdUnregisterExtraLdd", {0x1000, 0, 0, 0}},
    {"cellUsbd", "cellUsbdSetThreadPriority2", {0x10, 0, 0, 0}},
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

    /* The two halves that ARE implemented: Init/End must not be refusals. */
    CHECK(call("cellUsbd", "cellUsbdInit", ctx, 0, 0, 0, 0) != TEST_ENOSYS,
          "cellUsbdInit has a body (it is the module's one real entry)");
    CHECK(call("cellUsbd", "cellUsbdEnd", ctx, 0, 0, 0, 0) != TEST_ENOSYS,
          "cellUsbdEnd has a body too");

    std::printf("refusal_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
