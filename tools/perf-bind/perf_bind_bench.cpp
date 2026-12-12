/* perf/bind micro-banc: cout par draw du bind group, avant/apres.
 *
 * Reproduit la forme de runtime/src/gpu/wgpu_backend.cpp:bind_for() a
 * l'identique:
 *  - layout unique: 4 UBO dynamiques (bindings 0..3) + 4 paires vertex
 *    texture/sampler (16..19, 80..83) + 16 paires fragment (32..47,
 *    96..111) = 44 entries, toujours toutes remplies;
 *  - cle = pointeurs de vues/samplers (+ le "ring" pour le cache);
 *  - hit = SetBindGroup seul (offsets dynamiques dyn[4]);
 *  - miss = CreateBindGroup + SetBindGroup.
 *
 * Variantes mesurees (N = 2224 draws, REP repetitions):
 *  A = create+set a chaque draw (cache desactive)
 *  B = cache string 352 octets + map rouge-noir + set a chaque hit (etat 04734e67)
 *  C = cache cle 64 bits + set a chaque hit (patch perf/bind)
 *  D = C + memo dernier set (cle + dyn): set saute si identique
 * L'allocation des entries (reserve 44) est incluse dans chaque variante.
 * Aucun poll par draw (comme en production depuis 0.8.86).
 *
 * Build (wgpu-native v29.0.1.1, backend Vulkan RADV):
 *   g++ -O2 -std=c++17 -I<wgpu-native>/include perf_bind_bench.cpp \
 *       -o perf_bind_bench -L<wgpu-native>/lib \
 *       -Wl,-rpath,<wgpu-native>/lib -lwgpu_native -lpthread -ldl
 * Run: DISPLAY=:0 ./perf_bind_bench
 *
 * Resultats (sandbox Harbor perf-bind, RADV NAVI23, 2026-12-12, deux runs):
 *   A create+set/draw   : best ~17-21 us/draw
 *   B string+map+set    : best 1.4-1.6 us/draw
 *   C cle64+map+set     : best 0.8-1.1 us/draw
 *   D C+memo dernier set: best 0.8-1.3 us/draw, 0 set saute (dyn change a
 *                         chaque draw, comme en production)
 * Le gain mesure de la cle 64 bits vaut ~0.6 us/draw sur Vulkan/RADV.
 * Sur le backend D3D12 Xbox, le cout dominant reste SetBindGroup
 * (0.52 ms/draw mesure en 0.8.15.0, commentaire en tete de g_bg_cache).
 */
#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

static double us_between(std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
    return std::chrono::duration<double, std::micro>(b - a).count();
}

struct AdapterResult { WGPUAdapter adapter = nullptr; bool done = false; };
struct DeviceResult { WGPUDevice device = nullptr; bool done = false; };
static void on_adapter(WGPURequestAdapterStatus s, WGPUAdapter a, WGPUStringView msg, void* u1, void*) {
    auto* r = static_cast<AdapterResult*>(u1);
    if (s == WGPURequestAdapterStatus_Success) r->adapter = a;
    else std::fprintf(stderr, "adapter: %.*s\n", int(msg.length), msg.data ? msg.data : "?");
    r->done = true;
}
static void on_device(WGPURequestDeviceStatus s, WGPUDevice d, WGPUStringView msg, void* u1, void*) {
    auto* r = static_cast<DeviceResult*>(u1);
    if (s == WGPURequestDeviceStatus_Success) r->device = d;
    else std::fprintf(stderr, "device: %.*s\n", int(msg.length), msg.data ? msg.data : "?");
    r->done = true;
}
static void on_uncaptured(WGPUDevice const*, WGPUErrorType t, WGPUStringView m, void*, void*) {
    std::fprintf(stderr, "wgpu error %u: %.*s\n", unsigned(t), int(m.length), m.data ? m.data : "?");
}
static bool poll_until(WGPUInstance inst, const bool& done) {
    for (int i = 0; i < 5000 && !done; i++) {
        wgpuInstanceProcessEvents(inst);
        if (!wgpuInstanceWaitAny(inst, 0, nullptr, 0)) break;
    }
    return done;
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    WGPUInstance inst = wgpuCreateInstance(nullptr);
    if (!inst) { std::fprintf(stderr, "no instance\n"); return 1; }
    AdapterResult ar;
    WGPURequestAdapterOptions ao = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    ao.powerPreference = WGPUPowerPreference_HighPerformance;
    ao.backendType = WGPUBackendType_Vulkan;   /* RADV dans le sandbox */
    WGPURequestAdapterCallbackInfo aci = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    aci.mode = WGPUCallbackMode_AllowProcessEvents;
    aci.callback = on_adapter;
    aci.userdata1 = &ar;
    wgpuInstanceRequestAdapter(inst, &ao, aci);
    if (!poll_until(inst, ar.done) || !ar.adapter) { std::fprintf(stderr, "no adapter\n"); return 1; }
    WGPUDevice device = nullptr;
    {
        DeviceResult dr;
        WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
        WGPUUncapturedErrorCallbackInfo ec = WGPU_UNCAPTURED_ERROR_CALLBACK_INFO_INIT;
        ec.callback = on_uncaptured;
        dd.uncapturedErrorCallbackInfo = ec;
        WGPURequestDeviceCallbackInfo dci = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
        dci.mode = WGPUCallbackMode_AllowProcessEvents;
        dci.callback = on_device;
        dci.userdata1 = &dr;
        wgpuAdapterRequestDevice(ar.adapter, &dd, dci);
        if (!poll_until(inst, dr.done) || !dr.device) { std::fprintf(stderr, "no device\n"); return 1; }
        device = dr.device;
    }
    std::fprintf(stderr, "device up (wgpu-native v29.0.1.1, backend Vulkan)\n");

    /* Layout: memes bindings que le backend, hasDynamicOffset sur les UBO
     * (le mode cache). */
    std::vector<WGPUBindGroupLayoutEntry> le;
    for (uint32_t i = 0; i < 4; i++) {
        WGPUBindGroupLayoutEntry e = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        e.binding = i;
        e.visibility = i < 2 ? WGPUShaderStage_Vertex : WGPUShaderStage_Fragment;
        e.buffer.type = WGPUBufferBindingType_Uniform;
        e.buffer.hasDynamicOffset = true;
        le.push_back(e);
    }
    for (uint32_t i = 0; i < 4; i++) {
        WGPUBindGroupLayoutEntry t = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        t.binding = 16 + i; t.visibility = WGPUShaderStage_Vertex;
        t.texture.sampleType = WGPUTextureSampleType_Float;
        t.texture.viewDimension = WGPUTextureViewDimension_2D;
        le.push_back(t);
        WGPUBindGroupLayoutEntry s = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        s.binding = 16 + i + 64; s.visibility = WGPUShaderStage_Vertex;
        s.sampler.type = WGPUSamplerBindingType_Filtering;
        le.push_back(s);
    }
    for (uint32_t i = 0; i < 16; i++) {
        WGPUBindGroupLayoutEntry t = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        t.binding = 32 + i; t.visibility = WGPUShaderStage_Fragment;
        t.texture.sampleType = WGPUTextureSampleType_Float;
        t.texture.viewDimension = i == 7 ? WGPUTextureViewDimension_1D : WGPUTextureViewDimension_2D;
        le.push_back(t);
        WGPUBindGroupLayoutEntry s = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        s.binding = 32 + i + 64; s.visibility = WGPUShaderStage_Fragment;
        s.sampler.type = WGPUSamplerBindingType_Filtering;
        le.push_back(s);
    }
    WGPUBindGroupLayoutDescriptor bl = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    bl.entryCount = le.size(); bl.entries = le.data();
    WGPUBindGroupLayout layout = wgpuDeviceCreateBindGroupLayout(device, &bl);
    if (!layout) { std::fprintf(stderr, "layout failed\n"); return 1; }

    /* Ressources: 1 ring buffer 64 Mo, 32 vues de texture (31x2D + 1x1D), 2 samplers. */
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_Index | WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    bd.size = 64ull << 20;
    WGPUBuffer ring = wgpuDeviceCreateBuffer(device, &bd);
    if (!ring) { std::fprintf(stderr, "ring failed\n"); return 1; }

    WGPUTextureView views[32];
    uint32_t nv = 0;
    for (uint32_t i = 0; i < 32; i++) {
        WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
        td.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        td.dimension = (i == 31) ? WGPUTextureDimension_1D : WGPUTextureDimension_2D;
        td.size = {64, (i == 31) ? 1u : 64u, 1};
        td.format = WGPUTextureFormat_RGBA8Unorm;
        td.mipLevelCount = 1; td.sampleCount = 1;
        WGPUTexture t = wgpuDeviceCreateTexture(device, &td);
        if (!t) { std::fprintf(stderr, "tex %u failed\n", i); return 1; }
        WGPUTextureViewDescriptor vd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
        vd.format = WGPUTextureFormat_RGBA8Unorm;
        vd.dimension = (i == 31) ? WGPUTextureViewDimension_1D : WGPUTextureViewDimension_2D;
        vd.mipLevelCount = 1; vd.arrayLayerCount = 1;
        views[nv++] = wgpuTextureCreateView(t, &vd);
    }
    WGPUSampler s_identity = wgpuDeviceCreateSampler(device, nullptr);
    WGPUSampler s_linear = nullptr;
    {
        WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
        sd.magFilter = WGPUFilterMode_Linear; sd.minFilter = WGPUFilterMode_Linear;
        s_linear = wgpuDeviceCreateSampler(device, &sd);
    }

    /* Cible de rendu + passe. */
    WGPUTexture color, depth;
    WGPUTextureView color_view, depth_view;
    {
        WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
        td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        td.size = {1280, 720, 1};
        td.format = WGPUTextureFormat_BGRA8Unorm;
        color = wgpuDeviceCreateTexture(device, &td);
        WGPUTextureViewDescriptor vd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
        vd.format = WGPUTextureFormat_BGRA8Unorm; vd.mipLevelCount = 1; vd.arrayLayerCount = 1;
        color_view = wgpuTextureCreateView(color, &vd);
        td.format = WGPUTextureFormat_Depth24PlusStencil8;
        depth = wgpuDeviceCreateTexture(device, &td);
        vd.format = WGPUTextureFormat_Depth24PlusStencil8;
        depth_view = wgpuTextureCreateView(depth, &vd);
    }

    const uint32_t N = 2224, REP = 20;
    printf("N=%u draws, REP=%u\n", N, REP);

    WGPUCommandEncoder enc = nullptr;
    auto begin_pass = [&]() {
        enc = wgpuDeviceCreateCommandEncoder(device, nullptr);
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = color_view; ca.loadOp = WGPULoadOp_Load; ca.storeOp = WGPUStoreOp_Store;
        WGPURenderPassDepthStencilAttachment da = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
        da.view = depth_view; da.depthLoadOp = WGPULoadOp_Load; da.depthStoreOp = WGPUStoreOp_Store;
        da.stencilLoadOp = WGPULoadOp_Load; da.stencilStoreOp = WGPUStoreOp_Store;
        WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rp.colorAttachmentCount = 1; rp.colorAttachments = &ca; rp.depthStencilAttachment = &da;
        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(enc, &rp);
        return pass;
    };

    /* Fabrique les 44 entries du draw k, comme bind_for: 4 UBO (ring,
     * offset = draw*4*8192), 4 paires vertex (dummy), 16 paires fragment.
     * Les vues fragment tournent sur 16 textures. dyn = offsets UBO du draw. */
    auto make_entries = [&](uint32_t k, std::vector<WGPUBindGroupEntry>& be, uint32_t dyn[4]) {
        be.clear();
        for (uint32_t i = 0; i < 4; i++) {
            const uint64_t off = uint64_t(k) * 4 * 8192 + i * 8192;
            dyn[i] = uint32_t(off);
            WGPUBindGroupEntry e = WGPU_BIND_GROUP_ENTRY_INIT;
            e.binding = i; e.buffer = ring; e.offset = 0; e.size = 8160;
            be.push_back(e);
        }
        for (uint32_t v = 0; v < 4; v++) {
            WGPUBindGroupEntry te = WGPU_BIND_GROUP_ENTRY_INIT;
            te.binding = 16 + v; te.textureView = views[v]; be.push_back(te);
            WGPUBindGroupEntry se = WGPU_BIND_GROUP_ENTRY_INIT;
            se.binding = 16 + v + 64; se.sampler = s_identity; be.push_back(se);
        }
        for (uint32_t u = 0; u < 16; u++) {
            WGPUBindGroupEntry te = WGPU_BIND_GROUP_ENTRY_INIT;
            te.binding = 32 + u;
            te.textureView = (u == 7) ? views[31] : views[(k + u) % 31];
            be.push_back(te);
            WGPUBindGroupEntry se = WGPU_BIND_GROUP_ENTRY_INIT;
            se.binding = 32 + u + 64; se.sampler = (u % 3 == 0) ? s_linear : s_identity;
            be.push_back(se);
        }
    };

    auto run = [&](const char* name, int mode) {
        double best = 1e30, sum = 0;
        uint64_t hits = 0, miss = 0, skipped = 0;
        for (uint32_t r = 0; r < REP; r++) {
            WGPURenderPassEncoder pass = begin_pass();
            std::map<std::string, WGPUBindGroup> cache_s;
            std::map<uint64_t, WGPUBindGroup> cache_k;
            std::vector<WGPUBindGroup> created;
            std::vector<WGPUBindGroupEntry> be;
            be.reserve(44);
            uint64_t last_key = 0;
            uint32_t last_dyn[4] = {0, 0, 0, 0};
            bool last_valid = false;
            const auto t0 = std::chrono::steady_clock::now();
            for (uint32_t k = 0; k < N; k++) {
                uint32_t dyn[4];
                make_entries(k, be, dyn);
                uint64_t key = 0;
                if (mode >= 2) {
                    key = 14695981039346656037ull;
                    const uint64_t rp = reinterpret_cast<uint64_t>(ring);
                    key ^= rp; key *= 1099511628211ull;
                    for (const auto& e : be) {
                        const uint64_t h = e.textureView ? reinterpret_cast<uint64_t>(e.textureView)
                                                         : reinterpret_cast<uint64_t>(e.sampler);
                        key ^= h; key *= 1099511628211ull;
                    }
                }
                std::string skey;
                if (mode == 1) {
                    skey.reserve(be.size() * 8);
                    for (const auto& e : be) {
                        const uint64_t h = e.textureView ? reinterpret_cast<uint64_t>(e.textureView)
                                                         : reinterpret_cast<uint64_t>(e.sampler);
                        skey.append(reinterpret_cast<const char*>(&h), 8);
                    }
                    const uint64_t rp = reinterpret_cast<uint64_t>(ring);
                    skey.append(reinterpret_cast<const char*>(&rp), 8);
                }
                WGPUBindGroup group = nullptr;
                if (mode == 1) {
                    auto it = cache_s.find(skey);
                    if (it != cache_s.end()) { group = it->second; hits++; }
                } else if (mode == 2) {
                    auto it = cache_k.find(key);
                    if (it != cache_k.end()) { group = it->second; hits++; }
                } else if (mode == 3) {
                    auto it = cache_k.find(key);
                    if (it != cache_k.end()) {
                        group = it->second; hits++;
                        if (last_valid && last_key == key && !std::memcmp(last_dyn, dyn, 16)) {
                            skipped++;
                            continue;
                        }
                    }
                }
                if (!group) {
                    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
                    d.layout = layout; d.entryCount = be.size(); d.entries = be.data();
                    group = wgpuDeviceCreateBindGroup(device, &d);
                    miss++;
                    if (mode == 1) cache_s[skey] = group;
                    if (mode >= 2) cache_k[key] = group;
                    if (mode == 0) created.push_back(group);  /* mode cache: possede par le cache */
                }
                wgpuRenderPassEncoderSetBindGroup(pass, 0, group, 4, dyn);
                last_key = key; last_valid = true;
                std::memcpy(last_dyn, dyn, 16);
            }
            const auto t1 = std::chrono::steady_clock::now();
            const double us = us_between(t0, t1);
            wgpuRenderPassEncoderEnd(pass);
            wgpuRenderPassEncoderRelease(pass);
            if (enc) { wgpuCommandEncoderRelease(enc); enc = nullptr; }
            for (WGPUBindGroup g : created) wgpuBindGroupRelease(g);
            for (auto& kv : cache_s) wgpuBindGroupRelease(kv.second);
            for (auto& kv : cache_k) wgpuBindGroupRelease(kv.second);
            wgpuDevicePoll(device, true, nullptr);
            best = std::min(best, us);
            sum += us;
        }
        printf("%s: best %.1f us/draw, moyen %.1f us/draw (hits %llu, miss %llu, set sautes %llu)\n",
               name, best / N, (sum / REP) / N,
               (unsigned long long)hits, (unsigned long long)miss, (unsigned long long)skipped);
    };

    run("A create+set/draw        ", 0);
    run("B string+map+set         ", 1);
    run("C cle64+map+set          ", 2);
    run("D C+memo dernier set     ", 3);
    return 0;
}
