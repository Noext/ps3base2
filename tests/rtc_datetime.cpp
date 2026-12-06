/* ps3base -- CellRtcDateTime's extent, driven as a decision. */
#include "runtime/rtc_datetime.h"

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
    check(rtcdt::kDateTimeBytes == rtcdt::kMicrosecondOffset + rtcdt::kMicrosecondWidth,
          "kDateTimeBytes covers the microsecond word");
    check(rtcdt::kDateTimeBytes == 16, "the structure is sixteen bytes as documented");
    check(rtcdt::kYearOffset + 2 <= rtcdt::kDateTimeBytes, "year is inside the structure");

    check(!rtcdt::date_time_fits(0), "a zero-byte mapping is refused");
    check(!rtcdt::date_time_fits(14), "fourteen bytes (the six u16 fields) is refused");
    check(!rtcdt::date_time_fits(rtcdt::kDateTimeBytes - 1), "one byte short is refused");
    check(rtcdt::date_time_fits(rtcdt::kDateTimeBytes), "exactly kDateTimeBytes is accepted");

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}