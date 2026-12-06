/* ps3base -- the presence-details extent, driven as a decision. */
#include "runtime/np_presence.h"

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
    check(nppresence::kPresenceBytes == nppresence::kPayloadSizeOffset + nppresence::kWordWidth,
          "kPresenceBytes covers the last word read");
    check(nppresence::kStructSizeOffset + 4 <= nppresence::kPresenceBytes,
          "struct_size is inside the structure");
    check(nppresence::kPayloadSizeOffset + 4 <= nppresence::kPresenceBytes,
          "the payload-size word is inside the structure");

    /* The overrun that was: a pointer sized for the first word only must be refused. */
    check(!nppresence::details_fit(4), "a four-byte structure is refused (this was the 520-byte overrun)");
    check(!nppresence::details_fit(nppresence::kPayloadSizeOffset), "everything short of the last word is refused");
    check(!nppresence::details_fit(nppresence::kPresenceBytes - 1), "one byte short is refused");
    check(nppresence::details_fit(nppresence::kPresenceBytes), "exactly kPresenceBytes is accepted");

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}