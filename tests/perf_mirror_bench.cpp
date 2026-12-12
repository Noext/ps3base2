/* perf_mirror_bench -- micro-banc du chemin mirror (renderer -> wgpu::draw).
 *
 * Mesure par draw (p50/p90/p99) d'un lot de DrawInputs realistes (2224 draws :
 * vertex counts/indices/textures varies) rejoue dans le VRAI gpu::wgpu::draw
 * (wgpu_backend.cpp) sur le device RADV de la sandbox GPU. Apres chaque lot
 * de 2224, present_frame() pour borner la liste de commandes comme en jeu.
 *
 * Les DrawInputs reproduisent la forme exacte du renderer (rsx_renderer.cpp
 * win) : uniforms aux tailles reelles (0 = g_vp_constants 7488 o, 1 =
 * VertexState 64 o, 2 = lits, 3 = FragmentState 112 o), enums deja convertis
 * (format_for/compare_for/blend_for/equation_for/cull_for), slots vertex
 * 0/3/8 declares et toujours pointes par des buffers valides.
 *
 * Usage: perf_mirror_bench [iterations] [unique_shaders=0|1]
 *   iterations   = nombre de lots de 2224 draws (defaut 8)
 *   unique_shaders = 1 -> combinaisons vp/fp uniques par draw (stress cache pipeline)
 * PS3BASE_LEDGER_PROBE=1 : ventilation interne (pre/prof/tail/post) du ledger.
 * PS3BASE_WGPU_CHUNK_DRAWS=N : submit fractionne comme en production (defaut 512).
 */
#include "gpu/wgpu_backend.h"

#include <webgpu/webgpu.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace gpu::wgpu;
using clk = std::chrono::steady_clock;

static uint64_t splitmix(uint64_t& x) {
    uint64_t z = (x += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}
static double us_between(clk::time_point a, clk::time_point b) {
    return std::chrono::duration<double, std::micro>(b - a).count();
}
static void pct(const std::vector<double>& v, const char* name) {
    if (v.empty()) { std::printf("%s: (rien)\n", name); return; }
    std::vector<double> s = v;
    std::sort(s.begin(), s.end());
    auto q = [&](double p) { return s[std::min<size_t>(s.size() - 1, size_t(p * s.size()))]; };
    double mean = 0; for (double x : s) mean += x; mean /= double(s.size());
    std::printf("%-28s p50 %8.2f us | p90 %8.2f | p99 %8.2f | moy %8.2f | max %9.1f | n=%zu\n",
                name, q(0.50), q(0.90), q(0.99), mean, s.back(), s.size());
}

/* SPIR-V compile par glslangValidator (vulkan1.0) : vertex lit
 * @location(0/3/8) + bindings uniforms 0/1 ; fragment ecrit @location(0),
 * bindings 2/3 + texture2D/sampler separes 32/96 -- meme forme que la
 * sortie du decompilateur RSX. Regenere par tools/perf_mirror_bench/gen_spv.sh. */
static const uint32_t kVsSpv[] = {
    0x07230203u, 0x00010000u, 0x0008000bu, 0x0000002eu, 0x00000000u, 0x00020011u,
    0x00000001u, 0x0006000bu, 0x00000001u, 0x4c534c47u, 0x6474732eu, 0x3035342eu,
    0x00000000u, 0x0003000eu, 0x00000000u, 0x00000001u, 0x000c000fu, 0x00000000u,
    0x00000004u, 0x6e69616du, 0x00000000u, 0x0000000du, 0x00000011u, 0x0000001eu,
    0x0000001fu, 0x00000021u, 0x00000022u, 0x00000024u, 0x00030003u, 0x00000002u,
    0x000001c2u, 0x00040005u, 0x00000004u, 0x6e69616du, 0x00000000u, 0x00060005u,
    0x0000000bu, 0x505f6c67u, 0x65567265u, 0x78657472u, 0x00000000u, 0x00060006u,
    0x0000000bu, 0x00000000u, 0x505f6c67u, 0x7469736fu, 0x006e6f69u, 0x00070006u,
    0x0000000bu, 0x00000001u, 0x505f6c67u, 0x746e696fu, 0x657a6953u, 0x00000000u,
    0x00070006u, 0x0000000bu, 0x00000002u, 0x435f6c67u, 0x4470696cu, 0x61747369u,
    0x0065636eu, 0x00070006u, 0x0000000bu, 0x00000003u, 0x435f6c67u, 0x446c6c75u,
    0x61747369u, 0x0065636eu, 0x00030005u, 0x0000000du, 0x00000000u, 0x00030005u,
    0x00000011u, 0x00003076u, 0x00030005u, 0x00000013u, 0x00003055u, 0x00040006u,
    0x00000013u, 0x00000000u, 0x00000061u, 0x00030005u, 0x00000015u, 0x00003075u,
    0x00030005u, 0x0000001eu, 0x0000306fu, 0x00030005u, 0x0000001fu, 0x00003376u,
    0x00030005u, 0x00000021u, 0x0000316fu, 0x00030005u, 0x00000022u, 0x00003876u,
    0x00030005u, 0x00000024u, 0x0000326fu, 0x00030005u, 0x00000027u, 0x00003155u,
    0x00040006u, 0x00000027u, 0x00000000u, 0x00000061u, 0x00030005u, 0x00000029u,
    0x00003175u, 0x00030047u, 0x0000000bu, 0x00000002u, 0x00050048u, 0x0000000bu,
    0x00000000u, 0x0000000bu, 0x00000000u, 0x00050048u, 0x0000000bu, 0x00000001u,
    0x0000000bu, 0x00000001u, 0x00050048u, 0x0000000bu, 0x00000002u, 0x0000000bu,
    0x00000003u, 0x00050048u, 0x0000000bu, 0x00000003u, 0x0000000bu, 0x00000004u,
    0x00040047u, 0x00000011u, 0x0000001eu, 0x00000000u, 0x00030047u, 0x00000013u,
    0x00000002u, 0x00050048u, 0x00000013u, 0x00000000u, 0x00000023u, 0x00000000u,
    0x00040047u, 0x00000015u, 0x00000021u, 0x00000000u, 0x00040047u, 0x00000015u,
    0x00000022u, 0x00000000u, 0x00040047u, 0x0000001eu, 0x0000001eu, 0x00000000u,
    0x00040047u, 0x0000001fu, 0x0000001eu, 0x00000003u, 0x00040047u, 0x00000021u,
    0x0000001eu, 0x00000001u, 0x00040047u, 0x00000022u, 0x0000001eu, 0x00000008u,
    0x00040047u, 0x00000024u, 0x0000001eu, 0x00000002u, 0x00030047u, 0x00000027u,
    0x00000002u, 0x00050048u, 0x00000027u, 0x00000000u, 0x00000023u, 0x00000000u,
    0x00040047u, 0x00000029u, 0x00000021u, 0x00000001u, 0x00040047u, 0x00000029u,
    0x00000022u, 0x00000000u, 0x00020013u, 0x00000002u, 0x00030021u, 0x00000003u,
    0x00000002u, 0x00030016u, 0x00000006u, 0x00000020u, 0x00040017u, 0x00000007u,
    0x00000006u, 0x00000004u, 0x00040015u, 0x00000008u, 0x00000020u, 0x00000000u,
    0x0004002bu, 0x00000008u, 0x00000009u, 0x00000001u, 0x0004001cu, 0x0000000au,
    0x00000006u, 0x00000009u, 0x0006001eu, 0x0000000bu, 0x00000007u, 0x00000006u,
    0x0000000au, 0x0000000au, 0x00040020u, 0x0000000cu, 0x00000003u, 0x0000000bu,
    0x0004003bu, 0x0000000cu, 0x0000000du, 0x00000003u, 0x00040015u, 0x0000000eu,
    0x00000020u, 0x00000001u, 0x0004002bu, 0x0000000eu, 0x0000000fu, 0x00000000u,
    0x00040020u, 0x00000010u, 0x00000001u, 0x00000007u, 0x0004003bu, 0x00000010u,
    0x00000011u, 0x00000001u, 0x0003001eu, 0x00000013u, 0x00000007u, 0x00040020u,
    0x00000014u, 0x00000002u, 0x00000013u, 0x0004003bu, 0x00000014u, 0x00000015u,
    0x00000002u, 0x00040020u, 0x00000016u, 0x00000002u, 0x00000007u, 0x0004002bu,
    0x00000006u, 0x00000019u, 0x00000000u, 0x00040020u, 0x0000001cu, 0x00000003u,
    0x00000007u, 0x0004003bu, 0x0000001cu, 0x0000001eu, 0x00000003u, 0x0004003bu,
    0x00000010u, 0x0000001fu, 0x00000001u, 0x0004003bu, 0x0000001cu, 0x00000021u,
    0x00000003u, 0x0004003bu, 0x00000010u, 0x00000022u, 0x00000001u, 0x0004003bu,
    0x0000001cu, 0x00000024u, 0x00000003u, 0x0004002bu, 0x00000006u, 0x00000025u,
    0x3f800000u, 0x0007002cu, 0x00000007u, 0x00000026u, 0x00000025u, 0x00000025u,
    0x00000025u, 0x00000025u, 0x0003001eu, 0x00000027u, 0x00000007u, 0x00040020u,
    0x00000028u, 0x00000002u, 0x00000027u, 0x0004003bu, 0x00000028u, 0x00000029u,
    0x00000002u, 0x00050036u, 0x00000002u, 0x00000004u, 0x00000000u, 0x00000003u,
    0x000200f8u, 0x00000005u, 0x0004003du, 0x00000007u, 0x00000012u, 0x00000011u,
    0x00050041u, 0x00000016u, 0x00000017u, 0x00000015u, 0x0000000fu, 0x0004003du,
    0x00000007u, 0x00000018u, 0x00000017u, 0x0005008eu, 0x00000007u, 0x0000001au,
    0x00000018u, 0x00000019u, 0x00050081u, 0x00000007u, 0x0000001bu, 0x00000012u,
    0x0000001au, 0x00050041u, 0x0000001cu, 0x0000001du, 0x0000000du, 0x0000000fu,
    0x0003003eu, 0x0000001du, 0x0000001bu, 0x0004003du, 0x00000007u, 0x00000020u,
    0x0000001fu, 0x0003003eu, 0x0000001eu, 0x00000020u, 0x0004003du, 0x00000007u,
    0x00000023u, 0x00000022u, 0x0003003eu, 0x00000021u, 0x00000023u, 0x00050041u,
    0x00000016u, 0x0000002au, 0x00000029u, 0x0000000fu, 0x0004003du, 0x00000007u,
    0x0000002bu, 0x0000002au, 0x0005008eu, 0x00000007u, 0x0000002cu, 0x0000002bu,
    0x00000019u, 0x00050081u, 0x00000007u, 0x0000002du, 0x00000026u, 0x0000002cu,
    0x0003003eu, 0x00000024u, 0x0000002du, 0x000100fdu, 0x00010038u,
};
static const uint32_t kFsSpv[] = {
    0x07230203u, 0x00010000u, 0x0008000bu, 0x0000002du, 0x00000000u, 0x00020011u,
    0x00000001u, 0x0006000bu, 0x00000001u, 0x4c534c47u, 0x6474732eu, 0x3035342eu,
    0x00000000u, 0x0003000eu, 0x00000000u, 0x00000001u, 0x0009000fu, 0x00000004u,
    0x00000004u, 0x6e69616du, 0x00000000u, 0x00000009u, 0x00000019u, 0x00000028u,
    0x00000029u, 0x00030010u, 0x00000004u, 0x00000007u, 0x00030003u, 0x00000002u,
    0x000001c2u, 0x00040005u, 0x00000004u, 0x6e69616du, 0x00000000u, 0x00050005u,
    0x00000009u, 0x4374756fu, 0x726f6c6fu, 0x00000000u, 0x00030005u, 0x0000000cu,
    0x00307474u, 0x00030005u, 0x00000010u, 0x00307374u, 0x00030005u, 0x00000019u,
    0x0000306fu, 0x00030005u, 0x0000001eu, 0x00003255u, 0x00040006u, 0x0000001eu,
    0x00000000u, 0x00000061u, 0x00030005u, 0x00000020u, 0x00003275u, 0x00030005u,
    0x00000028u, 0x0000316fu, 0x00030005u, 0x00000029u, 0x0000326fu, 0x00030005u,
    0x0000002au, 0x00003355u, 0x00040006u, 0x0000002au, 0x00000000u, 0x00000061u,
    0x00030005u, 0x0000002cu, 0x00003375u, 0x00040047u, 0x00000009u, 0x0000001eu,
    0x00000000u, 0x00040047u, 0x0000000cu, 0x00000021u, 0x00000020u, 0x00040047u,
    0x0000000cu, 0x00000022u, 0x00000000u, 0x00040047u, 0x00000010u, 0x00000021u,
    0x00000060u, 0x00040047u, 0x00000010u, 0x00000022u, 0x00000000u, 0x00040047u,
    0x00000019u, 0x0000001eu, 0x00000000u, 0x00030047u, 0x0000001eu, 0x00000002u,
    0x00050048u, 0x0000001eu, 0x00000000u, 0x00000023u, 0x00000000u, 0x00040047u,
    0x00000020u, 0x00000021u, 0x00000002u, 0x00040047u, 0x00000020u, 0x00000022u,
    0x00000000u, 0x00040047u, 0x00000028u, 0x0000001eu, 0x00000001u, 0x00040047u,
    0x00000029u, 0x0000001eu, 0x00000002u, 0x00030047u, 0x0000002au, 0x00000002u,
    0x00050048u, 0x0000002au, 0x00000000u, 0x00000023u, 0x00000000u, 0x00040047u,
    0x0000002cu, 0x00000021u, 0x00000003u, 0x00040047u, 0x0000002cu, 0x00000022u,
    0x00000000u, 0x00020013u, 0x00000002u, 0x00030021u, 0x00000003u, 0x00000002u,
    0x00030016u, 0x00000006u, 0x00000020u, 0x00040017u, 0x00000007u, 0x00000006u,
    0x00000004u, 0x00040020u, 0x00000008u, 0x00000003u, 0x00000007u, 0x0004003bu,
    0x00000008u, 0x00000009u, 0x00000003u, 0x00090019u, 0x0000000au, 0x00000006u,
    0x00000001u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000001u, 0x00000000u,
    0x00040020u, 0x0000000bu, 0x00000000u, 0x0000000au, 0x0004003bu, 0x0000000bu,
    0x0000000cu, 0x00000000u, 0x0002001au, 0x0000000eu, 0x00040020u, 0x0000000fu,
    0x00000000u, 0x0000000eu, 0x0004003bu, 0x0000000fu, 0x00000010u, 0x00000000u,
    0x0003001bu, 0x00000012u, 0x0000000au, 0x00040017u, 0x00000014u, 0x00000006u,
    0x00000002u, 0x0004002bu, 0x00000006u, 0x00000015u, 0x3f000000u, 0x0005002cu,
    0x00000014u, 0x00000016u, 0x00000015u, 0x00000015u, 0x00040020u, 0x00000018u,
    0x00000001u, 0x00000007u, 0x0004003bu, 0x00000018u, 0x00000019u, 0x00000001u,
    0x0004002bu, 0x00000006u, 0x0000001bu, 0x00000000u, 0x0003001eu, 0x0000001eu,
    0x00000007u, 0x00040020u, 0x0000001fu, 0x00000002u, 0x0000001eu, 0x0004003bu,
    0x0000001fu, 0x00000020u, 0x00000002u, 0x00040015u, 0x00000021u, 0x00000020u,
    0x00000001u, 0x0004002bu, 0x00000021u, 0x00000022u, 0x00000000u, 0x00040020u,
    0x00000023u, 0x00000002u, 0x00000007u, 0x0004003bu, 0x00000018u, 0x00000028u,
    0x00000001u, 0x0004003bu, 0x00000018u, 0x00000029u, 0x00000001u, 0x0003001eu,
    0x0000002au, 0x00000007u, 0x00040020u, 0x0000002bu, 0x00000002u, 0x0000002au,
    0x0004003bu, 0x0000002bu, 0x0000002cu, 0x00000002u, 0x00050036u, 0x00000002u,
    0x00000004u, 0x00000000u, 0x00000003u, 0x000200f8u, 0x00000005u, 0x0004003du,
    0x0000000au, 0x0000000du, 0x0000000cu, 0x0004003du, 0x0000000eu, 0x00000011u,
    0x00000010u, 0x00050056u, 0x00000012u, 0x00000013u, 0x0000000du, 0x00000011u,
    0x00050057u, 0x00000007u, 0x00000017u, 0x00000013u, 0x00000016u, 0x0004003du,
    0x00000007u, 0x0000001au, 0x00000019u, 0x0005008eu, 0x00000007u, 0x0000001cu,
    0x0000001au, 0x0000001bu, 0x00050081u, 0x00000007u, 0x0000001du, 0x00000017u,
    0x0000001cu, 0x00050041u, 0x00000023u, 0x00000024u, 0x00000020u, 0x00000022u,
    0x0004003du, 0x00000007u, 0x00000025u, 0x00000024u, 0x0005008eu, 0x00000007u,
    0x00000026u, 0x00000025u, 0x0000001bu, 0x00050081u, 0x00000007u, 0x00000027u,
    0x0000001du, 0x00000026u, 0x0003003eu, 0x00000009u, 0x00000027u, 0x000100fdu,
    0x00010038u,
};

struct Lot {
    std::vector<DrawInputs> draws;
    /* Detenteurs stables pour toute la duree du bench. Ordre fixe par draw :
     * verts[3*i..3*i+2] = slots 0,3,8 ; idx[i] ; uni[4*i..4*i+3] = blocs 0..3. */
    std::vector<std::vector<float>> verts;
    std::vector<std::vector<uint32_t>> idx;
    std::vector<std::vector<uint8_t>> uni;
};

/* Construction d'un DrawInputs realiste, meme forme que rsx_renderer.cpp:4263. */
static DrawInputs make_draw(uint32_t seed, uint32_t i, bool unique_shaders,
                            Lot& lot, const uint32_t* vs_words, size_t vs_n,
                            const uint32_t* fs_words, size_t fs_n,
                            const uint8_t* texA, size_t texA_bytes,
                            const uint8_t* texB, size_t texB_bytes) {
    DrawInputs d{};
    uint64_t rng = 0x1234ull + seed * 0x100000001b3ull + i * 2654435761ull;
    const uint32_t kinds = splitmix(rng) % 10;  /* 0..8 variantes, 9 = strip */
    d.vertex_count = 3 + uint32_t(splitmix(rng) % 600);
    d.index_count = (d.vertex_count - 3) / 3 * 3 + 3;
    if (kinds == 9) { d.vertex_count = 6 + uint32_t(splitmix(rng) % 200); d.index_count = d.vertex_count; }
    if (kinds == 3 && d.vertex_count < 4) d.vertex_count = 4;
    /* Vertex : slots 0,3,8 declares (0x109), comme le shader de reference. */
    d.vertex_inputs = 0x109;
    uint32_t vi_slot = 0;
    for (uint32_t s : {0u, 3u, 8u}) {
        std::vector<float>& v = lot.verts[lot.verts.size() - 3 + vi_slot++];
        v.assign(size_t(d.vertex_count) * 4, 0.0f);
        for (uint32_t vi = 0; vi < d.vertex_count; ++vi) {
            v[vi * 4 + 0] = float(vi) * 0.01f;
            v[vi * 4 + 1] = float(vi % 97);
            v[vi * 4 + 2] = 0.25f;
            v[vi * 4 + 3] = 1.0f;
        }
        d.vertex[s] = v.data();
    }
    /* Index : deja converti en liste (le renderer produit la liste ; la
     * conversion strip/fan/quad du renderer a son propre banc CPU). */
    std::vector<uint32_t>& ix = lot.idx.back();
    ix.resize(d.index_count);
    for (uint32_t k = 0; k < d.index_count; ++k) ix[k] = (k + seed) % d.vertex_count;
    d.indices = ix.data();
    d.base_vertex = 0;
    /* Uniforms : tailles reelles du renderer (rsx_renderer.cpp:4315-4322) :
     * 0 = g_vp_constants (468*4 floats = 7488 o), 1 = VertexState (64 o),
     * 2 = lits (variable, ici 0..511 octets), 3 = FragmentState (112 o).
     * perf/uniform: mode de contenu (UNIFORM_CONTENT env, lu une fois):
     *   varying (defaut): chaque draw a son contenu (octet = f(b,i,k)) --
     *     le chemin actuel, ou la reutilisation ne peut jamais frapper;
     *   identical: les 4 blocs sont byte-identiques a chaque draw du lot
     *     (VP/FS constants par trame, comme le renderer quand rien ne
     *     bouge) -- la reutilisation de slot doit frapper a 100%. */
    static const int ucontent = [] { const char* e = std::getenv("UNIFORM_CONTENT"); return (e && std::strcmp(e, "identical") == 0) ? 1 : 0; }();
    const uint32_t usize[4] = {468u * 4u * 4u, 64u, uint32_t(splitmix(rng) % 128u) * 4u + 16u, 112u};
    for (uint32_t b = 0; b < 4; ++b) {
        std::vector<uint8_t>& u = lot.uni[lot.uni.size() - 4 + b];
        if (ucontent == 1) {
            u.assign(usize[b], uint8_t(0xA0u + b));
        } else {
            u.assign(usize[b], uint8_t(b * 37 + i));
            (void)0;
        }
        d.uniform[b] = u.data();
        d.uniform_size[b] = uint32_t(u.size());
    }
    /* Textures : 0..3 unites selon le tirage, formats RGBA8 (44 = BGRA8Unorm
     * cote Vulkan, que le backend mappe en BGRA8Unorm). */
    const uint32_t ntex = uint32_t(splitmix(rng) % 4);
    for (uint32_t tu = 0; tu < ntex; ++tu) {
        DrawInputs::Texture& t = d.texture[tu];
        const bool big = (splitmix(rng) % 8) == 0;
        if (big) { t.pixels = texA; t.width = 256; t.height = 256; t.bytes = texA_bytes; }
        else { t.pixels = texB; t.width = 64; t.height = 64; t.bytes = texB_bytes; }
        t.bytes_per_texel = 4;
        t.vk_format = 44;  /* VK_FORMAT_B8G8R8A8_UNORM */
        t.content_hash = (tu == 0) ? (big ? 0xA11CE5ull : 0xB0B1ull) : (0xC0FFEEull + tu);
        t.mapping[0] = 0; t.mapping[1] = 1; t.mapping[2] = 2; t.mapping[3] = 3;
        t.mip_count = 1;
        t.mips[0] = {0, 0, t.width, t.height};
        t.sampler.address = 0x11111111u + tu * 0x10101u;
        t.sampler.control0 = 0x80060000u;  /* max LOD 10 comme mesure en jeu */
        t.sampler.filter = 0x00000000u;
        t.sampler.levels = 1;
        t.sampler.shadow = false;
        d.texture_mask |= (1u << tu);
    }
    d.fp_texture_mask = d.texture_mask;
    /* Etat pipeline : dominant + variantes rares (le cache doit rester chaud,
     * comme en jeu). Valeurs deja converties (WGPU), comme le renderer. */
    const uint32_t st = splitmix(rng) % 100;
    d.color_format = uint32_t(WGPUTextureFormat_BGRA8Unorm);
    d.depth_format = uint32_t(WGPUTextureFormat_Depth24PlusStencil8);
    d.topology = 2;  /* triangle list */
    d.depth_test = true;
    d.depth_write = st >= 3;  /* 3 % de draws sans depth write */
    d.depth_compare = uint32_t(WGPUCompareFunction_LessEqual);
    d.blend_enable = (st >= 50 && st < 53) ? 1 : 0;  /* ~3 % de draws blend */
    /* Facteurs/op WGPU, deja convertis par blend_for/equation_for :
     * SrcAlpha / OneMinusSrcAlpha / Add -- le couple classique du jeu. */
    d.sfactor = uint32_t(WGPUBlendFactor_SrcAlpha);
    d.dfactor = uint32_t(WGPUBlendFactor_OneMinusSrcAlpha);
    d.equation = uint32_t(WGPUBlendOperation_Add);
    d.sfactor_alpha = uint32_t(WGPUBlendFactor_SrcAlpha);
    d.dfactor_alpha = uint32_t(WGPUBlendFactor_OneMinusSrcAlpha);
    d.equation_alpha = uint32_t(WGPUBlendOperation_Add);
    d.write_mask = 0xF;
    d.blend_constant[0] = 0.1f; d.blend_constant[1] = 0.2f;
    d.blend_constant[2] = 0.3f; d.blend_constant[3] = 1.0f;
    d.cull = uint32_t(WGPUCullMode_Back);  /* WGPU : 0=None, 1=Front, 2=Back */
    d.front_face_cw = false;
    d.zeta_offset = 0x300000u; d.zeta_main = false;
    d.vp_hash = unique_shaders ? (0x100000000ull + i) : 0x100000000ull;
    d.fp_hash = unique_shaders ? (0x200000000ull + i) : 0x200000000ull;
    d.vs_spirv = vs_words; d.vs_words = vs_n;
    d.fs_spirv = fs_words; d.fs_words = fs_n;
    d.target_width = 1280; d.target_height = 720;
    d.target_offset = 0xdc8000u; d.target_main = false;
    for (uint32_t tu = 0; tu < 16; ++tu) {
        d.texture_offset[tu] = 0x900000u + tu * 0x1000u;
        d.texture_main[tu] = false;
    }
    d.viewport[0] = 0; d.viewport[1] = 0; d.viewport[2] = 1280; d.viewport[3] = 720;
    d.scissor[0] = 0; d.scissor[1] = 0; d.scissor[2] = 1280; d.scissor[3] = 720;
    return d;
}

int main(int argc, char** argv) {
    const int iterations = argc > 1 ? std::atoi(argv[1]) : 8;
    const bool unique_sh = argc > 2 && std::atoi(argv[2]) != 0;
    setenv("PS3BASE_WGPU", "1", 1);
    setenv("PS3BASE_WGPU_BACKEND", "vulkan", 1);
    /* Defauts de production (uwp_entry.cpp:204-212, 396-408) : chunk 512,
     * ring 64 Mio, cache bind-group ACTIF. Le banc reproduit ce mode ; les
     * variables d'environnement fournies au lancement prevalant. */
    if (!std::getenv("PS3BASE_WGPU_CHUNK_DRAWS")) setenv("PS3BASE_WGPU_CHUNK_DRAWS", "512", 1);
    if (!std::getenv("PS3BASE_WGPU_RING_MB")) setenv("PS3BASE_WGPU_RING_MB", "64", 1);
    if (!std::getenv("PS3BASE_WGPU_BG_CACHE")) setenv("PS3BASE_WGPU_BG_CACHE", "1", 1);
    if (!init(1280, 720)) { std::printf("BENCH: init echouee\n"); return 1; }
    std::printf("BENCH: device pret, iterations=%d unique_shaders=%d\n", iterations, int(unique_sh));

    /* Textures sources stables (cle cache = pointeur + hash). */
    std::vector<uint8_t> texA(256 * 256 * 4), texB(64 * 64 * 4);
    for (size_t i = 0; i < texA.size(); ++i) texA[i] = uint8_t(i * 31);
    for (size_t i = 0; i < texB.size(); ++i) texB[i] = uint8_t(i * 17 + 3);

    /* Warm-up : creation des pipelines/textures/samplers du banc. */
    {
        Lot warm;
        warm.draws.reserve(64);
        for (uint32_t i = 0; i < 64; ++i) {
            for (int k = 0; k < 3; ++k) warm.verts.emplace_back();
            warm.idx.emplace_back();
            for (int k = 0; k < 4; ++k) warm.uni.emplace_back();
            warm.draws.push_back(make_draw(0, i, unique_sh, warm, kVsSpv, sizeof(kVsSpv)/4,
                                           kFsSpv, sizeof(kFsSpv)/4, texA.data(), texA.size(), texB.data(), texB.size()));
        }
        for (auto& d : warm.draws) draw(d);
        present_frame();
        std::printf("BENCH: warm-up fait, draws=%llu pipelines=%llu textures=%llu\n",
                    (unsigned long long)stats().draws, (unsigned long long)stats().pipelines,
                    (unsigned long long)stats().textures);
    }

    std::vector<double> per_draw;
    per_draw.reserve(size_t(iterations) * 2224);
    for (int it = 0; it < iterations; ++it) {
        Lot lot;
        lot.draws.reserve(2224);
        lot.verts.reserve(2224 * 3); lot.idx.reserve(2224); lot.uni.reserve(2224 * 4);
        for (uint32_t i = 0; i < 2224; ++i) {
            for (int k = 0; k < 3; ++k) lot.verts.emplace_back();
            lot.idx.emplace_back();
            for (int k = 0; k < 4; ++k) lot.uni.emplace_back();
            lot.draws.push_back(make_draw(uint32_t(it * 2224 + i), i, unique_sh, lot,
                                          kVsSpv, sizeof(kVsSpv)/4, kFsSpv, sizeof(kFsSpv)/4,
                                          texA.data(), texA.size(), texB.data(), texB.size()));
        }
        /* Le lot est construit AVANT le chronometrage : on mesure draw(). */
        for (auto& d : lot.draws) {
            auto a = clk::now();
            draw(d);
            auto b = clk::now();
            per_draw.push_back(us_between(a, b));
            /* Le ring du backend reutilise ses buffers : les pointeurs du lot
             * restent valides tant que le Lot vit (jusqu'au present). */
        }
        auto pa = clk::now();
        present_frame();
        auto pb = clk::now();
        std::printf("BENCH: lot %d presente en %.2f us (%.2f ms)\n", it, us_between(pa, pb), us_between(pa, pb) / 1000.0);
    }
    /* 0.8.302.0 (audit): test UAF du memo du cache bind-group. Deux draws de
     * MÊME cle (memo chaud), puis une eviction de texture qui vide le cache
     * bind-group (drop_views_of -> clear_bind_cache), puis le même draw :
     * avant correctif, le memo pointait dans un noeud libere et SetBindGroup
     * recevait un WGPUBindGroup relache (validation error / panic). Apres :
     * memo invalide par generation, le draw recree son groupe proprement.
     * Le budget minuscule force l eviction a la premiere nouvelle texture. */
    {
        setenv("PS3BASE_WGPU_TEX_BUDGET_MB", "0", 1);
        Lot u;
        u.draws.reserve(4);
        for (uint32_t i = 0; i < 4; ++i) {
            for (int k = 0; k < 3; ++k) u.verts.emplace_back();
            u.idx.emplace_back();
            for (int k = 0; k < 4; ++k) u.uni.emplace_back();
            u.draws.push_back(make_draw(777, 42, false, u, kVsSpv, sizeof(kVsSpv)/4,
                                        kFsSpv, sizeof(kFsSpv)/4, texA.data(), texA.size(), texB.data(), texB.size()));
        }
        const auto before = stats();
        /* 2 draws identiques : le second doit toucher le memo (hit). */
        draw(u.draws[0]);
        draw(u.draws[1]);
        /* Nouvelle texture jamais vue : miss upload -> eviction -> clear. */
        std::vector<uint8_t> texC(128 * 128 * 4, 0x5A);
        Lot w;
        w.draws.reserve(1);
        for (int k = 0; k < 3; ++k) w.verts.emplace_back();
        w.idx.emplace_back();
        for (int k = 0; k < 4; ++k) w.uni.emplace_back();
        DrawInputs dw = make_draw(778, 43, false, w, kVsSpv, sizeof(kVsSpv)/4,
                                  kFsSpv, sizeof(kFsSpv)/4, texC.data(), texC.size(), texC.data(), texC.size());
        dw.texture[0].pixels = texC.data();
        dw.texture[0].width = 128; dw.texture[0].height = 128; dw.texture[0].bytes = texC.size();
        dw.texture[0].content_hash = 0xE71C70ull;
        w.draws.push_back(dw);
        draw(w.draws[0]);
        /* Meme draw qu avant le clear : sans correctif, UAF ici. */
        draw(u.draws[2]);
        draw(u.draws[3]);
        present_frame();
        const auto after = stats();
        const bool ok = after.first_error.empty() && after.skipped == before.skipped;
        std::printf("BENCH: audit-uaf %s (draws %llu->%llu skipped %llu->%llu err='%s')\n",
                    ok ? "OK" : "ECHEC", (unsigned long long)before.draws, (unsigned long long)after.draws,
                    (unsigned long long)before.skipped, (unsigned long long)after.skipped, after.first_error.c_str());
        if (!ok) { std::printf("BENCH: FIN (audit-uaf en echec)\n"); std::fflush(stdout); return 2; }
    }
    /* perf/bindlife: test de remplacement de ring entre deux draws identiques.
     * Le ring est volontairement petit (RING_MB deja lu au premier appel ;
     * ici on force le wrap par des draws a gros vertex : le lot a deja rempli
     * le ring 64 Mio plusieurs fois via les 2224 draws precedents, donc un
     * remplacement a deja lieu). Deux draws de MEME cle emissent un hit ou un
     * miss responsable ; aucun use-after-free ne doit etre rapporte et le
     * compteur stale_rejected doit croitre si le pool a tournee. */
    {
        const Stats before = stats();
        Lot r;
        r.draws.reserve(4);
        for (uint32_t i = 0; i < 4; ++i) {
            for (int k = 0; k < 3; ++k) r.verts.emplace_back();
            r.idx.emplace_back();
            for (int k = 0; k < 4; ++k) r.uni.emplace_back();
            r.draws.push_back(make_draw(999, 77, false, r, kVsSpv, sizeof(kVsSpv)/4,
                                        kFsSpv, sizeof(kFsSpv)/4, texA.data(), texA.size(), texB.data(), texB.size()));
        }
        /* Premier draw : cree (ou hitte) sous le ring courant. */
        draw(r.draws[0]);
        /* Entre-temps, present_frame() range le ring dans le pool
         * (release_frame_buffers) : le draw suivant rejoue sous une
         * NOUVELLE generation de ring. Un groupe herite de l ancienne
         * generation ne doit jamais hitte : bg_cache_find le rejette
         * (stale_rejected), le draw cree un groupe propre. */
        present_frame();
        draw(r.draws[1]);
        draw(r.draws[2]);
        present_frame();
        const Stats after = stats();
        const bool ok = after.first_error.empty() && after.skipped == before.skipped &&
                        after.undef_window_bytes == before.undef_window_bytes;
        std::printf("BENCH: audit-ringreplace %s (hits %llu->%llu miss %llu->%llu creations %llu->%llu stale_rejected %llu->%llu clears ring %llu->%llu frame %llu->%llu err='%s')\n",
                    ok ? "OK" : "ECHEC",
                    (unsigned long long)before.bind_hits, (unsigned long long)after.bind_hits,
                    (unsigned long long)before.bind_miss, (unsigned long long)after.bind_miss,
                    (unsigned long long)before.bind_create, (unsigned long long)after.bind_create,
                    (unsigned long long)before.bind_stale_rejected, (unsigned long long)after.bind_stale_rejected,
                    (unsigned long long)before.bind_clears_ring, (unsigned long long)after.bind_clears_ring,
                    (unsigned long long)before.bind_clears_frame, (unsigned long long)after.bind_clears_frame,
                    after.first_error.c_str());
        if (!ok) { std::printf("BENCH: FIN (audit-ringreplace en echec)\n"); std::fflush(stdout); return 2; }
    }
    /* 0.8.303.0 combine-v3/audit StageU (mirror e732ac37 adapte):
     * aucun octet de binding indefini sur N>2 fenetres. Chaque draw
     * reserve de nouvelles fenetres ring ; le compteur undef_window_bytes
     * (Stats) doit rester a zero apres tous les draws du banc, y compris
     * sur fenetres successives du meme tampon stage. */
    {
        const Stats su = stats();
        const bool ok = su.undef_window_bytes == 0;
        std::printf("BENCH: audit-stageu %s (undef_window_bytes=%llu sur %llu draws)\n",
                    ok ? "OK" : "ECHEC", (unsigned long long)su.undef_window_bytes,
                    (unsigned long long)su.draws);
        if (!ok) { std::printf("BENCH: FIN (audit-stageu en echec)\n"); std::fflush(stdout); return 2; }
    }
    pct(per_draw, "wgpu::draw (backend)");
    pct(per_draw, "wgpu::draw (backend)");
    const UniformStats us = uniform_stats();
    std::printf("BENCH-UNIFORM: reserve %.3f us/draw | stage %.3f | probe %.3f | total %.3f | hit %llu miss %llu stage_bytes %llu fallback %llu\n",
                us.reserve_ns / 1000.0 / double(per_draw.size()), us.stage_ns / 1000.0 / double(per_draw.size()),
                us.probe_ns / 1000.0 / double(per_draw.size()),
                (us.reserve_ns + us.stage_ns + us.probe_ns) / 1000.0 / double(per_draw.size()),
                (unsigned long long)us.reuse_hit, (unsigned long long)us.reuse_miss,
                (unsigned long long)us.stage_bytes, (unsigned long long)us.stage_fallback);
    /* Lecture de retour CPU (preuve d'identite des octets vus par le GPU):
     * meme lot rejoue, present_frame, read_frame -> empreinte FNV-1a du
     * cadre. Compare entre variantes (reutilisation OFF vs ON): identique
     * = preuve. */
    {
        Lot lot;
        lot.draws.reserve(64);
        for (uint32_t i = 0; i < 64; ++i) {
            for (int k = 0; k < 3; ++k) lot.verts.emplace_back();
            lot.idx.emplace_back();
            for (int k = 0; k < 4; ++k) lot.uni.emplace_back();
            lot.draws.push_back(make_draw(777, i, false, lot, kVsSpv, sizeof(kVsSpv)/4,
                                          kFsSpv, sizeof(kFsSpv)/4, texA.data(), texA.size(), texB.data(), texB.size()));
        }
        for (auto& dd : lot.draws) draw(dd);
        present_frame();
        std::vector<uint8_t> rgba; uint32_t rw = 0, rh = 0;
        uint64_t fnv = 1469598103934665603ull; size_t nnz = 0;
        if (read_frame(rgba, rw, rh)) {
            for (uint8_t byte : rgba) { fnv ^= byte; fnv *= 1099511628211ull; if (byte) nnz++; }
            std::printf("BENCH-READBACK: ok %ux%u fnv %016llx nonzeros %zu\n", rw, rh,
                        (unsigned long long)fnv, nnz);
        } else {
            std::printf("BENCH-READBACK: echec\n");
        }
    }
    const Stats stf = stats();
    std::printf("BENCH: stats draws=%llu pipelines=%llu textures=%llu upload=%.1f MiB skipped=%llu undef_window_bytes=%llu err=%s\n",
                (unsigned long long)stf.draws, (unsigned long long)stf.pipelines,
                (unsigned long long)stf.textures, double(stf.upload_bytes) / 1048576.0,
                (unsigned long long)stf.skipped, (unsigned long long)stf.undef_window_bytes, stf.first_error.c_str());
    /* perf/bindlife: bind-group cache counters. hits/miss count every
     * bg_cache_find decision; creations/draw = stf.bind_create/stf.draws.
     * clears_* split the former single clear counter by cause. */
    {
        const uint64_t tot = stf.bind_hits + stf.bind_miss;
        std::printf("BENCH-BIND: hits=%llu miss=%llu (%.1f%% hits) creations=%llu (%.4f/draw) stale_rejected=%llu clears ring=%llu tex=%llu frame=%llu shutdown=%llu evict=%llu\n",
                    (unsigned long long)stf.bind_hits, (unsigned long long)stf.bind_miss,
                    tot ? 100.0 * double(stf.bind_hits) / double(tot) : 0.0,
                    (unsigned long long)stf.bind_create,
                    stf.draws ? double(stf.bind_create) / double(stf.draws) : 0.0,
                    (unsigned long long)stf.bind_stale_rejected,
                    (unsigned long long)stf.bind_clears_ring, (unsigned long long)stf.bind_clears_tex,
                    (unsigned long long)stf.bind_clears_frame, (unsigned long long)stf.bind_clears_shutdown,
                    (unsigned long long)stf.bind_clears_evict);
        /* Print the bind-cost line too, if the bench exposed it via env? No:
         * t_bg_create_us is not in Stats. The perf-bind fenetre logs carry
         * hits/miss; the creation count above times the D3D12 20 us/draw
         * figure is the expected gain (see report). */
    }
    /* Pas de shutdown() : il libere l encoder encore ouvert apres
     * present_frame et corrompt le heap (malloc_consolidate). Le processus
     * se termine directement, comme un banc de mesure. */
    std::printf("BENCH: FIN\n");
    std::fflush(stdout);
    return 0;
}
