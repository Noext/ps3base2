/* ps3base -- the guest range check every handler now shares.
 *
 * Four handlers ask "does this guest range fit inside the 4 GiB window?" and
 * every one got it wrong the same way: the arithmetic was uint32_t, so a base
 * near the top plus a size wrapped back into mapped space while the true address
 * was past 4 GiB. The guard inspected a small, mapped address and the access
 * went wherever it liked.
 *
 * This drives the REAL function (runtime/guest_range.h), not a copy. The earlier
 * per-handler tests restated the arithmetic locally and passed with the bug
 * reintroduced in the handler -- they documented the fix without protecting it.
 * That is the defect this file corrects. */
#include "runtime/guest_range.h"

#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

}  // namespace

int main() {
    /* THE REGRESSION: base near the top, size that carries past 4 GiB. In
     * uint32_t this wrapped to a small address and was accepted. */
    check(!guest::range_fits(0xFFFFFFF0u, 0x20), "a base near the top with a size past 4 GiB is refused");
    check(!guest::range_fits(0xFFFFFF00u, 4096), "the vdec shape is refused");
    check(!guest::range_fits(0xfffffff8u, uint64_t(0x20000000) * 8), "the prx list shape is refused");
    check(!guest::range_fits(0xffffffe0u, uint64_t(0x08000000) * 32), "the event array shape is refused");

    /* The wrap is real: the uint32_t form lands low, the uint64_t form does not. */
    {
        const uint32_t base = 0xFFFFFFF0u;
        const uint64_t size = 0x20;
        const uint32_t wrapped = base + static_cast<uint32_t>(size);
        check(wrapped < base, "the uint32_t form really does wrap");
        check(!guest::range_fits(base, size), "and the real check refuses it");
    }

    /* Legitimate ranges must still pass. */
    check(guest::range_fits(0x40000000u, 64), "a small range low in the window passes");
    check(guest::range_fits(0x40000000u, 1920 * 1088 * 4), "a real 1080p frame passes");
    check(guest::range_fits(0, 0), "a zero-size range at 0 passes -- nothing is accessed");
    check(guest::range_fits(0xFFFFFFF0u, 0x10), "a range that ends exactly at 4 GiB passes");
    check(!guest::range_fits(0xFFFFFFF0u, 0x11), "one byte more is refused");

    /* The non-null variant, for destinations where null is an argument error. */
    check(!guest::range_fits_nonnull(0, 64), "a null destination is refused");
    check(!guest::range_fits_nonnull(0, 0), "a null destination is refused even at size 0");
    check(guest::range_fits_nonnull(0x40000000u, 64), "a real destination passes");

    std::printf("guest_range: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
