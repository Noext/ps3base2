#pragma once

#include <cstdint>

/* The decision cellVdecGetPicture makes about its destination, pulled out of the
 * handler so a test can drive the REAL code.
 *
 * Three defects lived in the four lines this replaces:
 *
 *   1. `buf == 0` skipped the copy and still returned CELL_OK -- the picture was
 *      dropped and the caller was told it had been delivered.
 *   2. `buf + n` was never checked, so a destination near the top of the guest
 *      window with a large frame wrote past 4 GiB.
 *   3. `n` is a size_t but pgw::write takes uint32_t, so a frame over 4 GiB
 *      truncated the length.
 *
 * A test that restates this logic locally passes with the bugs reintroduced in
 * the handler. That happened here; the extraction is the correction. */
namespace vdec {

/* True when the handler may copy `n` bytes to `buf`. False means the call must
 * be refused with VDEC_ERROR_ARG before anything is written. */
inline bool destination_ok(uint32_t buf, uint64_t n) {
    if (!buf) return false;                       /* defect 1 */
    if (uint64_t(buf) + n > 0x100000000ull) return false;   /* defect 2 */
    if (n > 0xFFFFFFFFull) return false;          /* defect 3 */
    return true;
}

}  // namespace vdec
