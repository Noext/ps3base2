/* wgpu_d3d12_probe.c -- does wgpu-native's D3D12 backend work on this machine?
 *
 * MEASURED: the v29 Windows GNU release panics inside wgpuInstanceWaitAny
 * (src/unimplemented.rs:233 "not implemented", then panic_cannot_unwind) under
 * Wine, so this probe uses the other documented waiting mode:
 * WGPUCallbackMode_AllowProcessEvents + wgpuInstanceProcessEvents, which is what
 * an event-driven host uses anyway.
 *
 * What it proves when it prints PASS: a D3D12 adapter and device exist, a render
 * pass clears a texture, and the pixels come back through a buffer -- the whole
 * path the port's renderer needs, minus shaders and a swapchain.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "webgpu/webgpu.h"

static WGPUAdapter g_adapter = NULL;
static WGPUDevice g_device = NULL;
static int g_adapter_done = 0, g_device_done = 0, g_map_done = 0;
static char g_err[512];

static void copy_view(WGPUStringView v, char* out, size_t n) {
    size_t len = v.length == WGPU_STRLEN ? (v.data ? strlen(v.data) : 0) : v.length;
    if (len >= n) len = n - 1;
    if (v.data && len) memcpy(out, v.data, len);
    out[len] = 0;
}

static void on_adapter(WGPURequestAdapterStatus st, WGPUAdapter a, WGPUStringView msg, void* u1, void* u2) {
    (void)u1; (void)u2;
    if (st == WGPURequestAdapterStatus_Success) g_adapter = a;
    else copy_view(msg, g_err, sizeof g_err);
    g_adapter_done = 1;
}

static void on_device(WGPURequestDeviceStatus st, WGPUDevice d, WGPUStringView msg, void* u1, void* u2) {
    (void)u1; (void)u2;
    if (st == WGPURequestDeviceStatus_Success) g_device = d;
    else copy_view(msg, g_err, sizeof g_err);
    g_device_done = 1;
}

static void on_map(WGPUMapAsyncStatus st, WGPUStringView msg, void* u1, void* u2) {
    (void)u1; (void)u2;
    if (st != WGPUMapAsyncStatus_Success) copy_view(msg, g_err, sizeof g_err);
    g_map_done = 1;
}

static int pump(WGPUInstance instance, volatile int* flag, int ms) {
    for (int i = 0; i < ms; i++) {
        wgpuInstanceProcessEvents(instance);
        if (*flag) return 1;
        Sleep(1);
    }
    return 0;
}

int main(void) {
    WGPUInstance instance = wgpuCreateInstance(NULL);
    if (!instance) { printf("FAIL: no instance\n"); return 2; }
    printf("instance ok\n");

    WGPURequestAdapterOptions opts = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    opts.backendType = WGPUBackendType_D3D12;
    WGPURequestAdapterCallbackInfo aci = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    aci.mode = WGPUCallbackMode_AllowProcessEvents;
    aci.callback = on_adapter;
    (void)wgpuInstanceRequestAdapter(instance, &opts, aci);
    if (!pump(instance, &g_adapter_done, 15000) || !g_adapter) {
        printf("FAIL: no D3D12 adapter (%s)\n", g_err[0] ? g_err : "timeout");
        return 3;
    }
    WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
    if (wgpuAdapterGetInfo(g_adapter, &info) == WGPUStatus_Success) {
        char desc[256] = {0}, vendor[64] = {0};
        copy_view(info.description, desc, sizeof desc);
        copy_view(info.vendor, vendor, sizeof vendor);
        printf("adapter: backend=%d vendor=%s desc=%s\n", (int)info.backendType, vendor, desc);
    }

    WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
    WGPURequestDeviceCallbackInfo dci = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dci.mode = WGPUCallbackMode_AllowProcessEvents;
    dci.callback = on_device;
    (void)wgpuAdapterRequestDevice(g_adapter, &dd, dci);
    if (!pump(instance, &g_device_done, 15000) || !g_device) {
        printf("FAIL: no device (%s)\n", g_err[0] ? g_err : "timeout");
        return 4;
    }
    printf("device ok\n");

    const uint32_t W = 4, H = 4, ROW = 256;
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc;
    td.dimension = WGPUTextureDimension_2D;
    td.size.width = W; td.size.height = H; td.size.depthOrArrayLayers = 1;
    td.format = WGPUTextureFormat_RGBA8Unorm;
    td.mipLevelCount = 1;
    td.sampleCount = 1;
    WGPUTexture tex = wgpuDeviceCreateTexture(g_device, &td);
    WGPUTextureView view = wgpuTextureCreateView(tex, NULL);

    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
    bd.size = ROW * H;
    WGPUBuffer buf = wgpuDeviceCreateBuffer(g_device, &bd);

    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g_device, NULL);
    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = view;
    ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    ca.loadOp = WGPULoadOp_Clear;
    ca.storeOp = WGPUStoreOp_Store;
    ca.clearValue.r = 0.1; ca.clearValue.g = 0.8; ca.clearValue.b = 0.2; ca.clearValue.a = 1.0;
    WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rp.colorAttachmentCount = 1;
    rp.colorAttachments = &ca;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(enc, &rp);
    wgpuRenderPassEncoderEnd(pass);

    WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    src.texture = tex; src.mipLevel = 0; src.aspect = WGPUTextureAspect_All;
    WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    dst.buffer = buf;
    dst.layout.offset = 0;
    dst.layout.bytesPerRow = ROW;
    dst.layout.rowsPerImage = H;
    WGPUExtent3D ext = {0};
    ext.width = W; ext.height = H; ext.depthOrArrayLayers = 1;
    wgpuCommandEncoderCopyTextureToBuffer(enc, &src, &dst, &ext);
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, NULL);
    WGPUQueue q = wgpuDeviceGetQueue(g_device);
    wgpuQueueSubmit(q, 1, &cmd);

    WGPUBufferMapCallbackInfo mci = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    mci.mode = WGPUCallbackMode_AllowProcessEvents;
    mci.callback = on_map;
    (void)wgpuBufferMapAsync(buf, WGPUMapMode_Read, 0, ROW * H, mci);
    if (!pump(instance, &g_map_done, 15000)) {
        printf("FAIL: map timeout\n");
        return 5;
    }
    const uint8_t* px = (const uint8_t*)wgpuBufferGetMappedRange(buf, 0, ROW * H);
    if (!px) { printf("FAIL: no mapped range (%s)\n", g_err); return 6; }
    printf("pixel0 = %u %u %u %u (attendu ~25 204 51 255)\n", px[0], px[1], px[2], px[3]);
    int good = px[0] > 10 && px[0] < 45 && px[1] > 180 && px[1] < 220 && px[2] > 35 && px[2] < 70;
    printf(good ? "PASS: D3D12 render+readback works\n" : "FAIL: colour readback wrong\n");
    return good ? 0 : 7;
}