/* ps3base -- pgw::fill chunk alignment must not change guest bytes or versions.
 *
 * pgw::fill used to stream 512 B chunks from any destination offset, so a fill
 * starting mid-line crossed reservation lines at every chunk and paid the
 * multi-line store_range path per chunk. It now aligns chunks to 128 B lines.
 *
 * This test proves the two things that must hold after the change:
 *   1. the guest bytes after a fill are byte-identical to a direct memset of
 *      the same range (checked against a host reference buffer);
 *   2. every touched 128 B line's rsv::version advanced (the fill invalidates
 *      exactly like the old chunking did), and an untouched neighbouring line
 *      did not move.
 * It also checks the A-B-A property through the aligned fill: a reservation
 * taken before a fill that restores the original bytes must still fail.
 */
#include "runtime/memory.h"
#include "runtime/pgwrite.h"
#include "runtime/reservation.h"
#include "ppu/ops.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    const bool _ok = (cond); \
    std::fprintf(stderr, "  [%s] %s\n", _ok ? "ok" : "FAIL", msg); \
    if (!_ok) fails++; \
} while (0)

namespace {

uint32_t alloc_range(uint32_t size) {
    const uint32_t a = vm::reserve_slot(0x10000, 0x1000);
    if (!a || !vm::commit(a, 0x10000)) return 0;
    pgw::fill(a, 0, size + 0x1000);
    return a;
}

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }

    /* ---- 1. Mid-line fill: bytes identical, every touched line advanced. -- */
    {
        const uint32_t base = alloc_range(0x2000);
        if (!base) { std::fprintf(stderr, "could not map\n"); return 1; }
        const uint32_t addr = base + 64;          /* mid-line start */
        const uint32_t size = 0x1000 + 37;        /* spans many lines, odd tail */
        std::vector<uint8_t> ref(addr + size - base + 128, 0);
        /* reference: same fill done by hand on a host buffer (line at base) */
        std::memset(ref.data() + 64, 0xA5, size);

        const uint32_t first_line = addr & ~127u;
        const uint32_t last_line = (addr + size - 1) & ~127u;
        std::vector<uint64_t> v_before;
        for (uint32_t l = first_line; l <= last_line; l += 128)
            v_before.push_back(rsv::version(l).load(std::memory_order_relaxed));
        /* The line before the first touched one. base is line-aligned and addr
         * is base+64, so first_line == base and base-128 is the untouched one. */
        const uint64_t v_untouched = rsv::version(first_line - 128).load(std::memory_order_relaxed);

        pgw::fill(addr, 0xA5, size);

        bool bytes_ok = std::memcmp(vm::ptr(base), ref.data(), ref.size()) == 0;
        CHECK(bytes_ok, "mid-line fill leaves guest bytes identical to a plain memset");
        bool vers_ok = true;
        size_t i = 0;
        for (uint32_t l = first_line; l <= last_line; l += 128, i++)
            if (!(rsv::version(l).load(std::memory_order_relaxed) > v_before[i])) vers_ok = false;
        CHECK(vers_ok, "every line touched by the aligned fill advanced its version");
        CHECK(rsv::version(first_line - 128).load(std::memory_order_relaxed) == v_untouched,
              "the untouched line before the fill did not move");
    }

    /* ---- 2. Line-aligned fill of a whole page: same result. --------------- */
    {
        const uint32_t base = alloc_range(0x2000);
        const uint32_t size = 0x1000;
        pgw::fill(base, 0x3C, size);
        bool ok = true;
        for (uint32_t i = 0; i < size; i++) if (vm::ptr(base)[i] != 0x3C) ok = false;
        CHECK(ok, "page-aligned fill writes the whole range");
        CHECK(vm::ptr(base - 0) != nullptr, "sanity");
    }

    /* ---- 3. A-B-A through the aligned fill: reservation must fail. -------- */
    {
        const uint32_t base = alloc_range(0x1000);
        const uint32_t ea = base + 128 + 16;      /* second line, mid-line */
        pgw::fill(ea, 0, 4);
        ppu::Context ctx{};
        const uint32_t loaded = ppu::lwarx(ctx, vm::g_base, ea);
        pgw::fill(ea, 0xFF, 4);                    /* different bytes */
        pgw::fill(ea, 0, 4);                       /* restored bytes */
        const bool committed = ppu::stwcx(ctx, vm::g_base, ea, loaded + 1);
        CHECK(!committed, "aligned fill A-B-A invalidates the reservation (stwcx. fails)");
        CHECK(vm::read32(ea) == loaded, "the fill left the restored guest value");
    }

    /* ---- 4. Small mid-line fill smaller than one chunk head. -------------- */
    {
        const uint32_t base = alloc_range(0x1000);
        const uint32_t addr = base + 100;
        pgw::fill(addr, 0x7E, 20);                 /* stays inside one line */
        bool ok = true;
        for (uint32_t i = 0; i < 20; i++) if (vm::ptr(addr)[i] != 0x7E) ok = false;
        CHECK(ok, "sub-line fill writes exactly its range");
        CHECK(vm::ptr(addr - 1)[0] == 0 && vm::ptr(addr + 20)[0] == 0,
              "sub-line fill does not spill outside its range");
    }

    std::printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
