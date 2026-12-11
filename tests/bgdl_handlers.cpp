/* ps3base -- cellBGDLGetInfo2 through its handler: the one import ssx carries.
 *
 * Fiche /tmp/opencode/fiches/bgdl-rapport.md. The handler is a NAMED REFUSAL,
 * not an implementation, and this test pins exactly that and nothing more:
 *
 *   code exact      r3 == 0xFFFFFFFF80010003 -- CELL_ENOSYS (0x80010003) written
 *                   sign-extended, as every other refusal in the tree does
 *                   (cellFiber.cpp:885, cellPamf.cpp:664, sceNpCommerce2.cpp:417).
 *                   Not CELL_OK (the reference's fake success), not a member of
 *                   the module's own 0x8002ce0x space (an invented code).
 *   ecritures       the caller's array is untouched for every argument shape --
 *                   num 0, 1, 4, 2^31-1 and -1 included. A refusal that filled
 *                   `num` entries of an UNPROVEN 0x18-byte structure is the
 *                   failure this pins against.
 *   non-ecriture    same, on the failure path specifically: the 0x100 bytes of
 *   sur echec       buffer AND the 0x100 guard bytes after it keep their 0xEE.
 *   nom de registre the handler answers under "cellBGDLUtility::cellBGDLGetInfo2"
 *                   and under NO other spelling -- the dispatcher keys on the
 *                   import's module name (ppu_runtime.cpp:255) and
 *                   cellSearchUtility already lost a milestone to that trap.
 *   journal         one WARN line per call, carrying the module, the export,
 *                   the three arguments and CELL_ENOSYS, and never "CELL_OK".
 *                   An export is refused by NAME, not by silence.
 *
 * No game data and no guest code: a real guest buffer. Log capture goes through
 * logging::mirror_to (log.cpp:40), as the runtime's own session does.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>

/* The handler is included by its bare name: CMake puts runtime/src/hle on the
 * include path for this target, which is how tests/mic_handlers.cpp reaches
 * cellMic.cpp. Here /tmp/opencode/work/bgdl is the include path instead. */
#include "cellBGDL.cpp"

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

constexpr uint32_t TEST_ENOSYS = 0x80010003u;
/* What an int32_t returned through hle::ret puts in r3: ret() assigns to a
 * uint64_t through int64_t (common.h:17), so the 32-bit code is sign-extended. */
constexpr uint64_t TEST_ENOSYS_64 = 0xFFFFFFFF80010003ull;

const char* kModule = "cellBGDLUtility";
const char* kName = "cellBGDLGetInfo2";
const char* kServiceId = "EP0001-BLES00000_00-0000000000000000";

hle::Fn lookup(const char* module, const char* name) {
    auto it = test_registry().find(std::string(module) + "::" + name);
    return it == test_registry().end() ? nullptr : it->second;
}

/* Call the handler exactly as the dispatcher would: three argument registers,
 * sentinels in r4..r12 so a handler that scribbles elsewhere is caught, and r3
 * returned for inspection. */
uint64_t call(ppu::Context& ctx, hle::Fn fn, uint64_t a0, uint64_t a1, uint64_t a2) {
    for (int i = 0; i < 32; i++) ctx.gpr[i] = 0xDEADBEEF00000000ull | static_cast<uint64_t>(i);
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    fn(ctx, nullptr);
    return ctx.gpr[3];
}

bool all_bytes(uint32_t ea, uint32_t n, uint8_t v) {
    for (uint32_t i = 0; i < n; i++)
        if (vm::ptr(ea)[i] != v) return false;
    return true;
}

struct Case {
    const char* what;
    /* argument shape: 0 stays 0, non-zero is replaced by the guest buffer */
    int service_slot;  /* 0 = buffer, 1 = null, 2 = unmapped */
    int info_slot;
    int32_t num;
};

/* The refusal must not depend on the arguments being plausible: the reference
 * never looks at them either (cellBgdl.cpp:14-18). */
const Case kCases[] = {
    {"num 0: an empty request is still refused", 0, 0, 0},
    {"num 1: one entry", 0, 0, 1},
    {"num 4: four entries", 0, 0, 4},
    {"num 2^31-1: a num no 0x18-byte layout could survive", 0, 0, 0x7fffffff},
    {"num -1: a negative count", 0, 0, -1},
    {"null service_id", 1, 0, 2},
    {"null info", 0, 1, 2},
    {"both null", 1, 1, 0},
    {"unmapped service_id (0x1000)", 2, 0, 1},
    {"unmapped info (0x1000)", 0, 2, 1},
};

uint32_t arg(int slot, uint32_t buf) {
    if (slot == 1) return 0;
    if (slot == 2) return 0x00001000u;
    return buf;
}

}  // namespace

int main(int argc, char** argv) {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    const char* log_path = argc > 1 ? argv[1] : "bgdl_test.log";
    logging::mirror_to(log_path);

    ppu::Context ctx;
    const uint32_t buf = vm::alloc(vm::Region::Stack, 0x200, 0x10);
    const uint32_t str = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    CHECK(buf != 0 && str != 0, "guest memory allocated");
    std::memset(vm::ptr(str), 0, 0x100);
    std::memcpy(vm::ptr(str), kServiceId, std::strlen(kServiceId));

    /* --- the register name -----------------------------------------------
     * Three spellings that look right and are not: the file is cellBGDL.cpp,
     * RPCS3's C++ name is cellBGDL, and the export is "GetInfo2" inside a
     * module prefix. Only the import's own module string reaches resolve(). */
    const hle::Fn fn = lookup(kModule, kName);
    CHECK(fn != nullptr, "registered as cellBGDLUtility::cellBGDLGetInfo2");
    CHECK(test_registry().find("cellBGDLUtility::cellBGDLGetInfo2") != test_registry().end(),
          "the registry key is exactly cellBGDLUtility::cellBGDLGetInfo2");
    CHECK(lookup("cellBGDL", kName) == nullptr, "not registered under cellBGDL (the C++ name)");
    CHECK(lookup("cellBgdl", kName) == nullptr, "not registered under cellBgdl (the file name)");
    CHECK(lookup(kModule, "GetInfo2") == nullptr, "not registered as the bare export name");
    {
        int mine = 0;
        for (const auto& kv : test_registry())
            if (kv.first.rfind("cellBGDLUtility::", 0) == 0) mine++;
        CHECK(mine == 1, "exactly one handler registered for this module");
    }
    if (!fn) {
        std::printf("bgdl_handlers: %d checks, %d failures\n", checks, fails);
        return 1;
    }

    /* --- code exact, writes, per argument shape ------------------------- */
    int calls = 0;
    for (const Case& c : kCases) {
        std::memset(vm::ptr(buf), 0xEE, 0x200);
        const uint32_t sid = arg(c.service_slot, buf);
        const uint32_t info = arg(c.info_slot, buf);
        const uint64_t r = call(ctx, fn, sid, info, static_cast<uint64_t>(static_cast<uint32_t>(c.num)));
        calls++;

        const char* w = c.what;
        checks++;
        if (static_cast<uint32_t>(r) != TEST_ENOSYS) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s: r3 low 32 = 0x%08x, not CELL_ENOSYS\n", w,
                         static_cast<uint32_t>(r));
        }
        checks++;
        if (r != TEST_ENOSYS_64) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s: r3 = 0x%016llx, not the sign-extended 0x%016llx\n", w,
                         static_cast<unsigned long long>(r),
                         static_cast<unsigned long long>(TEST_ENOSYS_64));
        }
        /* Non-écriture sur échec: the buffer is 0x200 and the array only 0x100,
         * so an over-write past the caller's structure is caught as well. */
        checks++;
        if (!all_bytes(buf, 0x200, 0xEE)) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s: wrote into the caller's buffer\n", w);
        }
        checks++;
        if (sid == buf && !all_bytes(buf, 0x200, 0xEE)) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s: wrote over the service id it was given\n", w);
        }
    }

    /* --- only r3 is written ---------------------------------------------- */
    std::memset(vm::ptr(buf), 0xEE, 0x200);
    CHECK(all_bytes(buf, 0x200, 0xEE), "fixture: the buffer starts at 0xEE everywhere");
    call(ctx, fn, str, buf, 3);
    calls++;
    {
        int clobbered = 0;
        for (int i = 6; i < 32; i++) {
            if (ctx.gpr[i] != (0xDEADBEEF00000000ull | static_cast<uint64_t>(i))) clobbered++;
        }
        CHECK(clobbered == 0, "no register past the three argument slots is written");
        CHECK(ctx.gpr[4] == buf && ctx.gpr[5] == 3,
              "the argument registers are handed back as they were given");
        CHECK(all_bytes(buf, 0x200, 0xEE),
              "three entries requested, not one byte of the 0x200 written");
    }

    /* --- determinism: no state, same answer every time -------------------- */
    {
        const uint64_t a = call(ctx, fn, str, buf, 3);
        const uint64_t b = call(ctx, fn, str, buf, 3);
        calls += 2;
        CHECK(a == b, "two identical calls answer identically");
        CHECK(a == TEST_ENOSYS_64, "and both answer CELL_ENOSYS");
    }

    /* --- the journal ------------------------------------------------------
     * LOG_WARN is flushed by log.cpp:77 for every level >= Info, so the file is
     * complete here without a close. */
    {
        std::ifstream in(log_path);
        std::string log((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK(!log.empty(), "the log was captured");
        CHECK(log.find("cellBGDLUtility") != std::string::npos, "the line names the module");
        CHECK(log.find("cellBGDLGetInfo2") != std::string::npos, "the line names the export");
        CHECK(log.find("CELL_ENOSYS") != std::string::npos, "the line names the code");
        CHECK(log.find("0x80010003") != std::string::npos, "and its value");
        CHECK(log.find(kServiceId) != std::string::npos,
              "the line carries the service_id the caller passed");
        CHECK(log.find("num=3") != std::string::npos, "the line carries num");
        CHECK(log.find("CELL_OK") == std::string::npos,
              "the line never claims CELL_OK -- the reference's fake success");
        CHECK(log.find("no CellBGDLInfo written") != std::string::npos,
              "the line says nothing was written");

        /* One refusal, one line: a handler that logged per entry would bury the
         * name as num grows. */
        size_t n = 0;
        for (size_t p = log.find("cellBGDLGetInfo2("); p != std::string::npos;
             p = log.find("cellBGDLGetInfo2(", p + 1))
            n++;
        CHECK(n == static_cast<size_t>(calls), "one log line per call, no more");
    }

    std::printf("bgdl_handlers: %d checks, %d failures, %d calls\n", checks, fails, calls);
    return fails ? 1 : 0;
}
