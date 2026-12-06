/* ps3base -- every event-flag field must lie inside EF_GUEST_SIZE. */
#include "runtime/spurs_ef.h"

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
    using namespace spursef;

    for (unsigned i = 0; i < kFieldCount; i++) {
        const Field& f = kFields[i];
        if (f.at + f.bytes > kGuestSize) {
            std::printf("FAIL field %s runs past kGuestSize (%u + %u > %u)\n",
                        f.name, f.at, f.bytes, kGuestSize);
            g_failures++;
        }
        g_checks++;
    }

    /* The guard's size must be the structure's size, not something near it. */
    check(kGuestSize == 0x80, "the guarded structure is 0x80 bytes");

    /* The last field ends before the end, which is what makes the guard sufficient. */
    check(kAddr + 8 <= kGuestSize, "addr is the last field and ends at 0x78");

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}