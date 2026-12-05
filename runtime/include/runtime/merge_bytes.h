#pragma once

#include <cstdint>
#include <cstring>

/* The byte-merge loop inside rsv::commit_if, pulled out so a test can drive the
 * REAL code.
 *
 * The loop merges the caller's data into guest memory 8 bytes at a time. Every
 * caller in this tree passes size = 128, a multiple of 8, so the loop was safe by
 * luck: a caller passing 20 read [20, 28) out of BOTH buffers. AddressSanitizer
 * reported it as a heap-buffer-overflow.
 *
 * The fix keeps the 8-byte body and merges the tail byte by byte. A test that
 * restates this loop locally cannot catch a regression in it -- the previous
 * version of tests/commit_if_merge.cpp said "kept in sync by hand" and did
 * exactly that. */
namespace rsv {

/* Merge `size` bytes of `data` into `dst`, but only where they differ from
 * `expected`. Returns how many bytes were written. Touches exactly `size` bytes
 * of each buffer: never reads or writes past it, whatever `size` is. */
inline uint32_t merge_bytes(uint8_t* dst, const uint8_t* expected, const uint8_t* data, uint32_t size) {
    uint32_t acc = 0;
    uint32_t mi = 0;
    for (; mi + 8 <= size; mi += 8) {
        uint64_t want, was;
        std::memcpy(&want, data + mi, 8);
        std::memcpy(&was, expected + mi, 8);
        if (want == was) continue;
        for (uint32_t b = 0; b < 8; b++) {
            if (data[mi + b] != expected[mi + b]) { dst[mi + b] = data[mi + b]; acc++; }
        }
    }
    for (; mi < size; mi++) {
        if (data[mi] != expected[mi]) { dst[mi] = data[mi]; acc++; }
    }
    return acc;
}

}  // namespace rsv
