/* ps3base -- cellCelpEnc, the eight imports ssx reaches, through the handlers.
 *
 * Fiche /tmp/opencode/fiches/celp2-justification.md. The refusal is the whole
 * contract here, so one CHECK per clause:
 *
 *   - each of the eight answers CELL_ENOSYS (0x80010003) exactly, sign-extended
 *     into r3, and not CELL_OK and not a code of the module's own error space
 *     (CELL_CELPENC_ERROR_* = 0x80614001.., cellCelpEnc.h:12-17 -- inventing one
 *     is the cellSpurs mistake);
 *   - the caller's buffer keeps every byte, for every argument that points at
 *     it: a refusal must not write a structure it cannot fill;
 *   - the answer does not depend on the arguments: all-null and plausible
 *     pointers give the same code;
 *   - the answer does not depend on the log budget: the fourth call still
 *     refuses after the first three named themselves;
 *   - the export is registered under the module name the imports carry,
 *     "cellCelpEnc", and under no other.
 *
 * Plus the two exports ssx does not import (OpenEx, OpenExt): same refusal,
 * because the unresolved branch's r3 = 0 is a fake success whether or not
 * today's title reaches it.
 *
 * No game data, no guest code: a real guest buffer, filled with a known byte.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

/* In the tree this line is ../runtime/src/hle/cellCelpEnc.cpp, as in
 * tests/refusal_handlers.cpp; here both files sit in /tmp/opencode/work/celp2. */
#include "cellCelpEnc.cpp"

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
constexpr uint32_t NOT_ENOSYS = 0xFFFFFFFFu;    /* what a missing registration returns */
constexpr uint8_t SEED = 0xEE;

/* A call through the registry, i.e. through the name the import resolves by.
 * Returns the low 32 bits of r3; the full register is checked separately. */
uint32_t call(const char* name, ppu::Context& ctx, uint64_t a0, uint64_t a1, uint64_t a2,
              uint64_t a3) {
    auto it = test_registry().find(std::string("cellCelpEnc::") + name);
    if (it == test_registry().end()) return NOT_ENOSYS;
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    ctx.gpr[6] = a3;
    ctx.gpr[7] = 0;   /* GetAu's third argument lives in r5, the fourth in r6 */
    it->second(ctx, nullptr);
    return static_cast<uint32_t>(ctx.gpr[3]);
}

bool untouched(uint32_t ea, uint32_t n) {
    for (uint32_t i = 0; i < n; i++)
        if (vm::ptr(ea)[i] != SEED) return false;
    return true;
}

struct Case {
    const char* name;
    /* The argument slots a real caller fills. 0 means "not a pointer"; every
     * non-zero slot is replaced by the guest buffer, so a handler that writes
     * through any of them is caught. */
    uint64_t args[4];
};

/* The eight NIDs the ssx EBOOT imports (console-map.json, games.ssx.rows):
 * 6B148570, 77B3B29A, 15EC0CCA, 55DC23DE, F2B85DFF, 81FE030C, 9B244272,
 * 3773692F. The order here is the reference's declaration order. */
const Case kSssx[] = {
    {"cellCelpEncQueryAttr", {1, 0, 0, 0}},              /* (attr) */
    {"cellCelpEncOpen", {1, 1, 0, 0}},                   /* (res, handle) */
    {"cellCelpEncClose", {1, 0, 0, 0}},                  /* (handle) */
    {"cellCelpEncStart", {1, 1, 0, 0}},                  /* (handle, param) */
    {"cellCelpEncEnd", {1, 0, 0, 0}},                    /* (handle) */
    {"cellCelpEncEncodeFrame", {1, 1, 0, 0}},            /* (handle, frameInfo) */
    {"cellCelpEncWaitForOutput", {1, 0, 0, 0}},          /* (handle) */
    {"cellCelpEncGetAu", {1, 1, 1, 0}},                  /* (handle, outBuffer, auItem) */
};

/* Exported, never imported by ssx: the same answer. */
const Case kRest[] = {
    {"cellCelpEncOpenEx", {1, 1, 0, 0}},                 /* (res, handle) */
    {"cellCelpEncOpenExt", {0, 0, 0, 0}},                /* () */
};
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx{};
    const uint32_t buf = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    CHECK(buf != 0, "guest memory allocated");

    /* ---- the eight ssx imports ------------------------------------------- */
    for (const Case& c : kSssx) {
        std::memset(vm::ptr(buf), SEED, 0x100);
        uint64_t a[4];
        for (int i = 0; i < 4; i++) a[i] = c.args[i] ? buf : 0;

        const uint32_t r = call(c.name, ctx, a[0], a[1], a[2], a[3]);
        checks++;
        if (r != TEST_ENOSYS) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s answered 0x%08x, not CELL_ENOSYS\n", c.name, r);
        }
        checks++;
        if (!untouched(buf, 0x100)) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s wrote into the caller's buffer\n", c.name);
        }

        /* Null arguments, i.e. a caller that got everything else wrong: the
         * refusal is not a validation result and must not become CELL_EINVAL. */
        checks++;
        if (call(c.name, ctx, 0, 0, 0, 0) != TEST_ENOSYS) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s with all-null arguments is not CELL_ENOSYS\n", c.name);
        }

        /* The log budget silences the line after the third call, never the
         * answer: three more calls, then the fourth is still ENOSYS. */
        for (int i = 0; i < 4; i++) call(c.name, ctx, a[0], a[1], a[2], a[3]);
        checks++;
        if (static_cast<uint32_t>(ctx.gpr[3]) != TEST_ENOSYS) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s changed its answer after the log budget\n", c.name);
        }
    }

    /* ---- sign extension: an error is a 32-bit code widened into r3 -------- */
    call("cellCelpEncOpen", ctx, buf, buf, 0, 0);
    CHECK(ctx.gpr[3] == 0xFFFFFFFF80010003ull,
          "CELL_ENOSYS is sign-extended in r3 (0xffffffff80010003)");

    /* ---- the two exports ssx never imports -------------------------------- */
    for (const Case& c : kRest) {
        std::memset(vm::ptr(buf), SEED, 0x100);
        uint64_t a[4];
        for (int i = 0; i < 4; i++) a[i] = c.args[i] ? buf : 0;
        const uint32_t r = call(c.name, ctx, a[0], a[1], a[2], a[3]);
        checks++;
        if (r != TEST_ENOSYS) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s answered 0x%08x, not CELL_ENOSYS\n", c.name, r);
        }
        checks++;
        if (!untouched(buf, 0x100)) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s wrote into the caller's buffer\n", c.name);
        }
    }

    /* ---- registration: the module the imports name, and all ten ---------- */
    static const char* const kNames[] = {
        "cellCelpEncQueryAttr", "cellCelpEncOpen",  "cellCelpEncOpenEx", "cellCelpEncOpenExt",
        "cellCelpEncClose",     "cellCelpEncStart", "cellCelpEncEnd",    "cellCelpEncEncodeFrame",
        "cellCelpEncWaitForOutput", "cellCelpEncGetAu",
    };
    int registered = 0;
    for (const char* n : kNames) {
        checks++;
        if (test_registry().count(std::string("cellCelpEnc::") + n) != 1) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s is not registered under module cellCelpEnc\n", n);
        } else {
            registered++;
        }
    }
    CHECK(registered == 10, "ten exports registered, the whole module surface");

    /* Nothing answers under the wrong module: the import table says
     * "cellCelpEnc" and hle::find matches the module byte for byte. */
    checks++;
    if (test_registry().count("cellCelp::cellCelpEncOpen") ||
        test_registry().count("libcelpenc::cellCelpEncOpen") ||
        test_registry().count("cellCelpEnc8::cellCelpEncOpen")) {
        fails++;
        std::fprintf(stderr, "[FAIL] an export is registered under a module the imports never name\n");
    }

    std::printf("celp_test: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
