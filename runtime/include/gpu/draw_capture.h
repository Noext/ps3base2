/* Capture and replay of the REAL per-draw stream, for the off-console
 * RSX -> wgpu benchmark (perf-draws).
 *
 * The renderer already has, at every draw, everything the WebGPU backend
 * consumes in CPU-visible form (gpu::wgpu::DrawInputs): the decoded vertex
 * slots, the index list, the four uniform blocks, the decoded texture pixels
 * and their mip regions, the SPIR-V words and the full pipeline state. This
 * module writes those inputs to a file, once, from a real GTA run, and replays
 * them later through the SAME binary and the SAME backend. Nothing is
 * synthesised: the replay feeds back the bytes the game produced.
 *
 * Gate: PS3BASE_DRAW_CAPTURE=<path>. Optional:
 *   PS3BASE_DRAW_CAPTURE_MIN_DRAWS=<n>  only keep frames with >= n draws (default 1500)
 *   PS3BASE_DRAW_CAPTURE_FRAMES=<k>     keep at most k such frames (default 3)
 * The frame is buffered and only written at its boundary, so a light frame is
 * dropped without ever reaching the file.
 *
 * Replay: PS3BASE_DRAW_REPLAY=<path> replays the capture before the game loads,
 * through the real backend, and prints per-frame and per-stage microseconds.
 *   PS3BASE_DRAW_REPLAY_REPS=<n>        repetitions after a warm-up frame (default 5)
 *   PS3BASE_DRAW_REPLAY_PPM=<path>      after the first repetition, read the
 *                                       rendered target back and write it as a
 *                                       P6 PPM (backend capture_ppm); the dump
 *                                       is outside the measured timing.
 *   PS3BASE_DRAW_REPLAY_PPM_EACH=1      also dump after every repetition as
 *                                       <path>_rep<N>.ppm (exit 2 if a dump fails)
 * Compare two binaries on the same capture with tools/ppm_diff.py.
 */
#pragma once

#include <cstdint>

namespace gpu {
namespace wgpu {

struct DrawInputs;

/* True when PS3BASE_DRAW_CAPTURE names a file. Read once. */
bool capture_active();

/* Called once per draw, with the renderer's current frame number. Buffers the
 * draw; decides at the frame boundary whether the frame is kept. No-op when
 * capture_active() is false. */
void capture_draw(const DrawInputs& in, uint32_t frame);

/* Replay a capture file through this backend. Returns 0 on success. Called
 * from main() before the guest starts when PS3BASE_DRAW_REPLAY is set. */
int replay_capture(const char* path);

/* Backend stage counters, in microseconds (sums since start). Layout:
 *   [0] draw total  [1] pre-target  [2] bind_for  [3] uniforms
 *   [4] units       [5] upload      [6] cache key  [7] set
 *   [8] present     [9] draws       [10] bg create us
 *   [11] bg entries total  [12] bg entry draws  [13] layouts created
 *   [14] layout entries created
 * Used by the replay to report a per-stage breakdown. */
void replay_counters(uint64_t out[15]);

}  // namespace wgpu
}  // namespace gpu
