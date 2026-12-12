/* Preuve du cache de cibles du mirror (piste perf-draws, cibles).
 *
 * Ce binaire ne rejoue pas un jeu : il pilote le VRAI backend
 * (runtime/src/gpu/wgpu_backend.cpp) par son API publique -- init, clear,
 * present_frame, read_frame, shutdown -- pour repondre a trois questions
 * mesurables, avec une empreinte FNV-1a par image :
 *
 *   1. deux surfaces distinctes de meme taille restent deux textures
 *      distinctes (pas d'aliasing par la taille) ;
 *   2. une surface partagee garde son contenu quand on va dessiner sur une
 *      autre PUIS qu'on y revient (la texture est en cache de session, pas
 *      recreee ni effacee au retour) -- y compris d'une trame a la suivante ;
 *   3. une image depth par zeta (DepthKey) ne touche pas la couleur quand le
 *      zeta change : on revient au zeta precedent sans clear et la couleur
 *      est intacte.
 *
 * Le clear(0x00, ...) sert de "changer de cible sans effacer" : masque vide,
 * loadOp Load sur la couleur et la profondeur. C'est exactement le contrat
 * du backend quand le jeu enchaine deux passes sur des zeta differents.
 *
 * Sortie : une ligne par prise + PASS/FAIL ; code retour 0 si tout passe.
 * Aucun GPU materiel exige (llvmpipe suffit) mais DISPLAY=:0 + RADV donnent
 * la meme image que le jeu.
 */
#include <webgpu/webgpu.h>

#include "gpu/wgpu_backend.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

/* Liaison minimale : log.cpp/host.cpp/hostsleep.cpp/symbols.cpp sont lies pour
 * de vrai (aucun stub logging/host ici, sinon definitions multiples). Seuls
 * les symboles de jeu/overlay sans PPU/SPU vivent ici, comme dans le banc. */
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

namespace {

constexpr uint32_t kWidth = 1280;
constexpr uint32_t kHeight = 720;
/* Les deux surfaces 1280x720 du commentaire de CBTTarget (0.8.69.0) et les
 * deux zeta 1280x720 de DepthKey (0.8.284.0), valeurs mesurees en jeu. */
constexpr uint32_t kSurfA = 0x0dc8000u;
constexpr uint32_t kSurfB = 0x0a44000u;
constexpr uint32_t kZeta1 = 0x0300000u;
constexpr uint32_t kZeta2 = 0x0114c000u;
constexpr uint32_t kColorFormat = uint32_t(WGPUTextureFormat_BGRA8Unorm);
constexpr uint32_t kDepthFormat = uint32_t(WGPUTextureFormat_Depth24PlusStencil8);

const float kRed[4] = {1.0f, 0.0f, 0.0f, 1.0f};
const float kGreen[4] = {0.0f, 1.0f, 0.0f, 1.0f};
const float kBlue[4] = {0.0f, 0.0f, 1.0f, 1.0f};

uint64_t fnv1a(const std::vector<uint8_t>& v) {
    uint64_t h = 1469598103934665603ull;
    for (uint8_t b : v) { h ^= b; h *= 1099511628211ull; }
    return h;
}

struct Shot {
    bool ok = false;
    uint64_t hash = 0;
    uint8_t texel[4] = {0, 0, 0, 0};
    uint32_t width = 0, height = 0;
};

/* Ferme et soumet la trame courante, puis relit la cible courante. */
Shot shot(const char* what) {
    Shot s;
    gpu::wgpu::present_frame();
    std::vector<uint8_t> rgba;
    if (!gpu::wgpu::read_frame(rgba, s.width, s.height) || rgba.size() < 4) {
        std::printf("%-46s READBACK FAILED\n", what);
        return s;
    }
    s.ok = true;
    s.hash = fnv1a(rgba);
    std::memcpy(s.texel, rgba.data(), 4);
    std::printf("%-46s %ux%u fnv %016llx texel %02x %02x %02x %02x\n",
                what, s.width, s.height, (unsigned long long)s.hash,
                s.texel[0], s.texel[1], s.texel[2], s.texel[3]);
    return s;
}

void clear_to(uint32_t surf, const float color[4], uint32_t zeta, uint32_t mask = 0xF3u) {
    gpu::wgpu::clear(mask, color, 1.0f, 0, surf, false, kWidth, kHeight,
                     kColorFormat, kDepthFormat, zeta, false);
}

int failures = 0;
void expect(bool cond, const char* what) {
    std::printf("%s  %s\n", cond ? "PASS" : "FAIL", what);
    if (!cond) failures++;
}

}  // namespace

int main() {
    if (!gpu::wgpu::init(kWidth, kHeight)) {
        std::fprintf(stderr, "init wgpu echouee\n");
        return 2;
    }
    std::printf("perf_targets_check: surfaces 0x%x / 0x%x, zeta 0x%x / 0x%x, %ux%u\n",
                kSurfA, kSurfB, kZeta1, kZeta2, kWidth, kHeight);

    /* Trame 1 : deux surfaces distinctes, couleurs distinctes. */
    clear_to(kSurfA, kRed, kZeta1);
    const Shot a1 = shot("A trame 1 (clear rouge)");
    clear_to(kSurfB, kGreen, kZeta1);
    const Shot b1 = shot("B trame 1 (clear vert)");

    /* Trame 2 : on revient sur chacune SANS effacer (loadOp Load). */
    clear_to(kSurfA, kRed, kZeta1, 0x00u);
    const Shot a2 = shot("A trame 2 (Load, doit rester rouge)");
    clear_to(kSurfB, kGreen, kZeta1, 0x00u);
    const Shot b2 = shot("B trame 2 (Load, doit rester vert)");

    /* Trame 3 : nouveau contenu sur A (le jeu peut re-effacer). */
    clear_to(kSurfA, kBlue, kZeta1);
    const Shot a3 = shot("A trame 3 (clear bleu)");

    /* Trame 4 : meme couleur, AUTRE zeta, puis retour au zeta 1 sans clear. */
    clear_to(kSurfA, kGreen, kZeta2);
    const Shot a4 = shot("A trame 4 (clear vert, zeta 2)");
    clear_to(kSurfA, kGreen, kZeta1, 0x00u);
    const Shot a5 = shot("A trame 5 (Load zeta 1, doit rester vert)");

    const bool all_read = a1.ok && b1.ok && a2.ok && b2.ok && a3.ok && a4.ok && a5.ok;
    expect(all_read, "toutes les lectures ont abouti");
    if (all_read) {
        expect(a1.hash != b1.hash, "deux surfaces de meme taille = deux textures (FNV differents)");
        expect(a2.hash == a1.hash, "A garde son contenu apres une trame et un passage sur B");
        expect(b2.hash == b1.hash, "B garde son contenu apres une trame et un retour depuis A");
        expect(a3.hash != a1.hash, "un clear sur une surface en cache ecrit bien le nouveau contenu");
        expect(a5.hash == a4.hash, "changer de zeta ne touche pas la couleur (retour zeta 1 intact)");
        expect(a2.texel[0] == a1.texel[0] && a2.texel[1] == a1.texel[1] &&
               a2.texel[2] == a1.texel[2] && a2.texel[3] == a1.texel[3],
               "premier texel identique pour A entre trame 1 et trame 2");
    }
    gpu::wgpu::shutdown();
    std::printf("perf_targets_check: %s (%d echec(s))\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
