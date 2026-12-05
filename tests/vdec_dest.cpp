/* ps3base -- cellVdecGetPicture's destination decision, driven for real.
 *
 * Three defects lived in the four lines that copy a decoded frame:
 *
 *   1. `buf == 0` skipped the copy and still returned CELL_OK -- a fake success.
 *   2. `buf + n` was never checked, so a destination near 4 GiB overran.
 *   3. `n` is a size_t but pgw::write takes uint32_t, so a frame over 4 GiB
 *      truncated the length.
 *
 * This calls the REAL function the handler uses (runtime/vdec_dest.h). An
 * earlier version restated the arithmetic locally and passed with the bugs
 * reintroduced in cellVdec.cpp. */
#include "runtime/vdec_dest.h"

#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

}  // namespace

int main() {
    /* (1) the fake success: a null destination must be refused. */
    check(!vdec::destination_ok(0, 1024), "a null destination is refused");
    check(!vdec::destination_ok(0, 0), "a null destination is refused even at size 0");

    /* (2) the wrap past 4 GiB. */
    check(!vdec::destination_ok(0xFFFFFF00u, 4096), "a destination past 4 GiB is refused");
    check(vdec::destination_ok(0xFFFFFF00u, 256), "a destination that fits exactly is accepted");
    check(!vdec::destination_ok(0xFFFFFF00u, 257), "one byte more is refused");

    /* (3) the size_t -> uint32_t truncation. */
    {
        const uint64_t big = uint64_t(70000) * 70000 * 4;   /* > 4 GiB */
        check(big > 0xFFFFFFFFull, "the test length really exceeds uint32_t");
        check(!vdec::destination_ok(0x40000000u, big), "a length over 4 GiB is refused");
    }

    /* A real frame must still pass. */
    check(vdec::destination_ok(0x40000000u, 1920 * 1088 * 4), "a real 1080p frame passes");
    check(vdec::destination_ok(0x40000000u, 0), "a zero-length copy passes");

    std::printf("vdec_dest: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
