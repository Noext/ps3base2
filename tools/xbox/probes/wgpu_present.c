/* wgpu_present.c -- the second probe: a real swapchain on a real window.
 *
 * wgpu_probe.c answers 'does a device and a render pass work'. This one answers the
 * next question the port has to answer before the console: can wgpu PRESENT, through
 * the platform's window system, with D3D12 underneath? It creates a Win32 window,
 * wraps it in a wgpu surface, configures a swapchain and presents 200 cleared frames
 * whose colour cycles, so a screenshot proves the path.
 *
 * Measured under Wine 11 on Linux, RX 6600: the D3D12 backend works through WINE'S
 * BUILTIN d3d12 (do NOT set WINEDLLOVERRIDES for d3d12: vkd3d-proton's native DLL
 * fails with 'Parent device is lost').
 */
#include <stdint.h>
#include <stdio.h>
#include <windows.h>
#include "webgpu/webgpu.h"

static WGPUAdapter g_adapter = NULL;
static int g_adapter_done = 0, g_device_done = 0;
static WGPUDevice g_device = NULL;
static char g_err[512];

static void copy_view(WGPUStringView v, char* out, size_t n) {
    size_t len = v.length == WGPU_STRLEN ? (v.data ? strlen(v.data) : 0) : v.length;
    if (len >= n) len = n - 1;
    if (v.data && len) memcpy(out, v.data, len);
    out[len] = 0;
}

static void on_adapter(WGPURequestAdapterStatus st, WGPUAdapter a, WGPUStringView msg, void* u1, void* u2) {
    (void)u1; (void)u2;
    if (st == WGPURequestAdapterStatus_Success) g_adapter = a; else copy_view(msg, g_err, sizeof g_err);
    g_adapter_done = 1;
}

static void on_device(WGPURequestDeviceStatus st, WGPUDevice d, WGPUStringView msg, void* u1, void* u2) {
    (void)u1; (void)u2;
    if (st == WGPURequestDeviceStatus_Success) g_device = d; else copy_view(msg, g_err, sizeof g_err);
    g_device_done = 1;
}

static int pump(WGPUInstance instance, volatile int* flag, int ms) {
    for (int i = 0; i < ms; i++) {
        wgpuInstanceProcessEvents(instance);
        if (*flag) return 1;
        Sleep(1);
    }
    return 0;
}

static LRESULT CALLBACK wnd_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_CLOSE || m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(w, m, wp, lp);
}

int main(void) {
    const int W = 640, H = 360;
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"ps3base-wgpu-probe";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"ps3base wgpu D3D12 probe",
                                WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, W, H,
                                NULL, NULL, wc.hInstance, NULL);
    if (!hwnd) { printf("FAIL: no window\n"); return 2; }
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    WGPUInstance instance = wgpuCreateInstance(NULL);
    if (!instance) { printf("FAIL: no instance\n"); return 3; }

    WGPUSurfaceSourceWindowsHWND src = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
    src.hinstance = GetModuleHandleW(NULL);
    src.hwnd = hwnd;
    WGPUSurfaceDescriptor sd = {0};
    sd.nextInChain = &src.chain;
    WGPUSurface surface = wgpuInstanceCreateSurface(instance, &sd);
    if (!surface) { printf("FAIL: no surface\n"); return 4; }

    WGPURequestAdapterOptions opts = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    opts.backendType = WGPUBackendType_D3D12;
    opts.compatibleSurface = surface;
    WGPURequestAdapterCallbackInfo aci = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    aci.mode = WGPUCallbackMode_AllowProcessEvents;
    aci.callback = on_adapter;
    (void)wgpuInstanceRequestAdapter(instance, &opts, aci);
    if (!pump(instance, &g_adapter_done, 15000) || !g_adapter) {
        printf("FAIL: no D3D12 adapter for this surface (%s)\n", g_err[0] ? g_err : "timeout");
        return 5;
    }

    WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
    WGPURequestDeviceCallbackInfo dci = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dci.mode = WGPUCallbackMode_AllowProcessEvents;
    dci.callback = on_device;
    (void)wgpuAdapterRequestDevice(g_adapter, &dd, dci);
    if (!pump(instance, &g_device_done, 15000) || !g_device) {
        printf("FAIL: no device (%s)\n", g_err[0] ? g_err : "timeout");
        return 6;
    }

    WGPUSurfaceCapabilities caps = WGPU_SURFACE_CAPABILITIES_INIT;
    if (wgpuSurfaceGetCapabilities(surface, g_adapter, &caps) != WGPUStatus_Success || caps.formatCount == 0) {
        printf("FAIL: no surface capabilities\n");
        return 7;
    }
    WGPUTextureFormat fmt = caps.formats[0];
    printf("surface: %zu formats, using %d; present modes %zu\n",
           caps.formatCount, (int)fmt, caps.presentModeCount);

    WGPUSurfaceConfiguration cfg = WGPU_SURFACE_CONFIGURATION_INIT;
    cfg.device = g_device;
    cfg.format = fmt;
    cfg.usage = WGPUTextureUsage_RenderAttachment;
    cfg.width = W;
    cfg.height = H;
    cfg.alphaMode = WGPUCompositeAlphaMode_Opaque;
    cfg.presentMode = WGPUPresentMode_Fifo;
    wgpuSurfaceConfigure(surface, &cfg);

    WGPUQueue q = wgpuDeviceGetQueue(g_device);
    int frames = 0;
    for (int i = 0; i < 200; i++) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        wgpuInstanceProcessEvents(instance);

        WGPUSurfaceTexture st = WGPU_SURFACE_TEXTURE_INIT;
        wgpuSurfaceGetCurrentTexture(surface, &st);
        if (!st.texture) { Sleep(16); continue; }
        WGPUTextureView view = wgpuTextureCreateView(st.texture, NULL);
        WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g_device, NULL);
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = view;
        ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        ca.loadOp = WGPULoadOp_Clear;
        ca.storeOp = WGPUStoreOp_Store;
        /* A colour that moves, so a screenshot at two instants differs. */
        ca.clearValue.r = 0.05f + 0.9f * (float)((i * 7) % 100) / 100.0f;
        ca.clearValue.g = 0.2f + 0.6f * (float)((i * 13) % 100) / 100.0f;
        ca.clearValue.b = 0.4f;
        ca.clearValue.a = 1.0f;
        WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rp.colorAttachmentCount = 1;
        rp.colorAttachments = &ca;
        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(enc, &rp);
        wgpuRenderPassEncoderEnd(pass);
        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, NULL);
        wgpuQueueSubmit(q, 1, &cmd);
        if (wgpuSurfacePresent(surface) == WGPUStatus_Success) frames++;
        Sleep(16);
    }
    printf(frames > 0 ? "PASS: presented %d frames through the surface\n" : "FAIL: presented 0 frames\n", frames);
    return frames > 0 ? 0 : 8;
}
