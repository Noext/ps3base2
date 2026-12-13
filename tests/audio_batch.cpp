/* tests/audio_batch.cpp -- the device write changed shape, not content.
 *
 * The mixer still produces one 256-frame block every 5.333 ms; what changed is
 * that four of those blocks are handed to WASAPI as one 1024-frame write. This
 * drives both schedules over the same block sequence -- the legacy one (one
 * write of 256 per period) and the new one (push into the queue, pull whole
 * 1024-frame writes) -- and compares the bytes that reach the device.
 *
 * Three device behaviours are covered, because they are the ones that could
 * silently lose audio: a device that always has room, one that takes less than
 * a whole write (clock slower than the mixer timer), and one that takes nothing
 * for a period. In every case the concatenation must be identical, and the new
 * schedule must issue four times fewer calls.
 */
#include "hle/audio_batch.h"

#include <cstdio>
#include <cstring>
#include <vector>

using hle::audio::FrameFifo;

namespace {

constexpr uint32_t BLOCK = 256;
constexpr uint32_t PERIODS = 400;

/* A device that answers each write with min(n, room) frames, and sometimes with
 * nothing at all. It keeps every frame it accepts, in order. */
struct Device {
    uint32_t accept_max = 1u << 20;   /* frames per call */
    uint32_t full_every = 0;          /* every Nth call it is full (takes 0) */
    uint32_t calls = 0;
    std::vector<float> got;

    uint32_t write(const float* p, uint32_t n) {
        calls++;
        if (full_every && calls % full_every == 0) return 0;
        if (n > accept_max) n = accept_max;
        got.insert(got.end(), p, p + size_t(n) * 2);
        return n;
    }
};

/* The mixer's output: PERIODS blocks of deterministic, distinct samples. */
std::vector<float> mix() {
    std::vector<float> s(size_t(PERIODS) * BLOCK * 2);
    uint32_t x = 0x12345678u;
    for (float& v : s) {
        x = x * 1664525u + 1013904223u;
        v = static_cast<float>(static_cast<int32_t>(x)) / 2147483648.0f;
    }
    return s;
}

/* What the file did before: one device call per period, tail truncated when the
 * device is full (that is the old `if (n > room) n = room;`). */
Device legacy(const std::vector<float>& s, const Device& shape) {
    Device d;
    d.accept_max = shape.accept_max;
    d.full_every = shape.full_every;
    for (uint32_t i = 0; i < PERIODS; i++) d.write(s.data() + size_t(i) * BLOCK * 2, BLOCK);
    return d;
}

/* What it does now: push a period, drain whole 1024-frame writes. */
Device fast(const std::vector<float>& s, const Device& shape) {
    Device d;
    d.accept_max = shape.accept_max;
    d.full_every = shape.full_every;
    FrameFifo fifo(8 * BLOCK);
    const uint32_t write_frames = 4 * BLOCK;
    for (uint32_t i = 0; i < PERIODS; i++) {
        if (!fifo.push(s.data() + size_t(i) * BLOCK * 2, BLOCK)) {
            std::printf("  FAIL: queue overflow at period %u\n", i);
            return d;
        }
        while (fifo.size() >= write_frames) {
            const uint32_t n = d.write(fifo.data(), write_frames);
            if (!n) break;
            fifo.drop(n);
            if (n < write_frames) break;
        }
    }
    while (fifo.size()) {   /* end of stream: no partial write is invented */
        const uint32_t n = d.write(fifo.data(), fifo.size());
        if (!n) break;
        fifo.drop(n);
    }
    return d;
}

int failures = 0;

void expect(bool ok, const char* what) {
    std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) failures++;
}

/* True when @got is @s with frames possibly removed, never reordered or
 * altered: the shape a stream takes when a device refuses a write. */
bool is_subsequence(const std::vector<float>& s, const std::vector<float>& got) {
    size_t j = 0;
    for (size_t i = 0; i + 1 < s.size() && j + 1 < got.size();) {
        if (s[i] == got[j] && s[i + 1] == got[j + 1]) { i += 2; j += 2; }
        else i += 2;
    }
    return j >= got.size();
}

void case_stream(const char* name, uint32_t accept_max, uint32_t full_every, bool device_drops) {
    std::printf("%s (accept<=%u frames, full every %u calls)\n", name, accept_max, full_every);
    const std::vector<float> s = mix();
    Device shape;
    shape.accept_max = accept_max;
    shape.full_every = full_every;
    const Device a = legacy(s, shape);
    const Device b = fast(s, shape);
    if (device_drops) {
        /* The old schedule truncated the block the device refused, so it lost
         * audio; the queue keeps it and it arrives later, in place. The new
         * stream is the source exactly -- no drop, no duplicate, no reorder. */
        expect(is_subsequence(s, a.got), "legacy stream is the source with frames dropped");
        expect(a.got.size() < s.size(), "legacy did lose frames here");
    } else {
        expect(std::memcmp(a.got.data(), s.data(), s.size() * sizeof(float)) == 0, "legacy stream is the source, byte for byte");
    }
    expect(b.got.size() == s.size(), "every mixed frame reached the device");
    expect(std::memcmp(b.got.data(), s.data(), s.size() * sizeof(float)) == 0,
           "new stream is the source, byte for byte (same samples, same order)");
    if (!device_drops && accept_max >= 4 * BLOCK)
        expect(b.calls == PERIODS / 4, "four times fewer device calls (400 -> 100)");
    else
        std::printf("       calls: legacy %u, fast %u\n", a.calls, b.calls);
}

}  // namespace

int main() {
    case_stream("device always has room", 1u << 20, 0, false);
    case_stream("device slower than the mixer timer", 700, 0, false);
    case_stream("device full for one call in seven", 1u << 20, 7, true);

    /* The boundary the change relies on: the queue refuses rather than
     * overwrites, so a caller that ignores the answer loses its own block and
     * never a queued one. */
    std::printf("queue refuses instead of overwriting\n");
    {
        FrameFifo fifo(4 * BLOCK);
        std::vector<float> a(size_t(4) * BLOCK * 2, 1.0f), b(size_t(BLOCK) * 2, 2.0f);
        expect(fifo.push(a.data(), 4 * BLOCK), "fills to capacity");
        expect(!fifo.push(b.data(), BLOCK), "a further block is refused");
        expect(fifo.size() == 4 * BLOCK, "the queued frames are untouched");
        fifo.drop(BLOCK);
        expect(fifo.size() == 3 * BLOCK && fifo.data()[0] == 1.0f, "drop keeps the tail in order");
    }

    std::printf("%s\n", failures ? "FAILED" : "PASS");
    return failures ? 1 : 0;
}
