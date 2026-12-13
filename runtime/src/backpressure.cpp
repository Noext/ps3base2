#include "runtime/backpressure.h"
#include "runtime/log.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>

/* Implementation of the backpressure probe. One window accumulator per
 * family, emitted every 60 frame boundaries (present_frame on the wgpu
 * path, begin_frame on the Vulkan path -- the emitter is called from both,
 * so a session prints whichever path actually presented).
 *
 * Threading: put_wait/sema_wait/fence_wait(Vulkan) are fed from the FIFO
 * thread; ring_wait/fence_wait(wgpu)/frame_tick from the wgpu thread,
 * which IS the FIFO thread in the UWP/D3D12 build (draws run there). All
 * feeds therefore run on one thread in practice; the accumulator stays
 * lock-free plain state like the frametimeline row, which documents the
 * same single-owner assumption. */
namespace backpressure {

namespace {

bool env_on() {
    /* Lazy read (function-local static): uwp_entry sets the environment
     * after DLL load, so a load-time read would freeze the probe off. */
    static const bool on = [] {
        const char* e = std::getenv("PS3BASE_BACKPRESSURE");
        return e && *e && e[0] != '0';
    }();
    return on;
}

std::vector<uint64_t> g_ring, g_fence, g_put, g_sema;
uint64_t g_ring_miss = 0;
uint64_t g_frames = 0;
uint64_t g_stalls = 0;       /* samples >= 1 ms in any family this window */
uint64_t g_qproxy_max = 0;

inline void note_stall(uint64_t us) { if (us >= 1000) ++g_stalls; }

void emit_window() {
    const Stats r = stats_of(g_ring), f = stats_of(g_fence);
    const Stats p = stats_of(g_put), se = stats_of(g_sema);
    LOG_INFO("backpressure",
             "backpressure: ring_wait_ms p50=%.3f/%.3f/%.3f fence_wait_ms p50=%.3f/%.3f/%.3f "
             "put_wait_ms p50=%.3f/%.3f/%.3f sema_wait_ms p50=%.3f/%.3f/%.3f "
             "stalls=%llu queue_proxy_max=%llu ring_miss=%llu",
             /* ring_wait */ r.p50 * 1e-3, r.p95 * 1e-3, r.max * 1e-3,
             /* fence_wait */ f.p50 * 1e-3, f.p95 * 1e-3, f.max * 1e-3,
             /* put_wait */ p.p50 * 1e-3, p.p95 * 1e-3, p.max * 1e-3,
             /* sema_wait */ se.p50 * 1e-3, se.p95 * 1e-3, se.max * 1e-3,
             (unsigned long long)g_stalls,
             (unsigned long long)g_qproxy_max,
             (unsigned long long)g_ring_miss);
    g_ring.clear(); g_fence.clear(); g_put.clear(); g_sema.clear();
    g_ring_miss = 0; g_stalls = 0; g_qproxy_max = 0;
}

}  // namespace

bool enabled() { return env_on(); }

Stats stats_of(const std::vector<uint64_t>& us) {
    Stats s;
    s.n = us.size();
    if (us.empty()) return s;
    std::vector<uint64_t> v = us;
    std::sort(v.begin(), v.end());
    auto at = [&](double p) { return double(v[size_t(p * double(v.size() - 1))]); };
    s.p50 = at(0.50); s.p95 = at(0.95); s.max = double(v.back());
    return s;
}

void ring_wait_sample(uint64_t us) {
    if (!env_on()) return;
    g_ring.push_back(us);
    note_stall(us);
}

void fence_wait_sample(uint64_t us) {
    if (!env_on()) return;
    g_fence.push_back(us);
    note_stall(us);
}

void put_wait_sample(uint64_t us) {
    if (!env_on()) return;
    g_put.push_back(us);
    note_stall(us);
}

void sema_wait_sample(uint64_t us) {
    if (!env_on()) return;
    g_sema.push_back(us);
    note_stall(us);
}

void ring_miss_event() {
    if (!env_on()) return;
    ++g_ring_miss;
}

void frame_tick(uint64_t queue_proxy) {
    if (!env_on()) return;
    if (queue_proxy > g_qproxy_max) g_qproxy_max = queue_proxy;
    if (++g_frames >= 60) {
        g_frames = 0;
        emit_window();
    }
}

}  // namespace backpressure
