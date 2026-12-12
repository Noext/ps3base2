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

/* --- vblanksync (GVBS1): per-flip vblank-sync decomposition -------------
 * Buggy budget leaves 17.76 ms unexplained between draw (21.98 ms) and the
 * 39.78 ms frame, 45% of flips at 3 vblanks. For every flip, the GVBS1 record
 * carries (steady_clock ns, same clock): t_now (= flip_req, the FIFO stamp
 * that opens the pending row), t_submit_done (submit_end), t_present_done
 * (present_done), t_flip_done (flip_done), nb_vblanks_depuis_flip_precedent
 * (g_vb_seq delta between two flip_done), attendu_vblank_us (flip_done -
 * expected next tick from the last two ticks before flip_done, in
 * microseconds; <=0 = no miss), attente_pre_submit_us (flip_req ->
 * submit_begin) and attente_post_submit_us (submit_end -> present_done).
 * Durations are microseconds (truncation toward zero); the task fields are
 * milliseconds, so divide by 1000. Emitted by emit_pending() once flip_done
 * has closed the row. frames.bin has ONE writer: rsx_renderer stashes each
 * GFRM1 image (stash_gfrm) and emit_pending writes GFRM1[n] then GVBS1[n]
 * adjacently, so the file strictly alternates and index n is the same
 * present in both streams; only a row with a completed flip is ever
 * written. Off without the sentinel the getters return 0 and cost one branch,
 * like every hook above. */
struct VblankStamp {
    int64_t t_flip_req = 0, t_submit_begin = 0, t_submit_done = 0;
    int64_t t_present_done = 0, t_flip_done = 0;
    int64_t vb_before = 0; /* last tick stamp at/before flip_done */
    int64_t attendu_vblank_ms_x1000 = 0; /* (flip_done - expected next tick) us;
                                            <=0 = no miss; 0 if <2 ticks seen */
    uint64_t vb_seq_at_flip_done = 0; /* raw tick counter at flip_done */
    uint64_t nb_vb_depuis_flip_precedent = 0; /* vb_seq delta vs previous flip */
    uint32_t flip_seq = 0; /* frametimeline frame counter (CSV 'frame') */
};
VblankStamp vblank_stamp(); /* FIFO thread, after flip_done closed the row */
/* rsx_renderer (FIFO thread, present time): copy of the 80-byte GFRM1 image
 * just written, keyed by present index. FIFO-thread only, like the row. */
void stash_gfrm(const void* rec, size_t bytes);

}  // namespace frametimeline
