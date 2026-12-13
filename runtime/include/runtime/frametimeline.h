#pragma once

#include <cstdint>

/* Arming variable names — ONE definition site for the probe (header
 * constants, no .cpp): the canonical name is GOWA_FRAMES_HIST, the
 * historical alias GOWA_FRAMETIMELINE is accepted identically. The
 * session scripts pre-check the binary for the canonical string
 * (xbox-fair-ab-session.sh --probe frames-hist refuses a DLL without it),
 * so both literals must stay present in every probe build. Arming is by
 * the LocalState\sessionframes sentinel ALONE (uwp_entry.cpp sets both
 * variables + GOWA_SESSION_DIR); no env.txt is ever read by this runtime,
 * so the sentinel suffices and neither variable needs an external setter. */
/* Per-image timeline (production -> draw -> submit -> flip -> vblank) plus
 * the four FIFO-silence wait accumulators, armed only by the
 * LocalState\sessionframes sentinel (uwp_entry.cpp sets the arming
 * variables above and a session dir). One clock for every stamp:
 * steady_clock ns. Segments are summed per image and printed next to the
 * flip-to-flip gap, so the residual proves (or refutes) that the measured
 * waits cover the gap. Measurement only: no hook changes what is
 * rendered, queued or waited on. While unarmed every entry point is one
 * predictable branch on a static const bool -- the same shape execute()
 * already uses for its stats. */
namespace frametimeline {

/* Arming variable names (single definition site, see header note). */
inline constexpr const char* kEnvHist    = "GOWA_FRAMES_HIST";
inline constexpr const char* kEnvHistAlt = "GOWA_FRAMETIMELINE";

bool enabled(); /* armed AND session began */
bool armed();   /* arming env only; true before session::begin() */
int64_t now_ns();

/* FIFO thread: one packet about to be dispatched, put = the guest value the
 * walker just read. prod/put first/last stamps come from here; put has no
 * writer hook (the guest advances it in its own memory), so its stamps are
 * poll observations, an upper bound on when the guest moved it. */
void packet_consumed(uint32_t put);
/* FIFO thread: the walker found get==put. Opens the put_wait stretch. */
void fifo_starved();
void draw_begin();
void draw_end();
/* FIFO thread, before gpu::rsx::present(): the guest's flip request. */
void flip_requested(uint32_t buffer);
/* wgpu thread (= FIFO thread in the UWP/D3D12 build), around the final
 * wgpuQueueSubmit of present_frame. submit_us is its timed duration. */
void submit_begin();
void submit_end(int64_t us);
/* FIFO thread, after wgpu::present_frame() returned. */
void present_done();
/* Wait accumulators (microseconds), measured at the waited-on points even
 * when the measured wait is ~0, so the distribution is real. */
void add_sema_wait_us(int64_t us);
void add_sync_wait_us(int64_t us);
void add_stageu_us(int64_t us);
void add_live_flush_us(int64_t us);
/* VBlank thread (flip_done also runs in the fps-unlock path, FIFO thread):
 * the flip is complete. The row closes only at the NEXT vblank tick, so
 * vblank_after is a real tick and not a prediction. */
void flip_done(uint32_t buffer);
/* VBlank thread, one tick. */
void vblank_tick();

/* --- stall probe (PS3BASE_STALLPROBE, default OFF) -----------------------
 * Answers "where does the engine freeze" in the LOG, not in a CSV: an
 * inter-image interval above 200 ms is a stall, and one line names the
 * phase the engine was in when the interval opened. Kill-switch
 * PS3BASE_STALLPROBE=0 (default OFF) reads the variable lazily at the first
 * flip, and while OFF no clock is taken anywhere: every hook below is one
 * predictable branch on a function-local static const bool, the same shape
 * the rest of this file uses. Independent of the sessionframes sentinel:
 * the probe writes to the log only, so it needs no session dir. At most
 * kStallMaxLines lines per run (a stall is rare; a log flood would cost the
 * frames it measures). */
inline constexpr const char* kEnvStall = "PS3BASE_STALLPROBE";
inline constexpr int64_t kStallGapNs = 200000000; /* 200 ms */
inline constexpr unsigned kStallMaxLines = 30;
bool stall_on(); /* kill-switch only, lazily read */
/* FIFO thread: the guest's flip request is about to be presented; closes the
 * previous interval and opens this one with phase=present. */
void stall_flip_begin();
/* FIFO thread: present returned. */
void stall_flip_end();
/* FIFO thread: the guest's flip is complete (fps-unlock path). */
void stall_flip_done();
/* VBlank thread: the pending flip completed. */
void stall_vblank_done();
/* FIFO thread: one draw was executed (counts draws inside the interval). */
void stall_draw();
/* FIFO thread: the walker found get==put (the engine is waiting for the
 * guest to record packets). */
void stall_fifo_starved();
/* FIFO thread: a packet was consumed (the engine is recording). */
void stall_packet();

}  // namespace frametimeline
