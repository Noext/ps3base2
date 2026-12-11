/* ps3base -- cellSync2MutexLock, the DEADLK case.
 *
 * Fiche docs/conformite/scan/spurs.json (cellSync2) et audit/spurs.md : un
 * mutex NON recursif reverrouille par son proprietaire doit rendre
 * CELL_SYNC2_ERROR_DEADLK (0x80410c08). Le code attendait sur la condition
 * `owner == 0`, que seul le thread bloque pouvait satisfaire : blocage
 * definitif du thread invite, ce que gta subit sur ses 13 imports cellSync2.
 *
 * Aucune donnee de jeu, aucun GPU, aucun autre thread : le thread est identifie
 * par ctx.thread_id, comme dans le runtime.
 */
#include "runtime/memory.h"

#include <cstdio>

#include "../runtime/src/hle/cellSync2.cpp"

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

/* MutexCreate(mutex, buffer, attr): attr is 128 bytes, maxWaiters at +6,
 * recursive at +8. */
void make_mutex(ppu::Context& ctx, uint32_t mutex, uint32_t attr, bool recursive, int* rc) {
    pgw::fill(attr, 0, 128);
    vm::write16(attr + 6, 0);            /* no waiter buffer needed */
    vm::ptr(attr)[8] = recursive ? 1 : 0;
    *rc = static_cast<int>(low32(call(ctx, hle::hle_cellSync2_cellSync2MutexInitialize, mutex, 0, attr)));
}
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    const uint32_t mutex = vm::alloc(vm::Region::Stack, 0x100, 0x80);
    const uint32_t attr = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    CHECK(mutex && attr, "guest memory for the mutex and its attribute");
    ppu::Context ctx;
    ctx.thread_id = 7;

    /* ---- 1. non-recursive: the second lock is DEADLK, and returns --------- */
    {
        int rc = -1;
        make_mutex(ctx, mutex, attr, false, &rc);
        CHECK(rc == 0, "MutexCreate (non-recursive) -> CELL_OK");
        CHECK(low32(call(ctx, hle::hle_cellSync2_cellSync2MutexLock, mutex)) == 0,
              "first lock -> CELL_OK");
        CHECK(low32(call(ctx, hle::hle_cellSync2_cellSync2MutexLock, mutex)) == 0x80410c08u,
              "relock by the owner -> CELL_SYNC2_ERROR_DEADLK (0x80410c08), not a wait");
        CHECK(low32(call(ctx, hle::hle_cellSync2_cellSync2MutexTryLock, mutex)) == 0x80410c08u,
              "TryLock by the owner -> DEADLK too");
        CHECK(low32(call(ctx, hle::hle_cellSync2_cellSync2MutexUnlock, mutex)) == 0,
              "unlock -> CELL_OK");
        CHECK(low32(call(ctx, hle::hle_cellSync2_cellSync2MutexLock, mutex)) == 0,
              "after unlock the mutex can be taken again");
        call(ctx, hle::hle_cellSync2_cellSync2MutexUnlock, mutex);
        call(ctx, hle::hle_cellSync2_cellSync2MutexFinalize, mutex);
    }

    /* ---- 2. recursive: the second lock succeeds --------------------------- */
    {
        int rc = -1;
        make_mutex(ctx, mutex, attr, true, &rc);
        CHECK(rc == 0, "MutexCreate (recursive) -> CELL_OK");
        CHECK(low32(call(ctx, hle::hle_cellSync2_cellSync2MutexLock, mutex)) == 0, "lock #1");
        CHECK(low32(call(ctx, hle::hle_cellSync2_cellSync2MutexLock, mutex)) == 0,
              "a recursive mutex relocked by its owner is CELL_OK, not DEADLK");
        call(ctx, hle::hle_cellSync2_cellSync2MutexUnlock, mutex);
        call(ctx, hle::hle_cellSync2_cellSync2MutexUnlock, mutex);
        call(ctx, hle::hle_cellSync2_cellSync2MutexFinalize, mutex);
    }

    std::printf("sync2_deadlk: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
