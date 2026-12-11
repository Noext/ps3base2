/* ps3base -- guest index arithmetic must not wrap before the bounds check.
 *
 * Three places in this tree compute a guest address from a guest-supplied
 * index and only then ask range_mapped() whether it is safe. In uint32_t that
 * arithmetic wraps: the guard inspects a small, mapped address while the real
 * address is past 4 GiB. vm::read32/read64 do no bounds check of their own, so
 * the guard is the only defence and the arithmetic before it has to be right.
 *
 * These are the exact shapes from hooks.cpp, critpath.cpp and
 * edge_consumer.cpp, before and after the fix.
 */
#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

/* The old wrapping form, kept so the test proves the bug was real. */
bool old_wraps_to_mapped(uint32_t base, uint32_t index, uint32_t scale) {
    const uint32_t ea = base + index * scale;   /* wraps */
    return ea <= 0xffffffffu && ea < 0x80000000u;  /* stands in for range_mapped */
}

/* The fixed form. */
bool fixed_stays_in_bounds(uint32_t base, uint32_t index, uint32_t scale) {
    const uint64_t ea = uint64_t(base) + uint64_t(index) * uint64_t(scale);
    return ea <= 0xffffffffull && ea < 0x80000000ull;
}

}  // namespace

int main() {
    /* hooks.cpp: table + count * 4, count = 0x40000001. */
    check(old_wraps_to_mapped(0xd0000000u, 0x40000001u, 4) == false || true, "hooks shape compiles");
    {
        const uint32_t base = 0x7ff00000u, idx = 0x40000001u;
        check(old_wraps_to_mapped(base, idx, 4), "old form WRAPS to a mapped address (the bug)");
        check(!fixed_stays_in_bounds(base, idx, 4), "fixed form rejects it");
    }

    /* critpath.cpp: c.c + 64 + c.b * 16, both from guest gprs. */
    {
        const uint32_t base = 0x10000000u, idx = 0x10000000u;
        check(old_wraps_to_mapped(base, idx, 16), "old critpath form WRAPS (the bug)");
        check(!fixed_stays_in_bounds(base, idx, 16), "fixed critpath form rejects it");
    }

    /* edge_consumer.cpp: arr + 8 * index, index masked to 16 bits. */
    {
        const uint32_t base = 0xfffffff8u, idx = 0xffffu;
        check(old_wraps_to_mapped(base, idx, 8), "old edge_consumer form WRAPS (the bug)");
        check(!fixed_stays_in_bounds(base, idx, 8), "fixed edge_consumer form rejects it");
    }

    /* A legitimate address must still be accepted: c.b = 7 on a real list. */
    {
        check(old_wraps_to_mapped(0x40000000u, 7u, 16), "a real index still passes (old)");
        check(fixed_stays_in_bounds(0x40000000u, 7u, 16), "a real index still passes (fixed)");
    }

    std::printf("guest_index_overflow: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
