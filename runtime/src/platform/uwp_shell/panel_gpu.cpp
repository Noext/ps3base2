/* The shell's GPU side: it owns the panel and the swapchain.
 *
 * WHY THE SHELL AND NOT THE RUNTIME: configuring a SwapChainPanel swapchain from
 * the runtime aborts inside wgpu (wgpuSurfaceConfigure+0x185, measured on the
 * console). So the shell holds the surface and the runtime's finished frames are
 * copied into it.
 */
#include "grove_gpu.h"
#include <cstring>
#include <cstdio>

extern "C" void grove_log_appdata(const char* text);

namespace {
WGPUInstance instance = nullptr;
WGPUSurface surface = nullptr;
WGPUAdapter adapter = nullptr;
WGPUDevice device = nullptr;
WGPUQueue queue = nullptr;
bool adapter_done = false;
bool device_done = false;
bool configured_late = false;

void on_adapter(WGPURequestAdapterStatus status, WGPUAdapter a, WGPUStringView, void*, void*) {
    if (status == WGPURequestAdapterStatus_Success) adapter = a;
    adapter_done = true;
}

void on_device(WGPURequestDeviceStatus status, WGPUDevice d, WGPUStringView, void*, void*) {
    if (status == WGPURequestDeviceStatus_Success) device = d;
    device_done = true;
}

/* Ten frames of unmistakable colour so the surface is proven before the runtime
 * has anything to show. It stops quickly: painting over the runtime's frames is
 * exactly the mistake that hid them for several rounds. */
DWORD WINAPI orange_thread(LPVOID) {
    for (int frame = 0; frame < 10; ++frame) {
        WGPUSurfaceTexture st{};
        wgpuSurfaceGetCurrentTexture(surface, &st);
        if (!st.texture) { Sleep(16); continue; }
        WGPUTextureView view = wgpuTextureCreateView(st.texture, nullptr);
        WGPURenderPassColorAttachment ca{};
        ca.view = view;
        ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        ca.loadOp = WGPULoadOp_Clear;
        ca.storeOp = WGPUStoreOp_Store;
        ca.clearValue = {1.0, 0.45, 0.0, 1.0};
        WGPURenderPassDescriptor pass{};
        pass.colorAttachmentCount = 1;
        pass.colorAttachments = &ca;
        WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(device, nullptr);
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &pass);
        wgpuRenderPassEncoderEnd(rp);
        WGPUCommandBuffer cmds = wgpuCommandEncoderFinish(enc, nullptr);
        wgpuQueueSubmit(queue, 1, &cmds);
        wgpuSurfacePresent(surface);
        wgpuCommandBufferRelease(cmds);
        wgpuRenderPassEncoderRelease(rp);
        wgpuCommandEncoderRelease(enc);
        wgpuTextureViewRelease(view);
        wgpuTextureRelease(st.texture);
    }
    grove_log_appdata("gpu: shell stops drawing, the runtime owns the panel");
    return 0;
}
}  // namespace

void grove_gpu_start(void* panel_native) {
    WGPUInstanceDescriptor idesc = WGPU_INSTANCE_DESCRIPTOR_INIT;
    instance = wgpuCreateInstance(&idesc);
    if (!instance) { grove_log_appdata("gpu: no instance"); return; }
    grove_log_appdata("gpu: instance acquired");

    WGPUSurfaceSourceSwapChainPanel src{};
    src.chain.sType = static_cast<WGPUSType>(WGPUSType_SurfaceSourceSwapChainPanel);
    src.panelNative = panel_native;
    WGPUSurfaceDescriptor sd = {0};
    sd.nextInChain = &src.chain;
    surface = wgpuInstanceCreateSurface(instance, &sd);
    if (!surface) { grove_log_appdata("gpu: no surface"); return; }
    grove_log_appdata("gpu: surface created from the panel");

    WGPURequestAdapterOptions opts = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    opts.compatibleSurface = surface;
    WGPURequestAdapterCallbackInfo acb = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    acb.mode = WGPUCallbackMode_AllowProcessEvents;
    acb.callback = on_adapter;
    wgpuInstanceRequestAdapter(instance, &opts, acb);
    for (int i = 0; i < 2000 && !adapter_done; ++i) { wgpuInstanceProcessEvents(instance); Sleep(1); }
    if (!adapter) { grove_log_appdata("gpu: no adapter"); return; }
    grove_log_appdata("gpu: adapter acquired");

    WGPURequestDeviceCallbackInfo dcb = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dcb.mode = WGPUCallbackMode_AllowProcessEvents;
    dcb.callback = on_device;
    wgpuAdapterRequestDevice(adapter, nullptr, dcb);
    for (int i = 0; i < 2000 && !device_done; ++i) { wgpuInstanceProcessEvents(instance); Sleep(1); }
    if (!device) { grove_log_appdata("gpu: no device"); return; }
    queue = wgpuDeviceGetQueue(device);
    grove_log_appdata("gpu: device and queue acquired");

    configured_late = false;   /* configured late, by the present thread */
    /* orange thread removed: it called wgpuSurfaceGetCurrentTexture before the
     * surface was configured, which panics ("Surface is not configured for
     * presentation"). The present thread configures, then presents. */
}

/* Display the runtime's frames.
 *
 * THE SIZE IS THE SURFACE'S, NOT OURS. The panel chooses the swapchain size (it
 * turned out to be 1920x1080 whatever we configure), and copying a 1280-wide
 * image into it row by row SHEARED the picture -- the parallelogram seen on
 * screen. So the destination size is read from the texture itself, and the frame
 * is scaled to it on the CPU. */
typedef int (*read_frame_fn)(unsigned char*, int, int*, int*);

extern "C" void grove_present_runtime_frames(void* read_frame) {
    auto fn = reinterpret_cast<read_frame_fn>(read_frame);
    if (!fn) { grove_log_appdata("present: no read_frame"); return; }
    if (!device || !queue || !surface) { grove_log_appdata("present: no device yet"); return; }
    unsigned char* a = static_cast<unsigned char*>(VirtualAlloc(nullptr, size_t(1920) * 1080 * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    unsigned char* b = static_cast<unsigned char*>(VirtualAlloc(nullptr, size_t(1920) * 1080 * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!a || !b) return;
    /* Configure LATE: on the console wgpuSurfaceConfigure crashed when it ran from
     * the Loaded handler, before the panel had been laid out. */
    if (!configured_late) {
        Sleep(2000);
        WGPUSurfaceConfiguration cfg{};
        cfg.device = device;
        cfg.format = WGPUTextureFormat_BGRA8Unorm;
        cfg.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopyDst;
        cfg.width = 1280;
        cfg.height = 720;
        cfg.presentMode = WGPUPresentMode_Fifo;
        cfg.alphaMode = WGPUCompositeAlphaMode_Opaque;
        wgpuSurfaceConfigure(surface, &cfg);
        configured_late = true;
        grove_log_appdata("gpu: surface configured late, from the present thread");
    }
    WGPUTexture tex = nullptr;
    UINT32 tw = 0, th = 0;
    int frames = 0;
    for (;;) {
        WGPUSurfaceTexture st{};
        wgpuSurfaceGetCurrentTexture(surface, &st);
        if (!st.texture) { Sleep(16); continue; }
        const UINT32 dw = wgpuTextureGetWidth(st.texture), dh = wgpuTextureGetHeight(st.texture);
        int w = 0, h = 0;
        if (!fn(a, int(size_t(1920) * 1080 * 4), &w, &h) || w <= 0 || h <= 0) {
            wgpuTextureRelease(st.texture);
            Sleep(16);
            continue;
        }
        if (!tex || tw != dw || th != dh) {
            if (tex) wgpuTextureRelease(tex);
            tw = dw; th = dh;
            WGPUTextureDescriptor td{};
            td.usage = WGPUTextureUsage_CopyDst | WGPUTextureUsage_CopySrc | WGPUTextureUsage_RenderAttachment;
            td.dimension = WGPUTextureDimension_2D;
            td.size = {tw, th, 1};
            td.format = WGPUTextureFormat_BGRA8Unorm;
            td.mipLevelCount = 1;
            td.sampleCount = 1;
            tex = wgpuDeviceCreateTexture(device, &td);
            if (!tex) { grove_log_appdata("present: texture refused"); wgpuTextureRelease(st.texture); return; }
            char m[128];
            snprintf(m, sizeof m, "present: surface is %ux%u", tw, th);
            grove_log_appdata(m);
        }
        for (UINT32 y = 0; y < th; ++y) {
            const int sy = int(y) * h / int(th);
            const unsigned char* srow = a + size_t(sy) * size_t(w) * 4;
            unsigned char* drow = b + size_t(y) * size_t(tw) * 4;
            for (UINT32 x = 0; x < tw; ++x) {
                const int sx = int(x) * w / int(tw);
                memcpy(drow + size_t(x) * 4, srow + size_t(sx) * 4, 4);
            }
        }
        WGPUTexelCopyTextureInfo dst{};
        dst.texture = tex;
        WGPUTexelCopyBufferLayout layout{};
        layout.bytesPerRow = tw * 4;
        layout.rowsPerImage = th;
        WGPUExtent3D sz = {tw, th, 1};
        wgpuQueueWriteTexture(queue, &dst, b, size_t(tw) * th * 4, &layout, &sz);
        WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(device, nullptr);
        WGPUTexelCopyTextureInfo s2{};
        s2.texture = tex;
        WGPUTexelCopyTextureInfo d2{};
        d2.texture = st.texture;
        wgpuCommandEncoderCopyTextureToTexture(enc, &s2, &d2, &sz);
        WGPUCommandBuffer cmds = wgpuCommandEncoderFinish(enc, nullptr);
        wgpuCommandEncoderRelease(enc);
        if (cmds) { wgpuQueueSubmit(queue, 1, &cmds); wgpuCommandBufferRelease(cmds); }
        wgpuSurfacePresent(surface);
        wgpuTextureRelease(st.texture);
        if (frames++ == 2) grove_log_appdata("present: runtime frames on screen");
    }
}