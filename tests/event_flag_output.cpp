/* ps3base -- a failed event-flag wait must not write the caller's output.
 *
 * Both sys_event_flag_trywait and sys_event_flag_wait wrote the output slot
 * BEFORE taking the failure path, so a call that reported CELL_EBUSY,
 * CELL_ECANCELED or CELL_ETIMEDOUT still clobbered the caller's memory with the
 * current pattern. A caller that inspects the slot after a failure then reads a
 * value the call never produced.
 *
 * This calls the REAL rule the handlers use (lv2::event_flag_writes_output in
 * lv2/sync.h). An earlier version restated the ordering locally and passed with
 * the defect reintroduced in sync.cpp. */
#include "lv2/sync.h"

#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

}  // namespace

int main() {
    /* THE REGRESSION: none of the failure paths may write the output. */
    check(!lv2::event_flag_writes_output(false, false, false), "a failed match does not write (trywait EBUSY)");
    check(!lv2::event_flag_writes_output(false, true, false), "a cancel does not write");
    check(!lv2::event_flag_writes_output(false, false, true), "a timeout does not write");
    check(!lv2::event_flag_writes_output(true, true, false), "a cancel after a match does not write");
    check(!lv2::event_flag_writes_output(true, false, true), "a timeout after a match does not write");

    /* The success path must write. */
    check(lv2::event_flag_writes_output(true, false, false), "a clean match writes the output");

    std::printf("event_flag_output: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
