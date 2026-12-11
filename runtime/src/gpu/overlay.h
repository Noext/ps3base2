#pragma once

#include <cstdint>

/* FPS overlay switch, readable and togglable at runtime.
 *
 * The console draws the counter into the presented surface from
 * wgpu_backend.cpp (the wgpu path, the only one a console reaches). It used to
 * be compiled in by PS3BASE_FPS_OVERLAY, which 0.8.282 set only inside
 * ps3base_uwp_gpu_preinit -- a function the shell never calls -- so the counter
 * was OFF. unifie set the same variable in ps3base_uwp_main, which turned it
 * on, and that is the counter Maxime saw come back.
 *
 * Default is therefore OFF, and it can be changed three ways without a build:
 *   - a file named `fps_overlay` in LocalState, read at startup by uwp_entry;
 *   - the PS3BASE_FPS_OVERLAY environment variable, if a host sets it;
 *   - fps_toggle(), for the gamepad combo handler (see docs/xbox).
 *
 * The state is an atomic so the action can run on the pad thread while the
 * present thread reads it. */
namespace gpu::overlay {

/* True when the counter must be drawn. Seeds itself from the environment on the
 * first call and never consults it again, so a toggle survives. */
bool fps_enabled();

/* Flip the counter. Safe from any thread. */
void fps_toggle();

/* Force it, for a config file or a startup switch. */
void fps_set(bool on);

/* Draw the counter into a BGRA8 frame -- the one the shell presents, since a
 * console has no wgpu surface for the older draw site. No-op when off. */
void draw_frame(uint8_t* bgra, unsigned w, unsigned h);

}  // namespace gpu::overlay
