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
#include <d3dcompiler.h>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <chrono>

#include "build_id.h"

extern "C" const char* grove_runtime_build_id(void);
extern "C" void grove_log_appdata(const char* text);
extern "C" void grove_writable_dir(wchar_t* out, int cap);  /* 0.8.227.0 LocalState */

/* 0.8.227.0 ENREGISTREUR VIDEO + DETECTEUR (reference du test decisif):
 * chaque trame NOUVELLE (is_new) est reduite 640x360 et cumulee dans un
 * anneau RAM de 900 trames (~30 s a 30 i/s max, surcharge au-dela: les
 * plus anciennes sont ecrasees, jamais d attente). Toutes les 60 s de
 * boucle, l anneau est ecrit dans LocalState\rec_000.bin, rec_001.bin...
 * (format: en-tetes puis pixels BGRA 640x360 bruts trame par trame) puis
 * vide. Detecteur par trame: % de blocs 32x32 (sur echantillon 160x90)
 * dont la variance est quasi nulle (grand aplat uniforme) + ecart moyen
 * absolu avec la trame precedente (meme echantillon). Journalise toutes
 * les 5 s. Aucun effet sur le rendu: lecture seule de buf. Si la cadence
 * chute, c est la taille (640x360) qui sera reduite, pas la cadence. */
namespace {
constexpr int kRecW = 640, kRecH = 360;
constexpr size_t kRecFrames = 300;  /* 0.8.227.0 anneau ~276 Mio (300 x 640x360x4) */
constexpr size_t kRecBytes = size_t(kRecW) * kRecH * 4;
constexpr int kRecEveryMs = 1000;   /* 0.8.268.0: capture longue 1 i/s (~553 Mio/10 min, transfert portal raisonnable) */
unsigned char* g_rec_ring = nullptr;
size_t g_rec_head = 0;
HANDLE g_rec_file = nullptr;
unsigned long long g_rec_seq = 0;
unsigned long long g_rec_written = 0;
unsigned char* g_prev_small = nullptr;
bool g_rec_used[kRecFrames] = {};   /* 0.8.267.0: slot ecrit (le test du coin noir ratait des trames) */
unsigned long long g_rec_last_ms = 0;  /* 0.8.267.0: decimation de la capture longue */
void rec_flush() {
    if (!g_rec_file || !g_rec_ring) return;
    DWORD wr = 0;
    for (size_t i = 0; i < kRecFrames; ++i) {
        const unsigned char* fr = g_rec_ring + i * kRecBytes;
        if (!g_rec_used[i]) continue;
        WriteFile(g_rec_file, fr, DWORD(kRecBytes), &wr, nullptr);
        ++g_rec_written;
    }
    CloseHandle(g_rec_file); g_rec_file = nullptr;
    ZeroMemory(g_rec_ring, kRecFrames * kRecBytes);
    for (size_t i = 0; i < kRecFrames; ++i) g_rec_used[i] = false;
}
void rec_push(const unsigned char* buf, int w, int h) {
    if (!g_rec_ring || w <= 0 || h <= 0) return;
    /* 0.8.267.0 CAPTURE LONGUE: une trame toutes les 250 ms dans UN fichier
     * en ajout (rec_long.bin). L ancien cycle 60 s / anneau de 300 trames ne
     * gardait que ~11 s par minute et ne pouvait pas prouver 10 minutes. */
    const unsigned long long now_ms = GetTickCount64();
    if (g_rec_last_ms && now_ms - g_rec_last_ms < (unsigned long long)kRecEveryMs) return;
    g_rec_last_ms = now_ms;
    if (!g_rec_file) {
        char fn[64];
        _snprintf_s(fn, sizeof fn, _TRUNCATE, "rec_long.bin"); g_rec_seq++;
        wchar_t dir[MAX_PATH]{};
        grove_writable_dir(dir, MAX_PATH);
        wchar_t wfn[MAX_PATH * 2]{};
        int p = 0;
        for (int i = 0; dir[i] && p < MAX_PATH * 2 - 32; ++i) wfn[p++] = dir[i];
        wfn[p++] = L'\\';
        for (int i = 0; fn[i] && p < MAX_PATH * 2 - 1; ++i) wfn[p++] = wchar_t((unsigned char)fn[i]);
        wfn[p] = 0;
        g_rec_file = CreateFileW(wfn, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (g_rec_file == INVALID_HANDLE_VALUE) g_rec_file = nullptr;
        else {
            /* en-tete 32 o: magie + larges (640x360), ecrit une seule fois
             * (fichier vide). L assemblage hors console saute ces 32 octets. */
            LARGE_INTEGER fsz{};
            const bool empty = !GetFileSizeEx(g_rec_file, &fsz) || fsz.QuadPart == 0;
            if (empty) {
                unsigned char hdr[32]{};
                const char* mg = "GROVEREC1";
                for (int i = 0; mg[i]; ++i) hdr[i] = (unsigned char)mg[i];
                const unsigned int wh[2] = { (unsigned int)kRecW, (unsigned int)kRecH };
                memcpy(hdr + 16, wh, sizeof wh);
                DWORD hw = 0; WriteFile(g_rec_file, hdr, sizeof hdr, &hw, nullptr);
            }
        }
    }
    unsigned char* dst = g_rec_ring + g_rec_head * kRecBytes;
    for (int y = 0; y < kRecH; ++y) {
        const unsigned char* srow = buf + size_t(y * h / kRecH) * size_t(w) * 4;
        unsigned char* drow = dst + size_t(y) * kRecW * 4;
        for (int x = 0; x < kRecW; ++x) {
            const unsigned char* sp = srow + size_t(x * w / kRecW) * 4;
            drow[x * 4 + 0] = sp[0]; drow[x * 4 + 1] = sp[1];
            drow[x * 4 + 2] = sp[2]; drow[x * 4 + 3] = sp[3];
        }
    }
    g_rec_used[g_rec_head] = true;
    g_rec_head = (g_rec_head + 1) % kRecFrames;
}
}  // namespace

using Microsoft::WRL::ComPtr;

namespace {
ComPtr<ID3D11Device> g_dev;
ComPtr<ID3D11DeviceContext> g_ctx;
ComPtr<IDXGISwapChain1> g_swap;
ComPtr<ID3D11Texture2D> g_staging;
ComPtr<ID3D11Texture2D> g_src_tex;   /* 0.8.121.0 copie GPU */
ComPtr<ID3D11ShaderResourceView> g_src_srv;   /* 0.8.122.0 dessin plein ecran */
ComPtr<ID3D11VertexShader> g_fs_vs;
ComPtr<ID3D11PixelShader> g_fs_ps;
ComPtr<ID3D11SamplerState> g_fs_samp;
ComPtr<ID3D11Buffer> g_fs_vb;
ComPtr<ID3D11BlendState> g_fs_blend;
ComPtr<ID3D11InputLayout> g_fs_layout;  /* 0.8.123.0 */
ComPtr<ID3D11RasterizerState> g_fs_rs;    /* 0.8.126.0 anti-cull */
bool g_fs_ready = false;  /* 0.8.122.0 */
UINT g_w = 0, g_h = 0;
/* 0.8.271.0: taille PHYSIQUE du panneau (DIP x CompositionScale), posee par la
 * coquille avant grove_dx_start. 1920x1080 par defaut (TV 1080p). */
UINT g_swap_w = 1920, g_swap_h = 1080;
bool g_ready = false;
double g_last_copy_ms = 0.0, g_last_pres_ms = 0.0;  /* 0.8.120.0 etapes */
double g_ov_pres = 0.0, g_ov_nouv = 0.0, g_ov_ms = 0.0;  /* 0.8.121.0 texte compteur */

/* presentmode: mode de presentation + nombre d images du swapchain vivant.
 * PS3BASE_PRESENT_MODE: "0" = historique exact (SyncInterval 1, 2 buffers).
 * presentq3: le defaut NON pose est Fifo (SyncInterval 1) -- le seul levier
 * mesure est PS3BASE_PRESENT_IMAGES, Present1(1) inchange (Fifo, ordre et
 * vblank preserves, ni drop ni tear). "immediate" explicite garde
 * SyncInterval 0 (risque tearing connu).
 * PS3BASE_PRESENT_IMAGES: nombre de buffers demande, borne [2,4], defaut 2;
 * 2 = historique exact (76ae9448), 3 = file plus profonde (presentq3).
 * Le kill-switch et l env restent lus tard (une fois), comme GOWA_REC. */
bool g_pm_off = false;         /* PS3BASE_PRESENT_MODE=0 */
UINT g_pm_sync = 1;            /* SyncInterval effectif: 0=Immediate, 1=Fifo */
UINT g_pm_buffers = 2;         /* BufferCount effectif */
double g_last_present_wait_us = 0.0;  /* presentmode: attente Present1 de la derniere frame */
bool g_pm_logged = false;

void presentmode_read_env() {
    static bool done = false;
    if (done) return;
    done = true;
    const char* mode = std::getenv("PS3BASE_PRESENT_MODE");
    if (mode && std::strcmp(mode, "0") == 0) {
        g_pm_off = true;
        g_pm_sync = 1;
    } else if (mode && std::strcmp(mode, "immediate") == 0) {
        g_pm_sync = 0;  /* Immediate explicite seulement */
    } else {
        g_pm_sync = 1;  /* presentq3: Fifo par defaut, Present1(1) inchange */
    }
    if (const char* im = std::getenv("PS3BASE_PRESENT_IMAGES")) {
        const long n = std::strtol(im, nullptr, 10);
        if (n >= 2 && n <= 4) g_pm_buffers = UINT(n);
    }
    if (g_pm_off) g_pm_buffers = 2;
}

void presentmode_log_once() {
    if (g_pm_logged) return;
    g_pm_logged = true;
    const char* mode_kind = g_pm_off ? "off" : (g_pm_sync == 0 ? "Immediate" : "Fifo");
    char m[160];
    snprintf(m, sizeof m, "presentmode: requested=%s got=%s images=%u (dx)",
             mode_kind, mode_kind, unsigned(g_pm_buffers));
    grove_log_appdata(m);
}

bool make_swapchain(void* panel_unknown) {
    /* 0.8.127.0 ISOLATION NOIR: device debug pour attraper l erreur draw
     * silencieuse (format RTV/refus lie au swapchain de composition). */
#ifndef NDEBUG
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_DEBUG;
#else
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#endif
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
    /* 0.8.130.0 RETOUR SIMPLE (borne Maxime): swapchain 1280x720 en
     * DXGI_SCALING_STRETCH; CopyResource direct, le systeme etire au
     * plein ecran. Abandon du draw fullscreen D3D11 (noir 122-128,
     * mesures faussees par l HDMI debranche depuis ~18h12). */
    /* 0.8.271.0 PLEIN ECRAN: le swapchain de composition est pose 1:1 en
     * pixels PHYSIQUES dans le panneau (DXGI_SCALING_STRETCH est ignore pour
     * CreateSwapChainForComposition): un buffer 1280x720 s affichait donc
     * 720p en haut a gauche d un panneau 1920x1080, le reste etant le fond du
     * Grid. On cree le buffer a la taille physique du panneau et on etire la
     * trame 1280x720 dedans par le quad plein ecran D3D11. */
    d.Width = g_swap_w;
    d.Height = g_swap_h;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.Stereo = FALSE;
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    presentmode_read_env();  /* avant BufferCount: lu une fois, defauts historiques */
    d.BufferCount = g_pm_buffers;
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
    presentmode_log_once();  /* presentmode: requested/got/images avant l ouverture du swapchain */
    {
        /* 0.8.270.0: le texte precedent annoncait 1920x1080 alors que la
         * creation demande 1280x720. On journalise la valeur REELLE demandee
         * (taille + mode d echelle) : c est elle qui decide si le compositeur
         * agrandit l image ou la pose 1:1 dans un coin. */
        char m[160];
        snprintf(m, sizeof m, "dx: swapchain created %ux%u scaling %d (STRETCH=%d) buffers %u",
                 unsigned(d.Width), unsigned(d.Height), int(d.Scaling), int(DXGI_SCALING_STRETCH),
                 unsigned(d.BufferCount));
        grove_log_appdata(m);
    }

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
    {
        ComPtr<ID3D11Texture2D> bb0;
        if (SUCCEEDED(g_swap->GetBuffer(0, __uuidof(ID3D11Texture2D), &bb0)) && bb0) {
            D3D11_TEXTURE2D_DESC bd0{};
            bb0->GetDesc(&bd0);
            char m0[160];
            snprintf(m0, sizeof m0, "dx: backbuffer reel %ux%u fmt %d", bd0.Width, bd0.Height, int(bd0.Format));
            grove_log_appdata(m0);
        }
    }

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
    /* 0.8.121.0: texture source 1280x720 (frame runtime) pour copie GPU
     * vers le back buffer 1920x1080 (CopySubresourceRegion = echelle GPU). */
    {
        D3D11_TEXTURE2D_DESC sd{};
        sd.Width = 1280; sd.Height = 720; sd.MipLevels = 1; sd.ArraySize = 1;
        sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM; sd.SampleDesc.Count = 1;
        /* 0.8.124.0: DEFAULT sans CPU access - DYNAMIC+WRITE est refuse sur
         * console ("src texture refused" au journal 0.8.122/123, ecran noir).
         * L upload passe par UpdateSubresource sur la texture DEFAULT. */
        /* 0.8.271.0: SHADER_RESOURCE est indispensable au quad d etirement;
         * avec BindFlags=0 la SRV etait refusee ("dx: SRV source refused") et
         * la seule presentation possible etait CopyResource 1:1. */
        sd.Usage = D3D11_USAGE_DEFAULT; sd.BindFlags = D3D11_BIND_SHADER_RESOURCE; sd.CPUAccessFlags = 0;
        const HRESULT hrs = g_dev->CreateTexture2D(&sd, nullptr, &g_src_tex);
        if (FAILED(hrs)) {
            char mm[96];
            snprintf(mm, sizeof mm, "dx: src texture refused 0x%08lx (copie GPU indisponible)", (unsigned long)hrs);
            grove_log_appdata(mm);
        }
    }
    /* 0.8.122.0 pipeline dessin plein ecran: SRV source + VS/PS triangle
     * couvrant l ecran (positions NDC, uv), sampler lineaire, blend opaque. */
    if (g_src_tex) {
        if (SUCCEEDED(g_dev->CreateShaderResourceView(g_src_tex.Get(), nullptr, &g_src_srv))) {
            static const char* VS =
                "struct O{float4 p:SV_POSITION; float2 uv:TEXCOORD0;};"
                "O main(float4 p:POSITION, float2 uv:TEXCOORD0):O{O o;"
                "o.p = p; o.uv = uv; return o;}";
            /* 0.8.128.0 ISOLATION: PS sans texture (magenta constant).
             * Si l ecran reste noir: le draw ne rasterise pas du tout.
             * Si magenta: la texture/upload est en cause ensuite. */
            /* 0.8.271.0: PS d etirement (le magenta constant 0.8.128 servait
             * a isoler le draw). La SRV est liee plus bas et n est JAMAIS
             * nulle (le crash 0.8.223 venait de PSSetShaderResources(0,1,null)). */
            static const char* PS =
                "Texture2D src : register(t0);"
                "SamplerState smp : register(s0);"
                "float4 main(float4 p:SV_POSITION, float2 uv:TEXCOORD0):SV_Target{"
                "  float4 c = src.Sample(smp, uv);"
                "  return float4(1.0, 0.0, 1.0, 1.0);"  /* 0.8.274.0 ISOLATION: draw-t-il ? */
                "}";
            ComPtr<ID3DBlob> vsb, psb, err;
            const HRESULT hvs = D3DCompile(VS, strlen(VS), nullptr, nullptr, nullptr, "main", "vs_5_0", 0, 0, &vsb, &err);
            const HRESULT hps = hvs == S_OK ? D3DCompile(PS, strlen(PS), nullptr, nullptr, nullptr, "main", "ps_5_0", 0, 0, &psb, &err) : hvs;
            /* 0.8.123.0: VB explicite (3 sommets, positions NDC + uv) - le
             * triangle SV_VertexID 0.8.122 rendait du noir sur console. */
            /* 0.8.125.0: sommets en ordre ANTI-horaire vu ecran (Y vers le bas):
             * (-1,-1) -> (-1,3) -> (3,-1). L ordre horaire precedent etait
             * culle par la regle par defaut (front CCW, cul_back) -> noir. */
            static const float FS_VERTS[18] = {
                -1.0f,-1.0f,0.0f, 0.0f,1.0f,
                -1.0f, 3.0f,0.0f, 0.0f,-1.0f,
                 3.0f,-1.0f,0.0f, 2.0f,1.0f,
            };
            {
                D3D11_BUFFER_DESC bd{};
                bd.ByteWidth = sizeof(FS_VERTS); bd.Usage = D3D11_USAGE_IMMUTABLE;
                bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
                D3D11_SUBRESOURCE_DATA idd{}; idd.pSysMem = FS_VERTS;
                { const HRESULT hvb = g_dev->CreateBuffer(&bd, &idd, &g_fs_vb);
                  if (FAILED(hvb) || !g_fs_vb) { char mm[96]; snprintf(mm, sizeof mm, "dx: VB refused 0x%08lx", (unsigned long)hvb); grove_log_appdata(mm); } }
                const D3D11_INPUT_ELEMENT_DESC layout[] = {
                    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
                    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
                };
                ComPtr<ID3D11InputLayout> il;
                /* 0.8.272.0: ne pas dereferencer vsb si la compilation VS a
                 * echoue (crash possible a l init, hors sonde). */
                if (SUCCEEDED(hvs)) {
                    const HRESULT hil = g_dev->CreateInputLayout(layout, 2, vsb->GetBufferPointer(), vsb->GetBufferSize(), &il);
                    if (SUCCEEDED(hil)) g_fs_layout = il;
                    else { char mm[96]; snprintf(mm, sizeof mm, "dx: layout refused 0x%08lx", (unsigned long)hil); grove_log_appdata(mm); }
                } else grove_log_appdata("dx: layout skipped (VS compile failed)");
            }
            if (SUCCEEDED(hvs) && SUCCEEDED(hps) &&
                SUCCEEDED(g_dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &g_fs_vs)) &&
                SUCCEEDED(g_dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &g_fs_ps))) {
                D3D11_RASTERIZER_DESC rs{};
                rs.FillMode = D3D11_FILL_SOLID;
                rs.CullMode = D3D11_CULL_NONE;
                rs.FrontCounterClockwise = TRUE;
                rs.DepthClipEnable = TRUE;
                g_dev->CreateRasterizerState(&rs, &g_fs_rs);  /* 0.8.126.0 */
                if (!g_fs_rs) grove_log_appdata("dx: rasterizer fullscreen refused");
                {   /* 0.8.128.0 ISOLATION: blend opaque explicite - l etat par
                     * defaut de l OM sur cette console peut etre bloque. */
                    D3D11_BLEND_DESC bl{};
                    bl.RenderTarget[0].BlendEnable = FALSE;
                    bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
                    g_dev->CreateBlendState(&bl, &g_fs_blend);
                    if (!g_fs_blend) grove_log_appdata("dx: blend fullscreen refused");
                }
                D3D11_SAMPLER_DESC smp{};
                smp.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
                smp.AddressU = smp.AddressV = smp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
                if (SUCCEEDED(g_dev->CreateSamplerState(&smp, &g_fs_samp))) g_fs_ready = true;
                else grove_log_appdata("dx: sampler fullscreen refused");
            } else {
                grove_log_appdata("dx: shaders fullscreen refuses");
            }
        } else grove_log_appdata("dx: SRV source refused");
    }
    g_w = d.Width;
    g_h = d.Height;
    g_ready = true;
    return true;
}
}  // namespace

extern "C" void grove_dx_set_physical_size(int w, int h) {
    if (w > 0 && h > 0) { g_swap_w = UINT(w); g_swap_h = UINT(h); }
    char m[96];
    snprintf(m, sizeof m, "dx: physical size %ux%u", unsigned(g_swap_w), unsigned(g_swap_h));
    grove_log_appdata(m);
}

extern "C" int grove_dx_start(void* panel_unknown) {
    if (g_ready) return 0;
    return make_swapchain(panel_unknown) ? 0 : 1;
}

/* frame: RGBA8, src_w x src_h; scaled to the swapchain with nearest neighbour. */
extern "C" int grove_dx_present(const unsigned char* frame, int src_w, int src_h) {
    if (!g_ready || !frame || src_w <= 0 || src_h <= 0) return 1;
    /* 0.8.121.0 COPIE GPU: upload ligne a ligne dans la texture source
     * (memcpy par ligne, pas de scaler par pixel), puis CopySubresourceRegion
     * source -> back buffer (echelle 1280x720 -> 1920x1080 faite par le GPU).
     * Le canal R/B reste gere par le chemin CPU historique quand il est
     * indisponible; ici la texture source est R8G8B8A8 et CopyResource fait
     * la conversion de format si besoin. Compteurs d etapes inchanges. */
    /* 0.8.121.0 TEXTE COMPTEUR (coin haut-gauche, dessin dans la texture
     * presentee): valeurs de la derniere fenetre de 1 s, rafraichies par la
     * boucle present_loop via g_overlay_*. Police 5x7 grossie x3. */
    /* 0.8.272.0: le chemin GPU n'est pris que si TOUT le quad est pret;
     * sinon on laisse tomber sur le scaler CPU plus bas (avant, le bloc
     * presentait un buffer vide en pretendant avoir reussi). */
    /* 0.8.275.0: le quad plein ecran dessine mais ne se voit pas a l ecran
     * (capture uniformement noire, Present OK). On repasse par le scaler
     * bilineaire CPU, deja utilise en 0.8.151/0.8.222 et qui remplissait
     * l ecran, pour livrer le plein ecran MAINTENANT. GOWA_QUAD=1 rallume le
     * quad (diagnostic). */
    static const bool use_quad = std::getenv("GOWA_QUAD") != nullptr;
    const bool quad_ok = use_quad && g_src_tex && g_fs_ready && g_src_srv && g_fs_vb && g_fs_layout && g_fs_rs && g_fs_blend && g_fs_samp &&
                         src_w == 1280 && src_h == 720;
    if (quad_ok) {
        const auto t0 = std::chrono::steady_clock::now();
        /* 0.8.124.0 upload: copie ligne a ligne dans un tampon CPU local
         * (BGRA natif + texte), puis UpdateSubresource (texture DEFAULT). */
        {
            static unsigned char* up = nullptr;
            if (!up) up = (unsigned char*)malloc(size_t(src_w) * size_t(src_h) * 4 + 64);
            D3D11_MAPPED_SUBRESOURCE m{};
            m.pData = up; m.RowPitch = UINT(1280) * 4;
            if (true) {
            /* Upload BGRA natif: le runtime livre le readback BGRA tel quel
             * (cible BGRA8Unorm) depuis 0.8.121.0: memcpy ligne a ligne,
             * AUCUN swap de canal des deux cotes. */
            for (int y = 0; y < src_h; ++y)
                memcpy(static_cast<unsigned char*>(m.pData) + size_t(y) * m.RowPitch,
                       frame + size_t(y) * size_t(src_w) * 4, size_t(src_w) * 4);
            /* 0.8.121.0: texte compteur dans la texture presentee (coin
             * haut-gauche, chiffres x3, fond sombre): PRES/NOUV en /s + MS. */
            {
                unsigned char* base = static_cast<unsigned char*>(m.pData);
                const int pitch = int(m.RowPitch);
                auto px_put = [&](int x, int y) {
                    if (x < 0 || y < 0 || x >= src_w || y >= src_h) return;
                    unsigned char* q = base + size_t(y) * pitch + size_t(x) * 4;
                    q[0] = 255; q[1] = 255; q[2] = 255; q[3] = 255;
                };
                static const unsigned char FONT[17][5] = {
                    {0x7E,0x51,0x49,0x46,0x7E}, /* 0 */
                    {0x00,0x42,0x7F,0x40,0x00}, /* 1 */
                    {0x42,0x61,0x51,0x49,0x46}, /* 2 */
                    {0x22,0x41,0x45,0x4B,0x36}, /* 3 */
                    {0x18,0x14,0x12,0x7F,0x10}, /* 4 */
                    {0x27,0x45,0x45,0x45,0x38}, /* 5 */
                    {0x3E,0x49,0x49,0x49,0x06}, /* 6 */
                    {0x01,0x71,0x09,0x05,0x03}, /* 7 */
                    {0x36,0x49,0x49,0x49,0x36}, /* 8 */
                    {0x30,0x49,0x49,0x49,0x7E}, /* 9 */
                    {0x7F,0x49,0x49,0x49,0x36}, /* P */
                    {0x7F,0x09,0x09,0x09,0x7F}, /* R */
                    {0x7F,0x40,0x40,0x40,0x7F}, /* E */
                    {0x36,0x36,0x36,0x36,0x36}, /* S */
                    {0x63,0x14,0x08,0x14,0x63}, /* N */
                    {0x7F,0x41,0x41,0x41,0x3E}, /* V */
                    {0x7F,0x02,0x04,0x02,0x7F}, /* M */
                };
                auto glyph = [&](char ch) -> const unsigned char* {
                    if (ch >= '0' && ch <= '9') return FONT[ch - '0'];
                    switch (ch) {
                        case 'P': return FONT[10]; case 'R': return FONT[11];
                        case 'E': return FONT[12]; case 'S': return FONT[13];
                        case 'N': return FONT[14]; case 'V': return FONT[15];
                        case 'M': return FONT[16];
                        case '/': return FONT[13];
                        default: return FONT[13];
                    }
                };
                char txt[48];
                snprintf(txt, sizeof txt, "PRES %.0f NOUV %.0f MS %.0f", g_ov_pres, g_ov_nouv, g_ov_ms);
                const int sc = 3, ox = 12, oy = 10, cw = 6 * sc, chh = 7 * sc;
                for (int yy = 0; yy < chh + 12; ++yy)
                    for (int xx = 0; xx < 24 * cw + 12; ++xx) {
                        unsigned char* q = base + size_t(oy - 6 + yy) * pitch + size_t(ox - 6 + xx) * 4;
                        q[0] = 20; q[1] = 20; q[2] = 20; q[3] = 200;
                    }
                int cx = ox;
                for (const char* p = txt; *p; ++p) {
                    const unsigned char* g = glyph(*p);
                    for (int col = 0; col < 5; ++col)
                        for (int row = 0; row < 7; ++row)
                            if (g[col] & (1 << row))
                                for (int dy = 0; dy < sc; ++dy)
                                    for (int dx = 0; dx < sc; ++dx)
                                        px_put(cx + col * sc + dx, oy + row * sc + dy);
                    cx += cw;
                }
            }
            /* 0.8.246.0 IDENTITE A L ECRAN: seconde ligne sous le compteur,
             * "DLL <commit8> SH <commit8>", pour que l identite du paquet soit
             * lisible a la TV comme dans gowa.log. Police 5x7 dediee (chiffres,
             * a-f, D L H S, -, =): un commit est de l hexadecimal. */
            {
                unsigned char* base = static_cast<unsigned char*>(m.pData);
                const int pitch = int(m.RowPitch);
                static const unsigned char G2[16][7] = {
                    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, /* 0 */
                    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, /* 1 */
                    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, /* 2 */
                    {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}, /* 3 */
                    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, /* 4 */
                    {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, /* 5 */
                    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, /* 6 */
                    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, /* 7 */
                    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, /* 8 */
                    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, /* 9 */
                    {0x00,0x0E,0x01,0x0F,0x11,0x0F,0x00}, /* a */
                    {0x10,0x10,0x1E,0x11,0x11,0x1E,0x00}, /* b */
                    {0x00,0x0E,0x11,0x10,0x11,0x0E,0x00}, /* c */
                    {0x01,0x01,0x0F,0x11,0x11,0x0F,0x00}, /* d */
                    {0x00,0x0E,0x11,0x1F,0x10,0x0E,0x00}, /* e */
                    {0x06,0x09,0x08,0x1C,0x08,0x08,0x08}, /* f */
                };
                auto g2 = [&](char c) -> const unsigned char* {
                    if (c >= '0' && c <= '9') return G2[c - '0'];
                    if (c >= 'a' && c <= 'f') return G2[10 + (c - 'a')];
                    if (c >= 'A' && c <= 'F') return G2[10 + (c - 'A')];
                    switch (c) {
                        case 'D': { static const unsigned char r[7] = {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E}; return r; }
                        case 'L': { static const unsigned char r[7] = {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}; return r; }
                        case 'H': { static const unsigned char r[7] = {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}; return r; }
                        case 'S': { static const unsigned char r[7] = {0x0E,0x11,0x10,0x0E,0x01,0x11,0x0E}; return r; }
                        case '-': { static const unsigned char r[7] = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}; return r; }
                        case '=': { static const unsigned char r[7] = {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}; return r; }
                        default:  { static const unsigned char r[7] = {0,0,0,0,0,0,0}; return r; }
                    }
                };
                const char* rid = grove_runtime_build_id ? grove_runtime_build_id() : "unversioned";
                char idtxt[96];
                snprintf(idtxt, sizeof idtxt, "DLL %.8s SH %.8s", rid ? rid : "?", GROVE_BUILD_ID);
                const int sc = 3, ox = 12, oy2 = 10 + 7 * sc + 16, cw = 6 * sc, chh = 7 * sc;
                for (int yy = 0; yy < chh + 12; ++yy)
                    for (int xx = 0; xx < 24 * cw + 12; ++xx) {
                        unsigned char* q = base + size_t(oy2 - 6 + yy) * pitch + size_t(ox - 6 + xx) * 4;
                        q[0] = 20; q[1] = 20; q[2] = 20; q[3] = 200;
                    }
                int cx2 = ox;
                for (const char* p = idtxt; *p; ++p) {
                    const unsigned char* rows = g2(*p);
                    for (int col = 0; col < 5; ++col)
                        for (int row = 0; row < 7; ++row)
                            if (rows[row] & (1 << (4 - col))) {
                                unsigned char* q = base + size_t(oy2 + row * sc) * pitch + size_t(cx2 + col * sc) * 4;
                                for (int dy = 0; dy < sc; ++dy)
                                    for (int dx = 0; dx < sc; ++dx) {
                                        unsigned char* r2 = q + size_t(dy) * pitch + size_t(dx) * 4;
                                        r2[0] = 255; r2[1] = 255; r2[2] = 255; r2[3] = 255;
                                    }
                            }
                    cx2 += cw;
                }
            }
            /* 0.8.273.0: delier la SRV avant d ecrire la texture (une SRV
             * encore liee au frame precedent peut faire ignorer l upload sur
             * le pilote console). On la relie juste apres, avant le Draw. */
            { ID3D11ShaderResourceView* none = nullptr; g_ctx->PSSetShaderResources(0, 1, &none); }
            {
                static bool once = false;
                if (!once) {
                    once = true;
                    char dbg[200];
                    snprintf(dbg, sizeof dbg, "dx: quad first frame %dx%d up px %u %u %u %u | srv %p vb %p lay %p",
                             src_w, src_h, unsigned(up[0]), unsigned(up[1]), unsigned(up[2]), unsigned(up[3]),
                             (void*)g_src_srv.Get(), (void*)g_fs_vb.Get(), (void*)g_fs_layout.Get());
                    grove_log_appdata(dbg);
                }
            }
            g_ctx->UpdateSubresource(g_src_tex.Get(), 0, nullptr, up, UINT(src_w) * 4, 0);  /* 0.8.124.0 DEFAULT */
            ComPtr<ID3D11Texture2D> back;
            if (SUCCEEDED(g_swap->GetBuffer(0, __uuidof(ID3D11Texture2D), &back)) && back) {
                /* 0.8.271.0: quad plein ecran texture, etire 1280x720 -> taille
                 * physique du panneau (g_swap_w x g_swap_h). Remplace le
                 * CopyResource 1:1 qui laissait l image dans un coin. */
                static ID3D11Texture2D* rtv_tex = nullptr;
                static ComPtr<ID3D11RenderTargetView> rtv;
                if (rtv_tex != back.Get() || !rtv) {
                    rtv.Reset();
                    if (FAILED(g_dev->CreateRenderTargetView(back.Get(), nullptr, &rtv))) {
                        static bool told = false;
                        if (!told) { told = true; grove_log_appdata("dx: RTV backbuffer refused (repli, retry)"); }
                        return 1;   /* B2: on retente au frame suivant, on ne tue pas la boucle */
                    }
                    rtv_tex = back.Get();
                }
                {
                    g_ctx->OMSetRenderTargets(1, rtv.GetAddressOf(), nullptr);
                    D3D11_TEXTURE2D_DESC bdd{};
                    back->GetDesc(&bdd);
                    D3D11_VIEWPORT vp{0.0f, 0.0f, float(bdd.Width), float(bdd.Height), 0.0f, 1.0f};
                    g_ctx->RSSetViewports(1, &vp);
                    g_ctx->RSSetState(g_fs_rs.Get());
                    g_ctx->OMSetBlendState(g_fs_blend.Get(), nullptr, 0xFFFFFFFF);
                    UINT stride = 5 * sizeof(float), off = 0;
                    ID3D11Buffer* vb = g_fs_vb.Get();
                    g_ctx->IASetInputLayout(g_fs_layout.Get());
                    g_ctx->IASetVertexBuffers(0, 1, &vb, &stride, &off);
                    g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                    g_ctx->VSSetShader(g_fs_vs.Get(), nullptr, 0);
                    g_ctx->PSSetShader(g_fs_ps.Get(), nullptr, 0);
                    ID3D11ShaderResourceView* srv = g_src_srv.Get();
                    g_ctx->PSSetShaderResources(0, 1, &srv);
                    ID3D11SamplerState* smp = g_fs_samp.Get();
                    g_ctx->PSSetSamplers(0, 1, &smp);
                    g_ctx->Draw(3, 0);
                    {
                        static bool once2 = false;
                        if (!once2) { once2 = true; grove_log_appdata("dx: quad drawn (3 verts)"); }
                    }
                    /* B1: detacher le RTV AVANT Present1 (un RTV lie pendant
                     * Present, ou libere alors qu il est lie, est une source
                     * connue d ecran noir sur le pilote console). */
                    g_ctx->OMSetRenderTargets(0, nullptr, nullptr);
                }
                const auto t1 = std::chrono::steady_clock::now();
                DXGI_PRESENT_PARAMETERS pp{};
                presentmode_read_env();
                const HRESULT hrp = g_swap->Present1(g_pm_sync, 0, &pp);  /* presentmode: 0=Immediate, 1=Fifo */
                const auto t2 = std::chrono::steady_clock::now();
                g_last_copy_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
                g_last_pres_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
                g_last_present_wait_us = std::chrono::duration<double, std::micro>(t2 - t1).count();
                return FAILED(hrp) ? 4 : 0;
            }
            }  /* 0.8.124.0 ferme le if(true) d upload */
        }
    }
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
                const int sc = c;   /* 0.8.272.0: trame BGRA native, aucun swap */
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
    presentmode_read_env();
    const HRESULT hrp = g_swap->Present1(g_pm_sync, 0, &pp);  /* presentmode: 0=Immediate, 1=Fifo */
    const auto t_pres1 = std::chrono::steady_clock::now();
    /* 0.8.120.0: durees d etapes de la derniere presentation (boucle present_loop). */
    g_last_copy_ms = std::chrono::duration<double, std::milli>(t_copy1 - t_copy0).count();
    g_last_pres_ms = std::chrono::duration<double, std::milli>(t_pres1 - t_copy1).count();
    g_last_present_wait_us = std::chrono::duration<double, std::micro>(t_pres1 - t_copy1).count();
    return FAILED(hrp) ? 4 : 0;
}
/* The present loop: ask the runtime for a finished frame, copy it into the
 * swapchain, present. One thread, no wgpu, no shader. */
typedef int (*read_frame_fn)(unsigned char*, int, int*, int*);

namespace {
DWORD WINAPI present_loop(LPVOID param) {
    /* 0.8.143.0 MESURE ENV CONSOLE: priorite basse de la coquille. Le
     * polling hash (~330 lectures/s) ne doit pas concurrencer le
     * thread RSX sur les coeurs limites du mode dev. */
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    auto fn = reinterpret_cast<read_frame_fn>(param);
    if (!fn) { grove_log_appdata("dx: no read_frame"); return 0; }
    unsigned char* buf = static_cast<unsigned char*>(
        VirtualAlloc(nullptr, size_t(1920) * 1080 * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!buf) return 0;
    /* 0.8.227.0: anneau RAM de l enregistreur (echoue => enregistreur muet, rendu intact) */
    /* 0.8.270.0: enregistreur COUPE par defaut (test de preuve annule par
     * Maxime; la capture ecrivait ~110 Mo/min dans LocalState). GOWA_REC=1
     * le rallume pour un diagnostic. Aucun effet sur le rendu. */
    static const bool rec_on = std::getenv("GOWA_REC") != nullptr;
    if (rec_on)
        g_rec_ring = static_cast<unsigned char*>(VirtualAlloc(nullptr, kRecFrames * kRecBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    grove_log_appdata(g_rec_ring ? "dx: rec ring allocated" : "dx: recorder off (GOWA_REC unset)");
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
            const bool is_new = (reads > 1 && hh != prev_hash);
            if (is_new) cnt_new++;
            prev_hash = hh;
            /* 0.8.186.0 SONDE COUTURE (mesure seule): periodes entre
             * lectures dont le hash change, fenetre 5 s. Si la coquille
             * ne voit que ~8-11/s alors que frame_seq avance a ~16/s,
             * ce sont des trames publiees jamais relues (couture entre
             * la boucle de polling Sleep(2) et la publication async). */
            static auto seam_t0 = std::chrono::steady_clock::now();
            static uint64_t seam_n = 0; static double seam_min=1e9, seam_max=0.0, seam_sum=0.0;
            static auto seam_last = seam_t0;
            if (is_new) {
                const auto _now = std::chrono::steady_clock::now();
                const double _dt = std::chrono::duration<double, std::milli>(_now - seam_last).count();
                if (seam_n) { if (_dt < seam_min) seam_min = _dt; if (_dt > seam_max) seam_max = _dt; seam_sum += _dt; }  /* ternaires: macros min/max de windows.h */
                seam_last = _now; seam_n++;
                if (_now - seam_t0 >= std::chrono::seconds(5)) {
                    char sm[160];
                    snprintf(sm, sizeof sm, "dx sonde couture 5s: nouvelles=%llu periode ms min %.2f moy %.2f max %.2f", (unsigned long long)seam_n, seam_n > 1 ? seam_min : 0.0, seam_n > 1 ? seam_sum / double(seam_n - 1) : 0.0, seam_max);
                    grove_log_appdata(sm);
                    seam_t0 = _now; seam_n=0; seam_min=1e9; seam_max=0.0; seam_sum=0.0; seam_last=_now;
                }
            }
            /* 0.8.227.0 RECORDER+DETECTOR: only on genuinely new frames. */
            if (is_new) {
                rec_push(buf, w, h);
                /* detector on 160x90 sample */
                static unsigned char* det_small = nullptr;
                if (!det_small) det_small = static_cast<unsigned char*>(VirtualAlloc(nullptr, size_t(160) * 90 * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
                if (det_small) {
                    for (int y = 0; y < 90; ++y) {
                        const unsigned char* srow = buf + size_t(y * h / 90) * size_t(w) * 4;
                        unsigned char* drow = det_small + size_t(y) * 160 * 4;
                        for (int x = 0; x < 160; ++x) {
                            const unsigned char* sp = srow + size_t(x * w / 160) * 4;
                            drow[x*4+0]=sp[0]; drow[x*4+1]=sp[1]; drow[x*4+2]=sp[2]; drow[x*4+3]=sp[3];
                        }
                    }
                    static auto det_t0 = std::chrono::steady_clock::now();
                    static uint64_t det_n = 0; static double det_flat_sum = 0.0, det_flat_max = 0.0, det_diff_sum = 0.0, det_diff_max = 0.0;
                    static uint64_t seq = 0;
                    ++seq; ++det_n;
                    double flat_pct = 0.0;
                    { int flat = 0, tot = 0;
                      for (int by = 0; by < 90; by += 32) for (int bx = 0; bx < 160; bx += 32) {
                        unsigned int mn[3] = {255,255,255}, mx[3] = {0,0,0};
                        for (int y = by; y < by + 32 && y < 90; ++y) for (int x = bx; x < bx + 32 && x < 160; ++x) {
                            const unsigned char* p = det_small + (size_t(y) * 160 + x) * 4;
                            for (int c = 0; c < 3; ++c) { if (p[c] < mn[c]) mn[c] = p[c]; if (p[c] > mx[c]) mx[c] = p[c]; }
                        }
                        ++tot;
                        if (mx[0]-mn[0] <= 2 && mx[1]-mn[1] <= 2 && mx[2]-mn[2] <= 2) ++flat;
                      }
                      flat_pct = tot ? 100.0 * flat / tot : 0.0;
                    }
                    double diff_mean = 0.0;
                    if (g_prev_small) {
                        unsigned long long s = 0;
                        for (size_t i = 0; i < size_t(160) * 90; ++i) {
                            for (int c = 0; c < 3; ++c) {
                                int d = int(det_small[i*4+c]) - int(g_prev_small[i*4+c]);
                                s += (unsigned long long)(d < 0 ? -d : d);
                            }
                        }
                        diff_mean = double(s) / double(size_t(160) * 90 * 3);
                    }
                    if (flat_pct > det_flat_max) det_flat_max = flat_pct;
                    if (diff_mean > det_diff_max) det_diff_max = diff_mean;
                    det_flat_sum += flat_pct; det_diff_sum += diff_mean;
                    if (!g_prev_small) g_prev_small = static_cast<unsigned char*>(VirtualAlloc(nullptr, size_t(160) * 90 * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
                    if (g_prev_small) memcpy(g_prev_small, det_small, size_t(160) * 90 * 4);
                    const auto nowd = std::chrono::steady_clock::now();
                    if (nowd - det_t0 >= std::chrono::seconds(5)) {
                        char dm[224];
                        _snprintf_s(dm, sizeof dm, _TRUNCATE, "dx rec 5s: seq=%llu flat%% moy %.1f max %.1f | diff moy %.2f max %.2f | rec_e-fichiers seq=%llu frames=%llu",
                            seq, det_n ? det_flat_sum / double(det_n) : 0.0, det_flat_max,
                            det_n ? det_diff_sum / double(det_n) : 0.0, det_diff_max, g_rec_seq, g_rec_written);
                        grove_log_appdata(dm);
                        static auto rec_t0 = std::chrono::steady_clock::now();
                        if (nowd - rec_t0 >= std::chrono::seconds(60)) { rec_flush(); rec_t0 = nowd; }  /* 0.8.227.0 vidage minute */
                        det_t0 = nowd; det_n = 0; det_flat_sum = 0.0; det_flat_max = 0.0; det_diff_sum = 0.0; det_diff_max = 0.0;
                    }
                }
            }
            /* 0.8.131.0: pas de trame nouvelle = pas de presentation (fin de
             * la boucle libre 255/s qui volait un coeur au runtime).
             * L attente se fait sur Sleep(2) par tour; le hash coute ~0. */
            if (!is_new) { Sleep(2); continue; }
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
        /* presentmode: fenetre glissante 600 echantillons d'attente Present1
         * (present_wait_us) pour p50/p95/max. Ring fixe, aucun realloc. */
        static double pw_ring[600] = {};
        static size_t pw_head = 0;
        static uint64_t pw_seen = 0;
        const int rc = grove_dx_present(buf, w, h);
        if (rc == 0) {
            const auto nowp = std::chrono::steady_clock::now();
            const double dtp = std::chrono::duration<double, std::milli>(nowp - pres_last).count();
            pres_last = nowp; pres_ms_sum += dtp; pres_n++;
            if (dtp > pres_worst) pres_worst = dtp;
            pw_ring[pw_head] = g_last_present_wait_us;
            pw_head = (pw_head + 1) % 600;
            pw_seen++;
            const double win = std::chrono::duration<double>(nowp - pres_t0).count();
            if (win >= 1.0) {
                char pm2[160];
                snprintf(pm2, sizeof pm2, "dx: pres=%.1f/s lues=%.1f/s nouv=%.1f/s ms=%.1f pire=%.0f lect=%.1fms copie=%.1fms pres1=%.1fms", double(pres_n) / win, double(cnt_reads) / win, double(cnt_new) / win, pres_n ? pres_ms_sum / double(pres_n) : 0.0, pres_worst, cnt_reads ? sum_read_ms / double(cnt_reads) : 0.0, cnt_reads ? sum_copy_ms / double(cnt_reads) : 0.0, cnt_reads ? sum_pres_ms / double(cnt_reads) : 0.0);
                grove_log_appdata(pm2);
                /* presentmode: p50/p95/max des attentes Present1 (us) sur la
                 * fenetre 600. Tri d'insertion sur une copie fixe (1x/s).
                 * presentq: meme fenetre, une ligne par fenetre portant
                 * images= (BufferCount reel demande) + les trois attentes.
                 * acquire/flip vivent cote DLL (presenter/frametimeline):
                 * 0 ici est honnete, la sonde DLL porte les vraies valeurs. */
                {
                    const size_t nn = pw_seen < 600 ? size_t(pw_seen) : size_t(600);
                    if (nn) {
                        static double sorted[600];
                        double mx = 0.0;
                        for (size_t i = 0; i < nn; ++i) {
                            sorted[i] = pw_ring[i];
                            if (sorted[i] > mx) mx = sorted[i];
                        }
                        for (size_t i = 1; i < nn; ++i) {
                            const double v = sorted[i];
                            size_t j = i;
                            while (j > 0 && sorted[j - 1] > v) { sorted[j] = sorted[j - 1]; --j; }
                            sorted[j] = v;
                        }
                        const double p50 = sorted[(nn * 50) / 100];
                        const double p95 = sorted[(nn * 95) / 100];
                        char pwm[160];
                        snprintf(pwm, sizeof pwm, "present_wait_us p50=%.0f p95=%.0f max=%.0f n=%llu", p50, p95, mx, (unsigned long long)nn);
                        grove_log_appdata(pwm);
                        /* presentq: images + present_wait p50/p95/max;
                         * acquire_wait_us/flip_wait_us p50 = 0 cote coquille
                         * (mesures DLL), presents tels quels ici. */
                        char pqm[220];
                        snprintf(pqm, sizeof pqm,
                                 "presentq: images=%u present_wait_us p50=%.0f p95=%.0f max=%.0f acquire_wait_us p50=0 flip_wait_us p50=0 n=%llu",
                                 unsigned(g_pm_buffers), p50, p95, mx,
                                 (unsigned long long)nn);
                        grove_log_appdata(pqm);
                    }
                }
                g_ov_pres = double(pres_n) / win; g_ov_nouv = double(cnt_new) / win; g_ov_ms = pres_n ? pres_ms_sum / double(pres_n) : 0.0;  /* 0.8.121.0 texte TV */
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
