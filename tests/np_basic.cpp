/* ps3base -- sceNpBasicSetPresenceDetails2's decision, in order. */
#include "runtime/np_basic.h"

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
    using namespace npbasic;

    /* THE REGRESSION: a pointer whose structure is not fully mapped was read past. */
    check(answer(true, 1, false, 4) == kInvalidArgument, "an unmapped structure is refused, not read past");

    /* A null pointer is refused before anything else. */
    check(answer(false, 1, true, 4) == kInvalidArgument, "a null pointer is refused");

    /* Options outside 1..3 are refused before the extent is even consulted. */
    check(answer(true, 0, true, 4) == kInvalidArgument, "options 0 is refused");
    check(answer(true, 4, true, 4) == kInvalidArgument, "options 4 is refused");
    check(answer(true, 1, true, 4) == kOk, "options 1 is accepted");
    check(answer(true, 3, true, 4) == kOk, "options 3 is accepted");

    /* The payload cap is 128, and it is checked AFTER the extent: a well-formed call that is
     * too large gets EXCEEDS_MAX, not INVALID_ARGUMENT. */
    check(answer(true, 1, true, kMaxPayload) == kOk, "a payload of exactly 128 is accepted");
    check(answer(true, 1, true, kMaxPayload + 1) == kExceedsMax, "a payload of 129 is EXCEEDS_MAX");
    check(answer(true, 1, false, kMaxPayload + 1) == kInvalidArgument,
          "an unmapped structure is INVALID_ARGUMENT even when the payload is also too large");

    /* The constants themselves, so a change to any of them is visible here. */
    check(kStructureBytes == 0x20C, "the structure spans 0x20C");
    check(kMaxPayload == 128, "the payload cap is 128");

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}