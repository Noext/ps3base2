/* ps3base -- cellSyncMutexInitialize, driven through the HLE_FUNC body.
 *
 * ssx imports cellSync::cellSyncMutexInitialize (NID A9072DEE) and no other
 * export of the module. The contract is the reference's, cellSync.cpp:41-58:
 *
 *   mutex == 0                     -> CELL_SYNC_ERROR_NULL_POINTER 0x80410111
 *   mutex % alignof(CellSyncMutex) -> CELL_SYNC_ERROR_ALIGN        0x80410110
 *   otherwise                      -> CELL_OK, ctrl = {rel 0, acq 0} (4 bytes of 0)
 *
 * No game data, no GPU, no other thread: the handler reads r3 and the guest
 * bytes, and the test checks the guest bytes back.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <map>
#include <string>

/* The handler is pulled in rather than linked, exactly as tests/sync2_deadlk.cpp
 * pulls in cellSync2.cpp: this test drives the HLE_FUNC body, and the HLE_FUNC
 * macro already fed test_registry() below. The include is the tree-relative
 * form so this file is byte-identical to tests/sync_handlers.cpp; the standalone
 * build in /tmp mirrors that path with a symlink. */
#include "../runtime/src/hle/cellSync.cpp"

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

/* The same lookup the runtime does (ppu_runtime.cpp:88-91): module and name
 * concatenated, exact match. Reproduced here because the test links no
 * ppu_runtime.cpp -- so it exercises the REGISTRATION KEY, not just the body. */
Fn find(const char* module, const char* name) {
    auto it = test_registry().find(std::string(module) + "::" + name);
    return it == test_registry().end() ? nullptr : it->second;
}
}

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {
int64_t call(ppu::Context& ctx, void (*fn)(ppu::Context&, uint8_t*), uint64_t a0, uint64_t a1 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}
uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t NULL_POINTER = 0x80410111u;
constexpr uint32_t ALIGN = 0x80410110u;
constexpr uint32_t FAULT = 0x8041010du;
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }

    void (*fn)(ppu::Context&, uint8_t*) = hle::find("cellSync", "cellSyncMutexInitialize");
    CHECK(fn != nullptr, "the handler is registered as cellSync::cellSyncMutexInitialize");
    CHECK(hle::find("cellSync2", "cellSyncMutexInitialize") == nullptr,
          "cellSync2::cellSyncMutexInitialize is a DIFFERENT module and stays empty");
    CHECK(hle::find("cellSync", "cellSyncMutexLock") == nullptr,
          "no guessed Lock body was registered");

    const uint32_t base = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    CHECK(base != 0, "guest memory for the mutex");
    const uint32_t mutex = base + 0x40;  /* 4-aligned inside the allocation */
    ppu::Context ctx;

    /* ---- 1. null pointer ------------------------------------------------ */
    {
        const uint32_t rc = low32(call(ctx, fn, 0));
        CHECK(rc == NULL_POINTER,
              "mutex == 0 -> CELL_SYNC_ERROR_NULL_POINTER (0x80410111), not CELL_OK");
    }

    /* ---- 2. alignment --------------------------------------------------- */
    {
        /* Alignment is checked before the store, so a misaligned address that
         * is also unmapped answers ALIGN, as the reference's order does. */
        const uint32_t rc1 = low32(call(ctx, fn, mutex + 1));
        const uint32_t rc2 = low32(call(ctx, fn, mutex + 2));
        const uint32_t rc3 = low32(call(ctx, fn, 1));  /* misaligned AND unmapped */
        CHECK(rc1 == ALIGN, "mutex+1 -> CELL_SYNC_ERROR_ALIGN (0x80410110)");
        CHECK(rc2 == ALIGN, "mutex+2 -> CELL_SYNC_ERROR_ALIGN");
        CHECK(rc3 == ALIGN, "an unmapped misaligned address still answers ALIGN (check order)");
    }

    /* ---- 3. the write --------------------------------------------------- */
    {
        /* Pre-fill the word so a no-op handler that returns CELL_OK is caught. */
        vm::write32(mutex, 0xdeadbeefu);
        vm::write32(mutex - 4, 0x11111111u);
        vm::write32(mutex + 4, 0x22222222u);
        const uint32_t rc = low32(call(ctx, fn, mutex));
        CHECK(rc == 0, "an aligned mapped mutex -> CELL_OK");
        CHECK(vm::read32(mutex) == 0,
              "ctrl is written to 0: rel = 0 and acq = 0, i.e. ctrl.exchange({0, 0})");
        CHECK(vm::read32(mutex - 4) == 0x11111111u && vm::read32(mutex + 4) == 0x22222222u,
              "exactly the 4 bytes of ctrl are written, nothing around it");

        /* A second initialise of a live mutex is what the console does: a plain
         * store of zero, not a BUSY (there is no ownership to refuse). */
        vm::write32(mutex, 0x00010002u);
        CHECK(low32(call(ctx, fn, mutex)) == 0, "re-initialising a used mutex -> CELL_OK");
        CHECK(vm::read32(mutex) == 0, "and it is zeroed again");
    }

    /* ---- 4. unmapped destination ---------------------------------------- */
    {
        const uint32_t page = vm::alloc(vm::Region::Stack, 0x100, 0x10);
        CHECK(page != 0, "a second allocation to free");
        CHECK(vm::dealloc(page), "free it");
        CHECK(!vm::range_mapped(page, 4), "the freed range is unmapped");
        const uint32_t rc = low32(call(ctx, fn, page));
        CHECK(rc == FAULT,
              "an unmapped destination -> CELL_SYNC_ERROR_FAULT (0x8041010d), never CELL_OK");
    }

    std::printf("sync_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
