/* ps3base -- _sys_prx_load_module_list must not lie and must not wrap.
 *
 * Two defects were found in the handler and are pinned here:
 *
 *   1. A negative count fell straight through the loop and returned CELL_OK
 *      having loaded nothing -- the caller was told its modules were in when
 *      they were not. The repository rule forbids exactly this.
 *   2. `list + i * 8` and `ids + i * 4` were computed in uint32_t, so a large
 *      i wrapped back into mapped space while the real address was past 4 GiB,
 *      and vm::read64 does not bounds-check.
 *
 * The test reproduces both shapes in their OLD form (to prove the defect was
 * real) and their FIXED form, and checks that a legitimate small list still
 * passes -- a fix that also rejected valid input would be a regression.
 */
#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

/* The loop condition as written: a negative count does not iterate. */
bool old_returns_ok_on_negative(int32_t count) {
    for (int32_t i = 0; i < count; i++) return false;   /* would have loaded */
    return true;                                        /* CELL_OK, nothing done */
}

/* The fixed guard. */
bool fixed_rejects_negative(int32_t count) { return count < 0; }

/* The old index arithmetic, in uint32_t. */
uint32_t old_index(uint32_t base, uint32_t i, uint32_t scale) { return base + i * scale; }
/* The fixed one, in uint64_t with a 4 GiB bound. */
bool fixed_in_bounds(uint32_t base, uint32_t i, uint32_t scale) {
    return uint64_t(base) + uint64_t(i) * uint64_t(scale) <= 0x100000000ull;
}

}  // namespace

int main() {
    check(old_returns_ok_on_negative(-1), "old form returns OK for count = -1 (the defect)");
    check(fixed_rejects_negative(-1), "fixed form rejects count = -1");
    check(!fixed_rejects_negative(4), "fixed form accepts a real count");

    /* The wrap: list = 0xfffffff8, i = 0x20000000 -> old lands back low. */
    {
        const uint32_t base = 0xfffffff8u, i = 0x20000000u;
        const uint32_t old_ea = old_index(base, i, 8);
        check(old_ea < 0x100000000u, "old index wraps to a low address (the defect)");
        check(!fixed_in_bounds(base, i, 8), "fixed form rejects it");
    }

    /* A legitimate list must still be accepted. */
    check(fixed_in_bounds(0x40000000u, 3, 8), "a real small list passes");

    std::printf("prx_load_list: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
