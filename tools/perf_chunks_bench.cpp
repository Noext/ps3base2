/* Banc hors-console du DECOUPAGE EN CHUNKS des submits RSX->wgpu.
 *
 * Derive de tools/perf_draws_bench.cpp (piste pilote perf-draws) : meme corpus
 * de DrawInputs calibre sur le journal console (~900 draws/image normale,
 * 2224 sur image lourde), construit comme rsx_renderer.cpp le fait par draw.
 * La difference est ce qui est mesure : ici on fait varier la politique de
 * submit intermediaire et on lit la latence par draw, le temps d'image et
 * l'attente de fence, au lieu de ventiler le cout par etape du backend.
 *
 * Le decoupage reel est fait par wgpu_backend.cpp (seuils
 * PS3BASE_WGPU_CHUNK_DRAWS / _BYTES / _US) : ce fichier ne fait QUE mesurer,
 * il ne soumet rien lui-meme et ne change pas le rendu.
 *
 * Deux modes :
 *   gpu  DISPLAY=:0, adapter Vulkan RADV (PS3BASE_WGPU_BACKEND=vulkan).
 *   cpu  meme backend, adapter force sur llvmpipe (software) + aucun present.
 * --fence=1 ajoute une attente de fence en fin d'image : le temps d'image
 * devient bout-en-bout (enregistrement + GPU), et l'attente est comptee.
 *
 * Sortie CSV machine-lisible, une ligne par repetition.
 */
#include "gpu/wgpu_backend.h"
#include "runtime/log.h"
#include "runtime/host.h"
#include <webgpu/webgpu.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace lv2 {
uint64_t rsx_flip_count() { return 0; }
bool live_spu_groups_try(uint64_t&) { return false; }
uint64_t mem_used_bytes() { return 0; }
}
namespace guest {
uint64_t live_threads() { return 0; }
bool live_threads_try(uint64_t& o) { o = 0; return true; }
}  // namespace guest
namespace logging {
void write(Level, const char*, const char*, ...) {}
void set_level(Level) {}
void mirror_to(const char*) {}
bool enabled(Level) { return false; }
double uptime() { return 0.0; }
unsigned long long uptime_ns() { return 0; }
}  // namespace logging
namespace host {
void sleep_ms(uint32_t) {}
void sleep_us(uint64_t) {}
uint32_t tid() { return 0; }
void yield() {}
}  // namespace host
namespace gpu {
void* native_window() { return nullptr; }
void end_frame_host() {}
}  // namespace gpu

namespace {

using steady_clock = std::chrono::steady_clock;
inline uint64_t ns_since(steady_clock::time_point a, steady_clock::time_point b) {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(b - a).count());
}

/* SPIR-V 1.5 minimal : @builtin(position) depuis location 0 (vertex),
 * fragment constant. Produits seulement pour donner au vrai backend des
 * modules acceptes par naga ; les octets sont sans rapport avec un jeu.
 * Le backend passe deja en WGSL quand PS3BASE_WGPU_WGSL_VS=1 est pose, mais
 * le banc fixe SPIR-V pour rester sur le chemin de production. */
/* SPIR-V minimal, ASSEMBLE par glslang 15.1 pour que naga l'accepte
 * (les mots ecrits a la main du banc pilote etaient refuses : "invalid word
 * count"). Source :
 *   #version 450
 *   layout(location=0) in vec4 a0; layout(location=3) in vec4 a3;
 *   layout(location=8) in vec4 a8;
 *   void main(){ gl_Position = vec4(a0.xy + a3.xy + a8.xy, 0.0, 1.0); }
 *   fs: layout(location=0) out vec4 o; void main(){ o = vec4(.25,.5,.75,1.); }
 *   glslangValidator -V --target-env vulkan1.1 -o vs.spv vs.vert
 * Le contenu du shader n'entre pas dans le cout mesure (un draw, un submit,
 * un bind group) ; seule sa validite compte pour creer le pipeline.
 */
std::vector<uint32_t> make_vs_spirv() {
    return {
        0x07230203u, 0x00010300u, 0x0008000bu, 0x00000024u, 0x00000000u, 0x00020011u, 0x00000001u, 0x0006000bu,
        0x00000001u, 0x4c534c47u, 0x6474732eu, 0x3035342eu, 0x00000000u, 0x0003000eu, 0x00000000u, 0x00000001u,
        0x0009000fu, 0x00000000u, 0x00000004u, 0x6e69616du, 0x00000000u, 0x0000000du, 0x00000011u, 0x00000015u,
        0x00000019u, 0x00030003u, 0x00000002u, 0x000001c2u, 0x00040005u, 0x00000004u, 0x6e69616du, 0x00000000u,
        0x00060005u, 0x0000000bu, 0x505f6c67u, 0x65567265u, 0x78657472u, 0x00000000u, 0x00060006u, 0x0000000bu,
        0x00000000u, 0x505f6c67u, 0x7469736fu, 0x006e6f69u, 0x00070006u, 0x0000000bu, 0x00000001u, 0x505f6c67u,
        0x746e696fu, 0x657a6953u, 0x00000000u, 0x00070006u, 0x0000000bu, 0x00000002u, 0x435f6c67u, 0x4470696cu,
        0x61747369u, 0x0065636eu, 0x00070006u, 0x0000000bu, 0x00000003u, 0x435f6c67u, 0x446c6c75u, 0x61747369u,
        0x0065636eu, 0x00030005u, 0x0000000du, 0x00000000u, 0x00030005u, 0x00000011u, 0x00003061u, 0x00030005u,
        0x00000015u, 0x00003361u, 0x00030005u, 0x00000019u, 0x00003861u, 0x00030047u, 0x0000000bu, 0x00000002u,
        0x00050048u, 0x0000000bu, 0x00000000u, 0x0000000bu, 0x00000000u, 0x00050048u, 0x0000000bu, 0x00000001u,
        0x0000000bu, 0x00000001u, 0x00050048u, 0x0000000bu, 0x00000002u, 0x0000000bu, 0x00000003u, 0x00050048u,
        0x0000000bu, 0x00000003u, 0x0000000bu, 0x00000004u, 0x00040047u, 0x00000011u, 0x0000001eu, 0x00000000u,
        0x00040047u, 0x00000015u, 0x0000001eu, 0x00000003u, 0x00040047u, 0x00000019u, 0x0000001eu, 0x00000008u,
        0x00020013u, 0x00000002u, 0x00030021u, 0x00000003u, 0x00000002u, 0x00030016u, 0x00000006u, 0x00000020u,
        0x00040017u, 0x00000007u, 0x00000006u, 0x00000004u, 0x00040015u, 0x00000008u, 0x00000020u, 0x00000000u,
        0x0004002bu, 0x00000008u, 0x00000009u, 0x00000001u, 0x0004001cu, 0x0000000au, 0x00000006u, 0x00000009u,
        0x0006001eu, 0x0000000bu, 0x00000007u, 0x00000006u, 0x0000000au, 0x0000000au, 0x00040020u, 0x0000000cu,
        0x00000003u, 0x0000000bu, 0x0004003bu, 0x0000000cu, 0x0000000du, 0x00000003u, 0x00040015u, 0x0000000eu,
        0x00000020u, 0x00000001u, 0x0004002bu, 0x0000000eu, 0x0000000fu, 0x00000000u, 0x00040020u, 0x00000010u,
        0x00000001u, 0x00000007u, 0x0004003bu, 0x00000010u, 0x00000011u, 0x00000001u, 0x00040017u, 0x00000012u,
        0x00000006u, 0x00000002u, 0x0004003bu, 0x00000010u, 0x00000015u, 0x00000001u, 0x0004003bu, 0x00000010u,
        0x00000019u, 0x00000001u, 0x0004002bu, 0x00000006u, 0x0000001du, 0x00000000u, 0x0004002bu, 0x00000006u,
        0x0000001eu, 0x3f800000u, 0x00040020u, 0x00000022u, 0x00000003u, 0x00000007u, 0x00050036u, 0x00000002u,
        0x00000004u, 0x00000000u, 0x00000003u, 0x000200f8u, 0x00000005u, 0x0004003du, 0x00000007u, 0x00000013u,
        0x00000011u, 0x0007004fu, 0x00000012u, 0x00000014u, 0x00000013u, 0x00000013u, 0x00000000u, 0x00000001u,
        0x0004003du, 0x00000007u, 0x00000016u, 0x00000015u, 0x0007004fu, 0x00000012u, 0x00000017u, 0x00000016u,
        0x00000016u, 0x00000000u, 0x00000001u, 0x00050081u, 0x00000012u, 0x00000018u, 0x00000014u, 0x00000017u,
        0x0004003du, 0x00000007u, 0x0000001au, 0x00000019u, 0x0007004fu, 0x00000012u, 0x0000001bu, 0x0000001au,
        0x0000001au, 0x00000000u, 0x00000001u, 0x00050081u, 0x00000012u, 0x0000001cu, 0x00000018u, 0x0000001bu,
        0x00050051u, 0x00000006u, 0x0000001fu, 0x0000001cu, 0x00000000u, 0x00050051u, 0x00000006u, 0x00000020u,
        0x0000001cu, 0x00000001u, 0x00070050u, 0x00000007u, 0x00000021u, 0x0000001fu, 0x00000020u, 0x0000001du,
        0x0000001eu, 0x00050041u, 0x00000022u, 0x00000023u, 0x0000000du, 0x0000000fu, 0x0003003eu, 0x00000023u,
        0x00000021u, 0x000100fdu, 0x00010038u,
    };
}
std::vector<uint32_t> make_fs_spirv() {
    return {
        0x07230203u, 0x00010300u, 0x0008000bu, 0x0000000fu, 0x00000000u, 0x00020011u, 0x00000001u, 0x0006000bu,
        0x00000001u, 0x4c534c47u, 0x6474732eu, 0x3035342eu, 0x00000000u, 0x0003000eu, 0x00000000u, 0x00000001u,
        0x0006000fu, 0x00000004u, 0x00000004u, 0x6e69616du, 0x00000000u, 0x00000009u, 0x00030010u, 0x00000004u,
        0x00000007u, 0x00030003u, 0x00000002u, 0x000001c2u, 0x00040005u, 0x00000004u, 0x6e69616du, 0x00000000u,
        0x00030005u, 0x00000009u, 0x0000006fu, 0x00040047u, 0x00000009u, 0x0000001eu, 0x00000000u, 0x00020013u,
        0x00000002u, 0x00030021u, 0x00000003u, 0x00000002u, 0x00030016u, 0x00000006u, 0x00000020u, 0x00040017u,
        0x00000007u, 0x00000006u, 0x00000004u, 0x00040020u, 0x00000008u, 0x00000003u, 0x00000007u, 0x0004003bu,
        0x00000008u, 0x00000009u, 0x00000003u, 0x0004002bu, 0x00000006u, 0x0000000au, 0x3e800000u, 0x0004002bu,
        0x00000006u, 0x0000000bu, 0x3f000000u, 0x0004002bu, 0x00000006u, 0x0000000cu, 0x3f400000u, 0x0004002bu,
        0x00000006u, 0x0000000du, 0x3f800000u, 0x0007002cu, 0x00000007u, 0x0000000eu, 0x0000000au, 0x0000000bu,
        0x0000000cu, 0x0000000du, 0x00050036u, 0x00000002u, 0x00000004u, 0x00000000u, 0x00000003u, 0x000200f8u,
        0x00000005u, 0x0003003eu, 0x00000009u, 0x0000000eu, 0x000100fdu, 0x00010038u,
    };
}

struct TexBuf { std::vector<uint8_t> px; };
struct Corpus {
    std::vector<float> vtx[16];
    std::vector<uint32_t> idx;
    std::vector<uint8_t> uni[4];
    std::vector<TexBuf> tex;
    std::vector<uint32_t> vs_spirv, fs_spirv;
    Corpus() {
        for (auto& v : vtx) { v.assign(4 * 4200, 0.0f); for (size_t i = 0; i < v.size(); ++i) v[i] = float(i % 997) * 0.001f; }
        idx.resize(6300); for (size_t i = 0; i < idx.size(); ++i) idx[i] = uint32_t(i % 4200);
        for (auto& u : uni) u.assign(8160, 0x5A);
        const uint32_t sizes[][2] = {{512, 512}, {256, 256}, {128, 128}, {64, 64}, {1024, 256}};
        for (auto& s : sizes) { TexBuf t; t.px.assign(size_t(s[0]) * s[1] * 4, 0x7F); tex.push_back(std::move(t)); }
        vs_spirv = make_vs_spirv();
        fs_spirv = make_fs_spirv();
    }
};

gpu::wgpu::DrawInputs make_draw(const Corpus& c, uint32_t i, uint32_t target_off,
                                uint32_t zeta_off, uint32_t tex_unit_base) {
    gpu::wgpu::DrawInputs in;
    in.vertex_inputs = 0x109; /* slots 0, 3, 8 : le masque mesure en jeu */
    for (uint32_t s : {0u, 3u, 8u}) in.vertex[s] = c.vtx[s].data();
    in.vertex_count = 24 + (i % 5) * 12;
    in.indices = c.idx.data();
    in.index_count = 36 + (i % 7) * 18;
    in.base_vertex = 0;
    for (int b = 0; b < 4; ++b) { in.uniform[b] = c.uni[b].data(); in.uniform_size[b] = b == 2 ? 256 : 8160; }
    in.texture_mask = (1u << (tex_unit_base % 16));
    auto& t = in.texture[tex_unit_base % 16];
    const TexBuf& tb = c.tex[tex_unit_base % c.tex.size()];
    static const uint32_t kW[] = {512, 256, 128, 64, 1024};
    static const uint32_t kH[] = {512, 256, 128, 64, 256};
    size_t ti = tex_unit_base % c.tex.size();
    t.width = kW[ti]; t.height = kH[ti];
    t.vk_format = 43; /* VK_FORMAT_R8G8B8A8_SRGB */
    t.bytes_per_texel = 4;
    t.bytes = tb.px.size();
    t.content_hash = 0x1000 + tex_unit_base;
    t.mip_count = 1; t.mips[0] = {0, 0, t.width, t.height};
    t.sampler.address = 0; t.sampler.control0 = 0x80060000; t.sampler.filter = 0; t.sampler.levels = 1;
    in.fp_texture_mask = in.texture_mask;
    /* Noms d'enum du webgpu.h de wgpu-native v29 : 44 n'est PAS BGRA8Unorm
     * (0x1B = 27) mais Stencil8, ce qui faisait echouer la passe
     * ("Attachment format Stencil8 is not a color format"). */
    in.color_format = uint32_t(WGPUTextureFormat_BGRA8Unorm);
    in.depth_format = uint32_t(WGPUTextureFormat_Depth24PlusStencil8);
    in.topology = 2;      /* TriangleList (strip/fan/quad deja convertis par le renderer) */
    in.depth_test = true; in.depth_write = true;
    in.depth_compare = 2; /* Less */
    in.blend_enable = (i % 3) == 0 ? 1 : 0;
    in.sfactor = 5; in.dfactor = 6; in.equation = 0;
    in.sfactor_alpha = 5; in.dfactor_alpha = 6; in.equation_alpha = 0;
    in.write_mask = 0xF;
    in.cull = 0; in.front_face_cw = false;
    in.vs_spirv = c.vs_spirv.data(); in.vs_words = c.vs_spirv.size();
    in.fs_spirv = c.fs_spirv.data(); in.fs_words = c.fs_spirv.size();
    in.vp_hash = 0xA11CE000; in.fp_hash = 0xB0B50000;
    in.target_width = 1280; in.target_height = 720;
    in.target_offset = target_off; in.target_main = false;
    in.zeta_offset = zeta_off; in.zeta_main = false;
    /* Adresse de texture HORS des cibles de rendu : 0x300000 est la cible
     * couleur de la phase 0, et une passe qui echantillonne sa propre cible
     * est refusee (RESOURCE vs COLOR_TARGET). Le banc pilote prenait
     * 0x300000 + 0x10000*unite, d'ou un abort des la premiere image. */
    in.texture_offset[tex_unit_base % 16] = 0x800000 + 0x100000 * (tex_unit_base % 16);
    in.texture_main[tex_unit_base % 16] = false;
    in.viewport[2] = 1280; in.viewport[3] = 720;
    return in;
}

double pct(std::vector<uint64_t> v, double p) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    size_t k = size_t(p * double(v.size() - 1));
    return double(v[k]) / 1000.0; /* us */
}
double median(std::vector<uint64_t> v) { return pct(std::move(v), 0.5); }

}  // namespace

/* Banc de balayage des CHUNKS de submits (piste perf-draws/chunks).
 *
 * Rejoue le corpus DrawInputs du banc perf-draws (meme construction que
 * rsx_renderer.cpp, voir tools/perf_draws_bench.cpp) et mesure, pour une
 * valeur de PS3BASE_WGPU_CHUNK_DRAWS donnee :
 *   - la latence par draw (p50/p95) ;
 *   - le temps d'image CPU (enregistrement) ;
 *   - avec --fence=1, le temps d'image bout-en-bout et l'attente de fence ;
 *   - le nombre de submits par image et le debit (draws/s).
 * Mesure seule : aucun changement du rendu, aucun draw retire.
 */
int main(int argc, char** argv) {
    std::string mode = "gpu", out = "perf_chunks.csv";
    uint32_t draws_per_frame = 2224, frames = 30, reps = 3, warmup = 1;
    uint32_t target_switch_every = 131; /* ~17/s a 2224 draws/frame */
    bool fence = false;
    std::string ab_spec;
    uint32_t block = 5;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto val = [&](const char* prefix) -> std::string { return a.substr(std::strlen(prefix)); };
        if (a.rfind("--mode=", 0) == 0) mode = val("--mode=");
        else if (a.rfind("--out=", 0) == 0) out = val("--out=");
        else if (a.rfind("--draws=", 0) == 0) draws_per_frame = uint32_t(std::atoi(val("--draws=").c_str()));
        else if (a.rfind("--frames=", 0) == 0) frames = uint32_t(std::atoi(val("--frames=").c_str()));
        else if (a.rfind("--reps=", 0) == 0) reps = uint32_t(std::atoi(val("--reps=").c_str()));
        else if (a.rfind("--warmup=", 0) == 0) warmup = uint32_t(std::atoi(val("--warmup=").c_str()));
        else if (a.rfind("--switch-every=", 0) == 0) target_switch_every = uint32_t(std::atoi(val("--switch-every=").c_str()));
        else if (a.rfind("--fence=", 0) == 0) fence = std::atoi(val("--fence=").c_str()) != 0;
        else if (a.rfind("--ab=", 0) == 0) ab_spec = val("--ab=");
        else if (a.rfind("--block=", 0) == 0) block = uint32_t(std::atoi(val("--block=").c_str()));
        else if (a == "--help") { std::printf("usage: perf_chunks_bench --mode=gpu|cpu --draws=N --frames=N --reps=N --fence=0|1 --out=FILE\n"
                        "       --ab=d150,d400,b8388608,u4000 --block=N  (A/B: --frames = nombre de cycles)\n"); return 0; }
    }
    if (mode != "gpu" && mode != "cpu") { std::fprintf(stderr, "mode inconnu: %s (gpu|cpu)\n", mode.c_str()); return 2; }
    struct Variant { uint64_t draws = 0, bytes = 0, us = 0; std::string name; };
    std::vector<Variant> variants;
    if (!ab_spec.empty()) {
        size_t pos = 0;
        while (pos <= ab_spec.size()) {
            size_t comma = ab_spec.find(',', pos);
            if (comma == std::string::npos) comma = ab_spec.size();
            std::string tok = ab_spec.substr(pos, comma - pos);
            pos = comma + 1;
            if (tok.empty()) continue;
            Variant v;
            v.name = tok;
            if (tok[0] == 'b') v.bytes = std::strtoull(tok.c_str() + 1, nullptr, 0);
            else if (tok[0] == 'u') v.us = std::strtoull(tok.c_str() + 1, nullptr, 0);
            else v.draws = std::strtoull(tok.c_str() + (tok[0] == 'd' ? 1 : 0), nullptr, 0);
            variants.push_back(v);
        }
    }
    const char* ce = std::getenv("PS3BASE_WGPU_CHUNK_DRAWS");
    const char* be = std::getenv("PS3BASE_WGPU_CHUNK_BYTES");
    const char* ue = std::getenv("PS3BASE_WGPU_CHUNK_US");
    const long chunk_draws = ce ? std::atol(ce) : 0;
    const long chunk_bytes = be ? std::atol(be) : 0;
    const long chunk_us = ue ? std::atol(ue) : 0;
    std::printf("chunk: draws=%ld bytes=%ld us=%ld fence=%d\n", chunk_draws, chunk_bytes, chunk_us, int(fence));

    Corpus corpus;
    if (!gpu::wgpu::init(1280, 720)) { std::fprintf(stderr, "init wgpu echouee\n"); return 2; }
    const float cc[4] = {0.05f, 0.05f, 0.05f, 1.0f};
    uint64_t target_switches = 0;
    auto replay_frame = [&](uint32_t frame_no, std::vector<uint64_t>* dlat) {
        uint32_t cur = ~0u;
        for (uint32_t d = 0; d < draws_per_frame; ++d) {
            uint32_t phase = (d / std::max(1u, target_switch_every)) % 2;
            uint32_t target_off = phase ? 0x114C000 : 0x300000;
            uint32_t zeta_off = phase ? 0x114C000 : 0x300000;
            if (phase != cur) {
                gpu::wgpu::clear(0xF3, cc, 1.0f, 0, target_off, false, 1280, 720, uint32_t(WGPUTextureFormat_BGRA8Unorm), uint32_t(WGPUTextureFormat_Depth24PlusStencil8), zeta_off, false);
                cur = phase;
                target_switches++;
            }
            gpu::wgpu::DrawInputs in = make_draw(corpus, d + frame_no * 977, target_off, zeta_off, (d % 4) + (frame_no % 4));
            const auto t0 = steady_clock::now();
            gpu::wgpu::draw(in);
            if (dlat) dlat->push_back(ns_since(t0, steady_clock::now()));
        }
        gpu::wgpu::present_frame();
    };
    for (uint32_t w = 0; w < warmup; ++w) replay_frame(w, nullptr);

    /* MODE A/B : alterne les politiques par blocs de `block` trames dans le
     * meme processus. Le bruit de charge de la machine frappe tous les blocs
     * de la meme minute, donc la comparaison par cycle est appariée. */
    if (!variants.empty()) {
        std::FILE* fa = std::fopen(out.c_str(), "w");
        if (!fa) { std::fprintf(stderr, "cannot open %s\n", out.c_str()); return 2; }
        std::fprintf(fa, "variant,cycle,frame_ms,draw_p50_us,draw_p95_us,draw_mean_us,submits_per_frame,frame_index\n");
        /* chauffe : chaque variante une trame apres les warmup generaux */
        for (size_t v = 0; v < variants.size(); ++v) {
            gpu::wgpu::bench_set_chunk(variants[v].draws, variants[v].bytes, variants[v].us);
            replay_frame(1000 + uint32_t(v), nullptr);
        }
        std::vector<std::vector<double>> block_ms(variants.size());
        std::vector<std::vector<uint64_t>> draw_us(variants.size());
        uint32_t frame_no = 2000;
        for (uint32_t cycle = 0; cycle < frames; ++cycle) {  /* frames = nombre de cycles */
            /* Ordre alterne ABBA : un cycle sur deux parcourt les variantes a
             * l'envers, pour qu'une derive (chauffe, autre agent) ne frappe
             * pas toujours la meme variante en premier. */
            for (size_t k = 0; k < variants.size(); ++k) {
                const size_t v = (cycle % 2) ? (variants.size() - 1 - k) : k;
                gpu::wgpu::bench_set_chunk(variants[v].draws, variants[v].bytes, variants[v].us);
                gpu::wgpu::Counters a = gpu::wgpu::counters_snapshot();
                std::vector<uint64_t> dlat;
                dlat.reserve(size_t(draws_per_frame) * block);
                std::vector<double> ms;
                for (uint32_t k = 0; k < block; ++k) {
                    const auto t0 = steady_clock::now();
                    replay_frame(frame_no++, &dlat);
                    uint64_t wait_us = 0;
                    if (fence) wait_us = gpu::wgpu::bench_wait_gpu_us();
                    const auto t1 = steady_clock::now();
                    ms.push_back(double(ns_since(t0, t1)) / 1e6 + double(wait_us) / 1000.0);
                }
                gpu::wgpu::Counters b = gpu::wgpu::counters_snapshot();
                std::sort(ms.begin(), ms.end());
                const double med = ms[ms.size() / 2];
                block_ms[v].push_back(med);
                for (uint64_t x : dlat) draw_us[v].push_back(x);
                std::fprintf(fa, "%s,%u,%.3f,%.3f,%.3f,%.3f,%.2f,0\n", variants[v].name.c_str(), cycle, med,
                             pct(dlat, 0.50), pct(dlat, 0.95),
                             [&] { double t = 0; for (uint64_t x : dlat) t += double(x); return dlat.empty() ? 0.0 : t / double(dlat.size()) / 1000.0; }(),
                             double(b.c_submit - a.c_submit) / double(std::max(1u, block * 1u)));
                std::fflush(fa);
            }
        }
        std::fclose(fa);
        /* Resume apparie : ratio de chaque variante au cycle president, puis
         * mediane des ratios (chaque cycle est son propre temoin). */
        std::printf("A/B (%u cycles de %u trames, %u draws/trame, fence=%d)\n", frames, block, draws_per_frame, int(fence));
        for (size_t v = 0; v < variants.size(); ++v) {
            std::vector<double> ratios;
            for (size_t c = 0; c < block_ms[0].size(); ++c) ratios.push_back(block_ms[v][c] / block_ms[0][c]);
            std::sort(block_ms[v].begin(), block_ms[v].end());
            std::sort(draw_us[v].begin(), draw_us[v].end());
            const double med = block_ms[v][block_ms[v].size() / 2];
            const double rat = [&] { std::sort(ratios.begin(), ratios.end()); return ratios[ratios.size() / 2]; }();
            const double frame_p95 = block_ms[v][size_t(0.95 * double(block_ms[v].size() - 1))];
            std::printf("  %-6s frame_med %8.3f ms  frame_p95 %8.3f ms  ratio/%s %6.3f  draw_p50 %7.3f us  draw_p95 %7.3f us\n",
                        variants[v].name.c_str(), med, frame_p95, variants[0].name.c_str(), rat,
                        double(draw_us[v][draw_us[v].size() / 2]) / 1000.0,
                        double(draw_us[v][size_t(0.95 * double(draw_us[v].size() - 1))]) / 1000.0);
        }
        std::printf("(device non libere : arret connu de wgpu-native v29 sur cet hote)\n");
        return 0;
    }

    std::FILE* f = std::fopen(out.c_str(), "w");
    if (!f) { std::fprintf(stderr, "cannot open %s\n", out.c_str()); return 2; }
    std::fprintf(f, "chunk_draws,chunk_bytes,chunk_us,fence,rep,draws,frames,draw_p50_us,draw_p95_us,draw_mean_us,"
                    "frame_p50_ms,frame_p95_ms,frame_mean_ms,fence_p50_ms,fence_p95_ms,submits_per_frame,draws_per_s,ring_created_per_frame,errors,ring_retired_unsubmitted\n");
    uint64_t tot_draws = uint64_t(draws_per_frame) * frames;
    for (uint32_t r = 0; r < reps; ++r) {
        gpu::wgpu::Counters a = gpu::wgpu::counters_snapshot();
        std::vector<uint64_t> dlat, flt, flt_fence;
        dlat.reserve(draws_per_frame * frames);
        const auto wall0 = steady_clock::now();
        for (uint32_t fr = 0; fr < frames; ++fr) {
            if (fence) {
                const auto t0 = steady_clock::now();
                replay_frame(fr + 1 + warmup, &dlat);
                const uint64_t wait = gpu::wgpu::bench_wait_gpu_us();
                const auto t1 = steady_clock::now();
                flt.push_back(ns_since(t0, t1));
                flt_fence.push_back(wait * 1000ull);
            } else {
                const auto t0 = steady_clock::now();
                replay_frame(fr + 1 + warmup, &dlat);
                const auto t1 = steady_clock::now();
                flt.push_back(ns_since(t0, t1));
            }
        }
        const auto wall1 = steady_clock::now();
        gpu::wgpu::Counters b = gpu::wgpu::counters_snapshot();
        const double wall_s = double(ns_since(wall0, wall1)) / 1e9;
        double dmean = 0;
        for (uint64_t v : dlat) dmean += double(v);
        dmean = dlat.empty() ? 0.0 : dmean / double(dlat.size()) / 1000.0;
        const double fmean = [&] { double s = 0; for (uint64_t v : flt) s += double(v); return flt.empty() ? 0.0 : s / double(flt.size()) / 1e6; }();
        const double sub_per_frame = double(b.c_submit - a.c_submit) / double(std::max(1u, frames));
        const double ring_per_frame = double(b.c_bufcrea - a.c_bufcrea) / double(std::max(1u, frames));
        std::fprintf(f, "%ld,%ld,%ld,%d,%u,%llu,%u,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.0f,%.2f,%d,%llu\n",
                     chunk_draws, chunk_bytes, chunk_us, fence ? 1 : 0, r,
                     (unsigned long long)tot_draws, frames,
                     pct(dlat, 0.50), pct(dlat, 0.95), dmean,
                     pct(flt, 0.50) / 1000.0, pct(flt, 0.95) / 1000.0, fmean,
                     flt_fence.empty() ? 0.0 : pct(flt_fence, 0.50) / 1000.0,
                     flt_fence.empty() ? 0.0 : pct(flt_fence, 0.95) / 1000.0,
                     sub_per_frame, double(tot_draws) / wall_s, ring_per_frame, b.first_error.empty() ? 0 : 1,
                     (unsigned long long)(b.n_ring_retired_unsubmitted - a.n_ring_retired_unsubmitted));
        std::printf("rep %u: draw p50 %.2f p95 %.2f us | frame p50 %.2f ms | fence p50 %.2f ms | submits/frame %.1f | %.0f draws/s | rings/frame %.2f | rings retires non soumis %llu\n",
                    r, pct(dlat, 0.50), pct(dlat, 0.95), pct(flt, 0.50) / 1000.0,
                    flt_fence.empty() ? 0.0 : pct(flt_fence, 0.50) / 1000.0,
                    sub_per_frame, double(tot_draws) / wall_s, ring_per_frame,
                    (unsigned long long)(b.n_ring_retired_unsubmitted - a.n_ring_retired_unsubmitted));
        std::fflush(f);
    }
    std::fclose(f);
    /* Pas de shutdown(): sur cet hote POSIX, wgpuDeviceRelease du backend
     * provoque un double free dans wgpu-native v29 (malloc_consolidate,
     * "unaligned fastbin chunk") apres l'ecriture du CSV. Le processus sort
     * donc sans liberer le device ; la mesure est deja sur disque (fflush par
     * repetition). Constat reproductible avec la politique desactivee : ce
     * n'est pas le decoupage. */
    std::printf("(device non libere : arret connu de wgpu-native v29 sur cet hote)\n");
    std::fflush(stdout);
    std::printf("wrote %s (draws/rep %u x %u frames x %u reps, switches %llu)\n",
                out.c_str(), draws_per_frame, frames, reps, (unsigned long long)target_switches);
    return 0;
}
