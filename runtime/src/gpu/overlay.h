/* The diagnostic overlay: levels 0 to 3, common to every title.
 *
 * It is a runtime feature, not a game feature. The level is read from the same
 * source on every platform -- the environment variable PS3BASE_FPS_OVERLAY on
 * a desktop, the LocalState\fps_overlay file on the console, which the entry
 * point turns into that variable. The gamepad combination changes it at run
 * time and writes it back.
 *
 *   0  nothing at all, and nothing is collected
 *   1  FPS and milliseconds
 *   2  + frame min/avg/max over one second, a frame-time graph, CPU and memory
 *   3  + what the runtime did on this frame: draws, pipelines and shaders
 *        created (this frame and total), texture and buffer uploads (count and
 *        MB), files read, live PPU threads, SPU groups, slow syscalls, and the
 *        cause of the last frame above 50 ms
 *
 * Nothing here is per-game: every number comes from a counter the runtime
 * already maintains for all titles.
 */
#pragma once

#include <cstddef>
#include <cstdint>

namespace gpu::overlay {

/* 0 off, 1 counter, 2 medium, 3 everything. Seeded from the environment once,
 * then owned by set_level()/cycle_level() so it changes without a restart. */
int level();
void set_level(int lvl);

/* 0 -> 1 -> 2 -> 3 -> 0. What the gamepad combination calls. */
void cycle_level();

bool enabled();

/* Write the level to <GOWA_ROOT>\fps_overlay (or remove the file for level 0)
 * so a relaunch keeps it. False means it was not saved and the caller says so. */
bool persist();

/* Kept for the callers that predate the levels: the counter is level 1. */
bool fps_enabled();
void fps_toggle();
void fps_set(bool on);
bool fps_persist();

/* ---- counters fed by the runtime ---------------------------------------
 *
 * Every one of these early-outs on a single relaxed load while the level is
 * below 3, so a level-0 or level-1 run pays that load and nothing else. They
 * are out of line on purpose: their bodies touch atomics and a shot at the
 * frame snapshot rules, which must not be inlined into a 1000-draw loop. */
namespace stats {
void draw();
void pipeline_created();
void shader_created(uint64_t words);
void tex_upload(uint64_t bytes);
void buf_upload(uint64_t bytes);
void file_read(uint64_t bytes, double ms);
void syscall_slow(uint32_t number, uint64_t us);
/* perf/counterbatch: batched feeders, published once per chunk with the
 * same totals (append-only counters; level gating is sampled at flush
 * time, so a mid-chunk level change applies from the next flush --
 * identical totals, at most one chunk of latency). */
void add_draws(uint64_t n);
void add_shaders(uint64_t n, uint64_t words);
void add_tex(uint64_t bytes, uint64_t n);
void add_buf(uint64_t bytes, uint64_t n);
}  // namespace stats

/* Draw the overlay into the BGRA frame the host presents. Cheap when off. */
void draw_frame(uint8_t* bgra, unsigned w, unsigned h);

/* Make the buffer count as a NEW frame for the shell's presentation gate.
 *
 * The UWP shell (Grove.exe, precompiled and shared with the reference package)
 * hashes the buffer -- one byte every 4096 starting at 0, plus the last 64 --
 * and calls Present only when that hash changed; it also skips the very first
 * reading. A still picture therefore never reaches the television: the guest
 * keeps flipping, the panel keeps its initial black, and that is
 * indistinguishable from a rendering failure.
 *
 * Toggling one bit of the first byte -- sampled, one LSB of the top-left pixel,
 * invisible -- makes each new guest frame (and, when the guest is idle, each
 * 250 ms) count as new. Common to every title: it says nothing about what is
 * in the frame, only that it is a fresh one. */
void stamp_frame(uint8_t* bgra, size_t bytes);

}  // namespace gpu::overlay
