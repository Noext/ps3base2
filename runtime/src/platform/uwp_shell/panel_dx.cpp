/* Present the runtime's frames on a SwapChainPanel WITHOUT wgpu.
 *
 * WHY: configuring a wgpu surface on this panel dies silently on the console
 * (wgpuSurfaceConfigure, no panic message -- a fault, not a validation error).
 * The documented wgpu source for SwapChainPanel targets WinUI 3, while this app
 * is classic UWP XAML: the ISwapChainPanelNative IIDs differ, and the safe move is
 * to stop asking wgpu about the panel at all. This file owns a DXGI swapchain
 * created for composition, hands it to the panel through the SDK interop
 * interface, and copies the runtime's pixels into it with D3D11.
 */
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.ui.xaml.media.dxinterop.h>
#include <wrl/client.h>
#include <cstring>
#include <cstdio>
#include <chrono>

extern "C" void grove_log_appdata(const char* text);

using Microsoft::WRL::ComPtr;

namespace {
ComPtr<ID3D11Device> g_dev;
ComPtr<ID3D11DeviceContext> g_ctx;
ComPtr<IDXGISwapChain1> g_swap;
ComPtr<ID3D11Texture2D> g_staging;
UINT g_w = 0, g_h = 0;
bool g_ready = false;
double g_last_copy_ms = 0.0, g_last_pres_ms = 0.0;  /* 0.8.120.0 etapes */

bool make_swapchain(void* panel_unknown) {
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL want[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1};
    D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, want, 3,
                                   D3D11_SDK_VERSION, &g_dev, &got, &g_ctx);
    if (FAILED(hr)) {
        char m[96];
        snprintf(m, sizeof m, "dx: D3D11CreateDevice failed 0x%08lx", (unsigned long)hr);
        grove_log_appdata(m);
        return false;
    }
    grove_log_appdata("dx: D3D11 device created");

    ComPtr<IDXGIDevice> dxgi_dev;
    if (FAILED(g_dev.As(&dxgi_dev))) { grove_log_appdata("dx: no IDXGIDevice"); return false; }
    ComPtr<IDXGIAdapter> adapter;
    dxgi_dev->GetAdapter(&adapter);
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(adapter->GetParent(__uuidof(IDXGIFactory2), &factory))) {
        grove_log_appdata("dx: no IDXGIFactory2");
        return false;
    }

    /* The swapchain is created at the FRAME's size (1280x720) and the composition
     * stretches it to the panel. Reason: the runtime's own frame was measured
     * correct (PPM 1280x720, centred EULA text, full background) while the panel
     * showed it magnified and shifted, even though frame, staging, back buffer and
     * g_w/g_h all read 1920x1080. With the swap chain at the frame size there is no
     * scaling arithmetic left to get wrong: the copy is 1:1 and DXGI_SCALING_STRETCH
     * does the stretch, exactly as a 720p console output on a 1080p TV. */
    /* 1920x1080 again: with the 200% XAML layout scaling turned off (see
     * our_app.cpp), this swap chain now maps 1:1 onto the screen instead of being
     * composed at half resolution, so the frame has to be scaled here -- and a
     * bilinear scale is what makes a 720p picture look right on a 1080p panel. */
    DXGI_SWAP_CHAIN_DESC1 d{};
    d.Width = 1920;
    d.Height = 1080;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.Stereo = FALSE;
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = 2;
    d.Scaling = DXGI_SCALING_STRETCH;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    hr = factory->CreateSwapChainForComposition(g_dev.Get(), &d, nullptr, &g_swap);
    if (FAILED(hr)) {
        char m[96];
        snprintf(m, sizeof m, "dx: CreateSwapChainForComposition failed 0x%08lx", (unsigned long)hr);
        grove_log_appdata(m);
        return false;
    }
    grove_log_appdata("dx: composition swapchain created 1920x1080 (no layout scaling)");

    /* Hand the swapchain to the panel through the SDK interface. This is the step
     * wgpu was doing for us -- and the one that differs between WinUI 3 and UWP. */
    auto panel = static_cast<IUnknown*>(panel_unknown);
    ComPtr<ISwapChainPanelNative> native;
    HRESULT qhr = panel->QueryInterface(__uuidof(ISwapChainPanelNative), &native);
    if (FAILED(qhr) || !native) {
        char m[128];
        snprintf(m, sizeof m, "dx: panel is not ISwapChainPanelNative (0x%08lx)", (unsigned long)qhr);
        grove_log_appdata(m);
        return false;
    }
    HRESULT shr = native->SetSwapChain(g_swap.Get());
    if (FAILED(shr)) {
        char m[96];
        snprintf(m, sizeof m, "dx: SetSwapChain failed 0x%08lx", (unsigned long)shr);
        grove_log_appdata(m);
        return false;
    }
    grove_log_appdata("dx: swapchain set on the panel");

    D3D11_TEXTURE2D_DESC td{};
    td.Width = d.Width;
    td.Height = d.Height;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DYNAMIC;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_staging))) {
        grove_log_appdata("dx: staging texture refused");
        return false;
    }
    g_w = d.Width;
    g_h = d.Height;
    g_ready = true;
    return true;
}
}  // namespace

extern "C" int grove_dx_start(void* panel_unknown) {
    if (g_ready) return 0;
    return make_swapchain(panel_unknown) ? 0 : 1;
}

/* frame: RGBA8, src_w x src_h; scaled to the swapchain with nearest neighbour. */
extern "C" int grove_dx_present(const unsigned char* frame, int src_w, int src_h) {
    if (!g_ready || !frame || src_w <= 0 || src_h <= 0) return 1;
    /* The runtime's own frame is full and centred (measured: PPM 1280x720, content
     * 0,0 -> 1278,718) while the panel shows it shifted by about half its size, so
     * the defect is in THIS copy. These are the numbers that decide it: what the
     * runtime hands over, what the swapchain is, what the staging row pitch is and
     * what the back buffer really is. */
    {
        static bool once = false;
        if (!once) {
            once = true;
            ComPtr<ID3D11Texture2D> bb;
            UINT bw = 0, bh = 0;
            if (SUCCEEDED(g_swap->GetBuffer(0, __uuidof(ID3D11Texture2D), &bb)) && bb) {
                D3D11_TEXTURE2D_DESC bd{};
                bb->GetDesc(&bd);
                bw = bd.Width;
                bh = bd.Height;
            }
            D3D11_TEXTURE2D_DESC sd{};
            if (g_staging) g_staging->GetDesc(&sd);
            char m[220];
            snprintf(m, sizeof m,
                     "dx: frame %dx%d | staging %ux%u | backbuffer %ux%u | g_w x g_h %ux%u",
                     src_w, src_h, sd.Width, sd.Height, bw, bh, g_w, g_h);
            grove_log_appdata(m);
        }
    }
    const auto t_copy0 = std::chrono::steady_clock::now();
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(g_ctx->Map(g_staging.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) return 2;
    unsigned char* dst = static_cast<unsigned char*>(map.pData);
    /* Bilinear scale of the whole frame onto the whole swap chain, with the
     * RGBA->BGRA channel swap folded in. Source coordinates are derived from the
     * destination pixel centre, so the picture is centred with no border and no
     * cropped edge: (x + 0.5) * src_w / dst_w - 0.5. */
    for (UINT y = 0; y < g_h; ++y) {
        const float fy = (float(y) + 0.5f) * float(src_h) / float(g_h) - 0.5f;
        int y0 = int(fy);
        if (y0 < 0) y0 = 0;
        if (y0 > src_h - 1) y0 = src_h - 1;
        const int y1 = y0 + 1 < src_h ? y0 + 1 : y0;
        const float ty = fy - float(y0);
        const unsigned char* r0 = frame + size_t(y0) * size_t(src_w) * 4;
        const unsigned char* r1 = frame + size_t(y1) * size_t(src_w) * 4;
        unsigned char* drow = dst + size_t(y) * map.RowPitch;
        for (UINT x = 0; x < g_w; ++x) {
            const float fx = (float(x) + 0.5f) * float(src_w) / float(g_w) - 0.5f;
            int x0 = int(fx);
            if (x0 < 0) x0 = 0;
            if (x0 > src_w - 1) x0 = src_w - 1;
            const int x1 = x0 + 1 < src_w ? x0 + 1 : x0;
            const float tx = fx - float(x0);
            const unsigned char* p00 = r0 + size_t(x0) * 4;
            const unsigned char* p10 = r0 + size_t(x1) * 4;
            const unsigned char* p01 = r1 + size_t(x0) * 4;
            const unsigned char* p11 = r1 + size_t(x1) * 4;
            for (int c = 0; c < 3; ++c) {
                /* RGBA source order is R,G,B -> BGRA destination: 2,1,0 */
                const int sc = 2 - c;
                const float top = float(p00[sc]) * (1.0f - tx) + float(p10[sc]) * tx;
                const float bot = float(p01[sc]) * (1.0f - tx) + float(p11[sc]) * tx;
                drow[x * 4 + c] = (unsigned char)(top * (1.0f - ty) + bot * ty + 0.5f);
            }
            drow[x * 4 + 3] = 255;
        }
    }
    g_ctx->Unmap(g_staging.Get(), 0);
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(g_swap->GetBuffer(0, __uuidof(ID3D11Texture2D), &back))) return 3;
    g_ctx->CopyResource(back.Get(), g_staging.Get());
    DXGI_PRESENT_PARAMETERS pp{};
    /* sync interval 0: Present1(1, ...) waits for a vblank that a composition
     * swapchain on a panel does not always deliver -- measured: three frames
     * presented, then the loop stopped without a single log line. */
    const auto t_copy1 = std::chrono::steady_clock::now();
    const HRESULT hrp = g_swap->Present1(0, 0, &pp);
    const auto t_pres1 = std::chrono::steady_clock::now();
    /* 0.8.120.0: durees d etapes de la derniere presentation (boucle present_loop). */
    g_last_copy_ms = std::chrono::duration<double, std::milli>(t_copy1 - t_copy0).count();
    g_last_pres_ms = std::chrono::duration<double, std::milli>(t_pres1 - t_copy1).count();
    return FAILED(hrp) ? 4 : 0;
}
/* The present loop: ask the runtime for a finished frame, copy it into the
 * swapchain, present. One thread, no wgpu, no shader. */
typedef int (*read_frame_fn)(unsigned char*, int, int*, int*);

namespace {
DWORD WINAPI present_loop(LPVOID param) {
    auto fn = reinterpret_cast<read_frame_fn>(param);
    if (!fn) { grove_log_appdata("dx: no read_frame"); return 0; }
    unsigned char* buf = static_cast<unsigned char*>(
        VirtualAlloc(nullptr, size_t(1920) * 1080 * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!buf) return 0;
    grove_log_appdata("dx: loop started");
    static bool have_frame = false;
    int shown = 0;
    int reads = 0;
    for (;;) {
        int w = 0, h = 0;
        const auto t_read0 = std::chrono::steady_clock::now();
        const bool read_ok = fn(buf, int(size_t(1920) * 1080 * 4), &w, &h) != 0 && w > 0 && h > 0;
        const double read_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_read0).count();
        if (!read_ok) {
            static int fails = 0;
            if (++fails % 300 == 0) {
                char fm[96];
                snprintf(fm, sizeof fm, "dx: no frame from the runtime (attempt %d)", fails);
                grove_log_appdata(fm);
            }
            Sleep(16); continue; }
        /* the read succeeded: stop presenting the magenta placeholder.
         * Measured: setting this AFTER the gate made the gate permanent,
         * because the gate continues before reaching the assignment -- the
         * screen stayed magenta forever while real frames were arriving. */
        have_frame = true;
        /* magenta until a real frame has been read back: a colour the UI never
         * uses, so a capture showing it proves the swapchain->panel path, and a
         * black screen then means the runtime's target itself is black. */
        if (!have_frame) {
            static unsigned char* magenta = nullptr;
            if (!magenta) {
                magenta = static_cast<unsigned char*>(VirtualAlloc(nullptr, size_t(64) * 64 * 4,
                    MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
                if (magenta) {
                    for (size_t i = 0; i < size_t(64) * 64; ++i) {
                        magenta[i * 4 + 0] = 255; magenta[i * 4 + 1] = 0;
                        magenta[i * 4 + 2] = 255; magenta[i * 4 + 3] = 255;
                    }
                }
            }
            if (magenta) {
                grove_dx_present(magenta, 64, 64);
                Sleep(16);
                continue;
            }
        }
        if (++reads == 1) grove_log_appdata("dx: first frame read ok");
        if (reads % 60 == 0) {
            char rm[64]; snprintf(rm, sizeof rm, "dx: read %d", reads); grove_log_appdata(rm);
        }
        /* 0.8.120.0 COMPTEUR COMPLET (coquille): lectures/s, NOUVELLES/s (hash FNV different), Present1/s + ms/pire, durees moyennes lecture/copie/Present. */
        static uint64_t prev_hash = 0;
        static uint64_t cnt_reads = 0, cnt_new = 0;
        static double sum_read_ms = 0.0, sum_copy_ms = 0.0, sum_pres_ms = 0.0;
        {
            uint64_t hh = 1469598103934665603ull;
            const size_t nb = size_t(w) * size_t(h) * 4;
            const unsigned char* pp = buf;
            for (size_t i = 0; i < nb; i += 4096) { hh ^= pp[i]; hh *= 1099511628211ull; }
            for (size_t i = 0; i < 64 && i < nb; i++) { hh ^= pp[nb - 1 - i]; hh *= 1099511628211ull; }
            cnt_reads++;
            if (reads > 1 && hh != prev_hash) cnt_new++;
            prev_hash = hh;
            sum_read_ms += read_ms; sum_copy_ms += g_last_copy_ms; sum_pres_ms += g_last_pres_ms;
        }
        /* 0.8.120.0 COMPTEUR PRESENT REEL (coquille): Present1 D3D11 reussis/s
         * + ms + pire intervalle, journalises 1x/s dans grove.log. Sur console
         * le compteur wgpu ne tourne jamais (pas de surface): celui-ci est
         * l arbitre Present/s face aux flips RSX/s du runtime. */
        static auto pres_t0 = std::chrono::steady_clock::now();
        static auto pres_last = pres_t0;
        static uint64_t pres_n = 0;
        static double pres_ms_sum = 0.0, pres_worst = 0.0;
        const int rc = grove_dx_present(buf, w, h);
        if (rc == 0) {
            const auto nowp = std::chrono::steady_clock::now();
            const double dtp = std::chrono::duration<double, std::milli>(nowp - pres_last).count();
            pres_last = nowp; pres_ms_sum += dtp; pres_n++;
            if (dtp > pres_worst) pres_worst = dtp;
            const double win = std::chrono::duration<double>(nowp - pres_t0).count();
            if (win >= 1.0) {
                char pm2[160];
                snprintf(pm2, sizeof pm2, "dx: pres=%.1f/s lues=%.1f/s nouv=%.1f/s ms=%.1f pire=%.0f lect=%.1fms copie=%.1fms pres1=%.1fms", double(pres_n) / win, double(cnt_reads) / win, double(cnt_new) / win, pres_n ? pres_ms_sum / double(pres_n) : 0.0, pres_worst, cnt_reads ? sum_read_ms / double(cnt_reads) : 0.0, cnt_reads ? sum_copy_ms / double(cnt_reads) : 0.0, cnt_reads ? sum_pres_ms / double(cnt_reads) : 0.0);
                grove_log_appdata(pm2);
                pres_t0 = nowp; pres_n = 0; pres_ms_sum = 0.0; pres_worst = 0.0; cnt_reads = 0; cnt_new = 0; sum_read_ms = sum_copy_ms = sum_pres_ms = 0.0;
            }
        }
        if (rc == 0 && shown++ == 0) grove_log_appdata("dx: first present returned");
        if (rc == 0 && shown == 3) grove_log_appdata("dx: three frames presented");
        if (rc == 0 && shown % 120 == 0) {
            char pm[96];
            snprintf(pm, sizeof pm, "dx: presented %d frames %dx%d", shown, w, h);
            grove_log_appdata(pm);
        }
        if (rc != 0 && rc != 1 && shown == 0) {
            char m[64];
            snprintf(m, sizeof m, "dx: present failed %d", rc);
            grove_log_appdata(m);
            return 0;
        }
        Sleep(1);
    }
}
}  // namespace

static DWORD WINAPI watchdog(LPVOID) {
    for (;;) { Sleep(2000); grove_log_appdata("dx: watchdog alive"); }
}

extern "C" int grove_dx_present_loop(void* read_frame) {
    CreateThread(nullptr, 0, watchdog, nullptr, 0, nullptr);
    CreateThread(nullptr, 0, present_loop, read_frame, 0, nullptr);
    return 0;
}
