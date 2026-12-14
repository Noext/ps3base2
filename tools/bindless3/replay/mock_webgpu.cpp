/* Deterministic offline replay of the WebGPU mirror, for the ffifast check.
 * No GPU, no driver: every wgpu call is answered by a recorder that materialises
 * (a) the ordered draw list, (b) the bytes each draw actually READS through its
 * index/vertex bindings, (c) the staging bytes. Two builds are compared on the
 * read footprint (layout-independent) and on the command stream. */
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
    std::string uniforms;   /* bytes each draw reads through uniform bindings */
    std::string footprint;  /* canonical per-draw uniforms+textures */
};
FrameRec fr;
/* Staging overlay bookkeeping: which ring copy was last overlaid and up to which
 * absolute offset. Reset per frame and whenever the ring buffer changes. */
static uint64_t overlay_ring = 0, overlay_end = 0;

static uint64_t g_next = 1;
struct Hdr { uint64_t id; };
static Hdr* mkh() { auto* h = static_cast<Hdr*>(std::calloc(1, sizeof(Hdr))); h->id = g_next++; return h; }
template <class T> static T* mk() { auto* h = static_cast<T*>(std::calloc(1, sizeof(T))); h->id = g_next++; return h; }
static uint64_t idof(const void* p) { return p ? reinterpret_cast<const Hdr*>(p)->id : 0; }

struct Buf : Hdr {
    std::vector<uint8_t> data;
    std::vector<std::pair<size_t, size_t>> written;
};
static std::vector<Buf*> g_bufs;

struct CB : Hdr { std::string text; };
struct Tex : Hdr { std::string sig; };
struct View : Hdr { uint64_t tex = 0; int dim = 0; };
struct Smp : Hdr { uint64_t h = 0; std::string desc; };
struct BgEnt {
    uint32_t binding = 0;
    int kind = 0;                 /* 1 buffer, 2 view, 3 sampler, 4 arrays */
    uint64_t buf = 0, off = 0, size = 0;
    uint64_t view = 0, smp = 0;
    std::vector<uint64_t> views, samplers;
};
struct Bg : Hdr { std::vector<BgEnt> e; };
static std::map<uint64_t, Tex*> g_texs;
static std::map<uint64_t, View*> g_views;
static std::map<uint64_t, Smp*> g_smps;
static std::map<uint64_t, Bg*> g_bgs;
static std::map<uint64_t, uint64_t> g_bound_bg;                 /* pass -> bind group */
static std::map<uint64_t, std::vector<uint32_t>> g_bound_dyn;   /* pass -> dynamic offsets */
#if defined(REPLAY_FLUSH_STAGING)
/* The backend hands over the PENDING staging window (uniforms, records,
 * geometry). The mock overlays it into its copy of the ring; this is a read, not
 * a queue write, so wbuf/write_bytes stay the production counters. */
extern "C" int wgpu_mock_peek_staging(uint64_t* base, const void** data, WGPUBuffer* ring);
#endif
static Bg* mkb() { auto* b = new Bg(); b->id = g_next++; return b; }
struct Pass : Hdr { uint64_t enc = 0; };

/* Canonical, id-free signature of what a binding exposes: two runs of the same
 * replay must produce identical strings even though object ids differ. */
static std::string view_sig(uint64_t vid) {
    auto it = g_views.find(vid);
    if (it == g_views.end()) return "V?";
    auto tt = g_texs.find(it->second->tex);
    if (tt == g_texs.end()) return "T?";
    return "d" + std::to_string(it->second->dim) + "," + tt->second->sig;
}
static std::string smp_sig(uint64_t sid) {
    auto it = g_smps.find(sid);
    if (it == g_smps.end()) return "S?";
    char b[32];
    std::snprintf(b, sizeof b, "%016llx", (unsigned long long)it->second->h);
    return b;
}

struct Ib { uint64_t buf = 0, off = 0, size = 0; int fmt = -1; };
struct Vb { uint64_t buf = 0, off = 0, size = 0; };
static std::map<uint64_t, Ib> g_ib;                 /* pass id -> index binding */
static std::map<std::pair<uint64_t, uint32_t>, Vb> g_vb;  /* (pass,slot) -> vertex binding */

static std::string* g_enc_text = nullptr;
static bool g_in_pass = false;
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
    overlay_ring = 0;
    overlay_end = 0;

    fr = FrameRec{};
    for (Buf* b : g_bufs) b->written.clear();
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
    for (size_t i = 0; i < d->entryCount; i++) {
        const WGPUBindGroupEntry& de = d->entries[i];
        BgEnt e;
        e.binding = de.binding;
        const WGPUBindGroupEntryExtras* x = nullptr;
        for (WGPUChainedStruct* c = de.nextInChain; c; c = c->next)
            if (c->sType == (WGPUSType)WGPUSType_BindGroupEntryExtras) x = reinterpret_cast<const WGPUBindGroupEntryExtras*>(c);
        if (de.buffer) { e.kind = 1; e.buf = idof(de.buffer); e.off = de.offset; e.size = de.size; }
        else if (x && x->textureViewCount) {
            e.kind = 4;
            for (size_t k = 0; k < x->textureViewCount; k++) e.views.push_back(idof(x->textureViews[k]));
            if (de.textureView) e.view = idof(de.textureView);
        } else if (x && x->samplerCount) {
            e.kind = 4;
            for (size_t k = 0; k < x->samplerCount; k++) e.samplers.push_back(idof(x->samplers[k]));
            if (de.sampler) e.smp = idof(de.sampler);
        } else if (de.textureView) { e.kind = 2; e.view = idof(de.textureView); }
        else if (de.sampler) { e.kind = 3; e.smp = idof(de.sampler); }
        b->e.push_back(e);
    }
    g_bgs[b->id] = b;
    fr.bgcrea++;
    return reinterpret_cast<WGPUBindGroup>(b);
}
WGPUSampler wgpuDeviceCreateSampler(WGPUDevice, WGPUSamplerDescriptor const* d) {
    Smp* s = mk<Smp>();
    char b[256];
    std::snprintf(b, sizeof b, "%d,%d,%d,%d,%d,%d,%.3f,%.3f,%u,%d",
                  int(d->magFilter), int(d->minFilter), int(d->mipmapFilter),
                  int(d->addressModeU), int(d->addressModeV), int(d->addressModeW),
                  double(d->lodMinClamp), double(d->lodMaxClamp), unsigned(d->maxAnisotropy),
                  int(d->compare));
    s->h = fnv(reinterpret_cast<const uint8_t*>(b), std::strlen(b));
    s->desc = b;
    g_smps[s->id] = s;
    return reinterpret_cast<WGPUSampler>(s);
}
WGPUShaderModule wgpuDeviceCreateShaderModule(WGPUDevice, WGPUShaderModuleDescriptor const*) { return reinterpret_cast<WGPUShaderModule>(mkh()); }
WGPURenderPipeline wgpuDeviceCreateRenderPipeline(WGPUDevice, WGPURenderPipelineDescriptor const*) { return reinterpret_cast<WGPURenderPipeline>(mkh()); }
WGPUTexture wgpuDeviceCreateTexture(WGPUDevice, WGPUTextureDescriptor const* d) {
    Tex* t = mk<Tex>();
    char b[128];
    std::snprintf(b, sizeof b, "TEX %ux%ux%u fmt%d usage%u", unsigned(d->size.width), unsigned(d->size.height),
                  unsigned(d->size.depthOrArrayLayers), int(d->format), unsigned(d->usage));
    t->sig = b;
    g_texs[t->id] = t;
    return reinterpret_cast<WGPUTexture>(t);
}
WGPUTextureView wgpuTextureCreateView(WGPUTexture tex, WGPUTextureViewDescriptor const* d) {
    View* v = mk<View>();
    v->tex = idof(tex);
    v->dim = d ? int(d->dimension) : 0;
    g_views[v->id] = v;
    return reinterpret_cast<WGPUTextureView>(v);
}
WGPUBool wgpuAdapterHasFeature(WGPUAdapter, WGPUFeatureName) { return 1; }
WGPUStatus wgpuAdapterGetLimits(WGPUAdapter, WGPULimits*) { return WGPUStatus_Success; }
WGPUStatus wgpuDeviceGetLimits(WGPUDevice, WGPULimits* l) {
    /* The ring is bound whole as a read-only storage buffer (bindings 0 and 1),
     * so the backend asks the device for its real binding-size limit. */
    if (l) l->maxStorageBufferBindingSize = 128ull * 1024ull * 1024ull;
    return WGPUStatus_Success;
}
void wgpuBindGroupLayoutRelease(WGPUBindGroupLayout) {}
void wgpuPipelineLayoutRelease(WGPUPipelineLayout) {}

WGPUBuffer wgpuDeviceCreateBuffer(WGPUDevice, WGPUBufferDescriptor const* d) {
    Buf* b = mk<Buf>();
    b->data.assign(size_t(d->size), 0);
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
    g_in_pass = true;
    fr.pass_begins++;
    return reinterpret_cast<WGPURenderPassEncoder>(p);
}

void wgpuRenderPassEncoderSetPipeline(WGPURenderPassEncoder p, WGPURenderPipeline pipe) {
    bind_enc(reinterpret_cast<Pass*>(p)->enc);
    fr.setpipe++;
    line("PASS %llu SETPIPE %llu", idof(p), idof(pipe));
}
void wgpuRenderPassEncoderSetBindGroup(WGPURenderPassEncoder p, uint32_t group, WGPUBindGroup bg, size_t n, uint32_t const* offs) {
    bind_enc(reinterpret_cast<Pass*>(p)->enc);
    fr.setbg++;
    std::string o;
    for (size_t i = 0; i < n; i++) { o += std::to_string(offs[i]); o.push_back(','); }
    line("PASS %llu SETBG %u %llu n=%zu [%s]", idof(p), group, idof(bg), n, o.c_str());
    g_bound_bg[idof(p)] = idof(bg);
    g_bound_dyn[idof(p)].assign(offs, offs + n);
    /* Legacy uniform stream, kept for the earlier comparisons. A bindless group
     * binds the WHOLE ring at bindings 0 and 1, so hashing those two entries
     * would read 2 x ring per SetBindGroup; the bytes a bindless draw reads are
     * verified through the footprint (record -> uoff -> span), not here. */
    auto it = g_bgs.find(idof(bg));
    if (it == g_bgs.end()) return;
    for (const BgEnt& e : it->second->e) if (e.kind == 4) return;
    char ub[192];
    for (const BgEnt& e : it->second->e) {
        if (e.kind != 1 || e.binding >= 4) continue;
        Buf* b = bufof(e.buf);
        const uint64_t dyn = (e.binding < n) ? offs[e.binding] : 0;
        const uint64_t off = e.off + dyn;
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
#if defined(REPLAY_FLUSH_STAGING)
    /* Overlay the PENDING staging window (uniforms, records, geometry). Only the
     * delta since the previous draw is copied: the window grows monotonically
     * inside a flush, so re-copying it whole would be O(draws * window). */
    {
        uint64_t sbase = 0;
        const void* sdata = nullptr;
        WGPUBuffer sring = nullptr;
        const int n = wgpu_mock_peek_staging(&sbase, &sdata, &sring);
        if (n > 0) {
            Buf* sb = reinterpret_cast<Buf*>(sring);
            if (sb && sb->id != overlay_ring) { overlay_ring = sb->id; overlay_end = 0; }
            const uint64_t end = sbase + uint64_t(n);
            uint64_t from = sbase > overlay_end ? sbase : overlay_end;
            if (sb && end <= sb->data.size()) {
                if (from < end)
                    std::memcpy(sb->data.data() + from,
                                static_cast<const uint8_t*>(sdata) + (from - sbase), size_t(end - from));
                overlay_end = end;
            } else if (sb) err("staging overlay past ring: %llu..%llu > %zu",
                               (unsigned long long)sbase, (unsigned long long)end, sb->data.size());
        }
    }
#endif
    uint64_t pid = idof(p);
    bind_enc(reinterpret_cast<Pass*>(p)->enc);
    fr.draws++;
    line("PASS %llu DRAWIDX %u %u %u %d %u", pid, ic, inst, fi, bv, finst);

    /* The layout-independent footprint: absolute byte offset of the indices this
     * draw reads, and the bytes of every vertex slot it reads. Buffer identity
     * and binding offsets are deliberately left out: the two builds lay the ring
     * out differently, and that is exactly what must not matter. */
    char out[512];
    auto it = g_ib.find(pid);
    if (it == g_ib.end()) {
        err("DrawIndexed without a bound index buffer (pass %llu)", (unsigned long long)pid);
        std::snprintf(out, sizeof out, "DRAW ic=%u inst=%u bv=%d finst=%u IB=none\n", ic, inst, bv, finst);
        fr.reads += out;
        return;
    }
    const Ib& ib = it->second;
    Buf* ibb = bufof(ib.buf);
    const uint64_t esz = (ib.fmt == int(WGPUIndexFormat_Uint16)) ? 2 : 4;
    const uint64_t abs_off = ib.off + uint64_t(fi) * esz;
    const uint64_t need = abs_off + uint64_t(ic) * esz;
    uint64_t ih = 0;
    if (!ibb) err("DrawIndexed: index buffer vanished");
    else if (need > ibb->data.size()) {
        err("DrawIndexed reads %llu..%llu past index buffer %zu (fi=%u ic=%u window=%llu)",
            (unsigned long long)abs_off, (unsigned long long)need, ibb->data.size(), fi, ic,
            (unsigned long long)ib.size);
    } else {
        ih = fnv(ibb->data.data() + abs_off, size_t(uint64_t(ic) * esz));
    }
    std::snprintf(out, sizeof out, "DRAW ic=%u inst=%u bv=%d finst=%u IB n=%llu h=%016llx",
                  ic, inst, bv, finst, (unsigned long long)(uint64_t(ic) * esz), (unsigned long long)ih);
    fr.reads += out;
    for (auto& kv : g_vb) {
        if (kv.first.first != pid) continue;
        const Vb& vb = kv.second;
        Buf* b = bufof(vb.buf);
        uint64_t h = 0;
        if (!b) err("DrawIndexed: vertex buffer slot %u vanished", kv.first.second);
        else if (vb.off + vb.size > b->data.size())
            err("DrawIndexed: vertex slot %u reads past buffer", kv.first.second);
        else h = fnv(b->data.data() + vb.off, size_t(vb.size));
        std::snprintf(out, sizeof out, " VB %u n=%llu h=%016llx", kv.first.second,
                      (unsigned long long)vb.size, (unsigned long long)h);
        fr.reads += out;
    }
    fr.reads += "\n";

    /* ---- canonical per-draw footprint (uniforms + textures) -----------------
     * Both legs are reduced to what a shader READS, independent of object ids
     * and ring placement: the four constant blocks by content and size, and the
     * (view, sampler) pair of all 20 units by canonical texture/sampler state.
     * Bindless resolves the record at firstInstance and the arrays the record
     * indexes; the legacy path reads the single bindings. Same string => same
     * image inputs. */
    std::string fp;
    auto bbit = g_bound_bg.find(pid);
    const Bg* bound = bbit == g_bound_bg.end() ? nullptr : g_bgs[bbit->second];
    auto ent = [&](uint32_t binding) -> const BgEnt* {
        if (!bound) return nullptr;
        for (const BgEnt& e : bound->e) if (e.binding == binding) return &e;
        return nullptr;
    };
    auto hash_span = [&](const char* tag, uint32_t idx, uint64_t b, uint64_t off, uint64_t size) {
        Buf* bb = bufof(b);
        uint64_t h = 0;
        if (!bb) err("footprint: buffer %llu missing", (unsigned long long)b);
        else if (off + size > bb->data.size())
            err("footprint: %s%u reads %llu..%llu past buffer %zu (cst=%llu arena_off=%llu)", tag, idx,
                (unsigned long long)off, (unsigned long long)(off + size), bb->data.size(), (unsigned long long)b, (unsigned long long)off);
        else h = fnv(bb->data.data() + off, size_t(size));
        char lb[128];
        std::snprintf(lb, sizeof lb, "%s%u:%llu:%016llx;", tag, idx, (unsigned long long)size, (unsigned long long)h);
        fp += lb;
    };
    bool is_bindless = false;
    if (bound) for (const BgEnt& e : bound->e) if (e.kind == 4) { is_bindless = true; break; }
    if (is_bindless) {
        const BgEnt* rec = ent(0);
        const BgEnt* cst = ent(1);
        /* 16 uvec4 = 256 B per record: the ring's 256-byte alignment makes the
         * record index exactly firstInstance = byte offset / 256. */
        uint8_t rb[256] = {0};
        bool have = false;
        if (rec && rec->kind == 1) {
            Buf* bb = bufof(rec->buf);
            const uint64_t off = rec->off + uint64_t(finst) * 256ull;
            if (bb && off + 256 <= bb->data.size()) { std::memcpy(rb, bb->data.data() + off, 256); have = true; }
            else err("footprint: record %u out of range (buf=%llu off=%llu size=%llu)", finst, (unsigned long long)rec->buf, (unsigned long long)rec->off, (unsigned long long)rec->size);
        }
        if (!have) fp += "REC-missing;";
        else {
            uint32_t uoff[4], usize[4], t0[16], t1[16];
            std::memcpy(uoff, rb, 16); std::memcpy(usize, rb + 16, 16);
            std::memcpy(t0, rb + 32, 64); std::memcpy(t1, rb + 96, 64);
            if (cst && cst->kind == 1)
                for (int b = 0; b < 4; b++) hash_span("U", uint32_t(b), cst->buf, cst->off + uoff[b], usize[b]);
            else fp += "U-missing;";
            auto slot = [&](int stage, uint32_t u) {
                const uint32_t base = (stage == 0 ? 16u : 32u) + u;
                const uint32_t sbase = (stage == 0 ? 80u : 96u) + u;
                const BgEnt* te = ent(base);
                const BgEnt* se = ent(sbase);
                const uint32_t sl = stage == 0 ? t0[u] : t1[u];
                if (te && te->kind == 4 && sl < te->views.size())
                    fp += "T" + std::to_string(stage) + std::to_string(u) + ":" + view_sig(te->views[sl]) + ";";
                else fp += "T-missing;";
                if (se && se->kind == 4 && sl < se->samplers.size())
                    fp += "S" + std::to_string(stage) + std::to_string(u) + ":" + smp_sig(se->samplers[sl]) + ";";
                else fp += "S-missing;";
            };
            for (uint32_t u = 0; u < 4; u++) slot(0, u);
            for (uint32_t u = 0; u < 16; u++) slot(1, u);
        }
    } else {
        const std::vector<uint32_t>& dyn = g_bound_dyn[pid];
        for (int b = 0; b < 4; b++) {
            const BgEnt* e = ent(uint32_t(b));
            if (!e || e->kind != 1) { fp += "U-missing;"; continue; }
            const uint64_t d = (size_t(b) < dyn.size()) ? dyn[b] : 0;
            hash_span("U", uint32_t(b), e->buf, e->off + d, e->size);
        }
        auto one = [&](int stage, uint32_t u) {
            const uint32_t base = (stage == 0 ? 16u : 32u) + u;
            const uint32_t sbase = (stage == 0 ? 80u : 96u) + u;
            const BgEnt* te = ent(base);
            const BgEnt* se = ent(sbase);
            if (te && te->kind == 2) fp += "T" + std::to_string(stage) + std::to_string(u) + ":" + view_sig(te->view) + ";";
            else fp += "T-missing;";
            if (se && se->kind == 3) fp += "S" + std::to_string(stage) + std::to_string(u) + ":" + smp_sig(se->smp) + ";";
            else fp += "S-missing;";
        };
        for (uint32_t u = 0; u < 4; u++) one(0, u);
        for (uint32_t u = 0; u < 16; u++) one(1, u);
    }
    fr.footprint += fp + "\n";
}
void wgpuRenderPassEncoderEnd(WGPURenderPassEncoder p) {
    bind_enc(reinterpret_cast<Pass*>(p)->enc);
    line("PASS %llu END", idof(p));
    fr.pass_ends++;
    g_in_pass = false;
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
void wgpuCommandEncoderCopyTextureToBuffer(WGPUCommandEncoder enc, WGPUTexelCopyTextureInfo const*, WGPUTexelCopyBufferInfo const*, WGPUExtent3D const*) { bind_enc(idof(enc)); line("COPYT2B"); }
void wgpuCommandEncoderCopyTextureToTexture(WGPUCommandEncoder enc, WGPUTexelCopyTextureInfo const*, WGPUTexelCopyTextureInfo const*, WGPUExtent3D const*) { bind_enc(idof(enc)); line("COPYT2T"); }

void wgpuQueueSubmit(WGPUQueue, size_t n, WGPUCommandBuffer const* cbs) {
    fr.submits++;
    if (n > fr.max_cbs) fr.max_cbs = n;
    for (size_t i = 0; i < n; i++) fr.cmds += reinterpret_cast<CB*>(cbs[i])->text;
}
void wgpuQueueWriteBuffer(WGPUQueue, WGPUBuffer h, uint64_t off, void const* data, size_t size) {
    Buf* b = reinterpret_cast<Buf*>(h);
    if (off + size > b->data.size()) b->data.resize(size_t(off + size), 0);
    for (auto& r : b->written) if (off < r.second && r.first < off + size) { fr.overlap++; break; }
    b->written.push_back({size_t(off), size_t(off + size)});
    std::memcpy(b->data.data() + off, data, size);
    fr.writes++;
    fr.write_bytes += size;
}
void wgpuQueueWriteTexture(WGPUQueue, WGPUTexelCopyTextureInfo const* dst, void const* data, size_t size, WGPUTexelCopyBufferLayout const*, WGPUExtent3D const* ext) {
    fr.wtex++;
    uint64_t h = fnv(static_cast<const uint8_t*>(data), size);
    Tex* t = dst ? g_texs[idof(dst->texture)] : nullptr;
    if (t) {
        char b[160];
        std::snprintf(b, sizeof b, " W(mip%u,%llux%llu,%zu,%016llx)", unsigned(dst->mipLevel),
                      (unsigned long long)(ext ? ext->width : 0), (unsigned long long)(ext ? ext->height : 0),
                      size, (unsigned long long)h);
        t->sig += b;
    }
    char buf[80];
    std::snprintf(buf, sizeof buf, "WTEX %zu %016llx\n", size, (unsigned long long)h);
    fr.cmds += buf;
}

WGPUFuture wgpuQueueOnSubmittedWorkDone(WGPUQueue, WGPUQueueWorkDoneCallbackInfo ci) { ci.callback(WGPUQueueWorkDoneStatus_Success, WGPUStringView{nullptr, 0}, ci.userdata1, ci.userdata2); return WGPUFuture{3}; }
WGPUFuture wgpuBufferMapAsync(WGPUBuffer, WGPUMapMode, size_t, size_t, WGPUBufferMapCallbackInfo ci) { ci.callback(WGPUMapAsyncStatus_Success, WGPUStringView{nullptr, 0}, ci.userdata1, ci.userdata2); return WGPUFuture{4}; }
void const* wgpuBufferGetConstMappedRange(WGPUBuffer h, size_t off, size_t) { return reinterpret_cast<Buf*>(h)->data.data() + off; }
void* wgpuBufferGetMappedRange(WGPUBuffer h, size_t off, size_t) { return reinterpret_cast<Buf*>(h)->data.data() + off; }
void wgpuBufferUnmap(WGPUBuffer) {}

void wgpuBufferRelease(WGPUBuffer) {}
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
