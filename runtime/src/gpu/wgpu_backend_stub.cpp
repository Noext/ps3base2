/* ps3base -- the WebGPU backend, compiled out.
 *
 * The renderer calls gpu::wgpu::* unconditionally (the mirror is a compile-time
 * part of it, inert at run time until PS3BASE_WGPU=1). With the wgpu-native
 * release drop absent, those calls still have to resolve, or a checkout that
 * never asked for WebGPU fails to LINK -- measured: the explore/rR2 branch
 * only builds where third_party/wgpu-native exists.
 *
 * So this file answers every call with 'no': the backend is off, nothing is
 * uploaded, nothing is drawn, and no image is written. It is compiled exactly
 * when wgpu_native is not available (see CMakeLists.txt).
 */
#if !defined(PS3BASE_HAVE_WGPU)

#include "gpu/wgpu_backend.h"

namespace gpu {
namespace wgpu {

bool enabled() { return false; }
bool device_ready() { return false; }
void set_panel(void*) {}
bool init(uint32_t, uint32_t) { return false; }
void shutdown() {}
void draw(const DrawInputs&) {}
void clear(uint32_t, const float[4], float, uint32_t, uint32_t, bool,
           uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, bool) {}
bool capture_ppm(const std::string&, uint32_t, uint32_t) { return false; }
/* The rest of the header has to resolve too. Without the WebGPU backend there is
 * no surface, no frame and no readback, but a caller asking is not an error --
 * measured: a configure with WGPU_DIR pointing at nothing stopped at link time
 * on gpu::wgpu::device_ready(), so the "no wgpu" configuration did not work at
 * all. */
void request_frame() {}
void present_frame() {}
/* Le drain des cles du plan n'existe pas sans backend WebGPU ; l'appel des deux
 * present doit neanmoins resoudre. */
void pipeplan_tick() {}
bool read_frame(std::vector<uint8_t>&, uint32_t&, uint32_t&) { return false; }
void capture_frame_for_host() {}
/* perf-draws: sans backend il n'y a rien a capturer ni a rejouer. Les symboles
 * doivent resoudre, draw_capture.cpp etant compile inconditionnellement. */
bool capture_active() { return false; }
void capture_draw(const DrawInputs&, uint32_t) {}
int replay_capture(const char*) { return 1; }
void replay_counters(uint64_t*) {}
bool latest_frame(std::vector<uint8_t>&, uint32_t&, uint32_t&) { return false; }

uint32_t format_for(int) { return 0; }
uint32_t compare_for(int) { return 0; }
uint32_t blend_for(int) { return 0; }
uint32_t equation_for(int) { return 0; }
uint32_t cull_for(int) { return 0; }

Stats stats() { return Stats{}; }
UnitsStats units_stats() { return UnitsStats{}; }

}  // namespace wgpu
}  // namespace gpu

#endif  // !PS3BASE_HAVE_WGPU
