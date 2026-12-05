/* ps3base -- the byte-merge loop in rsv::commit_if must not read past `size`.
 *
 * commit_if merges the caller's data into guest memory 8 bytes at a time. Every
 * caller in this tree passes size = 128, a multiple of 8, so the loop was safe by
 * luck: a caller passing 20 read [20, 28) out of BOTH source buffers.
 * AddressSanitizer reported it as a heap-buffer-overflow.
 *
 * This drives the REAL loop (rsv::merge_bytes in runtime/merge_bytes.h), not a
 * copy. The previous version of this file said "kept in sync by hand" and
 * restated the loop, so it could not catch a regression in reservation.cpp.
 *
 * The buffers below are exactly `size` bytes with no slack, so an overread is
 * caught by ASan rather than hidden by padding. */
#include "runtime/merge_bytes.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

}  // namespace

int main() {
    /* Every size from 0 to 64: the merge must touch exactly `size` bytes and
     * produce the byte-wise reference result. Sizes that are not a multiple of 8
     * are the ones the old loop overran on. */
    for (uint32_t size = 0; size <= 64; size++) {
        /* No slack: exactly `size` bytes each. */
        std::vector<uint8_t> dst(size), expected(size), data(size);
        for (uint32_t i = 0; i < size; i++) {
            expected[i] = static_cast<uint8_t>(i * 7 + 1);
            dst[i] = 0xEE;                                  /* sentinel */
            data[i] = (i % 3 == 0) ? expected[i] : static_cast<uint8_t>(i * 5 + 2);
        }

        const uint32_t written = rsv::merge_bytes(dst.data(), expected.data(), data.data(), size);

        /* The reference: byte by byte, write only where data differs. */
        uint32_t want_written = 0;
        for (uint32_t i = 0; i < size; i++) {
            const bool differs = data[i] != expected[i];
            if (differs) want_written++;
            const uint8_t want = differs ? data[i] : 0xEE;
            if (dst[i] != want) {
                std::printf("FAIL size=%u byte %u: got 0x%02x want 0x%02x\n", size, i, dst[i], want);
                g_failures++;
                break;
            }
        }
        if (written != want_written) {
            std::printf("FAIL size=%u: wrote %u bytes, reference says %u\n", size, written, want_written);
            g_failures++;
        }
    }

    /* The specific shape ASan caught: size 20 is not a multiple of 8. */
    {
        std::vector<uint8_t> dst(20), expected(20), data(20);
        for (int i = 0; i < 20; i++) { expected[i] = 0; data[i] = static_cast<uint8_t>(i + 1); }
        check(rsv::merge_bytes(dst.data(), expected.data(), data.data(), 20) == 20,
              "size 20 writes all 20 bytes and reads no further");
    }

    std::printf("commit_if_merge: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
