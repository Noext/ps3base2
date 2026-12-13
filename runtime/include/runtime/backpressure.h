#pragma once

#include <cstdint>
#include <vector>

/* Backpressure probe (perf/backpressure, measurement only).
 *
 * One question: are the 16-45 ms missing per frame GPU wait or guest CPU
 * work? Three wait families are timed where the guest/FIFO thread can block
 * on the GPU, and reported window by window (60 present_frame on the wgpu
 * path, 60 begin_frame on the Vulkan path):
 *
 *  - put_wait:  FIFO starved stretch (get==put in lv2::fifo_thread, the
 *    frametimeline "put_wait" definition: from the first empty observation
 *    to the first packet again). One sample per starved stretch (the
 *    frame-level put_wait is the sum of the stretches).
 *  - sema_wait: lv2 semaphore_wait() acquire (method 0x68 mismatched value),
 *    the guest waiting on a GPU-released word. One sample per acquire.
 *  - fence_wait: every blocking wait on GPU completion that the rhythm
 *    thread can hit -- presenter begin_frame vkWaitForFences (the Vulkan
 *    submit queue's fence) and wgpu present_frame Finish+QueueSubmit (the
 *    wgpu path has no blocking fence wait in the hot path: the ring pool
 *    never waits, it creates -- so Finish+Submit is the observable
 *    backpressure point there). One sample per wait.
 *
 * Ring: on the wgpu path there is no wait for a free ring -- a pool miss
 * creates a new buffer instead (ring_take_pooled returns nullptr). The
 * observable substitute is measured as ring_wait: the duration of that
 * wgpuDeviceCreateBuffer on a pool miss (the cost paid instead of waiting
 * for a fence). ring_miss counts pool misses with a non-empty pool and
 * queue_proxy (submits_issued - submits_done, sampled at each
 * present_frame) gauges the in-flight queue. On the Vulkan path the fence
 * wait IS the ring wait, so ring_* stays 0 there.
 *
 * Everything is fed only to the window accumulator; the probe never
 * changes what is rendered, queued or waited on. Unarmed (no
 * PS3BASE_BACKPRESSURE env) every entry point is one predictable branch,
 * like the frametimeline hooks.
 */
namespace backpressure {

bool enabled();          /* env set (read lazily: UWP sets env after load) */
void ring_wait_sample(uint64_t us);
void fence_wait_sample(uint64_t us);
void put_wait_sample(uint64_t us);
void sema_wait_sample(uint64_t us);
void ring_miss_event();
void frame_tick(uint64_t queue_proxy); /* once per frame boundary; emits every 60 */

/* p50/p95/max in ms over a sample vector (0 when empty). Exposed for the
 * window emitter; also unit-testable. */
struct Stats {
    double p50 = 0, p95 = 0, max = 0;
    uint64_t n = 0;
};
Stats stats_of(const std::vector<uint64_t>& us);

}  // namespace backpressure
