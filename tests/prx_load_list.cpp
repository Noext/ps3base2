/* ps3base -- _sys_prx_load_module_list must not lie and must not wrap.
 *
 * Two defects lived in the handler's guards:
 *
 *   1. A negative `count` fell straight through the loop and returned CELL_OK
 *      having loaded nothing -- the caller was told its modules were in when they
 *      were not.
 *   2. `list + i * 8` and `ids + i * 4` were computed in uint32_t, so a large i
 *      wrapped back into mapped space while the real address was past 4 GiB.
 *
 * This calls the REAL check the handler uses (prx::load_list_check in lv2/prx.h).
 * An earlier version restated the arithmetic locally and passed with the defects
 * reintroduced in prx.cpp. */
#include "lv2/prx.h"

#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

}  // namespace

int main() {
    /* (1) a negative count must be refused, not silently succeed. */
    check(prx::load_list_check(-1, 0x40000000u, 0x40000000u) == prx::kInvalid,
          "a negative count is refused (the old code returned CELL_OK)");

    /* A count of 0 is a legal no-op, not an error. */
    check(prx::load_list_check(0, 0, 0) == prx::kOk, "a zero count is a legal no-op");

    /* (2) the wrap, in both arrays. */
    check(prx::load_list_check(4, 0xfffffff8u, 0x40000000u) == prx::kFault, "a list past 4 GiB is refused");
    check(prx::load_list_check(4, 0x40000000u, 0xfffffff8u) == prx::kFault, "an ids array past 4 GiB is refused");
    check(prx::load_list_check(0x20000000, 0xfffffff8u, 0x40000000u) == prx::kFault,
          "a huge count with a high list is refused");

    /* Null pointers are refused when entries would be read. */
    check(prx::load_list_check(4, 0, 0x40000000u) == prx::kFault, "a null list is refused");
    check(prx::load_list_check(4, 0x40000000u, 0) == prx::kFault, "a null ids array is refused");

    /* The boundary: 4 entries at 0xffffffe0 fill exactly to 4 GiB for the list. */
    check(prx::load_list_check(4, 0xffffffe0u, 0x40000000u) == prx::kOk,
          "a list that ends exactly at 4 GiB is accepted");
    check(prx::load_list_check(5, 0xffffffe0u, 0x40000000u) == prx::kFault,
          "one entry more crosses 4 GiB and is refused");

    /* A legitimate small list must pass. */
    check(prx::load_list_check(3, 0x40000000u, 0x40000000u) == prx::kOk, "a real small list passes");

    std::printf("prx_load_list: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
