/* Deterministic offline replay of the WebGPU mirror.
 *
 * No GPU, no driver: every wgpu call is answered by a recorder that
 * materialises (a) the ordered draw list, (b) the bytes each draw actually
 * READS through its index/vertex/uniform bindings, (c) the published image.
 *
 * TIMING IS THE POINT. A real GPU reads a buffer at EXECUTION time, i.e. when
 * the command buffer is submitted -- after the staging writes that preceded
 * the submit. The recorder therefore stores each draw's bindings and resolves
 * the hashes in wgpuQueueSubmit, not in DrawIndexed. Resolving at record time
 * made the historic arm read zeros on the first frame (its bytes only land at
 * the pre-submit flush) while a direct-write arm read them immediately: that
 * artefact, not a semantic difference, is what an eager recorder reports.
 *
 * The WebGPU rules the ring code must respect are ENFORCED here, because a
 * real device would only enforce them by refusing or by showing a wrong frame:
 *   - a mapped buffer may not be bound or drawn (mapped_in_use);
 *   - a mapped buffer may not receive QueueWriteBuffer;
 *   - a released buffer must not be written again (written_after_release),
 *     which is exactly "the retired ring is never touched again".
 *
 * Adapted from the ffifast replay harness of the same tree; test-only
 * material, links no shipped symbol (PS3BASE_WGPU_MOCK). */
#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace replay {

struct FrameRec {
    std::string cmds;        /* command text, in submission order */
    std::string reads;       /* one line per draw: the bytes it reads, hashed */
    uint64_t writes = 0, write_bytes = 0, submits = 0, finishes = 0;
    uint64_t pass_begins = 0, pass_ends = 0, draws = 0, overlap = 0, max_cbs = 0, wtex = 0;
    uint64_t setib = 0, setvb = 0, setpipe = 0, setbg = 0, errors = 0, lost = 0;
    uint64_t bgcrea = 0;
    uint64_t mapped_in_use = 0, written_after_release = 0, released_mapped = 0;
    std::string uniforms;   /* bytes each draw reads through uniform bindings */
};
FrameRec fr;

static uint64_t g_next = 1;
struct Hdr { uint64_t id; };
static Hdr* mkh() { auto* h = static_cast<Hdr*>(std::calloc(1, sizeof(Hdr))); h->id = g_next++; return h; }
template <class T> static T* mk() { auto* h = static_cast<T*>(std::calloc(1, sizeof(T))); h->id = g_next++; return h; }
static uint64_t idof(const void* p) { return p ? reinterpret_cast<const Hdr*>(p)->id : 0; }

struct Buf : Hdr {
    std::vector<uint8_t> data;
    std::vector<std::pair<size_t, size_t>> written;
    bool mapped = false;
    bool released = false;
};
static std::vector<Buf*> g_bufs;

struct CB : Hdr { std::string text; };
struct Bg : Hdr { std::vector<WGPUBindGroupEntry> e; };
static std::map<uint64_t, Bg*> g_bgs;
static Bg* mkb() { auto* b = new Bg(); b->id = g_next++; return b; }
struct Pass : Hdr { uint64_t enc = 0; };

struct Ib { uint64_t buf = 0, off = 0, size = 0; int fmt = -1; };
struct Vb { uint64_t buf = 0, off = 0, size = 0; };
static std::map<uint64_t, Ib> g_ib;                 /* pass id -> index binding */
static std::map<std::pair<uint64_t, uint32_t>, Vb> g_vb;  /* (pass,slot) -> vertex binding */
struct BoundBg { uint64_t id = 0; std::vector<uint32_t> dyn; };
static std::map<std::pair<uint64_t, uint32_t>, BoundBg> g_bgb; /* (pass,group) -> bg */

/* A draw recorded but not executed yet: resolved in wgpuQueueSubmit. */
struct PendingDraw {
    uint64_t pid = 0;
    uint32_t ic = 0, inst = 0, fi = 0, finst = 0;
    int32_t bv = 0;
    Ib ib;
    bool has_ib = false;
    std::vector<std::pair<uint32_t, Vb>> vb;
    std::vector<std::pair<uint32_t, BoundBg>> bgs;
};
static std::vector<PendingDraw> g_pending;

/* A texture->buffer copy recorded but not executed yet. */
struct PendingCopy { Buf* buf = nullptr; uint32_t w = 0, h = 0; uint64_t pitch = 0; };
static std::vector<PendingCopy> g_copies;

static std::string* g_enc_text = nullptr;
static WGPUInstance g_inst = nullptr;
static WGPUAdapter g_adapter = nullptr;
static WGPUDevice g_device = nullptr;
static WGPUQueue g_queue = nullptr;

static void err(const char* what, ...) {
    char buf[512];
    va_list ap; va_start(ap, what);
    std::vsnprintf(buf, sizeof buf, what, ap);
    va_end(ap);
    fr.errors++;
    std::fprintf(stderr, "replay: ERROR %s\n", buf);
}

static void line(const char* fmt, ...) {
    if (!g_enc_text) return;
    char buf[512];
    va_list ap; va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    g_enc_text->append(buf);
    g_enc_text->push_back('\n');
}

static Buf* bufof(uint64_t id) {
    for (Buf* b : g_bufs) if (b->id == id) return b;
    return nullptr;
}

/* FNV-1a over exactly the bytes a binding exposes. */
static uint64_t fnv(const uint8_t* p, size_t n) {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}

void reset_frame() {
    fr = FrameRec{};
    for (Buf* b : g_bufs) b->written.clear();
    g_pending.clear();
    g_copies.clear();
}

std::string staging() {
    std::string out;
    char hdr[96];
    for (Buf* b : g_bufs) {
        if (b->data.empty()) continue;
        std::snprintf(hdr, sizeof hdr, "BUF %llu %zu\n", (unsigned long long)b->id, b->data.size());
        out += hdr;
        out.append(reinterpret_cast<const char*>(b->data.data()), b->data.size());
    }
    return out;
}

/* Executed at submit: the bytes the GPU would read for one recorded draw. */
static void resolve_draw(const PendingDraw& d) {
    char out[512];
    uint64_t ih = 0;
    if (!d.has_ib) {
        err("DrawIndexed without a bound index buffer (pass %llu)", (unsigned long long)d.pid);
        std::snprintf(out, sizeof out, "DRAW ic=%u inst=%u bv=%d finst=%u IB=none\n", d.ic, d.inst, d.bv, d.finst);
        fr.reads += out;
        return;
    }
    const Ib& ib = d.ib;
    Buf* ibb = bufof(ib.buf);
    const uint64_t esz = (ib.fmt == int(WGPUIndexFormat_Uint16)) ? 2 : 4;
    const uint64_t abs_off = ib.off + uint64_t(d.fi) * esz;
    const uint64_t need = abs_off + uint64_t(d.ic) * esz;
    if (!ibb) err("DrawIndexed: index buffer vanished");
    else if (need > ibb->data.size()) {
        err("DrawIndexed reads %llu..%llu past index buffer %zu (fi=%u ic=%u window=%llu)",
            (unsigned long long)abs_off, (unsigned long long)need, ibb->data.size(), d.fi, d.ic,
            (unsigned long long)ib.size);
    } else {
        ih = fnv(ibb->data.data() + abs_off, size_t(uint64_t(d.ic) * esz));
    }
    std::snprintf(out, sizeof out, "DRAW ic=%u inst=%u bv=%d finst=%u IB n=%llu h=%016llx",
                  d.ic, d.inst, d.bv, d.finst, (unsigned long long)(uint64_t(d.ic) * esz), (unsigned long long)ih);
    fr.reads += out;
    for (const auto& kv : d.vb) {
        const Vb& vb = kv.second;
        Buf* b = bufof(vb.buf);
        uint64_t h = 0;
        if (!b) err("DrawIndexed: vertex buffer slot %u vanished", kv.first);
        else if (vb.off + vb.size > b->data.size())
            err("DrawIndexed: vertex slot %u reads past buffer", kv.first);
        else h = fnv(b->data.data() + vb.off, size_t(vb.size));
        std::snprintf(out, sizeof out, " VB %u n=%llu h=%016llx", kv.first,
                      (unsigned long long)vb.size, (unsigned long long)h);
        fr.reads += out;
    }
    fr.reads += "\n";

    /* Uniform-read footprint: entry.offset + dynamicOffset, per binding. */
    char ub[192];
    for (const auto& bgkv : d.bgs) {
        auto it = g_bgs.find(bgkv.second.id);
        if (it == g_bgs.end()) continue;
        for (const WGPUBindGroupEntry& e : it->second->e) {
            if (!e.buffer) continue;
            Buf* b = reinterpret_cast<Buf*>(e.buffer);
            const uint64_t dyn = (e.binding < bgkv.second.dyn.size()) ? bgkv.second.dyn[e.binding] : 0;
            const uint64_t off = e.offset + dyn;
            if (!b) { err("uniform binding %u has no buffer", e.binding); continue; }
            if (off + e.size > b->data.size()) {
                err("uniform binding %u reads %llu..%llu past buffer %zu", e.binding,
                    (unsigned long long)off, (unsigned long long)(off + e.size), b->data.size());
                continue;
            }
            const uint64_t h = fnv(b->data.data() + off, size_t(e.size));
            std::snprintf(ub, sizeof ub, "U %u %llu %016llx\n", e.binding,
                          (unsigned long long)e.size, (unsigned long long)h);
            fr.uniforms += ub;
        }
    }
}

static void check_unmapped(const PendingDraw& d) {
    /* Au submit, tout buffer lu par un draw doit etre DEMAPPE : un segment
     * encore mappe serait lu par le GPU avec des octets non verses. C'est le
     * "mappedAtCreation non demappe" que ce rejeu doit interdire. */
    auto check = [](uint64_t id, const char* what) {
        Buf* b = bufof(id);
        if (b && b->mapped) { fr.mapped_in_use++; err("%s: buffer still MAPPED at submit", what); }
        if (b && b->released) { fr.written_after_release++; err("%s: buffer RELEASED before submit", what); }
    };
    if (d.has_ib) check(d.ib.buf, "index");
    for (const auto& kv : d.vb) check(kv.second.buf, "vertex");
    for (const auto& bgkv : d.bgs) {
        auto it = g_bgs.find(bgkv.second.id);
        if (it == g_bgs.end()) continue;
        for (const WGPUBindGroupEntry& e : it->second->e) if (e.buffer) check(idof(e.buffer), "uniform");
    }
}

static void flush_pending() {
    for (const PendingDraw& d : g_pending) { check_unmapped(d); resolve_draw(d); }
    g_pending.clear();
    /* L'image publiee est une projection deterministe des octets lus par la
     * trame (le mock n'a pas de rasteriseur). */
    for (PendingCopy& c : g_copies) {
        if (!c.buf) continue;
        uint64_t st = 1469598103934665603ull;
        for (unsigned char ch : fr.reads) { st ^= ch; st *= 1099511628211ull; }
        c.buf->data.resize(size_t(c.pitch * c.h), 0);
        for (uint32_t y = 0; y < c.h; y++) {
            for (uint32_t x = 0; x < c.w; x++) {
                st ^= (uint64_t(x) << 32) | y;
                st *= 1099511628211ull;
                uint8_t* p = &c.buf->data[size_t(y) * size_t(c.pitch) + size_t(x) * 4];
                p[0] = uint8_t(st);
                p[1] = uint8_t(st >> 8);
                p[2] = uint8_t(st >> 16);
                p[3] = 255;
            }
        }
    }
    g_copies.clear();
}

}  // namespace replay

using namespace replay;

extern "C" {

WGPUInstance wgpuCreateInstance(WGPUInstanceDescriptor const*) { return reinterpret_cast<WGPUInstance>(mkh()); }

WGPUFuture wgpuInstanceRequestAdapter(WGPUInstance, WGPURequestAdapterOptions const*, WGPURequestAdapterCallbackInfo ci) {
    if (!g_adapter) g_adapter = reinterpret_cast<WGPUAdapter>(mkh());
    ci.callback(WGPURequestAdapterStatus_Success, g_adapter, WGPUStringView{nullptr, 0}, ci.userdata1, ci.userdata2);
    return WGPUFuture{1};
}
void wgpuInstanceProcessEvents(WGPUInstance) {}
WGPUStatus wgpuAdapterGetInfo(WGPUAdapter, WGPUAdapterInfo* info) { *info = WGPUAdapterInfo{}; return WGPUStatus_Success; }
void wgpuAdapterInfoFreeMembers(WGPUAdapterInfo) {}

WGPUFuture wgpuAdapterRequestDevice(WGPUAdapter, WGPUDeviceDescriptor const*, WGPURequestDeviceCallbackInfo ci) {
    if (!g_device) g_device = reinterpret_cast<WGPUDevice>(mkh());
    ci.callback(WGPURequestDeviceStatus_Success, g_device, WGPUStringView{nullptr, 0}, ci.userdata1, ci.userdata2);
    return WGPUFuture{2};
}

WGPUQueue wgpuDeviceGetQueue(WGPUDevice) { if (!g_queue) g_queue = reinterpret_cast<WGPUQueue>(mkh()); return g_queue; }
WGPUBool wgpuDevicePoll(WGPUDevice, WGPUBool, WGPUSubmissionIndex const*) { return 1; }

WGPUBindGroupLayout wgpuDeviceCreateBindGroupLayout(WGPUDevice, WGPUBindGroupLayoutDescriptor const*) { return reinterpret_cast<WGPUBindGroupLayout>(mkh()); }
WGPUPipelineLayout wgpuDeviceCreatePipelineLayout(WGPUDevice, WGPUPipelineLayoutDescriptor const*) { return reinterpret_cast<WGPUPipelineLayout>(mkh()); }
WGPUBindGroup wgpuDeviceCreateBindGroup(WGPUDevice, WGPUBindGroupDescriptor const* d) {
    Bg* b = mkb();
    b->e.assign(d->entries, d->entries + d->entryCount);
    g_bgs[b->id] = b;
    fr.bgcrea++;
    return reinterpret_cast<WGPUBindGroup>(b);
}
WGPUSampler wgpuDeviceCreateSampler(WGPUDevice, WGPUSamplerDescriptor const*) { return reinterpret_cast<WGPUSampler>(mkh()); }
WGPUShaderModule wgpuDeviceCreateShaderModule(WGPUDevice, WGPUShaderModuleDescriptor const*) { return reinterpret_cast<WGPUShaderModule>(mkh()); }
WGPURenderPipeline wgpuDeviceCreateRenderPipeline(WGPUDevice, WGPURenderPipelineDescriptor const*) { return reinterpret_cast<WGPURenderPipeline>(mkh()); }
WGPUTexture wgpuDeviceCreateTexture(WGPUDevice, WGPUTextureDescriptor const*) { return reinterpret_cast<WGPUTexture>(mkh()); }
WGPUTextureView wgpuTextureCreateView(WGPUTexture, WGPUTextureViewDescriptor const*) { return reinterpret_cast<WGPUTextureView>(mkh()); }

WGPUBuffer wgpuDeviceCreateBuffer(WGPUDevice, WGPUBufferDescriptor const* d) {
    Buf* b = mk<Buf>();
    b->data.assign(size_t(d->size), 0);
    b->mapped = d->mappedAtCreation;
    g_bufs.push_back(b);
    return reinterpret_cast<WGPUBuffer>(b);
}

WGPUCommandEncoder wgpuDeviceCreateCommandEncoder(WGPUDevice, WGPUCommandEncoderDescriptor const*) {
    return reinterpret_cast<WGPUCommandEncoder>(mkh());
}

static std::map<uint64_t, std::string> g_texts;

static void bind_enc(uint64_t enc) { g_enc_text = &g_texts[enc]; }

WGPURenderPassEncoder wgpuCommandEncoderBeginRenderPass(WGPUCommandEncoder enc, WGPURenderPassDescriptor const*) {
    Pass* p = mk<Pass>();
    p->enc = idof(enc);
    fr.pass_begins++;
    return reinterpret_cast<WGPURenderPassEncoder>(p);
}

void wgpuRenderPassEncoderSetPipeline(WGPURenderPassEncoder p, WGPURenderPipeline pipe) {
    bind_enc(reinterpret_cast<Pass*>(p)->enc);
    fr.setpipe++;
    line("PASS %llu SETPIPE %llu", idof(p), idof(pipe));
}
void wgpuRenderPassEncoderSetBindGroup(WGPURenderPassEncoder p, uint32_t group, WGPUBindGroup bg, size_t n, uint32_t const* offs) {
    const uint64_t pid = idof(p);
    bind_enc(reinterpret_cast<Pass*>(p)->enc);
    fr.setbg++;
    std::string o;
    for (size_t i = 0; i < n; i++) { o += std::to_string(offs[i]); o.push_back(','); }
    line("PASS %llu SETBG %u %llu n=%zu [%s]", pid, group, idof(bg), n, o.c_str());
    BoundBg b;
    b.id = idof(bg);
    if (offs && n) b.dyn.assign(offs, offs + n);
    g_bgb[{pid, group}] = b;
}
void wgpuRenderPassEncoderSetVertexBuffer(WGPURenderPassEncoder p, uint32_t slot, WGPUBuffer b, uint64_t off, uint64_t size) {
    uint64_t pid = idof(p);
    bind_enc(reinterpret_cast<Pass*>(p)->enc);
    fr.setvb++;
    Buf* buf = reinterpret_cast<Buf*>(b);
    if (!buf) err("SetVertexBuffer slot %u null", slot);
    else if (off + size > buf->data.size())
        err("SetVertexBuffer slot %u off=%llu size=%llu > buffer %zu", slot,
            (unsigned long long)off, (unsigned long long)size, buf->data.size());
    g_vb[{pid, slot}] = Vb{idof(b), off, size};
    line("PASS %llu SETVB %u %llu %llu %llu", pid, slot, idof(b), (unsigned long long)off, (unsigned long long)size);
}
void wgpuRenderPassEncoderSetIndexBuffer(WGPURenderPassEncoder p, WGPUBuffer b, WGPUIndexFormat f, uint64_t off, uint64_t size) {
    uint64_t pid = idof(p);
    bind_enc(reinterpret_cast<Pass*>(p)->enc);
    fr.setib++;
    Buf* buf = reinterpret_cast<Buf*>(b);
    if (!buf) err("SetIndexBuffer null");
    else if (off + size > buf->data.size())
        err("SetIndexBuffer off=%llu size=%llu > buffer %zu", (unsigned long long)off,
            (unsigned long long)size, buf->data.size());
    g_ib[pid] = Ib{idof(b), off, size, int(f)};
    line("PASS %llu SETIB %llu %d %llu %llu", pid, idof(b), int(f), (unsigned long long)off, (unsigned long long)size);
}
void wgpuRenderPassEncoderSetBlendConstant(WGPURenderPassEncoder p, WGPUColor const* c) {
    bind_enc(reinterpret_cast<Pass*>(p)->enc);
    line("PASS %llu BLEND %.9g %.9g %.9g %.9g", idof(p), double(c->r), double(c->g), double(c->b), double(c->a));
}
void wgpuRenderPassEncoderDraw(WGPURenderPassEncoder p, uint32_t v, uint32_t i, uint32_t fv, uint32_t fi) {
    bind_enc(reinterpret_cast<Pass*>(p)->enc);
    fr.draws++;
    line("PASS %llu DRAW %u %u %u %u", idof(p), v, i, fv, fi);
}
void wgpuRenderPassEncoderDrawIndexed(WGPURenderPassEncoder p, uint32_t ic, uint32_t inst, uint32_t fi, int32_t bv, uint32_t finst) {
    const uint64_t pid = idof(p);
    bind_enc(reinterpret_cast<Pass*>(p)->enc);
    fr.draws++;
    line("PASS %llu DRAWIDX %u %u %u %d %u", pid, ic, inst, fi, bv, finst);
    /* Record the bindings now, resolve the BYTES at submit: a GPU reads at
     * execution time, after the staging writes that precede the submit. */
    PendingDraw d;
    d.pid = pid;
    d.ic = ic; d.inst = inst; d.fi = fi; d.finst = finst; d.bv = bv;
    auto it = g_ib.find(pid);
    if (it != g_ib.end()) { d.ib = it->second; d.has_ib = true; }
    for (const auto& kv : g_vb) if (kv.first.first == pid) d.vb.push_back({kv.first.second, kv.second});
    for (const auto& kv : g_bgb) if (kv.first.first == pid) d.bgs.push_back({kv.first.second, kv.second});
    const bool has_ib = d.has_ib;
    g_pending.push_back(std::move(d));
    if (!has_ib) err("DrawIndexed without a bound index buffer (pass %llu)", (unsigned long long)pid);
}
void wgpuRenderPassEncoderEnd(WGPURenderPassEncoder p) {
    bind_enc(reinterpret_cast<Pass*>(p)->enc);
    line("PASS %llu END", idof(p));
    fr.pass_ends++;
}
void wgpuRenderPassEncoderRelease(WGPURenderPassEncoder) {}

WGPUCommandBuffer wgpuCommandEncoderFinish(WGPUCommandEncoder enc, WGPUCommandBufferDescriptor const*) {
    CB* cb = mk<CB>();
    uint64_t id = idof(enc);
    auto it = g_texts.find(id);
    if (it != g_texts.end()) { cb->text = it->second; it->second.clear(); }
    fr.finishes++;
    return reinterpret_cast<WGPUCommandBuffer>(cb);
}
void wgpuCommandEncoderRelease(WGPUCommandEncoder) {}
void wgpuCommandEncoderCopyTextureToBuffer(WGPUCommandEncoder enc, WGPUTexelCopyTextureInfo const*,
                                           WGPUTexelCopyBufferInfo const* dst, WGPUExtent3D const* size) {
    bind_enc(idof(enc));
    line("COPYT2B");
    PendingCopy c;
    if (!dst || !size) return;
    c.buf = reinterpret_cast<Buf*>(dst->buffer);
    c.w = size->width ? size->width : 1;
    c.h = size->height ? size->height : 1;
    c.pitch = dst->layout.bytesPerRow ? dst->layout.bytesPerRow : uint64_t(c.w) * 4;
    g_copies.push_back(c);
}
void wgpuCommandEncoderCopyTextureToTexture(WGPUCommandEncoder enc, WGPUTexelCopyTextureInfo const*, WGPUTexelCopyTextureInfo const*, WGPUExtent3D const*) { bind_enc(idof(enc)); line("COPYT2T"); }

void wgpuQueueSubmit(WGPUQueue, size_t n, WGPUCommandBuffer const* cbs) {
    fr.submits++;
    if (n > fr.max_cbs) fr.max_cbs = n;
    for (size_t i = 0; i < n; i++) fr.cmds += reinterpret_cast<CB*>(cbs[i])->text;
    flush_pending();
}
void wgpuQueueWriteBuffer(WGPUQueue, WGPUBuffer h, uint64_t off, void const* data, size_t size) {
    Buf* b = reinterpret_cast<Buf*>(h);
    if (b->mapped) { fr.mapped_in_use++; err("QueueWriteBuffer into a MAPPED buffer"); }
    if (b->released) { fr.written_after_release++; err("QueueWriteBuffer into a RELEASED buffer"); }
    if (off + size > b->data.size()) b->data.resize(size_t(off + size), 0);
    for (auto& r : b->written) if (off < r.second && r.first < off + size) { fr.overlap++; break; }
    b->written.push_back({size_t(off), size_t(off + size)});
    std::memcpy(b->data.data() + off, data, size);
    fr.writes++;
    fr.write_bytes += size;
}
void wgpuQueueWriteTexture(WGPUQueue, WGPUTexelCopyTextureInfo const*, void const* data, size_t size, WGPUTexelCopyBufferLayout const*, WGPUExtent3D const*) { fr.wtex++; uint64_t h = 1469598103934665603ull; const uint8_t* p = static_cast<const uint8_t*>(data); for (size_t i = 0; i < size; i++) { h ^= p[i]; h *= 1099511628211ull; } char buf[64]; std::snprintf(buf, sizeof buf, "WTEX %zu %016llx\n", size, (unsigned long long)h); fr.cmds += buf; }

WGPUFuture wgpuQueueOnSubmittedWorkDone(WGPUQueue, WGPUQueueWorkDoneCallbackInfo ci) { ci.callback(WGPUQueueWorkDoneStatus_Success, WGPUStringView{nullptr, 0}, ci.userdata1, ci.userdata2); return WGPUFuture{3}; }
WGPUFuture wgpuBufferMapAsync(WGPUBuffer, WGPUMapMode, size_t, size_t, WGPUBufferMapCallbackInfo ci) { ci.callback(WGPUMapAsyncStatus_Success, WGPUStringView{nullptr, 0}, ci.userdata1, ci.userdata2); return WGPUFuture{4}; }
void const* wgpuBufferGetConstMappedRange(WGPUBuffer h, size_t off, size_t) { return reinterpret_cast<Buf*>(h)->data.data() + off; }
void* wgpuBufferGetMappedRange(WGPUBuffer h, size_t off, size_t) {
    Buf* b = reinterpret_cast<Buf*>(h);
    if (b->released) { fr.written_after_release++; err("GetMappedRange on a RELEASED buffer"); }
    b->mapped = true;
    return b->data.data() + off;
}
void wgpuBufferUnmap(WGPUBuffer h) {
    Buf* b = reinterpret_cast<Buf*>(h);
    if (b) b->mapped = false;
}

void wgpuBufferRelease(WGPUBuffer h) {
    Buf* b = reinterpret_cast<Buf*>(h);
    if (!b) return;
    if (b->mapped) fr.released_mapped++;
    b->mapped = false;
    b->released = true;
}
void wgpuBindGroupRelease(WGPUBindGroup) {}
void wgpuCommandBufferRelease(WGPUCommandBuffer) {}
void wgpuRenderPipelineRelease(WGPURenderPipeline) {}
void wgpuShaderModuleRelease(WGPUShaderModule) {}
void wgpuTextureRelease(WGPUTexture) {}
void wgpuTextureViewRelease(WGPUTextureView) {}

WGPUStatus wgpuSurfaceGetCapabilities(WGPUSurface, WGPUAdapter, WGPUSurfaceCapabilities* caps) { *caps = WGPUSurfaceCapabilities{}; return WGPUStatus_Error; }
void wgpuSurfaceConfigure(WGPUSurface, WGPUSurfaceConfiguration const*) {}
void wgpuSurfaceGetCurrentTexture(WGPUSurface, WGPUSurfaceTexture* st) { *st = WGPUSurfaceTexture{}; }
WGPUStatus wgpuSurfacePresent(WGPUSurface) { return WGPUStatus_Error; }
}  // extern "C"
