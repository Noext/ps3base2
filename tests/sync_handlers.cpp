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
#include "runtime/reservation.h"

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
        const int64_t raw = call(ctx, fn, 0);
        const uint32_t rc = low32(raw);
        CHECK(rc == NULL_POINTER,
              "mutex == 0 -> CELL_SYNC_ERROR_NULL_POINTER (0x80410111), not CELL_OK");
        /* The ABI: a CELL error is a 32-bit value SIGN-EXTENDED into r3. A
         * handler that leaves the code zero-extended hands the title a positive
         * value where it tests for a negative one, and the refusal is lost. */
        CHECK(raw == static_cast<int64_t>(static_cast<int32_t>(NULL_POINTER)),
              "the error is sign-extended in r3 (0xffffffff80410111)");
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

    /* ---- 3bis. the required alignment is 4, not 8 and not 16 ------------ */
    {
        /* CHECK_SIZE_ALIGN(CellSyncMutex, 4, 4), cellSync.h:39-71, and
         * vm_ptr.h:109-113 makes aligned() test (addr & 3). A handler that
         * demanded 8 or 16 would refuse an address the console accepts --
         * exactly the over-refusal AGENTS.md forbids. */
        vm::write32(mutex + 4, 0x33333333u);
        CHECK(low32(call(ctx, fn, mutex + 4)) == 0,
              "an address congruent to 4 mod 8 is accepted: the requirement is 4");
        CHECK(vm::read32(mutex + 4) == 0, "and that mutex was zeroed where it stands");
    }

    /* ---- 3ter. the store goes through the reservation funnel ------------ */
    {
        /* Why this matters rather than being a detail of style: the lifted
         * Lock/Unlock own this word with lwarx/stwcx. A host store that does
         * not bump the 128-byte line version leaves a live reservation alone,
         * and the guest then commits a value it never observed --
         * tests/host_write_invalidation.cpp measures that defect. A raw
         * memcpy here writes the same zero bytes, so section 3 alone cannot
         * tell the two apart; the line version can. */
        const uint32_t line = mutex & ~127u;
        vm::write32(mutex, 0x0009000bu);
        const uint64_t v0 = rsv::version(line).load();
        const uint32_t rc = low32(call(ctx, fn, mutex));
        const uint64_t v1 = rsv::version(line).load();
        std::fprintf(stderr, "  line 0x%08x version: %llu -> %llu\n", line,
                     (unsigned long long)v0, (unsigned long long)v1);
        CHECK(rc == 0 && vm::read32(mutex) == 0, "an aligned mapped mutex -> CELL_OK, zeroed");
        CHECK(v1 > v0,
              "the store advanced the line version: it went through rsv::store_range, "
              "not through a raw host memcpy");
    }

    /* ---- 4. unmapped destination ---------------------------------------- */
    {
        const uint32_t page = vm::alloc(vm::Region::Stack, 0x100, 0x10);
        CHECK(page != 0, "a second allocation to free");
        CHECK(vm::dealloc(page), "free it");
        CHECK(!vm::range_mapped(page, 4), "the freed range is unmapped");
        const int64_t raw = call(ctx, fn, page);
        const uint32_t rc = low32(raw);
        CHECK(rc == FAULT,
              "an unmapped destination -> CELL_SYNC_ERROR_FAULT (0x8041010d), never CELL_OK");
        CHECK(raw == static_cast<int64_t>(static_cast<int32_t>(FAULT)),
              "FAULT is sign-extended in r3 too, not a plain 0x8041010d");
    }

    std::printf("sync_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
