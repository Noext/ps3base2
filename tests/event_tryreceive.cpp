/* ps3base -- sys_event_queue_tryreceive must not lie, wrap, or skip a pointer.
 *
 * Three defects lived in the handler's guards:
 *
 *   1. A negative `size` fell through the loop and returned CELL_OK having
 *      received nothing -- a fake success.
 *   2. `arr + n * 32` was computed in uint32_t, so a large n wrapped back into
 *      mapped space while the real address was past 4 GiB.
 *   3. Neither `arr` nor `number` was validated.
 *
 * This calls the REAL check the handler uses (lv2::event_tryreceive_check in
 * lv2/event.h). An earlier version restated the arithmetic locally and passed
 * with the defects reintroduced in event.cpp. */
#include "lv2/event.h"

#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

constexpr int32_t EINVAL_OK = 0;

}  // namespace

int main() {
    /* (1) a negative size must be refused, not silently succeed. */
    check(lv2::event_tryreceive_check(-1, 0x40000000u, 0x40000000u) != EINVAL_OK,
          "a negative size is refused (the old code returned CELL_OK)");

    /* (3) a null output count is always an error. */
    check(lv2::event_tryreceive_check(4, 0x40000000u, 0) != EINVAL_OK, "a null count is refused");

    /* (2) the wrap: an array near the top with a size that carries past 4 GiB. */
    check(lv2::event_tryreceive_check(8, 0xffffffe0u, 0x40000000u) != EINVAL_OK,
          "an array past 4 GiB is refused");
    /* The exact boundary: one 32-byte event at 0xffffffe0 fills [0xffffffe0,
     * 0x100000000), which is the last 32 bytes of the window. That is IN range,
     * so it must be accepted -- my first version of this test expected a refusal
     * and the real function corrected me. */
    check(lv2::event_tryreceive_check(1, 0xffffffe0u, 0x40000000u) == EINVAL_OK,
          "one event that ends exactly at 4 GiB is accepted");
    check(lv2::event_tryreceive_check(2, 0xffffffe0u, 0x40000000u) != EINVAL_OK,
          "two events there would cross 4 GiB and are refused");

    /* A null array is only an error when something could be copied. */
    check(lv2::event_tryreceive_check(4, 0, 0x40000000u) != EINVAL_OK, "a null array with size > 0 is refused");
    check(lv2::event_tryreceive_check(0, 0, 0x40000000u) == EINVAL_OK, "a zero-size call needs no array");

    /* The legitimate cases must pass. */
    check(lv2::event_tryreceive_check(8, 0x40000000u, 0x40000000u) == EINVAL_OK, "a real small array passes");
    check(lv2::event_tryreceive_check(0, 0x40000000u, 0x40000000u) == EINVAL_OK, "a zero-size call passes");

    std::printf("event_tryreceive: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
