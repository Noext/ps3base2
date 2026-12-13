#include "runtime/frametimeline.h"
#include "runtime/session.h"
#include "runtime/log.h"

#include <algorithm>
#include <filesystem>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

/* One clock for every stamp (steady_clock ns). FIFO-thread functions own the
 * accumulating row; vblank-thread functions only publish atomics, so no lock
 * sits in the packet loop. Emission happens on the FIFO thread, deferred
 * until the tick after flip_done, which makes vb_after a real tick.
 * Off (no sentinel): every entry point is one predictable branch on a
 * function-local static const bool, the same shape execute() already uses
 * for its stats. The flag is read lazily on first use, NOT at load time:
 * the namespace-scope initializer ran during DLL load, before the UWP
 * sentinel could set GOWA_FRAMETIMELINE=1, so the probe stayed off for the
 * whole 17:56 console session and left a 0-byte CSV. First use always
 * happens after the sentinel (packet_consumed / flip_requested on FIFO). */
namespace frametimeline {

namespace {

struct Row {
    int64_t prod_first = 0, prod_last = 0, put_first_ns = 0, put_last_ns = 0;
    int64_t draw_first = 0, draw_last = 0, submit_begin = 0, submit_end = 0;
    int64_t flip_req = 0, present_done = 0;
    /* Microsecond accumulators for the four FIFO-silence candidates. */
    int64_t put_wait_us = 0, sema_wait_us = 0, sync_wait_us = 0;
    int64_t stageu_us = 0, submit_us = 0, live_flush_us = 0;
    uint32_t put_first = 0, put_last = 0, buffer = 0;
    uint64_t packets = 0, draws = 0;
};

/* Lazy: a namespace-scope initializer would run at DLL load, before
 * ps3base_uwp_main sets GOWA_FRAMETIMELINE from the sentinel, and freeze
 * the probe off. A function-local static reads the variable only on the
 * first hook call, which is after the sentinel has run. */
bool env_on() {
    static const bool on = [] {
        /* Canonical GOWA_FRAMES_HIST first, historical GOWA_FRAMETIMELINE
         * alias identical. Both names come from frametimeline.h constants
         * (single definition site); the canonical literal stays in the
         * binary so the session scripts' pre-check accepts the DLL. */
        const char* e = std::getenv(kEnvHist);
        if (!e || !*e || e[0] == '0') e = std::getenv(kEnvHistAlt);
        return e && *e && e[0] != '0';
    }();
    return on;
}

/* Cross-thread stamps (vblank thread writes, FIFO thread reads at emit). */
std::atomic<int64_t> g_vb_last{0};
std::atomic<uint64_t> g_vb_seq{0};
std::atomic<int64_t> g_fd_ns{0};        /* flip_done stamp */
std::atomic<int64_t> g_fd_vb_before{0}; /* tick stamp of the flip_done tick */
std::atomic<uint64_t> g_fd_vb_seq{0};
std::atomic<uint64_t> g_fd_seq{0};

/* FIFO-thread owned state (packet/draw/flip/submit all run there). */
Row g_cur, g_pending;
bool g_has_pending = false;
int64_t g_idle_since = 0; /* starvation across a frame boundary, for put_wait */
FILE* g_out = nullptr;
bool g_open_tried = false;
uint64_t g_frame_no = 0;
int64_t g_prev_fd_ns = 0;
std::vector<int64_t> g_gaps; /* flip-to-flip ns, for the summary histogram */

double ms_of(int64_t a, int64_t b) { return (a && b) ? double(b - a) * 1e-6 : 0.0; }

void ensure_open() {
    if (g_out || g_open_tried) return;
    g_open_tried = true;
    /* session::begin() has already create_directories(GOWA_SESSION_DIR), but
     * re-assert it: if the folder vanished (or begin() raced), fopen would
     * fail silently and the whole session would be unmeasured. */
    {
        std::error_code ec;
        std::filesystem::create_directories(session::dir(), ec);
        if (ec) {
            LOG_WARN("frametimeline", "cannot create session dir %s", session::dir().c_str());
            return;
        }
    }
    g_out = session::open("frametimeline.csv");
    if (!g_out) {
        LOG_WARN("frametimeline", "cannot open %s/frametimeline.csv", session::dir().c_str());
        return;
    }
    std::fprintf(g_out,
        "frame,buffer,flip_seq,prod_first_ns,prod_last_ns,put_first,put_last,"
        "put_first_ns,put_last_ns,draw_first_ns,draw_last_ns,"
        "submit_begin_ns,submit_end_ns,flip_req_ns,present_done_ns,flip_done_ns,"
        "vb_before_ns,vb_after_ns,packets,draws,production_ms,guest_put_span_ms,"
        "draw_ms,gap_draw_to_submit_ms,submit_span_ms,present_tail_ms,"
        "gap_submit_to_flipreq_ms,flip_wait_ms,vblank_align_ms,vblank_lag_ms,gap_ms,"
        "put_wait_us,sema_wait_us,sync_wait_us,stageu_us,submit_us,live_flush_us,"
        "sum_segments_ms,residual_ms\n");
    /* The header must reach disk immediately: with the old code it sat in the
     * stdio buffer and the CSV was 0 bytes when the app was stopped. */
    std::fflush(g_out);
    LOG_INFO("frametimeline", "csv %s/frametimeline.csv open, header written", session::dir().c_str());
}

int64_t pct(std::vector<int64_t>& sorted, double p) {
    if (sorted.empty()) return 0;
    size_t i = size_t(p * double(sorted.size() - 1));
    return sorted[i];
}

void write_summary() {
    if (!session::active()) return;
    std::string path = session::dir() + "/frametimeline-summary.txt";
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::vector<int64_t> s = g_gaps;
    std::sort(s.begin(), s.end());
    const double n = double(s.size());
    auto frac = [&](int64_t lo_ns, int64_t hi_ns) {
        uint64_t c = 0;
        for (int64_t g : s) if (g >= lo_ns && g < hi_ns) ++c;
        return c;
    };
    /* Five buckets on the flip-to-flip gap (one entry per emitted frame,
     * first frame excluded by gap_ns>0 in emit_pending): boundaries are
     * half-open [lo,hi), the top bucket catches everything >= 66.7 ms, so
     * sum(buckets) == frames == s.size() by construction and max below is
     * coherent with the top bucket (max >= 66.7 iff top bucket > 0).
     * The old 3-bucket form hid the 50-66.7 vs >=66.7 split and, on the
     * script side, was fed by 1-per-60-flips log averages (see
     * VARIANT-FRAMES-HIST) -- the per-frame gaps here are the source. */
    const int64_t t167 = 16700000, t33 = 33400000, t50 = 50000000, t667 = 66700000;
    const uint64_t b0 = frac(0, t167), b1 = frac(t167, t33), b2 = frac(t33, t50);
    const uint64_t b3 = frac(t50, t667), b4 = frac(t667, INT64_MAX / 2);
    auto pct_of = [&](uint64_t c) { return n ? 100.0 * double(c) / n : 0.0; };
    std::fprintf(f,
        "frames=%llu hist_lt16_7=%llu (%.1f%%) hist_16_7_33_4=%llu (%.1f%%) "
        "hist_33_4_50=%llu (%.1f%%) hist_50_66_7=%llu (%.1f%%) hist_ge66_7=%llu (%.1f%%) "
        "hist_total=%llu\n",
        (unsigned long long)s.size(),
        (unsigned long long)b0, pct_of(b0), (unsigned long long)b1, pct_of(b1),
        (unsigned long long)b2, pct_of(b2), (unsigned long long)b3, pct_of(b3),
        (unsigned long long)b4, pct_of(b4), (unsigned long long)s.size());
    /* Legacy 3-bucket view, derived from the same gaps (lt33 = b0+b1,
     * ge50 = b3+b4) so old readers keep exact numbers. */
    std::fprintf(f, "gap<33.4ms=%llu (%.1f%%) 33.4-50ms=%llu (%.1f%%) >=50ms=%llu (%.1f%%)\n",
                 (unsigned long long)(b0 + b1), pct_of(b0 + b1),
                 (unsigned long long)b2, pct_of(b2),
                 (unsigned long long)(b3 + b4), pct_of(b3 + b4));
    std::fprintf(f, "gap_ms p50=%.3f p90=%.3f p95=%.3f p99=%.3f max=%.3f\n",
                 double(pct(s, 0.50)) * 1e-6, double(pct(s, 0.90)) * 1e-6,
                 double(pct(s, 0.95)) * 1e-6, double(pct(s, 0.99)) * 1e-6,
                 s.empty() ? 0.0 : double(s.back()) * 1e-6);
    std::fflush(f);
    std::fclose(f);
}

void emit_pending(int64_t vb_after) {
    if (!g_out || !g_has_pending) return;
    const Row& r = g_pending;
    const int64_t fd = g_fd_ns.load(std::memory_order_acquire);
    const int64_t vb_before = g_fd_vb_before.load(std::memory_order_acquire);
    const uint64_t fseq = g_fd_seq.load(std::memory_order_acquire);
    const int64_t gap_ns = (fd && g_prev_fd_ns) ? fd - g_prev_fd_ns : 0;
    if (gap_ns > 0 && g_gaps.size() < 1000000) g_gaps.push_back(gap_ns);
    const double draw_ms = ms_of(r.draw_first, r.draw_last);
    const double flip_wait_ms = ms_of(r.flip_req, fd);
    const double segments_ms =
        double(r.put_wait_us + r.sema_wait_us + r.sync_wait_us) * 1e-3 + draw_ms + flip_wait_ms;
    const double gap_ms = double(gap_ns) * 1e-6;
    std::fprintf(g_out,
        "%llu,%u,%llu,%lld,%lld,%u,%u,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,"
        "%llu,%llu,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,"
        "%lld,%lld,%lld,%lld,%lld,%lld,%.3f,%.3f\n",
        (unsigned long long)++g_frame_no, r.buffer, (unsigned long long)fseq,
        (long long)r.prod_first, (long long)r.prod_last, r.put_first, r.put_last,
        (long long)r.put_first_ns, (long long)r.put_last_ns,
        (long long)r.draw_first, (long long)r.draw_last,
        (long long)r.submit_begin, (long long)r.submit_end,
        (long long)r.flip_req, (long long)r.present_done,
        (long long)fd, (long long)vb_before, (long long)vb_after,
        (unsigned long long)r.packets, (unsigned long long)r.draws,
        ms_of(r.prod_first, r.prod_last), ms_of(r.put_first_ns, r.put_last_ns),
        draw_ms, ms_of(r.draw_last, r.submit_begin), ms_of(r.submit_begin, r.submit_end),
        ms_of(r.submit_end, r.present_done), ms_of(r.submit_end, r.flip_req),
        flip_wait_ms, ms_of(fd, vb_after), ms_of(vb_before, fd), gap_ms,
        (long long)r.put_wait_us, (long long)r.sema_wait_us, (long long)r.sync_wait_us,
        (long long)r.stageu_us, (long long)r.submit_us, (long long)r.live_flush_us,
        segments_ms, gap_ms - segments_ms);
    if (fd) g_prev_fd_ns = fd;
    g_has_pending = false;
    /* Flush at least every 60 rows, and in fact every emitted row: the
     * console app is usually stopped from the portal, never exits cleanly,
     * so anything left in the stdio buffer is lost. A row is ~250 bytes;
     * one fflush per flip is cheaper than losing the session, and it
     * satisfies "at least every 60 images (and at each flip)". */
    std::fflush(g_out);
    if (g_frame_no % 600 == 0) write_summary();
}

int64_t read_pending() {
    /* Idempotent close: emit only once a tick strictly after flip_done exists. */
    if (!g_has_pending) return 0;
    const int64_t fd = g_fd_ns.load(std::memory_order_acquire);
    if (!fd || fd < g_pending.flip_req) return 0;
    if (g_vb_seq.load(std::memory_order_acquire) <= g_fd_vb_seq.load(std::memory_order_acquire)) return 0;
    emit_pending(g_vb_last.load(std::memory_order_acquire));
    return 1;
}

}  // namespace

bool enabled() { return env_on() && session::active(); }
bool armed() { return env_on(); } /* before session::begin() runs; see header */

int64_t now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

void packet_consumed(uint32_t put) {
    if (!env_on()) return;
    ensure_open();
    read_pending();
    const int64_t now = now_ns();
    if (g_idle_since) { g_cur.put_wait_us += (now - g_idle_since) / 1000; g_idle_since = 0; }
    if (!g_cur.prod_first) { g_cur.prod_first = now; g_cur.put_first_ns = now; g_cur.put_first = put; }
    g_cur.prod_last = now; g_cur.put_last_ns = now; g_cur.put_last = put;
    ++g_cur.packets;
}

void fifo_starved() {
    if (!env_on()) return;
    if (!g_idle_since) g_idle_since = now_ns();
    /* A starved FIFO may sit across the flip boundary: close the pending
     * row here too, not only in packet_consumed. */
    read_pending();
}

void draw_begin() {
    if (!env_on()) return;
    const int64_t now = now_ns();
    if (!g_cur.draw_first) g_cur.draw_first = now;
    g_cur.draw_last = now;
    ++g_cur.draws;
}

void draw_end() {
    if (!env_on()) return;
    g_cur.draw_last = now_ns();
}

void add_sema_wait_us(int64_t us) {
    if (!env_on()) return;
    g_cur.sema_wait_us += us;
}

void add_sync_wait_us(int64_t us) {
    if (!env_on()) return;
    g_cur.sync_wait_us += us;
}

void add_stageu_us(int64_t us) {
    if (!env_on()) return;
    /* stageu_flush runs inside present_frame (after flip_req is latched in
     * the pending row) and, in the chunk path, mid-frame. Attribute to the
     * pending row after the flip request, else the current one. */
    if (g_has_pending) g_pending.stageu_us += us;
    else g_cur.stageu_us += us;
}

void add_live_flush_us(int64_t us) {
    if (!env_on()) return;
    if (g_has_pending) g_pending.live_flush_us += us;
    else g_cur.live_flush_us += us;
}

void flip_requested(uint32_t buffer) {
    if (!env_on()) return;
    ensure_open();
    read_pending();
    g_pending = g_cur;
    g_pending.buffer = buffer;
    g_pending.flip_req = now_ns();
    g_has_pending = true;
    g_cur = Row{};
    /* g_idle_since intentionally survives: starvation before the next
     * packet belongs to whichever frame consumes it. */
}

void submit_begin() {
    if (!env_on()) return;
    g_pending.submit_begin = now_ns();
}

void submit_end(int64_t us) {
    if (!env_on()) return;
    g_pending.submit_end = now_ns();
    g_pending.submit_us += us;
}

void present_done() {
    if (!env_on()) return;
    g_pending.present_done = now_ns();
}

void flip_done(uint32_t /*buffer*/) {
    if (!env_on()) return;
    g_fd_vb_before.store(g_vb_last.load(std::memory_order_relaxed), std::memory_order_relaxed);
    g_fd_vb_seq.store(g_vb_seq.load(std::memory_order_relaxed), std::memory_order_relaxed);
    g_fd_ns.store(now_ns(), std::memory_order_release);
    g_fd_seq.fetch_add(1, std::memory_order_release);
    /* No summary here: flip_done runs on the vblank thread while emit_pending
     * owns g_gaps on the FIFO thread, so writing the histogram from here
     * would race the vector. The pending row still closes without new
     * packets: fifo_starved() (FIFO loop, get==put) calls read_pending() on
     * every idle spin, and emit_pending flushes + summarizes periodically. */
}

void vblank_tick() {
    if (!env_on()) return;
    g_vb_last.store(now_ns(), std::memory_order_release);
    g_vb_seq.fetch_add(1, std::memory_order_release);
}

/* --- stall probe (see header) -------------------------------------------
 * State is only touched when the kill-switch is ON, so OFF costs one branch
 * per hook and no clock. The interval is opened at one of the three points
 * the engine can be "in" (present, the vblank wait, the FIFO walk) and
 * closed at the next flip request, which is where a new image starts. The
 * phase reported is the one the interval opened in, so the line says where
 * the engine was when it froze, not where it happened to be when it woke. */
namespace {

std::atomic<bool> g_stall_on{false};
std::atomic<bool> g_stall_read{false};
std::atomic<int64_t> g_stall_open_ns{0};   /* interval opened (0 = none) */
std::atomic<int> g_stall_phase{0};         /* Phase of the open interval */
std::atomic<uint64_t> g_stall_draws{0};    /* draws since the open interval */
std::atomic<uint64_t> g_stall_events{0};   /* events since the open interval */
std::atomic<unsigned> g_stall_lines{0};
std::atomic<int64_t> g_stall_t0{0};        /* first flip, for t=<s> */

const char* stall_phase_name(int p) {
    switch (p) {
    case 1: return "record";
    case 2: return "submit";
    case 3: return "present";
    case 4: return "flip";
    case 5: return "load";
    default: return "idle";
    }
}

void stall_open(int phase) {
    g_stall_open_ns.store(now_ns(), std::memory_order_relaxed);
    g_stall_phase.store(phase, std::memory_order_relaxed);
    g_stall_draws.store(0, std::memory_order_relaxed);
    g_stall_events.store(0, std::memory_order_relaxed);
}

/* Close the open interval if it is a stall, then open the next one. Called
 * from the flip request, which runs once per image on the FIFO thread. */
void stall_close_and_open(int phase) {
    const int64_t now = now_ns();
    const int64_t opened = g_stall_open_ns.exchange(now, std::memory_order_relaxed);
    if (opened) {
        const int64_t gap = now - opened;
        const unsigned n = g_stall_lines.load(std::memory_order_relaxed);
        if (gap > kStallGapNs && n < kStallMaxLines) {
            g_stall_lines.store(n + 1, std::memory_order_relaxed);
            int64_t t0 = g_stall_t0.load(std::memory_order_relaxed);
            if (!t0) { t0 = opened; g_stall_t0.store(t0, std::memory_order_relaxed); }
            LOG_WARN("stall", "stall: gap_ms=%lld t=%.3f phase=%s draws=%llu last_event=%s",
                     (long long)(gap / 1000000), double(opened - t0) * 1e-9,
                     stall_phase_name(g_stall_phase.load(std::memory_order_relaxed)),
                     (unsigned long long)g_stall_draws.load(std::memory_order_relaxed),
                     "flip_request");
        }
    }
    g_stall_phase.store(phase, std::memory_order_relaxed);
    g_stall_draws.store(0, std::memory_order_relaxed);
    g_stall_events.store(0, std::memory_order_relaxed);
}

}  // namespace

bool stall_on() {
    if (!g_stall_read.load(std::memory_order_acquire)) {
        const char* e = std::getenv(kEnvStall);
        g_stall_on.store(e && *e && e[0] != '0', std::memory_order_relaxed);
        g_stall_read.store(true, std::memory_order_release);
    }
    return g_stall_on.load(std::memory_order_relaxed);
}

void stall_flip_begin() {
    if (!stall_on()) return;
    stall_close_and_open(3); /* present */
}

void stall_flip_end() {
    if (!stall_on()) return;
    /* The present returned; the engine now waits for the vblank that
     * completes the flip. Re-open so a freeze in that wait is named flip. */
    g_stall_open_ns.store(now_ns(), std::memory_order_relaxed);
    g_stall_phase.store(4, std::memory_order_relaxed);
    g_stall_events.fetch_add(1, std::memory_order_relaxed);
}

void stall_flip_done() {
    if (!stall_on()) return;
    g_stall_open_ns.store(now_ns(), std::memory_order_relaxed);
    g_stall_phase.store(0, std::memory_order_relaxed);
    g_stall_events.fetch_add(1, std::memory_order_relaxed);
}

void stall_vblank_done() {
    if (!stall_on()) return;
    /* Same as stall_flip_done but on the vblank thread: only the atomics
     * are touched, so no lock sits in the tick. */
    g_stall_open_ns.store(now_ns(), std::memory_order_relaxed);
    g_stall_phase.store(0, std::memory_order_relaxed);
    g_stall_events.fetch_add(1, std::memory_order_relaxed);
}

void stall_draw() {
    if (!stall_on()) return;
    g_stall_draws.fetch_add(1, std::memory_order_relaxed);
}

void stall_fifo_starved() {
    if (!stall_on()) return;
    /* Only the first starvation of an interval sets the phase: once the
     * walker has been idle, staying idle is the same freeze, not a new one. */
    if (g_stall_phase.load(std::memory_order_relaxed) == 0) {
        g_stall_phase.store(6, std::memory_order_relaxed); /* idle */
        g_stall_events.fetch_add(1, std::memory_order_relaxed);
    }
}

void stall_packet() {
    if (!stall_on()) return;
    /* A packet arriving after a starvation means the engine is recording
     * again; re-open so a freeze while recording is named record. */
    if (g_stall_phase.load(std::memory_order_relaxed) == 6) {
        g_stall_open_ns.store(now_ns(), std::memory_order_relaxed);
        g_stall_phase.store(1, std::memory_order_relaxed); /* record */
        g_stall_events.fetch_add(1, std::memory_order_relaxed);
    }
}

}  // namespace frametimeline
