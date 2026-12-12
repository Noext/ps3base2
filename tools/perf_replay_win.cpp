/* Rejeu Windows hors-console d'une capture de draws (D3D12 via wgpu-native).
 *
 * Ce binaire est le pendant minimal Windows du rejeu Linux
 * (gpu::wgpu::replay_capture, runtime/src/gpu/draw_capture.cpp): il charge
 * une capture DRAW_CAPv1 produite par le runtime Linux
 * (PS3BASE_DRAW_CAPTURE, voir runtime/include/gpu/draw_capture.h) et la
 * rejoue contre le VRAI backend runtime/src/gpu/wgpu_backend.cpp compile
 * pour Windows (wgpu-native D3D12), sans presenter, sans jeu, sans PPU/SPU.
 *
 * Usage :
 *   perf-replay.exe <capture.gta> [reps]
 *   perf-replay.exe --help
 *
 * `reps` est optionnel (defaut 5, comme le rejeu Linux) ; PS3BASE_DRAW_
 * REPLAY_REPS / PS3BASE_DRAW_REPLAY_CSV restent lus par replay_capture().
 * PS3BASE_WGPU=1 est pose par ce main (le backend refuse sinon) et
 * PS3BASE_WGPU_PRESENT n'est PAS pose : aucun surface/hwmd n'est cree, le
 * backend encode et soumet sans presenter (present_frame seulement submit,
 * sans surface) -- ce qui mesure le cout CPU d'encodage + submit D3D12.
 *
 * Sortie : le rejeu imprime par repetition le mur par frame/draw et la
 * ventilation par etape (draw/pre/bind/uniform/units/upload/key/set/
 * present, compteurs replay_counters en delta) et ecrit draw_replay.csv
 * dans le repertoire courant (PS3BASE_DRAW_REPLAY_CSV pour changer).
 *
 * Liaison minimale (miroir de tools/perf_draws_bench.cpp branche perf/bench) :
 * backend + draw_capture + overlay + log + hostsleep reels ; host.cpp est
 * evite (il tire SDL3) et remplace par des stubs faibles ci-dessous pour les
 * seuls symboles que le backend appelle (host::sleep_ms). Les symboles
 * runtime sans jeu (lv2/guest compteurs, gpu::native_window, end_frame_host)
 * sont des stubs no-op, comme dans le banc Linux.
 */
#include "gpu/draw_capture.h"
#include "runtime/log.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

/* ---- stubs faibles : aucun jeu, aucun presenter, aucun SDL --------------- */
#include <thread>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
namespace host { uint32_t tid() { return 0; } }  // namespace host
namespace lv2 {
uint64_t rsx_flip_count() { return 0; }
uint64_t mem_used_bytes() { return 0; }
bool live_spu_groups_try(uint64_t& out) { out = 0; return true; }
}  // namespace lv2
namespace guest {
uint64_t live_threads() { return 0; }
bool live_threads_try(uint64_t& o) { o = 0; return true; }
}  // namespace guest
namespace gpu {
void* native_window() { return nullptr; }
void end_frame_host() {}
}  // namespace gpu
namespace host {
void sleep_ms(uint32_t ms) {
    /* Le watchdog backend dort 2 ms entre deux polls de capture ; Sleep()
     * suffit ici (mingw le fournit via windows.h, sans tirer host.cpp/SDL). */
#if defined(_WIN32)
    ::Sleep(ms);
#else
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
#endif
}
}  // namespace host

int main(int argc, char** argv) {
    if (argc >= 2 && (std::strcmp(argv[1], "--help") == 0 || std::strcmp(argv[1], "-h") == 0)) {
        std::printf("usage: perf-replay.exe <capture.gta> [reps]\n"
                    "  capture.gta  fichier DRAW_CAPv1 (PS3BASE_DRAW_CAPTURE)\n"
                    "  reps         repetitions apres warm-up (defaut 5)\n"
                    "variables: PS3BASE_DRAW_REPLAY_CSV (defaut draw_replay.csv)\n"
                    "           PS3BASE_WGPU_PRESENT=1 pour presenter sur une fenetre\n");
        return 0;
    }
    if (argc < 2) {
        std::fprintf(stderr, "usage: perf-replay.exe <capture.gta> [reps]  (--help)\n");
        return 2;
    }
    /* Le backend ne demarre que si PS3BASE_WGPU est present (enabled()) ;
     * on le pose soi-meme pour que le binaire soit autonome en double-clic. */
    _putenv_s("PS3BASE_WGPU", "1");
    if (argc >= 3) _putenv_s("PS3BASE_DRAW_REPLAY_REPS", argv[2]);
    /* Les sondes compteurs du backend sont latchees au premier draw ;
     * PS3BASE_LEDGER_PROBE doit etre pose avant init (comme le banc). */
    _putenv_s("PS3BASE_LEDGER_PROBE", "1");
    logging::set_level(logging::Level::Info);
    const int rc = gpu::wgpu::replay_capture(argv[1]);
    std::printf("perf-replay: %s (%d)\n", rc == 0 ? "ok" : "echec", rc);
    return rc;
}
