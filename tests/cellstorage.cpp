/* ps3base -- cellStorage, driven through the handler itself.
 *
 * Fiche docs/conformite/scan/storage.json, decision
 * docs/conformite/audit/storage-decision.md. The properties:
 *
 *   1. each of the three calls answers CELL_OK immediately and arms exactly ONE
 *      funcFinish through the sysutil queue -- never calls it during the call;
 *   2. the delivered callback receives result 0 (CELL_OK) and the title's
 *      userdata, in that order;
 *   3. a null funcFinish is CELL_STORAGEDATA_ERROR_PARAM (0x8002be03) and arms
 *      nothing -- the one deviation, named in the source;
 *   4. the functions are registered under cellSysutil, the module the imports
 *      name, not under "cellStorage".
 *
 * No game, no GPU, no threads: the queue and the guest trampoline are local.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../runtime/src/hle/cellStorage.cpp"

namespace {
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
std::vector<std::function<void(ppu::Context&)>> g_queue;
struct GuestCall {
    uint32_t fn, a0, a1;
};
std::vector<GuestCall> g_calls;
}

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
void sysutil_post(std::function<void(ppu::Context&)> fn) { g_queue.push_back(std::move(fn)); }
void call_guest(ppu::Context&, uint32_t opd, uint64_t a0, uint64_t a1, uint64_t, uint64_t, uint64_t) {
    g_calls.push_back({opd, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)});
}
}

namespace cbwatch {
void note_register(const char*, uint32_t, uint32_t) {}
void note_call(const char*, uint32_t, uint64_t) {}
}

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {

int64_t call(ppu::Context& ctx, void (*fn)(ppu::Context&, uint8_t*), uint64_t a0 = 0, uint64_t a1 = 0,
             uint64_t a2 = 0, uint64_t a3 = 0, uint64_t a4 = 0, uint64_t a5 = 0, uint64_t a6 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    ctx.gpr[6] = a3;
    ctx.gpr[7] = a4;
    ctx.gpr[8] = a5;
    ctx.gpr[9] = a6;
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}

uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }

void drain(ppu::Context& ctx) {
    for (auto& fn : g_queue) fn(ctx);
    g_queue.clear();
}

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    const uint32_t opd = 0x20000000u;   /* a mapped .opd descriptor */
    const uint32_t paths = 0x20001000u;
    CHECK(vm::map(opd, 0x1000), "guest memory for the callback descriptor");
    CHECK(vm::map(paths, 0x2000), "guest memory for the paths");

    const char* src = "/dev_bdvd/PS3/EXPORT/SAVE";
    const char* dst = "/dev_hdd0/savedata/IMPORT";
    std::memcpy(vm::ptr(paths), src, std::strlen(src) + 1);
    std::memcpy(vm::ptr(paths + 0x100), dst, std::strlen(dst) + 1);

    /* ---- 1. Import: CELL_OK now, ONE callback later -------------------- */
    {
        g_calls.clear();
        g_queue.clear();
        CHECK(low32(call(ctx, hle::hle_cellSysutil_cellStorageDataImport, 0, paths, paths + 0x100, 0, opd, 0,
                         0x12345678u)) == 0,
              "cellStorageDataImport -> CELL_OK");
        CHECK(g_calls.empty(), "the callback is NOT called during the call");
        CHECK(g_queue.size() == 1, "exactly one funcFinish was armed");
        drain(ctx);
        CHECK(g_calls.size() == 1, "the armed funcFinish reached the guest once");
        if (!g_calls.empty()) {
            CHECK(g_calls[0].fn == opd, "the callback delivered is the one registered");
            CHECK(g_calls[0].a0 == 0, "the result passed to funcFinish is CELL_OK");
            CHECK(g_calls[0].a1 == 0x12345678u, "the title's userdata is passed back unchanged");
        }
    }

    /* ---- 2. Export and ImportMove have the same contract --------------- */
    for (int which = 0; which < 2; which++) {
        g_calls.clear();
        g_queue.clear();
        void (*fn)(ppu::Context&, uint8_t*) = which == 0
            ? hle::hle_cellSysutil_cellStorageDataExport
            : hle::hle_cellSysutil_cellStorageDataImportMove;
        CHECK(low32(call(ctx, fn, 1, paths, paths + 0x100, 0, opd, 0xFFFFFFFFu, 0xAABBCCDDu)) == 0,
              "Export/ImportMove -> CELL_OK");
        CHECK(g_queue.size() == 1, "Export/ImportMove arm one funcFinish");
        drain(ctx);
        CHECK(g_calls.size() == 1 && g_calls[0].a1 == 0xAABBCCDDu,
              "Export/ImportMove deliver the userdata unchanged");
    }

    /* ---- 3. a null callback is PARAM and arms nothing ------------------ */
    {
        g_calls.clear();
        g_queue.clear();
        CHECK(low32(call(ctx, hle::hle_cellSysutil_cellStorageDataImport, 0, paths, paths + 0x100, 0, 0, 0,
                         0)) == 0x8002be03u,
              "a null funcFinish -> CELL_STORAGEDATA_ERROR_PARAM (0x8002be03)");
        CHECK(g_queue.empty(), "a refused call arms no callback");
        CHECK(g_calls.empty(), "a refused call calls nothing");
    }

    /* ---- 4. registration names ----------------------------------------- */
    {
        const auto& reg = test_registry();
        for (const char* n : {"cellStorageDataImport", "cellStorageDataImportMove", "cellStorageDataExport"}) {
            const std::string key = std::string("cellSysutil::") + n;
            CHECK(reg.count(key) == 1, "registered under cellSysutil, not cellStorage");
        }
    }

    std::printf("cellstorage: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
