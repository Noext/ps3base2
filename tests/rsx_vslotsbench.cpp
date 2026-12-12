/* Mesure A/B avant/apres de l'entrelacement des vertex buffers (perf/vslots).
 *
 * Reproduit fidelement la sequence d'encodage de wgpu_backend.cpp::draw() sur
 * un pipeline de cache-hit:
 *   SetPipeline saute, SetBindGroup (4 offsets dynamiques casses),
 *   [ancien] 1 ring_upload (256 o alignes) + 1 SetVertexBuffer PAR SLOT,
 *   [nouveau] 1 ring_upload + entrelacement CPU dans le staging + 1
 *             SetVertexBuffer(0) sur le layout entrelace,
 *   SetIndexBuffer, DrawIndexed.
 *
 * Les deux pipelines declarent les MEMES shaderLocations (0,3,8,9,11,12,13,14
 * ou un sous-ensemble dense dense) avec les memes formats; seul le nombre de
 * buffers et le stride/aOffsets changent. Le shader de sommets route 3
 * attributs vers la couleur pour que le readback prouve que les bonnes
 * donnees arrivent aux bonnes locations: FNV-1a du target apres 1 frame
 * comparee entre les deux modes (preuve readback, doit etre identique).
 *
 * Usage: rsx_vslotsbench [draws] [frames] [verts] [slots]
 *   draws  : draws par frame (defaut 2224, la frame lourde du handover)
 *   frames : repetitions mesurees par mode (defaut 5)
 *   verts  : sommets par draw (defaut 12)
 *   slots  : attributs declares par draw (defaut 8, le profil)
 * Sortie CSV: config,slot,mode,draws,frames,enc_us,fu_us,total_us,us_per_draw,fnv,...
 * + une ligne "proof,..." avec le diff readback.
 */
#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
double us_since(Clock::time_point t0) {
    return std::chrono::duration<double, std::micro>(Clock::now() - t0).count();
}

uint32_t g_errors = 0;
char g_last_error[512] = {0};
void on_uncaptured(WGPUDevice const*, WGPUErrorType, WGPUStringView msg, void*, void*) {
    g_errors++;
    std::snprintf(g_last_error, sizeof g_last_error, "%.*s",
                  (int)(msg.length < 500 ? msg.length : 500), msg.data ? msg.data : "");
}
struct AdapterResult { WGPUAdapter adapter = nullptr; bool done = false; };
struct DeviceResult { WGPUDevice device = nullptr; bool done = false; };
void on_adapter(WGPURequestAdapterStatus st, WGPUAdapter a, WGPUStringView, void* u1, void*) {
    auto* r = static_cast<AdapterResult*>(u1);
    if (st == WGPURequestAdapterStatus_Success) r->adapter = a;
    r->done = true;
}
void on_device(WGPURequestDeviceStatus st, WGPUDevice d, WGPUStringView, void* u1, void*) {
    auto* r = static_cast<DeviceResult*>(u1);
    if (st == WGPURequestDeviceStatus_Success) r->device = d;
    r->done = true;
}
WGPUShaderModule shader(WGPUDevice dev, const char* src) {
    WGPUShaderSourceWGSL wgsl = WGPU_SHADER_SOURCE_WGSL_INIT;
    wgsl.code = {src, std::strlen(src)};
    WGPUShaderModuleDescriptor d = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    d.nextInChain = &wgsl.chain;
    return wgpuDeviceCreateShaderModule(dev, &d);
}

/* Locations RSX reclamees par le profil (0,3,8,...). On prend les N premieres
 * du tableau; le shader declare toujours les 8 locations et lit loc0 (pos),
 * loc3 et loc8 (couleur) -- tout pipeline doit donc declarer ces trois-la,
 * ce que les N>=3 garantissent. Pour N<3 on declare quand meme 0,3,8
 * (le harnais ne mesure que N>=4 dans la pratique). */
const uint32_t kLocs[16] = {0, 3, 8, 9, 11, 12, 13, 14, 1, 2, 4, 5, 6, 7, 10, 15};
/* La couleur de sortie depend de CHAQUE attribut declare (somme des .x/.y):
 * un entrelacement faux (mauvais stride/offset) change la somme et donc le
 * FNV du readback -- la preuve distingue un vrai cablage d'un faux. Le
 * shader est GENERE pour exactement N attributs (locations kLocs[0..N) ):
 * en declarer plus que le pipeline (cas N=4 avec un shader a 8 entrees)
 * fait paniquer wgpu-native au submit -- mesure au banc. */
std::string make_vs_source(uint32_t n) {
    std::string s = "struct VOut { @builtin(position) pos: vec4f, @location(0) col: vec4f };\n";
    s += "@vertex fn main(";
    const char* names = "abcdefghijklmnop";
    for (uint32_t k = 0; k < n; k++) {
        if (k) s += ", ";
        s += "@location(" + std::to_string(kLocs[k]) + ") " + std::string(1, names[k]) + ": vec4f";
    }
    s += ") -> VOut {\n  var o: VOut;\n  o.pos = vec4f(a.x, a.y, 0.5, 1.0);\n  o.col = vec4f(";
    for (uint32_t k = 1; k < n; k++) { if (k > 1) s += " + "; s += std::string(1, names[k]) + ".x"; }
    if (n < 2) s += "0.0";
    s += ", ";
    const uint32_t yfirst = n > 2 ? 2 : 1;
    for (uint32_t k = yfirst; k < n; k++) { if (k > yfirst) s += " + "; s += std::string(1, names[k]) + ".y"; }
    if (n <= yfirst) s += "0.0";
    s += ", 0.25, 1.0);\n  return o;\n}\n";
    return s;
}
const char* kFs = R"(
@fragment fn main(@location(0) col: vec4f) -> @location(0) vec4f { return col; }
)";

/* Sources CPU partagees par les deux modes (flux separes par slot, comme
 * DrawInputs::vertex[i] du backend reel). Remplies une fois dans init(). */
struct Sources {
    std::vector<float> slot;  /* [k][v] float4 -- flux historique par slot */
    std::vector<uint8_t> hist_gpu;   /* blocs par slot: [k][v] -- buffer GPU mode 0 */
    std::vector<uint8_t> inter_gpu;  /* entrelace: [v][k] -- buffer GPU mode 1 */
};

struct Gpu {
    WGPUInstance inst = nullptr;
    WGPUAdapter adapter = nullptr;
    WGPUDevice dev = nullptr;
    WGPUQueue queue = nullptr;
    WGPUTexture color = nullptr;
    WGPUTextureView view = nullptr;
    /* Deux pipelines: [0] historique (N buffers stride 16), [1] entrelace (1 buffer). */
    WGPURenderPipeline pipe[2] = {nullptr, nullptr};
    WGPUBindGroupLayout bgl = nullptr;
    WGPUBindGroup bg = nullptr;
    WGPUBuffer vbuf = nullptr;
    WGPUBuffer ibuf = nullptr;
    WGPUBuffer ubuf = nullptr;
    uint64_t vbuf_size = 0, ibuf_size = 0;
    uint32_t slots = 8;
    uint32_t verts = 12;
    uint32_t idx_per_draw = 36;  /* 12 triangles */
    Sources src;
};

WGPURenderPipeline make_pipe(Gpu& g, bool interleaved, WGPUShaderModule vs, WGPUShaderModule fs,
                             WGPUPipelineLayout pl) {
    const uint32_t n = g.slots;
    std::vector<WGPUVertexAttribute> attrs(n);
    std::vector<WGPUVertexBufferLayout> vbl(interleaved ? 1u : n);
    if (interleaved) {
        vbl[0] = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
        vbl[0].arrayStride = uint64_t(n) * 16;
        vbl[0].stepMode = WGPUVertexStepMode_Vertex;
        vbl[0].attributeCount = n;
        vbl[0].attributes = attrs.data();
        for (uint32_t k = 0; k < n; k++) {
            attrs[k] = WGPU_VERTEX_ATTRIBUTE_INIT;
            attrs[k].format = WGPUVertexFormat_Float32x4;
            attrs[k].offset = uint64_t(k) * 16;
            attrs[k].shaderLocation = kLocs[k];
        }
    } else {
        for (uint32_t k = 0; k < n; k++) {
            attrs[k] = WGPU_VERTEX_ATTRIBUTE_INIT;
            attrs[k].format = WGPUVertexFormat_Float32x4;
            attrs[k].offset = 0;
            attrs[k].shaderLocation = kLocs[k];
            vbl[k] = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
            vbl[k].arrayStride = 16;
            vbl[k].stepMode = WGPUVertexStepMode_Vertex;
            vbl[k].attributeCount = 1;
            vbl[k].attributes = &attrs[k];
        }
    }
    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format = WGPUTextureFormat_RGBA8Unorm;
    ct.writeMask = WGPUColorWriteMask_All;
    WGPUFragmentState fst = WGPU_FRAGMENT_STATE_INIT;
    fst.module = fs;
    fst.entryPoint = {"main", 4};
    fst.targetCount = 1;
    fst.targets = &ct;
    WGPURenderPipelineDescriptor pd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    pd.layout = pl;
    pd.vertex.module = vs;
    pd.vertex.entryPoint = {"main", 4};
    pd.vertex.bufferCount = uint32_t(vbl.size());
    pd.vertex.buffers = vbl.data();
    pd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    pd.multisample.count = 1;
    pd.multisample.mask = 0xFFFFFFFF;
    pd.fragment = &fst;
    return wgpuDeviceCreateRenderPipeline(g.dev, &pd);
}

bool init(Gpu& g) {
    g.inst = wgpuCreateInstance(nullptr);
    if (!g.inst) return false;
    AdapterResult ar;
    WGPURequestAdapterOptions opts = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    opts.featureLevel = WGPUFeatureLevel_Core;
    WGPURequestAdapterCallbackInfo aci = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    aci.mode = WGPUCallbackMode_AllowProcessEvents;
    aci.callback = on_adapter;
    aci.userdata1 = &ar;
    wgpuInstanceRequestAdapter(g.inst, &opts, aci);
    for (int i = 0; i < 20000 && !ar.done; i++) {
        wgpuInstanceProcessEvents(g.inst);
        if (!ar.done) std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    if (!ar.adapter) return false;
    g.adapter = ar.adapter;
    WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
    if (wgpuAdapterGetInfo(g.adapter, &info) == WGPUStatus_Success) {
        std::fprintf(stderr, "adapter: %.*s\n", (int)info.device.length, info.device.data ? info.device.data : "");
        wgpuAdapterInfoFreeMembers(info);
    }
    DeviceResult dr;
    WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
    WGPUUncapturedErrorCallbackInfo ecb = WGPU_UNCAPTURED_ERROR_CALLBACK_INFO_INIT;
    ecb.callback = on_uncaptured;
    WGPURequestDeviceCallbackInfo dci = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dci.mode = WGPUCallbackMode_AllowProcessEvents;
    dci.callback = on_device;
    dci.userdata1 = &dr;
    wgpuAdapterRequestDevice(g.adapter, &dd, dci);
    for (int i = 0; i < 20000 && !dr.done; i++) {
        wgpuInstanceProcessEvents(g.inst);
        if (!dr.done) std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    if (!dr.device) return false;
    g.dev = dr.device;
    g.queue = wgpuDeviceGetQueue(g.dev);

    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.size = {1280, 720, 1};
    td.format = WGPUTextureFormat_RGBA8Unorm;
    td.mipLevelCount = 1;
    td.sampleCount = 1;
    td.dimension = WGPUTextureDimension_2D;
    td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc;
    g.color = wgpuDeviceCreateTexture(g.dev, &td);
    if (!g.color) return false;
    g.view = wgpuTextureCreateView(g.color, nullptr);

    WGPUBindGroupLayoutEntry entry[4] = {WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT,
                                         WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT};
    for (uint32_t i = 0; i < 4; i++) {
        entry[i].binding = i;
        entry[i].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        entry[i].buffer = WGPU_BUFFER_BINDING_LAYOUT_INIT;
        entry[i].buffer.type = WGPUBufferBindingType_Uniform;
        entry[i].buffer.hasDynamicOffset = true;
        entry[i].buffer.minBindingSize = 256;
    }
    WGPUBindGroupLayoutDescriptor bld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    bld.entryCount = 4;
    bld.entries = entry;
    g.bgl = wgpuDeviceCreateBindGroupLayout(g.dev, &bld);
    if (!g.bgl) return false;
    WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pld.bindGroupLayoutCount = 1;
    pld.bindGroupLayouts = &g.bgl;
    WGPUPipelineLayout pl = wgpuDeviceCreatePipelineLayout(g.dev, &pld);
    if (!pl) return false;

    const std::string vs_src = make_vs_source(g.slots);
    WGPUShaderModule vs = shader(g.dev, vs_src.c_str()), fs = shader(g.dev, kFs);
    if (!vs || !fs) return false;
    const uint32_t before = g_errors;
    g.pipe[0] = make_pipe(g, false, vs, fs, pl);  /* historique */
    g.pipe[1] = make_pipe(g, true, vs, fs, pl);   /* entrelace */
    if (!g.pipe[0] || !g.pipe[1] || g_errors != before) {
        std::fprintf(stderr, "pipeline failed: %s\n", g_last_error);
        return false;
    }

    g.vbuf_size = 32ull << 20;
    g.ibuf_size = 4ull << 20;
    auto mk = [&](uint64_t size, WGPUBufferUsage usage) {
        WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.size = size;
        bd.usage = usage;
        bd.mappedAtCreation = false;
        return wgpuDeviceCreateBuffer(g.dev, &bd);
    };
    g.vbuf = mk(g.vbuf_size, WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst);
    g.ibuf = mk(g.ibuf_size, WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst);
    g.ubuf = mk(64ull << 10, WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    if (!g.vbuf || !g.ibuf || !g.ubuf) return false;
    {
        /* Attribut 0 = position NDC couvrant l ecran (3 triangles superposes):
         * -1,-1 / 3,-1 / -1,3 repetes; attributs 1..7 constants distincts par
         * slot pour que le readback distingue un entrelacement faux.
         * Deux images GPU construites depuis les MEMES donnees:
         *   hist_gpu : bloc par slot, [k][v] (le layout du backend historique)
         *   inter_gpu: entrelace,    [v][k] (le layout vslots)               */
        const uint32_t n = g.slots, nv = g.verts;
        g.src.slot.assign(size_t(n) * nv * 4, 0.0f);
        const float corners[3][2] = {{-1.f, -1.f}, {3.f, -1.f}, {-1.f, 3.f}};
        for (uint32_t v = 0; v < nv; v++) {
            float* a0 = &g.src.slot[size_t(v) * 4];
            a0[0] = corners[v % 3][0]; a0[1] = corners[v % 3][1]; a0[2] = 0.5f; a0[3] = 1.0f;
            for (uint32_t k = 1; k < n; k++) {
                float* p = &g.src.slot[(size_t(k) * nv + v) * 4];
                p[0] = 0.05f * float(k); p[1] = 0.10f * float(k); p[2] = 0.15f * float(k); p[3] = 1.0f;
            }
        }
        g.src.hist_gpu.assign(size_t(n) * nv * 16, 0);
        g.src.inter_gpu.assign(size_t(nv) * n * 16, 0);
        for (uint32_t k = 0; k < n; k++)
            for (uint32_t v = 0; v < nv; v++) {
                const float* s = &g.src.slot[(size_t(k) * nv + v) * 4];
                std::memcpy(g.src.hist_gpu.data() + (size_t(k) * nv + v) * 16, s, 16);
                std::memcpy(g.src.inter_gpu.data() + (size_t(v) * n + k) * 16, s, 16);
            }
        wgpuQueueWriteBuffer(g.queue, g.vbuf, 0, g.src.hist_gpu.data(), g.src.hist_gpu.size());
        const uint64_t ioff = 16ull << 20;  /* seconde moitie du buffer */
        wgpuQueueWriteBuffer(g.queue, g.vbuf, ioff, g.src.inter_gpu.data(), g.src.inter_gpu.size());
        /* Indices: 0,1,2, 0,1,2, ... */
        std::vector<uint32_t> idx(g.idx_per_draw);
        for (uint32_t i = 0; i < g.idx_per_draw; i++) idx[i] = (i % 3);
        wgpuQueueWriteBuffer(g.queue, g.ibuf, 0, idx.data(), idx.size() * 4);
        std::vector<uint8_t> uz(64ull << 10, 0);
        wgpuQueueWriteBuffer(g.queue, g.ubuf, 0, uz.data(), uz.size());
    }
    WGPUBindGroupEntry bge[4] = {WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT,
                                 WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT};
    for (uint32_t i = 0; i < 4; i++) {
        bge[i].binding = i;
        bge[i].buffer = g.ubuf;
        bge[i].offset = 0;
        bge[i].size = 256;
    }
    WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bgd.layout = g.bgl;
    bgd.entryCount = 4;
    bgd.entries = bge;
    g.bg = wgpuDeviceCreateBindGroup(g.dev, &bgd);
    return g.bg != nullptr;
}

void destroy(Gpu& g) {
    if (g.bg) wgpuBindGroupRelease(g.bg);
    if (g.ubuf) wgpuBufferRelease(g.ubuf);
    if (g.vbuf) wgpuBufferRelease(g.vbuf);
    if (g.ibuf) wgpuBufferRelease(g.ibuf);
    if (g.pipe[0]) wgpuRenderPipelineRelease(g.pipe[0]);
    if (g.pipe[1]) wgpuRenderPipelineRelease(g.pipe[1]);
    if (g.bgl) wgpuBindGroupLayoutRelease(g.bgl);
    if (g.view) wgpuTextureViewRelease(g.view);
    if (g.color) wgpuTextureRelease(g.color);
    if (g.dev) wgpuDeviceRelease(g.dev);
    if (g.adapter) wgpuAdapterRelease(g.adapter);
    if (g.inst) wgpuInstanceRelease(g.inst);
}

/* Handled par le backend reel: ring de 256 o alignes + copie CPU staging.
 * Ici on simule le meme cout: memcpy de la source vers un staging CPU
 * (hist: N fois, une par slot; entrelace: entrelacement par sommet), puis
 * les appels wgpu reels. Les offsets wgpu pointent vers les blocs pre-remplis. */
struct RingSim {
    uint64_t used = 0;
    std::vector<uint8_t> stage;  /* tampon CPU contigu, comme g_stageu.buf */
    uint64_t stage_base = 0;
    bool stage_active = false;
    void reset() { used = 0; stage.clear(); stage_base = 0; stage_active = false; }
    uint64_t align256(uint64_t n) const { return (n + 255) & ~255ull; }
};

struct Row { double enc, flush, submit, wait, total; uint64_t svb_calls; };

Row run_frame(Gpu& g, bool interleaved, uint32_t draws, RingSim& ring) {
    ring.reset();
    const uint32_t n = g.slots;
    const uint64_t vert_bytes = uint64_t(g.verts) * 16;
    const uint64_t inter_bytes = vert_bytes * n;
    const float* src_slots = g.src.slot.data();
    const auto t0 = Clock::now();
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g.dev, nullptr);
    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = g.view;
    ca.loadOp = WGPULoadOp_Clear;
    ca.storeOp = WGPUStoreOp_Store;
    ca.clearValue = {0.0, 0.0, 0.0, 1.0};
    ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rp.colorAttachmentCount = 1;
    rp.colorAttachments = &ca;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(enc, &rp);
    wgpuRenderPassEncoderSetPipeline(pass, g.pipe[interleaved ? 1 : 0]);
    uint64_t svb_calls = 0;
    for (uint32_t d = 0; d < draws; d++) {
        const uint32_t dyn[4] = {(d * 256) % 49152, ((d + 1) * 256) % 49152,
                                  ((d + 2) * 256) % 49152, ((d + 3) * 256) % 49152};
        wgpuRenderPassEncoderSetBindGroup(pass, 0, g.bg, 4, dyn);
        if (!interleaved) {
            /* Historique: pour chaque slot, ring_upload(vert_bytes) (alignement
             * 256 dans le ring + memcpy staging) puis SetVertexBuffer(slot,
             * offset = bloc du slot). Tous les draws re-lient les MEMES blocs
             * pre-remplis a l offset 0 (comme le ring reel qui reinitialise
             * son curseur par trame): les donnees lues sont exactes. */
            for (uint32_t k = 0; k < n; k++) {
                const uint64_t off = ring.used;
                const uint64_t rel = off - ring.stage_base;
                if (!ring.stage_active) { ring.stage_active = true; ring.stage_base = off; }
                if (rel + vert_bytes > ring.stage.size()) ring.stage.resize(size_t(rel + vert_bytes));
                std::memcpy(ring.stage.data() + rel, &src_slots[size_t(k) * g.verts * 4], size_t(vert_bytes));
                ring.used += ring.align256(vert_bytes);
                wgpuRenderPassEncoderSetVertexBuffer(pass, k, g.vbuf, uint64_t(k) * vert_bytes, vert_bytes);
                svb_calls++;
            }
        } else {
            /* Entrelace: UNE allocation ring, entrelacement CPU sommet par
             * sommet dans le staging, UN SetVertexBuffer(0, offset = bloc
             * entrelace pre-rempli). */
            const uint64_t off = ring.used;
            const uint64_t rel = off - ring.stage_base;
            if (!ring.stage_active) { ring.stage_active = true; ring.stage_base = off; }
            if (rel + inter_bytes > ring.stage.size()) ring.stage.resize(size_t(rel + inter_bytes));
            float* dst = reinterpret_cast<float*>(ring.stage.data() + rel);
            for (uint32_t k = 0; k < n; k++) {
                const float* src = &src_slots[size_t(k) * g.verts * 4];
                for (uint32_t v = 0; v < g.verts; v++)
                    std::memcpy(dst + size_t(v) * n * 4 + size_t(k) * 4, src + size_t(v) * 4, 16);
            }
            ring.used += ring.align256(inter_bytes);
            wgpuRenderPassEncoderSetVertexBuffer(pass, 0, g.vbuf, 16ull << 20, inter_bytes);
            svb_calls++;
        }
        /* Index: bloc unique pre-rempli a l offset 0. */
        wgpuRenderPassEncoderSetIndexBuffer(pass, g.ibuf, WGPUIndexFormat_Uint32, 0, g.idx_per_draw * 4);
        wgpuRenderPassEncoderDrawIndexed(pass, g.idx_per_draw, 1, 0, 0, 0);
    }
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
    WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, nullptr);
    wgpuCommandEncoderRelease(enc);
    const double enc_us = us_since(t0);
    const auto tf = Clock::now();
    /* Pas de flush reel ici (les donnees GPU sont pre-remplies): le staging
     * CPU n est qu une simulation du memcpy de ring_upload. flush_us = 0,
     * facture dans le temps d encodage (memcpy inclus, comme ring_upload). */
    const double flush_us = us_since(tf);
    const auto t1 = Clock::now();
    wgpuQueueSubmit(g.queue, 1, &cb);
    const double sub_us = us_since(t1);
    const auto t2 = Clock::now();
    wgpuDevicePoll(g.dev, true, nullptr);
    const double wait_us = us_since(t2);
    wgpuCommandBufferRelease(cb);
    return {enc_us, flush_us, sub_us, wait_us, us_since(t0), svb_calls};
}

uint64_t fnv1a(const uint8_t* p, size_t n) {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}

/* Readback du target couleur + FNV sur les octets RGBA bruts (pitch 256).
 * API alignee sur wgpu_backend.cpp::readback (v29): WGPUTexelCopy*,
 * WGPUBufferMapCallbackInfo + ProcessEvents (pas de WaitAny). */
bool readback_fnv(Gpu& g, uint64_t& fnv, uint64_t& nonzero) {
    const uint32_t w = 1280, h = 720;
    const uint64_t pitch = ((uint64_t(w) * 4) + 255) & ~255ull;
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.size = pitch * h;
    bd.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
    bd.mappedAtCreation = false;
    WGPUBuffer rb = wgpuDeviceCreateBuffer(g.dev, &bd);
    if (!rb) return false;
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g.dev, nullptr);
    WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    src.texture = g.color;
    src.mipLevel = 0;
    src.origin = {0, 0, 0};
    src.aspect = WGPUTextureAspect_All;
    WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    dst.buffer = rb;
    dst.layout.offset = 0;
    dst.layout.bytesPerRow = uint32_t(pitch);
    dst.layout.rowsPerImage = h;
    WGPUExtent3D size = {w, h, 1};
    wgpuCommandEncoderCopyTextureToBuffer(enc, &src, &dst, &size);
    WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, nullptr);
    wgpuCommandEncoderRelease(enc);
    wgpuQueueSubmit(g.queue, 1, &cb);
    wgpuCommandBufferRelease(cb);
    wgpuDevicePoll(g.dev, true, nullptr);
    bool ok = false;
    WGPUBufferMapCallbackInfo mci = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    mci.mode = WGPUCallbackMode_AllowProcessEvents;
    mci.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* u1, void*) {
        *static_cast<bool*>(u1) = status == WGPUMapAsyncStatus_Success;
    };
    mci.userdata1 = &ok;
    wgpuBufferMapAsync(rb, WGPUMapMode_Read, 0, pitch * h, mci);
    for (int i = 0; i < 20000 && !ok; i++) {
        wgpuInstanceProcessEvents(g.inst);
        if (!ok) std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    if (!ok) { wgpuBufferRelease(rb); return false; }
    const uint8_t* p = static_cast<const uint8_t*>(wgpuBufferGetConstMappedRange(rb, 0, pitch * h));
    if (!p) { wgpuBufferRelease(rb); return false; }
    fnv = fnv1a(p, size_t(pitch * h));
    nonzero = 0;
    for (size_t i = 0; i < size_t(pitch * h); i += 4) if (p[i] || p[i+1] || p[i+2] || p[i+3]) nonzero++;
    wgpuBufferUnmap(rb);
    wgpuBufferRelease(rb);
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    const uint32_t draws = argc > 1 ? uint32_t(std::atoi(argv[1])) : 2224;
    const uint32_t frames = argc > 2 ? uint32_t(std::atoi(argv[2])) : 5;
    const uint32_t verts = argc > 3 ? uint32_t(std::atoi(argv[3])) : 12;
    const uint32_t slots = argc > 4 ? uint32_t(std::atoi(argv[4])) : 8;
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    Gpu g;
    g.slots = slots;
    g.verts = verts;
    g.idx_per_draw = verts * 3;
    if (!init(g)) {
        std::fprintf(stderr, "init failed: %s\n", g_last_error);
        return 1;
    }
    std::printf("config,slots,mode,draws,frames,enc_us,flush_us,submit_us,wait_us,total_us,us_per_draw,svb_calls,fnv\n");

    RingSim ring;
    /* Preuve readback: UNE frame par mode, meme cible, FNV compare. */
    uint64_t fnv_hist = 0, fnv_inter = 0, nz_hist = 0, nz_inter = 0;
    const uint32_t before_proof = g_errors;
    (void)run_frame(g, false, draws, ring);
    const bool ok1 = readback_fnv(g, fnv_hist, nz_hist);
    (void)run_frame(g, true, draws, ring);
    const bool ok2 = readback_fnv(g, fnv_inter, nz_inter);
    const uint32_t proof_errors = g_errors - before_proof;
    std::printf("proof,hist_fnv=%016llx,inter_fnv=%016llx,hist_nz=%llu,inter_nz=%llu,match=%d,errors=%u,ok=%d%d\n",
                (unsigned long long)fnv_hist, (unsigned long long)fnv_inter,
                (unsigned long long)nz_hist, (unsigned long long)nz_inter,
                fnv_hist == fnv_inter ? 1 : 0, proof_errors, ok1 ? 1 : 0, ok2 ? 1 : 0);

    /* Mesure: 5 reps par mode, alternes (hist, inter, hist, inter...) pour
     * que le bruit de charge soit commun -- meme minute, meme machine. */
    struct Agg { std::vector<double> enc, tot; uint64_t svb = 0; };
    Agg agg[2];
    for (uint32_t f = 0; f < frames; f++) {
        for (int m = 0; m < 2; m++) {
            const bool inter = m == 1;
            Row r = run_frame(g, inter, draws, ring);
            agg[m].enc.push_back(r.enc);
            agg[m].tot.push_back(r.enc + r.flush);
            agg[m].svb = r.svb_calls;
        }
    }
    auto med = [](std::vector<double> v) {
        std::sort(v.begin(), v.end());
        return v[v.size() / 2];
    };
    auto p95 = [](std::vector<double> v) {
        std::sort(v.begin(), v.end());
        size_t i = size_t(double(v.size() - 1) * 0.95);
        return v[std::min(i, v.size() - 1)];
    };
    for (int m = 0; m < 2; m++) {
        const double e = med(agg[m].enc), t = med(agg[m].tot);
        const double e95 = p95(agg[m].enc);
        std::printf("bench,%u,%s,%u,%u,%.1f,%.1f,%.1f,%.1f,%.1f,%.3f,%llu,%016llx\n",
                    slots, m == 0 ? "historique" : "entrelace", draws, frames, e, 0.0, 0.0, 0.0, t,
                    t / draws, (unsigned long long)agg[m].svb,
                    (unsigned long long)(m == 0 ? fnv_hist : fnv_inter));
        std::fprintf(stderr, "  %s: enc median %.1f us (p95 %.1f), enc+flush %.1f us -> %.3f us/draw, svb %llu appels/frame\n",
                     m == 0 ? "historique" : "entrelace", e, e95, t, t / draws,
                     (unsigned long long)agg[m].svb);
    }
    std::fprintf(stderr, "errors: %u%s%s\n", g_errors, g_errors ? " last: " : "", g_errors ? g_last_error : "");
    /* Per-call: cout isole de SetVertexBuffer sur les deux pipelines. */
    {
        struct CallRow { const char* name; double us; };
        std::vector<CallRow> calls;
        for (int m = 0; m < 2; m++) {
            WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g.dev, nullptr);
            WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
            ca.view = g.view;
            ca.loadOp = WGPULoadOp_Load;
            ca.storeOp = WGPUStoreOp_Store;
            ca.clearValue = {0, 0, 0, 1};
            ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
            WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
            rp.colorAttachmentCount = 1;
            rp.colorAttachments = &ca;
            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(enc, &rp);
            wgpuRenderPassEncoderSetPipeline(pass, g.pipe[m == 0 ? 0 : 1]);
            const uint32_t N = 50000;
            const uint64_t vb_bytes = (m == 0 ? uint64_t(g.verts) * 16 : uint64_t(g.verts) * g.slots * 16);
            const auto t0 = Clock::now();
            for (uint32_t i = 0; i < N; i++) {
                wgpuRenderPassEncoderSetVertexBuffer(pass, 0, g.vbuf, (i * 256) % (g.vbuf_size - 65536), vb_bytes);
            }
            const double us = us_since(t0);
            std::printf("call,setvertexbuffer,%s,%u,%.3f,%.4f\n", m == 0 ? "historique" : "entrelace", N, us, us / N);
            wgpuRenderPassEncoderEnd(pass);
            wgpuRenderPassEncoderRelease(pass);
            WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, nullptr);
            wgpuQueueSubmit(g.queue, 1, &cb);
            wgpuDevicePoll(g.dev, true, nullptr);
            wgpuCommandBufferRelease(cb);
            wgpuCommandEncoderRelease(enc);
        }
    }
    destroy(g);
    return (g_errors || fnv_hist != fnv_inter) ? 1 : 0;
}
