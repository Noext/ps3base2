#pragma once

#include "gpu/rsx_method_table.h"

#include <cstddef>
#include <cstdint>

/* What the PS3 declares as a FIFO method, and what to do with one it does not.
 *
 * The reference's dispatch is a 16384-entry table filled with invalid_method and
 * then assigned (rsx_methods.cpp:1277-1782). Every method the console has ends up
 * assigned; anything else reaches invalid_method, which logs and recovers
 * (rsx_methods.cpp:19-31). This runtime used to latch the value and say nothing,
 * so a desynchronised FIFO wrote arbitrary numbers into the register file and
 * every later frame was unexplained.
 *
 * The declared set and the names come from the reference, via
 * tools/gen_rsx_method_table.py -> runtime/include/gpu/rsx_method_table.h.
 *
 * Threading: note_unknown_method() is called by the RSX FIFO thread only, which is
 * why the counters are plain words rather than atomics.
 */
namespace gpu::rsx {

/* Is `reg` a method the console declares? `reg` is a byte address, as the packet
 * header carries it. Inline on purpose: it is asked once per FIFO argument, on
 * the RSX thread's hottest loop. */
inline bool method_known(uint32_t reg) { return rsx_method_known_raw(reg); }

/* The console's name for `reg`, or nullptr when it is not a declared method. */
const char* method_name(uint32_t reg);

struct UnknownMethod {
    uint32_t reg = 0;
    uint32_t arg = 0;
    uint32_t packet_start = 0;
    uint32_t packet_count = 0;
    uint64_t occurrences = 0; /* of this id, including this one */
    uint64_t total = 0;       /* of every unknown id so far */
    uint32_t distinct = 0;    /* unknown ids seen so far */
    bool first = false;       /* first time this id was seen */
    bool drop = false;        /* PS3BASE_RSX_UNKNOWN=drop: do not latch */
};

/* Record one occurrence of an undeclared method and log it: the first time an id
 * is seen, then every 4096th occurrence, so a flood stays measurable without
 * filling the disk. `packet_start` and `packet_count` are the fields the
 * reference prints: the register range the packet begins at and the argument
 * count its header claims (rsx_methods.cpp:22-24).
 *
 * Reads PS3BASE_RSX_UNKNOWN, "log" by default and "drop" to refuse the latch as
 * well. */
UnknownMethod note_unknown_method(uint32_t reg, uint32_t arg, uint32_t packet_start, uint32_t packet_count);

/* Render the log line. Pure: no I/O, no counters. Exposed so the wording and
 * every field can be checked without a GPU. Returns snprintf's convention. */
int format_unknown_method(char* out, size_t cap, const UnknownMethod& u);

uint64_t unknown_method_total();
uint32_t unknown_method_distinct();

/* Clear the counters. Tests only. */
void reset_unknown_methods();

}  // namespace gpu::rsx
