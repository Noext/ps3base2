/* The FPS overlay switch lives in its own translation unit on purpose.
 *
 * It was first written inside wgpu_backend.cpp, which is compiled only when
 * PS3BASE_HAVE_WGPU is set. The moment a caller outside that guard exists (the
 * gamepad combo handler, or a host tool), a build without the wgpu drop fails
 * to link on three symbols that have nothing to do with the renderer. Here the
 * switch is always compiled and always answers.
 */
#include "overlay.h"

#include <atomic>
#include <cstdlib>

namespace gpu::overlay {
namespace {

/* -1 unseeded, 0 off, 1 on. Seeded once from the environment, then owned by
 * fps_toggle()/fps_set() so the counter can change without a restart. */
std::atomic<int> g_fps{-1};

}  // namespace

bool fps_enabled() {
    int s = g_fps.load(std::memory_order_relaxed);
    if (s < 0) {
        s = std::getenv("PS3BASE_FPS_OVERLAY") ? 1 : 0;
        g_fps.store(s, std::memory_order_relaxed);
    }
    return s != 0;
}

void fps_toggle() {
    const bool on = fps_enabled();
    g_fps.store(on ? 0 : 1, std::memory_order_relaxed);
}

void fps_set(bool on) { g_fps.store(on ? 1 : 0, std::memory_order_relaxed); }

}  // namespace gpu::overlay
