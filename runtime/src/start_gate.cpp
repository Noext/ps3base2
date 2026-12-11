#include "runtime/start_gate.h"

#include <chrono>
#include <cstdlib>

namespace start_gate {

bool enabled_value(const char* value) {
    if (!value || !*value) return true;
    return value[0] != '0';
}

bool enabled() {
    static const bool on = enabled_value(std::getenv("PS3BASE_PPU_START_GATE"));
    return on;
}

bool takes_precedence(int32_t child_prio, int32_t creator_prio) {
    /* Strict, as RPCS3 is: equal priority does not take precedence. But equal priority is
     * exactly the case that races for this title: auto_load and its creator are both 768, the
     * gate never arms, and the creator rewrites the argument buffer while the thread reads it
     * -- measured as a fault at guest 0x4ad, different every run.
     *
     * PS3BASE_PPU_START_GATE_EQUAL=1 arms the gate for equal priorities too, so a title whose
     * creator writes after start can be tested without rebuilding. Default off: this changes
     * thread ordering for every title, and that is a decision to make with measurements on
     * several titles, not one. */
    static const bool equal_gates = std::getenv("PS3BASE_PPU_START_GATE_EQUAL") != nullptr;
    return child_prio < creator_prio || (equal_gates && child_prio == creator_prio);
}

uint64_t budget_us() { return 5000; }

uint64_t clock_us() {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
}

}
