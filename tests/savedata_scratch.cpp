/* ps3base -- the save-data scratch plan: no overlap, everything fits. */
#include "runtime/savedata_scratch.h"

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
    using namespace sdscratch;

    for (unsigned i = 0; i < kRegionCount; i++) {
        const Region& r = kRegions[i];
        if (!(r.at + r.bytes <= kScratchSize)) {
            std::printf("FAIL %s runs past the buffer (%u + %u > %u)\n", r.name, r.at, r.bytes, kScratchSize);
            g_failures++;
        }
        g_checks++;
    }

    /* No two regions may overlap: an overlap corrupts one structure with another. */
    for (unsigned i = 0; i < kRegionCount; i++) {
        for (unsigned j = i + 1; j < kRegionCount; j++) {
            const Region& a = kRegions[i];
            const Region& b = kRegions[j];
            const bool overlap = a.at < b.at + b.bytes && b.at < a.at + a.bytes;
            if (overlap) {
                std::printf("FAIL %s and %s overlap\n", a.name, b.name);
                g_failures++;
            }
            g_checks++;
        }
    }

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}