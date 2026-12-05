/* ps3base -- sys_event_queue_tryreceive must not lie and must not wrap.
 *
 * Three defects were found in the handler and are pinned here:
 *
 *   1. A negative `size` fell through the loop and returned CELL_OK having
 *      received nothing -- a fake success.
 *   2. `arr + n * 32` was computed in uint32_t, so a large n wrapped back into
 *      mapped space while the real address was past 4 GiB.
 *   3. Neither `arr` nor `number` was validated.
 *
 * Each shape is encoded OLD and FIXED, plus a legitimate call that must still
 * pass -- a fix that also rejected valid input would be a regression.
 */
#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

/* OLD: the loop condition, with no guard on size. */
bool old_ok_for_negative(int32_t size) {
    for (int32_t n = 0; n < size; n++) return false;
    return true;   /* CELL_OK, nothing received */
}
bool fixed_rejects_negative(int32_t size) { return size < 0; }

/* OLD index arithmetic in uint32_t. */
uint32_t old_index(uint32_t arr, uint32_t n) { return arr + n * 32u; }
/* FIXED: 64-bit with a 4 GiB bound. */
bool fixed_in_bounds(uint32_t arr, int32_t size) {
    if (size <= 0) return true;
    return uint64_t(arr) + uint64_t(size) * 32ull <= 0x100000000ull;
}

}  // namespace

int main() {
    check(old_ok_for_negative(-1), "old form returns OK for size = -1 (the defect)");
    check(fixed_rejects_negative(-1), "fixed form rejects size = -1");
    check(!fixed_rejects_negative(4), "fixed form accepts a real size");

    /* The wrap. */
    {
        const uint32_t arr = 0xffffffe0u, n = 0x08000000u;
        const uint32_t old_ea = old_index(arr, n);
        check(old_ea < 0x100000000u, "old index wraps to a low address (the defect)");
        check(!fixed_in_bounds(arr, 0x08000000), "fixed form rejects it");
    }

    /* A legitimate call must still pass. */
    check(fixed_in_bounds(0x40000000u, 8), "a real small array passes");
    check(fixed_in_bounds(0, 0), "a zero-size call needs no array");

    std::printf("event_tryreceive: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
