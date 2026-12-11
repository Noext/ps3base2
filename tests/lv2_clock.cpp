/* ps3base -- the guest system clock must be monotone and must not report the epoch. */
#include "runtime/lv2_clock.h"

#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool ok, const char* what) {
    g_checks++;
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

}  // namespace

int main() {
    using namespace lv2clock;

    /* THE REGRESSION: the syscall returned a constant 0. */
    check(from_timebase(0, 0) == kEpochUs, "at the start the clock reads one second, not zero");
    check(from_timebase(0, 0) != 0, "the clock never reports the epoch");

    /* Monotone: a later timebase cannot yield an earlier microsecond count. */
    const uint64_t start = 12345;
    uint64_t prev = from_timebase(start, start);
    for (uint64_t n = 1; n <= 1000; n++) {
        const uint64_t v = from_timebase(start + n * 80000, start);
        if (v < prev) {
            std::printf("FAIL the clock went backwards at %llu\n", (unsigned long long)n);
            g_failures++;
            break;
        }
        prev = v;
    }
    g_checks++;

    /* One millisecond of timebase is exactly 1000 us. */
    check(from_timebase(80 * 1000, 0) - from_timebase(0, 0) == 1000, "a millisecond of timebase is 1000 us");
    check(kDivisor == 80, "the timebase is 80 MHz");

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}