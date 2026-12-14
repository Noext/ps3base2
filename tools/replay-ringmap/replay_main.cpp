/* Deterministic offline replay: one frame = clear + 900 draws + readback.
 *
 * 4 frames x 900 draws is the shape the ring levers are judged on offline:
 * every draw uploads 4 uniform blocks (8160 bytes each), one vertex buffer
 * and one index buffer, so a frame writes ~30 MB through the ring. The draw
 * list is identical for every arm; only the transport (QueueWriteBuffer +
 * stage buffer, or direct writes into a mapped ring segment) changes, and the
 * harness compares the bytes each draw READS, the published image, the
 * staging contents and the command stream.
 *
 * The ring counters are read through the test-only accessor compiled into
 * wgpu_backend.cpp under PS3BASE_WGPU_MOCK. */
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
    uint64_t mapped_in_use, written_after_release, released_mapped;
    std::string uniforms;
};
extern FrameRec fr;
void reset_frame();
std::string staging();
}

/* Test-only accessor defined in wgpu_backend.cpp under PS3BASE_WGPU_MOCK.
 * out = { writes, mapped, direct, fallback, copy_saved, segments, remaps,
 *         ring_current_mismatch, mode(1=mapped) } */
extern "C" void wgpu_mock_ringmap_counters(uint64_t* out);

static void write_file(const std::string& path, const std::string& s) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) { std::perror(path.c_str()); return; }
    std::fwrite(s.data(), 1, s.size(), f);
    std::fclose(f);
}

int main(int argc, char** argv) {
    const char* outdir = argc > 1 ? argv[1] : ".";
    const int frames = argc > 2 ? std::atoi(argv[2]) : 4;
    const int shape = argc > 3 ? std::atoi(argv[3]) : 0;   /* 0 = real slots, 1 = one stand-in slot */
    if (!gpu::wgpu::init(64, 64)) { std::fprintf(stderr, "replay: init refused\n"); return 2; }

    float verts[16] = {-1, -1, 0, 1, 1, -1, 0, 1, 1, 1, 0, 1, -1, 1, 0, 1};
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    static const uint32_t vs_words[5] = {0x07230203u, 0x00010500u, 0u, 1u, 0u};
    static const uint32_t fs_words[5] = {0x07230203u, 0x00010500u, 0u, 2u, 0u};
    /* 8160 bytes per block: the worst case the backend accepts. Block 0 (VP)
     * and block 3 (composite) are constant for a frame, like GTA's per-frame
     * constants; blocks 1 and 2 vary per draw. */
    std::vector<float> uni[4];
    for (int u = 0; u < 4; u++) uni[u].assign(2040, 0.0f);

    for (int f = 0; f < frames; f++) {
        replay::reset_frame();
        char base[512];
        std::snprintf(base, sizeof base, "%s/frame%d", outdir, f);
        const float color[4] = {0.25f, 0.50f, 0.75f, 1.0f};
        gpu::wgpu::clear(0xF1u, color, 1.0f, 0, 0x1000u, true, 64, 64, 0, 0, 0xFFFFFFFFu, true);
        for (int d = 0; d < 900; d++) {
            gpu::wgpu::DrawInputs in;
            in.vertex[0] = verts;
            if (shape == 1) in.vertex[1] = nullptr;      /* declared, no data: the stand-in */
            in.vertex_inputs = shape == 1 ? 3u : 1u;
            in.vertex_count = 4;
            in.indices = idx;
            in.index_count = 6;
            in.base_vertex = 0;
            for (int u = 0; u < 4; u++) {
                if (u == 0) uni[u][0] = float(f);
                else if (u == 3) uni[u][0] = float(1000 + f);
                else { uni[u][0] = float(f * 1000 + d); uni[u][1] = float(u); }
                in.uniform[u] = uni[u].data();
                in.uniform_size[u] = uint32_t(uni[u].size() * sizeof(float));
            }
            in.vs_spirv = vs_words;
            in.vs_words = 5;
            in.fs_spirv = fs_words;
            in.fs_words = 5;
            in.vp_hash = 0x1111111111111111ull;
            in.fp_hash = 0x2222222222222222ull;
            in.topology = 4;
            in.color_format = 0;
            in.depth_format = 0;
            in.blend_constant[0] = 0.0f;
            in.blend_constant[1] = 0.0f;
            in.blend_constant[2] = 0.0f;
            in.blend_constant[3] = 0.0f;
            gpu::wgpu::draw(in);
        }
        const bool ok = gpu::wgpu::capture_ppm(std::string(base) + ".ppm", 64, 64);
        write_file(std::string(base) + ".stream", replay::fr.cmds);
        write_file(std::string(base) + ".reads", replay::fr.reads);
        write_file(std::string(base) + ".ubytes", replay::fr.uniforms);
        const replay::FrameRec& r = replay::fr;
        uint64_t rm[9] = {0};
        wgpu_mock_ringmap_counters(rm);
        std::printf("frame %d ppm=%d draws=%llu setib=%llu setvb=%llu setpipe=%llu setbg=%llu bgcrea=%llu "
                    "pass_begin=%llu pass_end=%llu finishes=%llu submits=%llu wbuf=%llu write_bytes=%llu "
                    "max_cbs=%llu staging_overlap=%llu wtex=%llu errors=%llu device_lost=%llu "
                    "mapped_in_use=%llu written_after_release=%llu released_mapped=%llu "
                    "ringmap[writes=%llu mapped=%llu segments=%llu direct=%llu fallback=%llu copy_saved=%llu remaps=%llu mismatch=%llu mode=%s]\n",
                    f, int(ok), (unsigned long long)r.draws, (unsigned long long)r.setib,
                    (unsigned long long)r.setvb, (unsigned long long)r.setpipe, (unsigned long long)r.setbg,
                    (unsigned long long)r.bgcrea,
                    (unsigned long long)r.pass_begins, (unsigned long long)r.pass_ends,
                    (unsigned long long)r.finishes, (unsigned long long)r.submits,
                    (unsigned long long)r.writes, (unsigned long long)r.write_bytes,
                    (unsigned long long)r.max_cbs, (unsigned long long)r.overlap,
                    (unsigned long long)r.wtex, (unsigned long long)r.errors, (unsigned long long)r.lost,
                    (unsigned long long)r.mapped_in_use, (unsigned long long)r.written_after_release,
                    (unsigned long long)r.released_mapped,
                    (unsigned long long)rm[0], (unsigned long long)rm[1],
                    (unsigned long long)rm[5], (unsigned long long)rm[2], (unsigned long long)rm[3],
                    (unsigned long long)rm[4], (unsigned long long)rm[6], (unsigned long long)rm[7],
                    rm[8] ? "mapped" : "fallback");
    }
    return 0;
}
