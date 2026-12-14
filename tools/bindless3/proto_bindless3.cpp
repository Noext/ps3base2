/* BINDLESS3 prototype, off-console.
 *
 * Models the two binding schemes of the wgpu mirror against the deterministic
 * WebGPU mock (mock_webgpu.cpp, the recorder used by the BINDLESS2
 * measurement), same 4 frames x 900 draws / 4 units / 150 texture sets / 600
 * textures as replay_tex:
 *
 *   baseline  : one bind group per draw, four uniform buffers with DYNAMIC
 *               offsets (the step-1 SSBO path), SetBindGroup per draw.
 *   bindless3 : ONE bind group per pass. Binding 0 is the draw-record SSBO,
 *               binding 1 the constants arena (no dynamic offset), 16..19 and
 *               32..35 are per-unit texture arrays, 48.. / 64.. sampler
 *               arrays. Per draw only the 80-byte record is written and the
 *               identifier travels as DrawIndexed(firstInstance = record id).
 *
 * The mock records every API call but cannot run a shader (its readback is a
 * constant black image). The equivalence check is therefore the FLUX: for each
 * draw both legs emit the exact bytes a shader would read (4 uniform blocks,
 * texture content + sampler state for each unit, index/vertex bytes, draw
 * parameters without firstInstance). The two streams must hash identically.
 *
 * Build:
 *   g++ -O1 -std=c++17 -I <wgpu-native>/include \
 *       proto_bindless3.cpp mock_webgpu.cpp -o proto_bindless3
 * Run:
 *   ./proto_bindless3 4 900
 */
#include <webgpu/webgpu.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "mock_webgpu.h"

namespace {

struct Sha256 {
    uint32_t h[8];
    uint64_t len = 0;
    uint8_t buf[64];
    size_t fill = 0;
    Sha256() {
        static const uint32_t iv[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                       0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
        std::memcpy(h, iv, sizeof h);
    }
    static uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    void block(const uint8_t* p) {
        static const uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t w[64];
        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t(p[i * 4]) << 24) | (uint32_t(p[i * 4 + 1]) << 16) |
                   (uint32_t(p[i * 4 + 2]) << 8) | uint32_t(p[i * 4 + 3]);
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = ror(e, 6) ^ ror(e, 11) ^ ror(e, 25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = hh + S1 + ch + k[i] + w[i];
            uint32_t S0 = ror(a, 2) ^ ror(a, 13) ^ ror(a, 22);
            uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + mj;
            hh = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    void put(const void* p, size_t n) {
        const uint8_t* q = static_cast<const uint8_t*>(p);
        len += n;
        while (n) {
            size_t take = 64 - fill;
            if (take > n) take = n;
            std::memcpy(buf + fill, q, take);
            fill += take; q += take; n -= take;
            if (fill == 64) { block(buf); fill = 0; }
        }
    }
    std::string hex() {
        uint64_t bits = len * 8;
        uint8_t pad = 0x80, z = 0;
        put(&pad, 1);
        while (fill != 56) put(&z, 1);
        uint8_t l[8];
        for (int i = 0; i < 8; i++) l[i] = uint8_t(bits >> (56 - i * 8));
        put(l, 8);
        char out[65];
        for (int i = 0; i < 8; i++) std::snprintf(out + i * 8, 9, "%08x", h[i]);
        return std::string(out, 64);
    }
};
std::string sha256(const void* p, size_t n) { Sha256 s; s.put(p, n); return s.hex(); }

struct Texture {
    std::vector<uint8_t> px;
    uint32_t w = 4, h = 4;
};
struct Sampler {
    uint32_t address = 0, control0 = 1u << 20, filter = 0, levels = 1;
    bool shadow = false;
};
struct Entry {
    uint32_t tex = 0;
    Sampler smp;
};

#pragma pack(push, 1)
struct Rec {
    uint32_t uoff[4];
    uint32_t t[2][4];
    uint32_t s[2][4];
};
#pragma pack(pop)
static_assert(sizeof(Rec) == 80, "record must stay 80 bytes");

constexpr int NTEX = 600;
constexpr uint32_t UBLOCK = 2040 * 4;
constexpr int NUNIT = 4;
constexpr int NSETS = 300;
constexpr int PASSES = 3;

std::vector<Texture> make_textures() {
    std::vector<Texture> t(NTEX);
    for (int i = 0; i < NTEX; i++) {
        t[i].px.assign(64, 0);
        for (int p = 0; p < 16; p++) {
            t[i].px[p * 4 + 0] = uint8_t(i * 7 + p * 13);
            t[i].px[p * 4 + 1] = uint8_t(i * 3 + p * 29);
            t[i].px[p * 4 + 2] = uint8_t(i + p * 5);
            t[i].px[p * 4 + 3] = 255;
        }
    }
    return t;
}

void fill_uniforms(int f, int d, float uni[4][UBLOCK / 4]) {
    for (int b = 0; b < 4; b++) {
        for (uint32_t i = 0; i < UBLOCK / 4; i++) uni[b][i] = 0.0f;
        uni[b][0] = (b == 0) ? float(f) : float(f * 1000 + d);
        uni[b][1] = float(b);
    }
}

Entry entry_for(int d, int u) {
    Entry e;
    const int set_id = (d / 3) % NSETS;
    e.tex = uint32_t((set_id * 4 + u) % NTEX);
    e.smp.address = (u == 0) ? 1u : 0u;
    e.smp.filter = (u == 0) ? 0u : 0x01000000u;
    return e;
}

std::string entry_key(int stage, int u, const Entry& e) {
    char k[112];
    std::snprintf(k, sizeof k, "%d/%d/%u/%u/%u/%u/%u/%d", stage, u, e.tex, e.smp.address,
                  e.smp.control0, e.smp.filter, e.smp.levels, int(e.smp.shadow));
    return std::string(k);
}

struct Footprint {
    std::string data;
    void u(const void* p, size_t n) {
        data += "U";
        data.append(reinterpret_cast<const char*>(&n), sizeof n);
        data += sha256(p, n);
    }
    void t(const Entry& e, const std::vector<Texture>& tex) {
        const Texture& t = tex[e.tex];
        data += "T";
        data.append(reinterpret_cast<const char*>(&t.w), sizeof t.w);
        data.append(reinterpret_cast<const char*>(&t.h), sizeof t.h);
        data += sha256(t.px.data(), t.px.size());
        data.append(reinterpret_cast<const char*>(&e.smp.address), sizeof e.smp.address);
        data.append(reinterpret_cast<const char*>(&e.smp.control0), sizeof e.smp.control0);
        data.append(reinterpret_cast<const char*>(&e.smp.filter), sizeof e.smp.filter);
        data.append(reinterpret_cast<const char*>(&e.smp.levels), sizeof e.smp.levels);
        data.push_back(e.smp.shadow ? 1 : 0);
    }
    void geom(const uint32_t* idx, size_t ni, const float* verts, size_t nv) {
        data += "I" + sha256(idx, ni * 4);
        data += "V" + sha256(verts, nv * 4);
        data += "D6,1,0,0";
    }
};

uint32_t align16(uint32_t v) { return (v + 15u) & ~15u; }

}  // namespace

int main(int argc, char** argv) {
    const int frames = argc > 1 ? std::atoi(argv[1]) : 4;
    const int ndraw = argc > 2 ? std::atoi(argv[2]) : 900;

    std::vector<Texture> tex = make_textures();

    float verts[16] = {-1, -1, 0, 1, 1, -1, 0, 1, 1, 1, 0, 1, -1, 1, 0, 1};
    uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    float uni[4][UBLOCK / 4];

    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
    bd.size = sizeof verts;
    WGPUBuffer vb = wgpuDeviceCreateBuffer(nullptr, &bd);
    wgpuQueueWriteBuffer(nullptr, vb, 0, verts, sizeof verts);
    bd.size = sizeof idx;
    WGPUBuffer ib = wgpuDeviceCreateBuffer(nullptr, &bd);
    wgpuQueueWriteBuffer(nullptr, ib, 0, idx, sizeof idx);

    WGPUBufferDescriptor ring = WGPU_BUFFER_DESCRIPTOR_INIT;
    ring.size = 64u << 20;
    ring.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    WGPUBuffer bring = wgpuDeviceCreateBuffer(nullptr, &ring);
    WGPUBufferDescriptor cst = WGPU_BUFFER_DESCRIPTOR_INIT;
    cst.size = 64u << 20;
    cst.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
    WGPUBuffer cbuf = wgpuDeviceCreateBuffer(nullptr, &cst);
    WGPUBufferDescriptor rcd = WGPU_BUFFER_DESCRIPTOR_INIT;
    rcd.size = size_t(ndraw) * sizeof(Rec) + 4096;
    rcd.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
    WGPUBuffer rbuf = wgpuDeviceCreateBuffer(nullptr, &rcd);

    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.size = WGPUExtent3D{4, 4, 1};
    td.format = WGPUTextureFormat_RGBA8Unorm;
    td.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    WGPUTexture t = wgpuDeviceCreateTexture(nullptr, &td);
    WGPUTextureViewDescriptor tvd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    WGPUTextureView tv = wgpuTextureCreateView(t, &tvd);
    WGPUSamplerDescriptor smpd = WGPU_SAMPLER_DESCRIPTOR_INIT;
    WGPUSampler smp = wgpuDeviceCreateSampler(nullptr, &smpd);

    std::map<int, WGPUBindGroup> bg_cache;
    std::vector<Entry> tbl[2][NUNIT];
    std::map<std::string, uint32_t> slot_of[2][NUNIT];
    uint64_t table_gen = 0, bound_gen = ~0ull;

    for (int f = 0; f < frames; f++) {
        replay::reset_frame();
        uint32_t ring_cursor = 0, const_cursor = 0;
        uint64_t base_setbg = 0, bl_setbg = 0, base_bg = 0, bl_bg = 0;

        for (int p = 0; p < PASSES; p++) {
            const int first = p * (ndraw / PASSES);
            const int last = (p + 1 == PASSES) ? ndraw : (p + 1) * (ndraw / PASSES);
            WGPUCommandEncoderDescriptor ced = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
            WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(nullptr, &ced);

            const uint64_t s0 = replay::fr.setbg, b0 = replay::fr.bgcrea;
            {
                WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
                WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
                for (int d = first; d < last; d++) {
                    fill_uniforms(f, d, uni);
                    uint32_t off[4];
                    for (int b = 0; b < 4; b++) {
                        off[b] = ring_cursor;
                        wgpuQueueWriteBuffer(nullptr, bring, ring_cursor, uni[b], UBLOCK);
                        ring_cursor += align16(UBLOCK);
                    }
                    const int set_id = (d / 3) % NSETS;
                    WGPUBindGroup bg;
                    auto it = bg_cache.find(set_id);
                    if (it == bg_cache.end()) {
                        WGPUBindGroupEntry be[4 + 4 * NUNIT];
                        uint32_t n = 0;
                        for (int b = 0; b < 4; b++) {
                            be[n] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
                            be[n].binding = uint32_t(b);
                            be[n].buffer = bring;
                            be[n].offset = 0;
                            be[n].size = UBLOCK;
                            n++;
                        }
                        for (int u = 0; u < NUNIT; u++) {
                            be[n] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
                            be[n].binding = uint32_t(16 + u);
                            be[n].textureView = tv;
                            n++;
                            be[n] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
                            be[n].binding = uint32_t(16 + u + 64);
                            be[n].sampler = smp;
                            n++;
                            be[n] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
                            be[n].binding = uint32_t(32 + u);
                            be[n].textureView = tv;
                            n++;
                            be[n] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
                            be[n].binding = uint32_t(32 + u + 64);
                            be[n].sampler = smp;
                            n++;
                        }
                        WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
                        bgd.entryCount = n;
                        bgd.entries = be;
                        bg = wgpuDeviceCreateBindGroup(nullptr, &bgd);
                        bg_cache[set_id] = bg;
                    } else {
                        bg = it->second;
                    }
                    wgpuRenderPassEncoderSetBindGroup(rp, 0, bg, 4, off);
                    wgpuRenderPassEncoderSetVertexBuffer(rp, 0, vb, 0, sizeof verts);
                    wgpuRenderPassEncoderSetIndexBuffer(rp, ib, WGPUIndexFormat_Uint32, 0, sizeof idx);
                    wgpuRenderPassEncoderDrawIndexed(rp, 6, 1, 0, 0, 0);
                }
                wgpuRenderPassEncoderEnd(rp);
            }

            const uint64_t s1 = replay::fr.setbg, b1 = replay::fr.bgcrea;
            {
                WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
                WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rpd);
                WGPUBindGroup pass_bg = nullptr;
                bool pass_bound = false;
                for (int d = first; d < last; d++) {
                    fill_uniforms(f, d, uni);
                    Rec r{};
                    for (int b = 0; b < 4; b++) {
                        r.uoff[b] = const_cursor;
                        wgpuQueueWriteBuffer(nullptr, cbuf, const_cursor, uni[b], UBLOCK);
                        const_cursor += align16(UBLOCK);
                    }
                    for (int stage = 0; stage < 2; stage++)
                        for (int u = 0; u < NUNIT; u++) {
                            const Entry e = entry_for(d, u);
                            const std::string key = entry_key(stage, u, e);
                            auto sit = slot_of[stage][u].find(key);
                            if (sit == slot_of[stage][u].end()) {
                                const uint32_t slot = uint32_t(tbl[stage][u].size());
                                tbl[stage][u].push_back(e);
                                slot_of[stage][u][key] = slot;
                                table_gen++;
                            }
                            r.t[stage][u] = slot_of[stage][u][key];
                            r.s[stage][u] = r.t[stage][u];
                        }
                    wgpuQueueWriteBuffer(nullptr, rbuf, size_t(d) * sizeof(Rec), &r, sizeof r);

                    if (!pass_bound || bound_gen != table_gen) {
                        WGPUBindGroupEntry be[2 + 2 * 2 * NUNIT];
                        uint32_t n = 0;
                        be[n] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
                        be[n].binding = 0; be[n].buffer = rbuf; be[n].size = size_t(ndraw) * sizeof(Rec); n++;
                        be[n] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
                        be[n].binding = 1; be[n].buffer = cbuf; be[n].size = 64u << 20; n++;
                        for (int stage = 0; stage < 2; stage++)
                            for (int u = 0; u < NUNIT; u++) {
                                be[n] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
                                be[n].binding = uint32_t(16 + stage * 32 + u); be[n].textureView = tv; n++;
                                be[n] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT;
                                be[n].binding = uint32_t(48 + stage * 32 + u); be[n].sampler = smp; n++;
                            }
                        WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
                        bgd.entryCount = n; bgd.entries = be;
                        pass_bg = wgpuDeviceCreateBindGroup(nullptr, &bgd);
                        wgpuRenderPassEncoderSetBindGroup(rp, 0, pass_bg, 0, nullptr);
                        bound_gen = table_gen;
                        pass_bound = true;
                    }
                    wgpuRenderPassEncoderSetVertexBuffer(rp, 0, vb, 0, sizeof verts);
                    wgpuRenderPassEncoderSetIndexBuffer(rp, ib, WGPUIndexFormat_Uint32, 0, sizeof idx);
                    wgpuRenderPassEncoderDrawIndexed(rp, 6, 1, 0, 0, uint32_t(d));
                }
                wgpuRenderPassEncoderEnd(rp);
            }
            const uint64_t s2 = replay::fr.setbg, b2 = replay::fr.bgcrea;
            base_setbg += s1 - s0; bl_setbg += s2 - s1; base_bg += b1 - b0; bl_bg += b2 - b1;

            WGPUCommandBufferDescriptor cbd = WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
            WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, &cbd);
            wgpuQueueSubmit(nullptr, 1, &cb);
        }

        std::vector<uint8_t> arena(64u << 20), recs(size_t(ndraw) * sizeof(Rec));
        uint32_t c2 = 0;
        for (int p = 0; p < PASSES; p++) {
            const int first = p * (ndraw / PASSES);
            const int last = (p + 1 == PASSES) ? ndraw : (p + 1) * (ndraw / PASSES);
            for (int d = first; d < last; d++) {
                fill_uniforms(f, d, uni);
                Rec r{};
                for (int b = 0; b < 4; b++) {
                    r.uoff[b] = c2;
                    std::memcpy(arena.data() + c2, uni[b], UBLOCK);
                    c2 += align16(UBLOCK);
                }
                for (int stage = 0; stage < 2; stage++)
                    for (int u = 0; u < NUNIT; u++) {
                        const Entry e = entry_for(d, u);
                        r.t[stage][u] = slot_of[stage][u][entry_key(stage, u, e)];
                        r.s[stage][u] = r.t[stage][u];
                    }
                std::memcpy(recs.data() + size_t(d) * sizeof(Rec), &r, sizeof r);
            }
        }

        std::string base_stream, bindless_stream;
        for (int d = 0; d < ndraw; d++) {
            Footprint fb;
            fill_uniforms(f, d, uni);
            for (int b = 0; b < 4; b++) fb.u(uni[b], UBLOCK);
            for (int stage = 0; stage < 2; stage++)
                for (int u = 0; u < NUNIT; u++) fb.t(entry_for(d, u), tex);
            fb.geom(idx, 6, verts, 16);
            base_stream += fb.data;

            Rec r;
            std::memcpy(&r, recs.data() + size_t(d) * sizeof(Rec), sizeof r);
            Footprint fx;
            for (int b = 0; b < 4; b++) {
                if (r.uoff[b] + UBLOCK > arena.size()) {
                    std::fprintf(stderr, "record %d block %d out of arena\n", d, b);
                    return 3;
                }
                fx.u(arena.data() + r.uoff[b], UBLOCK);
            }
            for (int stage = 0; stage < 2; stage++)
                for (int u = 0; u < NUNIT; u++) {
                    const uint32_t slot = r.t[stage][u];
                    if (slot >= tbl[stage][u].size()) {
                        std::fprintf(stderr, "record %d slot %u/%d/%d out of table\n", d, slot, stage, u);
                        return 4;
                    }
                    const Entry& e = tbl[stage][u][slot];
                    const int want = entry_for(d, u).tex;
                    if (e.tex != uint32_t(want)) {
                        std::fprintf(stderr, "record %d resolves tex%u instead of tex%d\n", d, e.tex, want);
                        return 5;
                    }
                    fx.t(e, tex);
                }
            fx.geom(idx, 6, verts, 16);
            bindless_stream += fx.data;
        }

        std::printf("leg setbg baseline=%llu bindless=%llu | bgcrea baseline=%llu bindless=%llu", (unsigned long long)base_setbg, (unsigned long long)bl_setbg, (unsigned long long)base_bg, (unsigned long long)bl_bg); std::fputc(10, stdout);
        const replay::FrameRec& r = replay::fr;
        std::printf("frame %d setbg=%llu bgcrea=%llu draws=%llu setvb=%llu setib=%llu passes=%llu "
                    "base_sha=%s bindless_sha=%s %s\n",
                    f, (unsigned long long)r.setbg, (unsigned long long)r.bgcrea,
                    (unsigned long long)r.draws, (unsigned long long)r.setvb,
                    (unsigned long long)r.setib, (unsigned long long)r.pass_begins,
                    sha256(base_stream.data(), base_stream.size()).c_str(),
                    sha256(bindless_stream.data(), bindless_stream.size()).c_str(),
                    base_stream == bindless_stream ? "SAME" : "DIFF");
        if (base_stream != bindless_stream) return 6;
    }
    return 0;
}
