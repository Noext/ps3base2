#include "gpu/wgpu_backend.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace replay {
struct FrameRec {
    std::string cmds, reads;
    uint64_t writes, write_bytes, submits, finishes, pass_begins, pass_ends, draws, overlap, max_cbs, wtex;
    uint64_t setib, setvb, setpipe, setbg, errors, lost;
    uint64_t bgcrea;
    std::string uniforms, footprint;
};
extern FrameRec fr;
void reset_frame();
std::string staging();
}

static void write_file(const std::string& path, const std::string& s) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fwrite(s.data(), 1, s.size(), f);
    std::fclose(f);
}

int main(int argc, char** argv) {
    const char* outdir = argc > 1 ? argv[1] : ".";
    const int frames = argc > 2 ? std::atoi(argv[2]) : 4;
    const int ndraw = argc > 3 ? std::atoi(argv[3]) : 900;
    const int nsets = argc > 4 ? std::atoi(argv[4]) : 300;
    /* Unites texture REELLEMENT liees par draw: 4 = pire cas, 1 = calibration
     * sur les journaux console (texmask 0x1 dans 71 cas sur 109). */
    const int nunits = argc > 5 ? std::atoi(argv[5]) : 4;
    if (!gpu::wgpu::init(64, 64)) { std::fprintf(stderr, "replay: init refused\n"); return 2; }

    float verts[16] = {-1, -1, 0, 1, 1, -1, 0, 1, 1, 1, 0, 1, -1, 1, 0, 1};
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    static const uint32_t vs_words[5] = {0x07230203u, 0x00010500u, 0u, 1u, 0u};
    static const uint32_t fs_words[5] = {0x07230203u, 0x00010500u, 0u, 2u, 0u};

    const int NTEX = 600;
    std::vector<std::vector<uint8_t>> tex((size_t)NTEX, std::vector<uint8_t>(64, 0));
    for (int i = 0; i < NTEX; i++)
        for (int p = 0; p < 16; p++) {
            tex[i][p * 4 + 0] = uint8_t(i * 7 + p * 13);
            tex[i][p * 4 + 1] = uint8_t(i * 3 + p * 29);
            tex[i][p * 4 + 2] = uint8_t(i + p * 5);
            tex[i][p * 4 + 3] = 255;
        }

    std::vector<float> uni[4];
    for (int u = 0; u < 4; u++) uni[u].assign(2040, 0.0f);

    for (int f = 0; f < frames; f++) {
        replay::reset_frame();
        char base[512];
        std::snprintf(base, sizeof base, "%s/frame%d", outdir, f);
        const float color[4] = {0.25f, 0.50f, 0.75f, 1.0f};
        gpu::wgpu::clear(0xF1u, color, 1.0f, 0, 0x1000u, true, 64, 64, 0, 0, 0xFFFFFFFFu, true);
        for (int d = 0; d < ndraw; d++) {
            gpu::wgpu::DrawInputs in;
            in.vertex[0] = verts;
            in.vertex_inputs = 1u;
            in.vertex_count = 4;
            in.indices = idx;
            in.index_count = 6;
            in.base_vertex = 0;
            for (int u = 0; u < 4; u++) {
                uni[u][0] = (u == 0) ? float(f) : float(f * 1000 + d);
                uni[u][1] = float(u);
                in.uniform[u] = uni[u].data();
                in.uniform_size[u] = uint32_t(uni[u].size() * sizeof(float));
            }
            const int set_id = (d / 3) % nsets;
            in.texture_mask = nunits >= 16 ? 0xFFFFu : ((1u << nunits) - 1u);
            in.fp_texture_mask = in.texture_mask;
            for (int u = 0; u < 4; u++) {
                if (u >= nunits) { in.texture[u].pixels = nullptr; continue; }
                auto& t = in.texture[u];
                const int ti = (set_id * 4 + u) % NTEX;
                t.pixels = tex[ti].data();
                t.width = 4;
                t.height = 4;
                t.vk_format = 0;
                t.bytes_per_texel = 4;
                t.bytes = 64;
                t.content_hash = 0xA0000ull + (uint64_t)ti;
                t.mapping[0] = 0; t.mapping[1] = 1; t.mapping[2] = 2; t.mapping[3] = 3;
                t.sampler.address = (u == 0) ? 1u : 0u;
                t.sampler.control0 = 1u << 20;
                t.sampler.filter = (u == 0) ? 0u : 0x01000000u;
                t.sampler.levels = 1;
                t.sampler.shadow = false;
            }
            in.vs_spirv = vs_words; in.vs_words = 5;
            in.fs_spirv = fs_words; in.fs_words = 5;
            in.vp_hash = 0x1111111111111111ull;
            in.fp_hash = 0x2222222222222222ull;
            in.topology = 4;
            in.blend_constant[0] = in.blend_constant[1] = in.blend_constant[2] = 0.0f;
            in.blend_constant[3] = 0.0f;
            gpu::wgpu::draw(in);
        }
        const bool ok = gpu::wgpu::capture_ppm(std::string(base) + ".ppm", 64, 64);
        write_file(std::string(base) + ".stream", replay::fr.cmds);
        write_file(std::string(base) + ".uniforms", replay::fr.uniforms);
        write_file(std::string(base) + ".reads", replay::fr.reads);
        write_file(std::string(base) + ".footprint", replay::fr.footprint);
        const replay::FrameRec& r = replay::fr;
        std::printf("frame %d ppm=%d draws=%llu setib=%llu setvb=%llu setpipe=%llu setbg=%llu bgcrea=%llu "
                    "pass_begin=%llu pass_end=%llu wbuf=%llu write_bytes=%llu wtex=%llu errors=%llu lost=%llu\n",
                    f, int(ok), (unsigned long long)r.draws, (unsigned long long)r.setib,
                    (unsigned long long)r.setvb, (unsigned long long)r.setpipe, (unsigned long long)r.setbg,
                    (unsigned long long)r.bgcrea, (unsigned long long)r.pass_begins,
                    (unsigned long long)r.pass_ends, (unsigned long long)r.writes,
                    (unsigned long long)r.write_bytes, (unsigned long long)r.wtex,
                    (unsigned long long)r.errors, (unsigned long long)r.lost);
    }
    return 0;
}
