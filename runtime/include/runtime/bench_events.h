#pragma once

#include <cstdint>

/* Opt-in structured event stream for benchmark runs.
 *
 * PS3BASE_BENCH_EVENTS=<path> appends one JSON object per line:
 *
 *   {"v":1,"t":"stage","ts_ns":123,"stage":"gpu"}
 *   {"v":1,"t":"present","ts_ns":456,"n":1,"img":2,"frame":3}
 *
 * Nothing is opened and nothing is written when the variable is unset, so the
 * default run pays no I/O. The present counter is still maintained (one relaxed
 * atomic increment) because it is also the value a caller can read back.
 *
 * PS3BASE_BENCH_EVENTS_EVERY=N samples present lines: 0 and 1 mean every
 * successful present, N>1 writes only when the ordinal is a multiple of N. The
 * counter itself is never sampled.
 *
 * No title path, disc id, seed or licence text is ever written: events carry
 * only generic stage names, the monotonic present ordinal, the swapchain image
 * index and the presenter frame serial.
 */
namespace bench_events {

void init();
void shutdown();

bool enabled();
void stage(const char* name);

/* Call once per successful presentation, right after vkQueuePresentKHR. The
 * image index is the swapchain image that was presented. Returns the new
 * monotonic present ordinal, which starts at 1. */
uint64_t present(uint32_t image_index, uint64_t frame_serial);

/* Monotonic and maintained whether or not the stream is enabled. */
uint64_t present_count();
/* steady_clock nanoseconds of the last present event actually written, or 0
 * while the stream is disabled or before the first written event. A present
 * sampled away by PS3BASE_BENCH_EVENTS_EVERY does not move it, so the value
 * always matches a line that is in the file. */
uint64_t last_present_ns();

}  // namespace bench_events
