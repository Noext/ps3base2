#pragma once

#include <cstdint>

namespace host {

/* Returns the microseconds spent in the active spin, so a caller can account for
 * the CPU an exact short sleep costs. */
uint64_t sleep_us(uint64_t us);
void sleep_until_ns(int64_t steady_ns);

}
