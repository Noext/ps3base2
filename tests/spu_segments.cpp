/* ps3base -- a guest segment table must not wrap before the bounds check.
 *
 * Both _sys_spu_image_get_segments and sys_spu_thread_initialize walk a guest
 * segment table with `base + i * 0x18` computed in uint32_t. With a base near
 * the top of the window and i >= 1 the sum wraps to a LOW, MAPPED address while
 * the true address is past 4 GiB. vm::write32 and vm::read32 do no bounds check,
 * so the access lands in low guest memory: silent corruption, not a fault.
 *
 * This drives the REAL function the handlers use (spu::segment_fits in
 * lv2/spu_segments.h). A restated copy would pass with the bug reintroduced.
 *
 * The title this worktree targets never calls the SPU, so this is latent here.
 * It is not latent for the other title that shares this runtime. */
#include "lv2/spu_segments.h"

#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

}  // namespace

int main() {
    /* THE REGRESSION: base near the top, i = 1 carries past 4 GiB. In uint32_t
     * this wrapped to 0x00000008 -- low, mapped, and written to. */
    check(!spu::segment_fits(0xFFFFFFF0u, 1), "segment 1 at a base near the top is refused");
    check(!spu::segment_fits(0xFFFFFFF0u, 2), "segment 2 there is refused");
    check(!spu::segment_fits(0xFFFFFF00u, 32), "a full 32-segment table past 4 GiB is refused");

    /* The wrap is real, and this is the arithmetic that caused it. */
    {
        const uint32_t base = 0xFFFFFFF0u;
        const uint32_t wrapped = base + 1u * 0x18u;
        check(wrapped == 0x8u, "the uint32_t form really does land at 0x8");
        check(!spu::segment_fits(base, 1), "and the real check refuses it");
    }

    /* The boundary: the last segment that ends exactly at 4 GiB is legal. */
    check(spu::segment_fits(0xFFFFFFE8u, 0), "a segment ending exactly at 4 GiB is accepted");
    check(!spu::segment_fits(0xFFFFFFE9u, 0), "one byte past is refused");

    /* Legitimate tables must still pass, and the address must be right. */
    check(spu::segment_fits(0x40000000u, 0), "a real table, segment 0, passes");
    check(spu::segment_fits(0x40000000u, 31), "a real table, last segment, passes");
    check(spu::segment_address(0x40000000u, 0) == 0x40000000u, "segment 0 is at the base");
    check(spu::segment_address(0x40000000u, 1) == 0x40000018u, "segment 1 is one entry along");
    check(spu::segment_address(0x40000000u, 31) == 0x40000000u + 31u * 0x18u, "segment 31 is right");

    std::printf("spu_segments: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
