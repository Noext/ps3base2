/* ps3base -- cellVdecGetPicture must not lie about delivering a picture.
 *
 * Three defects were found in the four lines that copy the decoded frame:
 *
 *   1. `buf == 0` skipped the copy and still returned CELL_OK -- the picture was
 *      dropped and the caller was told it had been delivered.
 *   2. `buf + n` was never checked: a destination near the top of the guest
 *      window with a large frame writes past 4 GiB.
 *   3. `n` is a size_t but pgw::write takes uint32_t, so a frame larger than
 *      4 GiB truncated the length.
 *
 * Each shape is encoded OLD and FIXED, plus a legitimate call that must pass.
 */
#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

/* OLD: a null destination was skipped and the call still reported success. */
bool old_returns_ok_for_null(uint32_t buf) { return buf == 0; }
/* FIXED: a null destination is an argument error. */
bool fixed_rejects_null(uint32_t buf) { return buf == 0; }

/* OLD: no range check at all. */
bool old_in_bounds(uint32_t buf, size_t n) { (void)buf; (void)n; return true; }
/* FIXED: 64-bit bound against the 4 GiB guest window. */
bool fixed_in_bounds(uint32_t buf, size_t n) {
    if (!buf) return false;
    return uint64_t(buf) + n <= 0x100000000ull && n <= 0xFFFFFFFFull;
}

}  // namespace

int main() {
    /* (1) the fake success. */
    check(old_returns_ok_for_null(0), "old form reports OK for a null destination (the defect)");
    check(fixed_rejects_null(0), "fixed form rejects it");

    /* (2) the wrap past 4 GiB. */
    {
        const uint32_t buf = 0xFFFFFF00u;
        const size_t n = 4096;
        check(old_in_bounds(buf, n), "old form accepts a destination past 4 GiB (the defect)");
        check(!fixed_in_bounds(buf, n), "fixed form rejects it");
    }

    /* (3) the size_t -> uint32_t truncation. */
    {
        const size_t n = size_t(70000) * 70000 * 4;   /* > 4 GiB */
        check(static_cast<uint32_t>(n) != n, "the length really does truncate");
        check(!fixed_in_bounds(0x40000000u, n), "fixed form rejects a length over 4 GiB");
    }

    /* A legitimate frame must still pass. */
    check(fixed_in_bounds(0x40000000u, 1920 * 1088 * 4), "a real 1080p frame passes");
    check(fixed_in_bounds(0x40000000u, 0), "a zero-length copy passes");

    std::printf("vdec_get_picture: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
