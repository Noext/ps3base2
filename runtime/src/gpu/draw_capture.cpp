/* Real per-draw capture and replay for the perf-draws benchmark.
 *
 * The format is internal to this binary: a capture and its replay are always
 * produced by the same build, so the DrawInputs layout is written verbatim.
 * Records: TEX (decoded texture, deduplicated), UBO (uniform block,
 * deduplicated), SPV (shader words, deduplicated), DRAW, FRAM (frame end),
 * END. All integers are host-endian.
 */
#include "gpu/draw_capture.h"
#include "gpu/wgpu_backend.h"
#include "runtime/log.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace gpu {
namespace wgpu {
namespace {

constexpr uint32_t kMagic = 0x31434450u;  /* "PDC1" */
constexpr uint32_t kVersion = 1;

uint64_t fnv(const void* p, size_t n, uint64_t h = 14695981039346656037ull) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; }
    return h;
}

template <class T>
void put(std::vector<uint8_t>& v, const T& x) {
    const size_t n = v.size();
    v.resize(n + sizeof(T));
    std::memcpy(v.data() + n, &x, sizeof(T));
}
void putb(std::vector<uint8_t>& v, const void* p, size_t n) {
    if (!n) return;
    const size_t o = v.size();
    v.resize(o + n);
    std::memcpy(v.data() + o, p, n);
}

struct Reader {
    const uint8_t* p;
    const uint8_t* end;
    bool ok = true;
    template <class T>
    bool get(T& out) {
        if (!ok || size_t(end - p) < sizeof(T)) { ok = false; return false; }
        std::memcpy(&out, p, sizeof(T));
        p += sizeof(T);
        return true;
    }
    const void* getb(size_t n) {
        if (!ok || size_t(end - p) < n) { ok = false; return nullptr; }
        const void* q = p;
        p += n;
        return q;
    }
};

/* ------------------------------------------------------------------ capture */

struct Capture {
    bool init = false;
    bool active = false;
    FILE* f = nullptr;
    std::string path;
    uint32_t min_draws = 1500;
    uint32_t max_frames = 3;
    uint32_t frames = 0;
    uint32_t cur_frame = 0xFFFFFFFFu;
    uint32_t cur_draws = 0;
    std::vector<uint8_t> buf;
    std::unordered_map<uint64_t, uint32_t> tex_ids, ubo_ids, spv_ids;
    uint32_t next_tex = 1, next_ubo = 1, next_spv = 1;
};

Capture g_cap;

void cap_init() {
    if (g_cap.init) return;
    g_cap.init = true;
    const char* p = std::getenv("PS3BASE_DRAW_CAPTURE");
    if (!p || !*p) return;
    g_cap.path = p;
    if (const char* m = std::getenv("PS3BASE_DRAW_CAPTURE_MIN_DRAWS"))
        g_cap.min_draws = uint32_t(std::strtoul(m, nullptr, 10));
    if (const char* k = std::getenv("PS3BASE_DRAW_CAPTURE_FRAMES"))
        g_cap.max_frames = uint32_t(std::strtoul(k, nullptr, 10));
    if (!g_cap.max_frames) g_cap.max_frames = 1;
    g_cap.f = std::fopen(g_cap.path.c_str(), "wb");
    if (!g_cap.f) { LOG_WARN("capture", "cannot open %s", g_cap.path.c_str()); return; }
    const uint32_t hdr[4] = {kMagic, kVersion, g_cap.min_draws, g_cap.max_frames};
    std::fwrite(hdr, sizeof hdr, 1, g_cap.f);
    g_cap.active = true;
    LOG_INFO("capture", "on: %s (min_draws %u, frames %u)", g_cap.path.c_str(), g_cap.min_draws, g_cap.max_frames);
}

void cap_flush_frame() {
    if (!g_cap.f || !g_cap.active) return;
    if (g_cap.cur_draws >= g_cap.min_draws && g_cap.frames < g_cap.max_frames) {
        const char tag[4] = {'F', 'R', 'A', 'M'};
        const uint32_t meta[2] = {g_cap.cur_frame, g_cap.cur_draws};
        std::fwrite(tag, 1, 4, g_cap.f);
        std::fwrite(meta, sizeof meta, 1, g_cap.f);
        std::fwrite(g_cap.buf.data(), 1, g_cap.buf.size(), g_cap.f);
        std::fflush(g_cap.f);
        g_cap.frames++;
        LOG_INFO("capture", "kept frame %u: %u draws, %zu bytes (frame %u/%u)",
                 g_cap.cur_frame, g_cap.cur_draws, g_cap.buf.size(), g_cap.frames, g_cap.max_frames);
        if (g_cap.frames >= g_cap.max_frames) {
            const char end[4] = {'E', 'N', 'D', ' '};
            std::fwrite(end, 1, 4, g_cap.f);
            std::fclose(g_cap.f);
            g_cap.f = nullptr;
            g_cap.active = false;
            LOG_INFO("capture", "done: %s", g_cap.path.c_str());
        }
    }
    g_cap.buf.clear();
    g_cap.cur_draws = 0;
}

void cap_texture(const DrawInputs::Texture& t, uint32_t& id) {
    uint64_t key = t.content_hash;
    if (!key && t.pixels && t.bytes) key = fnv(t.pixels, size_t(t.bytes));
    if (!key) key = (uint64_t(t.width) << 32) ^ (uint64_t(t.height) << 16) ^ uint64_t(t.vk_format);
    auto it = g_cap.tex_ids.find(key);
    if (it != g_cap.tex_ids.end()) { id = it->second; return; }
    id = g_cap.next_tex++;
    g_cap.tex_ids.emplace(key, id);
    const char tag[4] = {'T', 'E', 'X', '0'};
    std::fwrite(tag, 1, 4, g_cap.f);
    std::fwrite(&id, sizeof id, 1, g_cap.f);
    std::fwrite(&t.width, sizeof t.width, 1, g_cap.f);
    std::fwrite(&t.height, sizeof t.height, 1, g_cap.f);
    std::fwrite(&t.vk_format, sizeof t.vk_format, 1, g_cap.f);
    std::fwrite(&t.bytes_per_texel, sizeof t.bytes_per_texel, 1, g_cap.f);
    std::fwrite(&t.bytes, sizeof t.bytes, 1, g_cap.f);
    std::fwrite(&t.content_hash, sizeof t.content_hash, 1, g_cap.f);
    std::fwrite(&t.mip_count, sizeof t.mip_count, 1, g_cap.f);
    for (int i = 0; i < 16; ++i) {
        std::fwrite(&t.mips[i].level, sizeof t.mips[i].level, 1, g_cap.f);
        std::fwrite(&t.mips[i].offset, sizeof t.mips[i].offset, 1, g_cap.f);
        std::fwrite(&t.mips[i].width, sizeof t.mips[i].width, 1, g_cap.f);
        std::fwrite(&t.mips[i].height, sizeof t.mips[i].height, 1, g_cap.f);
    }
    std::fwrite(&t.sampler.address, sizeof t.sampler.address, 1, g_cap.f);
    std::fwrite(&t.sampler.control0, sizeof t.sampler.control0, 1, g_cap.f);
    std::fwrite(&t.sampler.filter, sizeof t.sampler.filter, 1, g_cap.f);
    std::fwrite(&t.sampler.levels, sizeof t.sampler.levels, 1, g_cap.f);
    const uint8_t shadow = t.sampler.shadow ? 1 : 0;
    std::fwrite(&shadow, 1, 1, g_cap.f);
    for (int i = 0; i < 4; ++i) std::fwrite(&t.mapping[i], sizeof t.mapping[i], 1, g_cap.f);
    const uint32_t stored = (t.pixels && t.bytes) ? uint32_t(t.bytes) : 0u;
    std::fwrite(&stored, sizeof stored, 1, g_cap.f);
    if (stored) std::fwrite(t.pixels, 1, stored, g_cap.f);
}

uint32_t cap_ubo(const void* p, uint32_t size) {
    if (!p || !size) return 0;
    const uint64_t key = fnv(p, size);
    auto it = g_cap.ubo_ids.find(key);
    if (it != g_cap.ubo_ids.end()) return it->second;
    const uint32_t id = g_cap.next_ubo++;
    g_cap.ubo_ids.emplace(key, id);
    const char tag[4] = {'U', 'B', 'O', '0'};
    std::fwrite(tag, 1, 4, g_cap.f);
    std::fwrite(&id, sizeof id, 1, g_cap.f);
    std::fwrite(&size, sizeof size, 1, g_cap.f);
    std::fwrite(p, 1, size, g_cap.f);
    return id;
}

uint32_t cap_spv(const uint32_t* words, size_t n, uint64_t hash) {
    if (!words || !n) return 0;
    const uint64_t key = fnv(words, n * 4, hash);
    auto it = g_cap.spv_ids.find(key);
    if (it != g_cap.spv_ids.end()) return it->second;
    const uint32_t id = g_cap.next_spv++;
    g_cap.spv_ids.emplace(key, id);
    const char tag[4] = {'S', 'P', 'V', '0'};
    const uint32_t n32 = uint32_t(n);
    std::fwrite(tag, 1, 4, g_cap.f);
    std::fwrite(&id, sizeof id, 1, g_cap.f);
    std::fwrite(&hash, sizeof hash, 1, g_cap.f);
    std::fwrite(&n32, sizeof n32, 1, g_cap.f);
    std::fwrite(words, 4, n, g_cap.f);
    return id;
}

/* ------------------------------------------------------------------- replay */

struct RD {
    DrawInputs in{};
    std::vector<std::vector<uint8_t>> vert;  /* [16], empty when unused */
    std::vector<uint32_t> idx;
    int ubo_id[4] = {0, 0, 0, 0};
    int tex_id[16] = {0};
    int vs_id = 0, fs_id = 0;
};

struct TexBlob {
    DrawInputs::Texture t{};
    std::vector<uint8_t> pixels;
};

struct Replay {
    std::vector<std::vector<RD>> frames;
    std::unordered_map<uint32_t, TexBlob> tex;
    std::unordered_map<uint32_t, std::vector<uint8_t>> ubo;
    std::unordered_map<uint32_t, std::vector<uint32_t>> spv;
};

double us_since(std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
    return std::chrono::duration<double, std::micro>(b - a).count();
}

bool env_on(const char* name) {
    const char* v = std::getenv(name);
    return v && *v && std::strcmp(v, "0") != 0;
}
/* Fichier PPM P6 ecrit par capture_ppm : en-tete saute, FNV-1a des octets
 * pixels (RGB). Binaire illisible/tronque = 0 (dump deja signale en echec). */
uint64_t ppm_fnv(const char* path, size_t& bytes) {
    bytes = 0;
    FILE* f = std::fopen(path, "rb");
    if (!f) return 0;
    char magic[3] = {};
    unsigned w = 0, h = 0, maxv = 0;
    if (std::fscanf(f, "%2s %u %u %u", magic, &w, &h, &maxv) != 4 || std::strcmp(magic, "P6") != 0 || maxv != 255) {
        std::fclose(f);
        return 0;
    }
    std::fgetc(f);
    uint64_t hh = 14695981039346656037ull;
    uint8_t buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
        bytes += n;
        hh = fnv(buf, n, hh);
    }
    std::fclose(f);
    return hh;
}

}  // namespace

bool capture_active() {
    cap_init();
    return g_cap.active;
}

void capture_draw(const DrawInputs& in, uint32_t frame) {
    if (!g_cap.active) return;
    if (frame != g_cap.cur_frame) {
        if (g_cap.cur_frame != 0xFFFFFFFFu) cap_flush_frame();
        g_cap.cur_frame = frame;
        if (!g_cap.active) return;
    }
    /* Tables first: a texture/uniform/shader record must appear before the DRAW
     * that references it, and the dedup ids are decided here. These records go
     * straight to the file so that dropping a light frame never leaves a
     * dangling id behind. */
    uint32_t tex_ids[16] = {};
    uint32_t ubo_ids[4] = {};
    uint32_t vs_id = 0, fs_id = 0;
    for (int u = 0; u < 16; ++u) if (in.texture[u].pixels) cap_texture(in.texture[u], tex_ids[u]);
    for (int i = 0; i < 4; ++i) if (in.uniform[i] && in.uniform_size[i]) ubo_ids[i] = cap_ubo(in.uniform[i], in.uniform_size[i]);
    vs_id = cap_spv(in.vs_spirv, in.vs_words, in.vp_hash);
    fs_id = cap_spv(in.fs_spirv, in.fs_words, in.fp_hash);

    const char tag[4] = {'D', 'R', 'A', 'W'};
    putb(g_cap.buf, tag, 4);
    put(g_cap.buf, frame);
    put(g_cap.buf, in);
    uint32_t nv = 0;
    for (int i = 0; i < 16; ++i) if (in.vertex[i]) ++nv;
    put(g_cap.buf, nv);
    for (int i = 0; i < 16; ++i) {
        if (!in.vertex[i]) continue;
        put(g_cap.buf, uint32_t(i));
        put(g_cap.buf, in.vertex_count);
        putb(g_cap.buf, in.vertex[i], size_t(in.vertex_count) * 16);
    }
    const uint32_t has_idx = in.indices ? 1u : 0u;
    put(g_cap.buf, has_idx);
    if (has_idx) {
        put(g_cap.buf, in.index_count);
        putb(g_cap.buf, in.indices, size_t(in.index_count) * 4);
    }
    uint32_t nubo = 0;
    for (int i = 0; i < 4; ++i) if (ubo_ids[i]) ++nubo;
    put(g_cap.buf, nubo);
    for (int i = 0; i < 4; ++i) {
        if (!ubo_ids[i]) continue;
        put(g_cap.buf, uint32_t(i));
        put(g_cap.buf, in.uniform_size[i]);
        put(g_cap.buf, ubo_ids[i]);
    }
    uint32_t ntex = 0;
    for (int u = 0; u < 16; ++u) if (tex_ids[u]) ++ntex;
    put(g_cap.buf, ntex);
    for (int u = 0; u < 16; ++u) {
        if (!tex_ids[u]) continue;
        put(g_cap.buf, uint32_t(u));
        put(g_cap.buf, tex_ids[u]);
    }
    put(g_cap.buf, vs_id);
    put(g_cap.buf, fs_id);
    ++g_cap.cur_draws;
}

int replay_capture(const char* path) {
    FILE* f = std::fopen(path, "rb");
    if (!f) { std::fprintf(stderr, "replay: cannot open %s\n", path); return 1; }
    std::fseek(f, 0, SEEK_END);
    const long sz = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> data(size_t(sz > 0 ? sz : 0));
    if (!data.empty() && std::fread(data.data(), 1, data.size(), f) != data.size()) {
        std::fclose(f);
        std::fprintf(stderr, "replay: short read on %s\n", path);
        return 1;
    }
    std::fclose(f);

    Reader r{data.data(), data.data() + data.size()};
    uint32_t hdr[4] = {};
    for (int i = 0; i < 4; ++i) r.get(hdr[i]);
    if (!r.ok || hdr[0] != kMagic) { std::fprintf(stderr, "replay: bad header\n"); return 1; }

    Replay rep;
    std::vector<RD> frame;
    size_t bytes_tex = 0, bytes_vert = 0;
    while (r.ok && r.p < r.end) {
        char tag[4];
        if (!r.getb(4)) break;
        std::memcpy(tag, r.p - 4, 4);
        if (!std::memcmp(tag, "TEX0", 4)) {
            uint32_t id; uint32_t w, h; int32_t vk; uint32_t bpt; uint64_t bytes, ch; uint32_t nm;
            if (!r.get(id) || !r.get(w) || !r.get(h) || !r.get(vk) || !r.get(bpt) || !r.get(bytes) || !r.get(ch) || !r.get(nm)) break;
            TexBlob tb;
            tb.t.width = w; tb.t.height = h; tb.t.vk_format = vk; tb.t.bytes_per_texel = bpt;
            tb.t.bytes = bytes; tb.t.content_hash = ch; tb.t.mip_count = std::min(nm, 16u);
            for (int i = 0; i < 16; ++i) {
                r.get(tb.t.mips[i].level); r.get(tb.t.mips[i].offset);
                r.get(tb.t.mips[i].width); r.get(tb.t.mips[i].height);
            }
            uint32_t sa, sc, sf, sl; uint8_t sh;
            r.get(sa); r.get(sc); r.get(sf); r.get(sl); r.get(sh);
            tb.t.sampler.address = sa; tb.t.sampler.control0 = sc; tb.t.sampler.filter = sf;
            tb.t.sampler.levels = sl; tb.t.sampler.shadow = sh != 0;
            for (int i = 0; i < 4; ++i) r.get(tb.t.mapping[i]);
            uint32_t stored = 0;
            r.get(stored);
            if (stored) {
                const void* px = r.getb(stored);
                if (!px) break;
                tb.pixels.assign(static_cast<const uint8_t*>(px), static_cast<const uint8_t*>(px) + stored);
                bytes_tex += stored;
            }
            tb.t.pixels = tb.pixels.data();
            rep.tex.emplace(id, std::move(tb));
        } else if (!std::memcmp(tag, "UBO0", 4)) {
            uint32_t id, size;
            if (!r.get(id) || !r.get(size)) break;
            const void* p = r.getb(size);
            if (!p) break;
            rep.ubo.emplace(id, std::vector<uint8_t>(static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + size));
        } else if (!std::memcmp(tag, "SPV0", 4)) {
            uint32_t id, n; uint64_t hash;
            if (!r.get(id) || !r.get(hash) || !r.get(n)) break;
            const void* p = r.getb(size_t(n) * 4);
            if (!p) break;
            rep.spv.emplace(id, std::vector<uint32_t>(static_cast<const uint32_t*>(p), static_cast<const uint32_t*>(p) + n));
        } else if (!std::memcmp(tag, "DRAW", 4)) {
            RD rd;
            uint32_t frame_no = 0;
            if (!r.get(frame_no) || !r.get(rd.in)) break;
            uint32_t nv = 0;
            if (!r.get(nv)) break;
            rd.vert.resize(16);
            for (uint32_t k = 0; k < nv; ++k) {
                uint32_t slot = 0, count = 0;
                if (!r.get(slot) || !r.get(count)) { r.ok = false; break; }
                const void* p = r.getb(size_t(count) * 16);
                if (!p) { r.ok = false; break; }
                rd.vert[slot].assign(static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + size_t(count) * 16);
                bytes_vert += size_t(count) * 16;
            }
            uint32_t has_idx = 0;
            if (!r.get(has_idx)) break;
            if (has_idx) {
                uint32_t n = 0;
                if (!r.get(n)) break;
                const void* p = r.getb(size_t(n) * 4);
                if (!p) break;
                rd.idx.assign(static_cast<const uint32_t*>(p), static_cast<const uint32_t*>(p) + n);
                bytes_vert += size_t(n) * 4;
            }
            uint32_t nubo = 0;
            if (!r.get(nubo)) break;
            for (uint32_t k = 0; k < nubo; ++k) {
                uint32_t i = 0, size = 0, id = 0;
                if (!r.get(i) || !r.get(size) || !r.get(id)) { r.ok = false; break; }
                if (i < 4) rd.ubo_id[i] = int(id);
            }
            uint32_t ntex = 0;
            if (!r.get(ntex)) break;
            for (uint32_t k = 0; k < ntex; ++k) {
                uint32_t u = 0, id = 0;
                if (!r.get(u) || !r.get(id)) { r.ok = false; break; }
                if (u < 16) rd.tex_id[u] = int(id);
            }
            uint32_t vs = 0, fs = 0;
            if (!r.get(vs) || !r.get(fs)) break;
            rd.vs_id = int(vs); rd.fs_id = int(fs);
            frame.push_back(std::move(rd));
        } else if (!std::memcmp(tag, "FRAM", 4)) {
            uint32_t fr = 0, n = 0;
            if (!r.get(fr) || !r.get(n)) break;
            rep.frames.push_back(std::move(frame));
            frame.clear();
        } else if (!std::memcmp(tag, "END ", 4)) {
            break;
        } else {
            std::fprintf(stderr, "replay: unknown record %.4s at %zu\n", tag, size_t(r.p - data.data()));
            break;
        }
    }
    if (!r.ok) { std::fprintf(stderr, "replay: truncated capture\n"); return 1; }
    if (!frame.empty()) rep.frames.push_back(std::move(frame));

    size_t draws = 0, max_frame = 0;
    for (auto& fr : rep.frames) { draws += fr.size(); max_frame = std::max(max_frame, fr.size()); }
    if (!draws) { std::fprintf(stderr, "replay: no draws\n"); return 1; }

    /* Fix the pointers now that every vector has its final size. */
    for (auto& fr : rep.frames) {
        for (auto& d : fr) {
            for (int i = 0; i < 16; ++i)
                d.in.vertex[i] = d.vert[i].empty() ? nullptr : reinterpret_cast<const float*>(d.vert[i].data());
            d.in.indices = d.idx.empty() ? nullptr : d.idx.data();
            for (int i = 0; i < 4; ++i) {
                auto it = rep.ubo.find(uint32_t(d.ubo_id[i]));
                d.in.uniform[i] = (d.ubo_id[i] && it != rep.ubo.end()) ? it->second.data() : nullptr;
            }
            for (int u = 0; u < 16; ++u) {
                auto it = rep.tex.find(uint32_t(d.tex_id[u]));
                if (d.tex_id[u] && it != rep.tex.end()) d.in.texture[u] = it->second.t;
            }
            auto vit = rep.spv.find(uint32_t(d.vs_id));
            auto fit = rep.spv.find(uint32_t(d.fs_id));
            d.in.vs_spirv = (d.vs_id && vit != rep.spv.end()) ? vit->second.data() : nullptr;
            d.in.vs_words = (d.vs_id && vit != rep.spv.end()) ? vit->second.size() : 0;
            d.in.fs_spirv = (d.fs_id && fit != rep.spv.end()) ? fit->second.data() : nullptr;
            d.in.fs_words = (d.fs_id && fit != rep.spv.end()) ? fit->second.size() : 0;
        }
    }

    std::printf("replay: %zu frames, %zu draws (max %zu/frame), textures %zu, ubos %zu, spv %zu, %.1f MiB tex, %.1f MiB vert\n",
                rep.frames.size(), draws, max_frame, rep.tex.size(), rep.ubo.size(), rep.spv.size(),
                double(bytes_tex) / 1048576.0, double(bytes_vert) / 1048576.0);

    if (!gpu::wgpu::init(1280, 720)) {
        std::fprintf(stderr, "replay: wgpu init failed (PS3BASE_WGPU=1 and a working adapter are required)\n");
        return 1;
    }

    /* Warm-up: one pass over the frames so pipelines, bind groups and textures
     * exist before the measured repetitions (the game also runs warm). */
    for (auto& fr : rep.frames) {
        for (auto& d : fr) gpu::wgpu::draw(d.in);
        gpu::wgpu::present_frame();
    }

    uint32_t reps = 5;
    if (const char* s = std::getenv("PS3BASE_DRAW_REPLAY_REPS")) {
        const unsigned long v = std::strtoul(s, nullptr, 10);
        if (v) reps = uint32_t(v);
    }
    /* Preuve pixel (perf/replay-pixelproof): PS3BASE_DRAW_REPLAY_PPM=<path>
     * dump PPM apres la 1re repetition mesuree ; _EACH=1 dump a chaque rep
     * (<path>_rep<N>.ppm). PS3BASE_DRAW_REPLAY_FNV=1 calcule le FNV-1a sur le
     * readback meme sans PPM. Hors temps mesure (apres la ligne CSV),
     * capture_ppm relit la cible couleur finale via son readback synchrone. */
    const char* ppm_path = std::getenv("PS3BASE_DRAW_REPLAY_PPM");
    const bool ppm_each = env_on("PS3BASE_DRAW_REPLAY_PPM_EACH");
    const bool fnv_on = env_on("PS3BASE_DRAW_REPLAY_FNV");
    bool proof_failed = false;
    const char* csv_path = std::getenv("PS3BASE_DRAW_REPLAY_CSV");
    if (!csv_path || !*csv_path) csv_path = "draw_replay.csv";
    FILE* csv = std::fopen(csv_path, "wb");
    if (csv)
        std::fprintf(csv, "rep,frames,draws,draw_us_total,us_per_draw_p50,us_per_draw_p95,"
                          "stage_draw_us,stage_pre_us,stage_bind_us,stage_uniform_us,stage_units_us,"
                          "stage_upload_us,stage_key_us,stage_set_us,stage_present_us,"
                          "stage_bgcreate_us,bg_entries_per_draw,layouts_created,layout_entries_created\n");

    for (uint32_t rep_i = 0; rep_i < reps; ++rep_i) {
        uint64_t c0[15], c1[15];
        replay_counters(c0);
        std::vector<uint32_t> per_draw;
        per_draw.reserve(draws);
        const auto t_begin = std::chrono::steady_clock::now();
        for (auto& fr : rep.frames) {
            for (auto& d : fr) {
                const auto a = std::chrono::steady_clock::now();
                gpu::wgpu::draw(d.in);
                const auto b = std::chrono::steady_clock::now();
                per_draw.push_back(uint32_t(us_since(a, b) * 1000.0));
            }
            gpu::wgpu::present_frame();
        }
        const auto t_end = std::chrono::steady_clock::now();
        replay_counters(c1);
        const double wall_us = us_since(t_begin, t_end);
        std::sort(per_draw.begin(), per_draw.end());
        const double p50 = per_draw.empty() ? 0.0 : per_draw[per_draw.size() / 2] / 1000.0;
        const double p95 = per_draw.empty() ? 0.0 : per_draw[size_t(per_draw.size() * 95 / 100)] / 1000.0;
        auto d = [&](int i) { return double(c1[i] - c0[i]) / double(draws); };
        const double bg_entries_pd = (c1[12] > c0[12]) ? double(c1[11] - c0[11]) / double(c1[12] - c0[12]) : 0.0;
        const uint64_t layouts_delta = c1[13] - c0[13];
        const uint64_t layout_entries_delta = c1[14] - c0[14];
        std::printf("replay rep %u: wall %.1f us/frame, %.2f us/draw p50 %.2f p95 %.2f | stages us/draw: draw %.2f pre %.2f bind %.2f uniform %.2f units %.2f upload %.2f key %.2f set %.2f present %.2f | bindlayout: bgcreate %.2f bgentries/draw %.2f layouts +%llu (entries +%llu)\n",
                    rep_i, wall_us / double(rep.frames.size()), wall_us / double(draws), p50, p95,
                    d(0), d(1), d(2), d(3), d(4), d(5), d(6), d(7), d(8),
                    d(10), bg_entries_pd,
                    (unsigned long long)layouts_delta, (unsigned long long)layout_entries_delta);
        if (csv)
            std::fprintf(csv, "%u,%zu,%zu,%.1f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%llu,%llu\n",
                         rep_i, rep.frames.size(), draws, wall_us, p50, p95,
                         d(0), d(1), d(2), d(3), d(4), d(5), d(6), d(7), d(8), d(10), bg_entries_pd,
                         (unsigned long long)layouts_delta, (unsigned long long)layout_entries_delta);
        if ((ppm_path && *ppm_path && (ppm_each || rep_i == 0)) || fnv_on) {
            std::string out_path = (ppm_path && *ppm_path) ? ppm_path : "replay_proof.ppm";
            if (ppm_each && ppm_path && *ppm_path) {
                std::string base = out_path;
                if (base.size() > 4 && base.compare(base.size() - 4, 4, ".ppm") == 0) base.erase(base.size() - 4);
                char suffix[32];
                std::snprintf(suffix, sizeof suffix, "_rep%u.ppm", rep_i);
                out_path = base + suffix;
            }
            const bool ok = gpu::wgpu::capture_ppm(out_path, 1280, 720);
            size_t nbytes = 0;
            const uint64_t hh = ok ? ppm_fnv(out_path.c_str(), nbytes) : 0;
            std::printf("replay pixel proof: frame=%u/%zu fnv=%016llx bytes=%zu ppm=%s\n",
                        rep_i, rep.frames.size(), (unsigned long long)hh, nbytes, out_path.c_str());
            if (!ok) proof_failed = true;
            if (!ppm_path || !*ppm_path) std::remove(out_path.c_str());
        }
    }
    if (csv) std::fclose(csv);
    return proof_failed ? 2 : 0;
}

}  // namespace wgpu
}  // namespace gpu
