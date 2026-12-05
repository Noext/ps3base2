/* ps3base -- the byte-merge loop in rsv::commit_if must not read past `size`.
 *
 * commit_if merges the caller's data into guest memory 8 bytes at a time. Every
 * caller in this tree passes size = 128, which is a multiple of 8, so the loop
 * was safe by luck: a caller passing 20 would read [20, 28) out of both source
 * buffers. AddressSanitizer reports it as a heap-buffer-overflow (reproduced
 * with the exact loop before the fix).
 *
 * This pins the loop's contract: for every size from 0 to 64 the merge must
 * touch exactly `size` bytes and produce the byte-wise reference result.
 */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

/* The loop exactly as it is written in reservation.cpp after the fix. Kept in
 * sync by hand: the test is the specification the fix has to satisfy. */
uint64_t merge(uint8_t* dst, const uint8_t* expected, const uint8_t* data, uint32_t size) {
    uint64_t acc = 0;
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

}  // namespace

int main() {
    /* Buffers are sized to exactly `size`: under ASan any read past the end is
     * reported, so this also proves the loop stays inside. */
    for (uint32_t size = 0; size <= 64; size++) {
        std::vector<uint8_t> expected(size, 0x11);
        std::vector<uint8_t> data(size);
        std::vector<uint8_t> dst(size, 0);
        for (uint32_t i = 0; i < size; i++) data[i] = static_cast<uint8_t>(i * 7 + 1);

        uint8_t* p = dst.empty() ? nullptr : dst.data();
        const uint8_t* q = expected.empty() ? nullptr : expected.data();
        const uint8_t* r = data.empty() ? nullptr : data.data();
        const uint64_t got = merge(p, q, r, size);

        std::vector<uint8_t> ref(size, 0);
        uint64_t want = 0;
        for (uint32_t i = 0; i < size; i++) {
            if (data[i] != expected[i]) { ref[i] = data[i]; want++; }
        }
        if (got != want) { std::printf("FAIL size %u: %llu merged, expected %llu\n", size,
                                       (unsigned long long)got, (unsigned long long)want); g_failures++; }
        if (size && std::memcmp(ref.data(), dst.data(), size) != 0) {
            std::printf("FAIL size %u: bytes differ from the reference\n", size);
            g_failures++;
        }
    }
    std::printf("commit_if_merge: %d failures (sizes 0..64)\n", g_failures);
    return g_failures ? 1 : 0;
}
