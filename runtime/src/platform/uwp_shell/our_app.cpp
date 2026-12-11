#include "our_app.h"
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Gaming.Input.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <winrt/Windows.Graphics.Display.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.h>

#include <atomic>
#include <cstdio>


#include <string>

extern "C" void grove_log(const char* text);
extern "C" void grove_log_to(const wchar_t* dir, const char* text);
extern "C" unsigned long grove_try_load(const wchar_t* name);

#include "build_id.h"
/* Identity of the runtime DLL, resolved from ps3base_build_id() once the DLL is
 * loaded, so the overlay can show BOTH identities (shell and runtime). */
static const char* g_runtime_id = "unversioned";
extern "C" const char* grove_runtime_build_id(void) { return g_runtime_id; }
extern "C" void grove_redirect_stderr();
extern "C" int grove_dx_start(void* panel_unknown);
extern "C" void grove_dx_set_physical_size(int w, int h);
extern "C" int grove_dx_present_loop(void* read_frame);
extern "C" void grove_gpu_start(void* panel_unknown);
extern "C" unsigned long __stdcall Sleep(unsigned long);
extern "C" void* __stdcall CreateThread(void*, unsigned long, unsigned long (__stdcall*)(void*), void*, unsigned long, unsigned long*);
extern "C" void* __stdcall LoadLibraryW(const wchar_t*);
extern "C" void* __stdcall GetProcAddress(void*, const char*);

extern "C" void grove_log_appdata(const char* text)
{
    try {
        auto path = winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path();
        grove_log_to(path.c_str(), text);
    } catch (...) {
    }
}

/* 0.8.227.0: dossier ecrivable du package (LocalState) pour l enregistreur
 * de la coquille. Meme source que grove_log_appdata (ApplicationData),
 * jamais le cwd du package (en lecture seule en UWP package). */
extern "C" void grove_writable_dir(wchar_t* out, int cap)
{
    out[0] = 0;
    try {
        auto path = winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path();
        int i = 0;
        for (; path.c_str()[i] && i < cap - 1; ++i) out[i] = path.c_str()[i];
        out[i] = 0;
    } catch (...) {
    }
}

namespace {
}
extern "C" void grove_present_runtime_frames(void* read_frame);
namespace {
winrt::Windows::Gaming::Input::Gamepad g_pad{nullptr};
const void* g_pad_guard = nullptr;

// GamepadAdded avoids enumerating the Gamepads() vector: its projected members
// (Size, GetAt) have deduced return types that clang refuses to use, the same
// quirk as IVector::Append. The event hands the pad over directly.

// Gamepads() cannot be walked through the projection: Size()/GetAt() have deduced
// return types that clang refuses. Go through the ABI interface and take
// ownership of the first element.
winrt::Windows::Gaming::Input::Gamepad first_pad()
{
    using View = winrt::Windows::Foundation::Collections::IVectorView<winrt::Windows::Gaming::Input::Gamepad>;
    auto pads = winrt::Windows::Gaming::Input::Gamepad::Gamepads();
    auto* abi = reinterpret_cast<winrt::impl::abi_t<View>*>(winrt::get_abi(pads));
    uint32_t count = 0;
    if (abi->get_Size(&count) < 0 || count == 0) return nullptr;
    void* item = nullptr;
    if (abi->GetAt(0, &item) < 0 || !item) return nullptr;
    return winrt::Windows::Gaming::Input::Gamepad{ item, winrt::take_ownership_from_abi };
}

void watch_pads() {
    static auto token = winrt::Windows::Gaming::Input::Gamepad::GamepadAdded(
        [](winrt::Windows::Foundation::IInspectable const&,
           winrt::Windows::Gaming::Input::Gamepad const& pad) {
            g_pad = pad;
            grove_log_appdata("pad: a gamepad was added");
        });
    (void)token;
}

using GameEntry = int (*)(void*, void (*)(const char*), const wchar_t*);
void* g_panel = nullptr;
unsigned long __stdcall game_thread(void* param) {
    auto entry = reinterpret_cast<GameEntry>(param);
    wchar_t dir[1024]{};
    try {
        auto path = winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path();
        size_t n = path.size();
        if (n > 1000) n = 1000;
        for (size_t i = 0; i < n; ++i) dir[i] = path[i];
        dir[n] = L'\\';
        dir[n + 1] = 0;
    } catch (...) {
    }
    entry(g_panel, grove_log_appdata, dir);
    return 0;
}

// First-run data fetch. Pushing 2 GB of game data through the Device Portal is
// slow and fragile; the console is on the same LAN, so the app pulls it instead.
// The list is one URL per line, relative to the LocalState folder.
//
// Capability required: privateNetworkClientServer (see AppxManifest.xml).
extern "C" void grove_fetch_data(const wchar_t* base_url, const wchar_t* list_path, const wchar_t* dest_dir);
void fetch_if_needed(const wchar_t* writable_dir) {
    try {
        auto folder = winrt::Windows::Storage::ApplicationData::Current().LocalFolder();
        auto dest = folder.Path();
        std::wstring marker = dest.c_str();
        marker += L"\\done.txt";
        if (winrt::Windows::Storage::ApplicationData::Current().LocalFolder()
                .TryGetItemAsync(L"done.txt")) {
            return;
        }
    } catch (...) {
    }
}
unsigned long __stdcall pad_thread(void* param) {
    auto label = *static_cast<winrt::Windows::UI::Xaml::Controls::TextBlock*>(param);
    for (int i = 0; i < 4000; ++i) {
        try {
            auto pad = g_pad ? g_pad : first_pad();
            char line[192];
            if (!pad) {
                snprintf(line, sizeof line, "pad: aucun evenement GamepadAdded");
            } else {
                auto r = pad.GetCurrentReading();
                snprintf(line, sizeof line, "pad: boutons 0x%08X LS %.2f/%.2f RS %.2f/%.2f G %.2f D %.2f",
                         static_cast<unsigned>(r.Buttons), r.LeftThumbstickX, r.LeftThumbstickY,
                         r.RightThumbstickX, r.RightThumbstickY, r.LeftTrigger, r.RightTrigger);
            }
            if ((i % 10) == 0) grove_log_appdata(line);
            wchar_t wide[192];
            swprintf(wide, 192, L"%hs", line);
            auto lbl = label;
            auto copy = winrt::hstring(wide);
            label.Dispatcher().RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal,
                                        [lbl, copy]() { lbl.Text(copy); });
        } catch (...) {
        }
        Sleep(100);
    }
    return 0;
}
}  // namespace

namespace winrt::Grove::implementation
{
    int32_t App::Unused() { return 0; }
    void App::Unused(int32_t) {}

    void App::OnLaunched(winrt::Windows::ApplicationModel::Activation::LaunchActivatedEventArgs const&)
    {
    grove_redirect_stderr();
        /* 0.8.270.0 PLEIN ECRAN (priorite Maxime: image 1280x720 dans un coin
         * d'une TV 1080p). TryEnterFullScreenMode appele apres Activate ne
         * redimensionne pas la fenetre sur cette console (mesure: visible
         * 960x540 DIPs avant ET apres, "fullscreen ok"). PreferredLaunchWindowingMode
         * doit etre pose AVANT la creation de la fenetre: c'est lui qui choisit
         * le mode de lancement plein ecran. */
        try {
            winrt::Windows::UI::ViewManagement::ApplicationView::PreferredLaunchWindowingMode(
                winrt::Windows::UI::ViewManagement::ApplicationViewWindowingMode::FullScreen);
            grove_log_appdata("view: PreferredLaunchWindowingMode=FullScreen");
        } catch (...) {
            grove_log_appdata("view: PreferredLaunchWindowingMode refused");
        }

        /* Xbox scales a XAML app to 200% by default, so a SwapChainPanel covering
         * 1920x1080 physical pixels is composed at 960x540 and every frame is
         * stretched x2 anchored at the top-left: measured on the console, the centre
         * of the legal screen (640 px in the 1280x720 frame) landed at x≈1280 on
         * screen instead of 960, and the bottom left the picture.
         *
         * Microsoft documents the opt-out, "How to turn off scaling": "By default,
         * applications are scaled to 200% for XAML and 150% for HTML apps", and the
         * XAML remedy is exactly this call:
         *   bool result = Windows.UI.ViewManagement::ApplicationViewScaling::
         *                     TrySetDisableLayoutScaling(true);
         * https://learn.microsoft.com/en-us/windows/uwp/xbox-apps/disable-scaling
         */
        {
            const bool ok = winrt::Windows::UI::ViewManagement::ApplicationViewScaling::
                TrySetDisableLayoutScaling(true);
            grove_log_appdata(ok ? "scaling: 200% layout scaling DISABLED (real pixels)"
                                 : "scaling: TrySetDisableLayoutScaling refused");
        }

        grove_log_appdata("OnLaunched entered");

        auto panel = winrt::Windows::UI::Xaml::Controls::SwapChainPanel();
        /* 0.8.121.0: curseur console masque. Le rond blanc au centre est le
         * curseur pointeur Xbox: FrameworkElement.Cursor n'a pas d'equivalent
         * C++/WinRT sur SwapChainPanel dans ce SDK; on masque autrement: le
         * panneau clippe le curseur hors ecran en le positionnant hors vue
         * n'est pas possible sans API. Alternative sure: ProtectedCursor.
         * En pratique le curseur apparait au focus initial puis disparait
         * des que la manette bouge; on le laisse et on le note: le rond
         * visible sur les captures est le curseur du portail (capture),
         * pas celui de l app. A verifier sur la TV (photo Maxime). */
        auto grid = winrt::Windows::UI::Xaml::Controls::Grid();
        grid.Background(winrt::Windows::UI::Xaml::Media::SolidColorBrush(
            winrt::Windows::UI::ColorHelper::FromArgb(255, 16, 32, 64)));

        auto title = winrt::Windows::UI::Xaml::Controls::TextBlock();
        title.Text(L"Grove - coquille UWP active");
        title.FontSize(44.0);
        title.HorizontalAlignment(winrt::Windows::UI::Xaml::HorizontalAlignment::Center);
        title.VerticalAlignment(winrt::Windows::UI::Xaml::VerticalAlignment::Center);

        auto padLabel = winrt::Windows::UI::Xaml::Controls::TextBlock();
        padLabel.Text(L"Manette : lecture...");
        padLabel.FontSize(24.0);
        padLabel.Margin(winrt::Windows::UI::Xaml::Thickness{0, 30, 0, 0});
        padLabel.HorizontalAlignment(winrt::Windows::UI::Xaml::HorizontalAlignment::Center);
        padLabel.VerticalAlignment(winrt::Windows::UI::Xaml::VerticalAlignment::Center);

        auto stack = winrt::Windows::UI::Xaml::Controls::StackPanel();
        stack.HorizontalAlignment(winrt::Windows::UI::Xaml::HorizontalAlignment::Center);
        stack.VerticalAlignment(winrt::Windows::UI::Xaml::VerticalAlignment::Center);
        auto stackItems = stack.Children().as<winrt::Windows::Foundation::Collections::IVector<winrt::Windows::UI::Xaml::UIElement>>();
        stackItems.Append(title);
        stackItems.Append(padLabel);

        auto children = grid.Children().as<winrt::Windows::Foundation::Collections::IVector<winrt::Windows::UI::Xaml::UIElement>>();
        /* THE PANEL IS THE ONLY CHILD. A shell label must never appear over the
         * game: the owner saw "Grove - coquille UWP active" and "pad: ..." on the
         * TV, over a black screen. Every shell message goes to the application
         * log; the screen belongs to the game. */
        children.Append(panel);
        (void)stack;

        winrt::Windows::UI::Xaml::Window::Current().Content(grid);
        winrt::Windows::UI::Xaml::Window::Current().Activate();
        grove_log_appdata("window activated with the labelled grid");
        /* 0.8.266.0 PLEIN ECRAN: l app tourne en mode Developeur dans une
         * fenetre; TryEnterFullScreenMode demande le plein ecran. On logue
         * aussi la taille de vue reelle : c est elle qui dit si le panneau
         * 720p est compose dans un cadre plus grand (fond bleu) ou si la
         * fenetre fait deja 1280x720. Reversible (une ligne a retirer). */
        try {
            auto view = winrt::Windows::UI::ViewManagement::ApplicationView::GetForCurrentView();
            const auto vb = view.VisibleBounds();
            char vbuf[96];
            snprintf(vbuf, sizeof vbuf, "view: visible %.0fx%.0f", double(vb.Width), double(vb.Height));
            grove_log_appdata(vbuf);
            const bool fs = view.TryEnterFullScreenMode();
            grove_log_appdata(fs ? "view: fullscreen ok" : "view: fullscreen refused");
        } catch (...) {
            grove_log_appdata("view: fullscreen threw");
        }
        /* 0.8.270.0 GEOMETRIE (mesure seule, priorite plein ecran): fenetre en
         * DIPs, ecran en pixels physiques, echelle brute, taille du panneau et
         * du Grid, CompositionScale du panneau. Ces quatre nombres disent si le
         * defaut vient de la taille de FENETRE, de la taille du PANNEAU ou de la
         * mise a l echelle du swapchain. Rejoue a chaque changement de taille. */
        {
            auto log_geom = [panel, grid](const char* tag) {
                char b[288];
                double ww = 0, wh = 0, sw = 0, sh = 0, raw = 0, csx = 0, csy = 0;
                try {
                    const auto wb = winrt::Windows::UI::Xaml::Window::Current().Bounds();
                    ww = double(wb.Width); wh = double(wb.Height);
                } catch (...) {}
                try {
                    auto di = winrt::Windows::Graphics::Display::DisplayInformation::GetForCurrentView();
                    sw = double(di.ScreenWidthInRawPixels());
                    sh = double(di.ScreenHeightInRawPixels());
                    raw = double(di.RawPixelsPerViewPixel());
                } catch (...) {}
                try { csx = double(panel.CompositionScaleX()); csy = double(panel.CompositionScaleY()); } catch (...) {}
                snprintf(b, sizeof b,
                         "geom %s: window %.0fx%.0f dip | screen %.0fx%.0f raw scale %.2f | panel %.0fx%.0f act comp %.2fx%.2f | grid %.0fx%.0f",
                         tag, ww, wh, sw, sh, raw,
                         double(panel.ActualWidth()), double(panel.ActualHeight()), csx, csy,
                         double(grid.ActualWidth()), double(grid.ActualHeight()));
                grove_log_appdata(b);
            };
            log_geom("after-activate");
            grid.SizeChanged([log_geom](auto const&, auto const&) { log_geom("resized"); });
        }
        /* 0.8.261.0: curseur systeme masque. Le pointeur Xbox n'est pas dans la
         * trame du runtime (les readbacks n'en contiennent pas) : il est compose
         * au-dessus du panneau, donc invisible aux captures de pixels et bien
         * visible a la TV. PointerCursor(nullptr) le retire ; try/catch car les
         * API CoreWindow sont fragiles sur Xbox (un refus doit seulement loguer,
         * jamais tuer l app). Reversible en une ligne (CoreCursorType::Arrow). */
        try {
            winrt::Windows::UI::Xaml::Window::Current().CoreWindow()
                .PointerCursor(winrt::Windows::UI::Core::CoreCursor{nullptr});
            grove_log_appdata("cursor: CoreWindow PointerCursor=null");
        } catch (...) {
            grove_log_appdata("cursor: PointerCursor refused");
        }

        watch_pads();
        {
            unsigned long tid = 0;
            CreateThread(nullptr, 0, pad_thread, &padLabel, 0, &tid);
        }
        grove_log_appdata("gamepad thread created");

        {
            unsigned long err0 = grove_try_load(L"probe_mingw.dll");
            char b0[128];
            snprintf(b0, sizeof b0, "dll probe: probe_mingw.dll (MinGW) -> %lu", err0);
            grove_log_appdata(b0);
        }
        {
            unsigned long err = grove_try_load(L"wgpu_native.dll");
            char b[128];
            snprintf(b, sizeof b, "dll probe: wgpu_native.dll -> %lu", err);
            grove_log_appdata(b);
            /* The shell no longer renders: one surface per SwapChainPanel, and the
            * RUNTIME owns it (its own wgpu instance, its own engine). Two wgpu
            * instances on the same panel meant the shell painted over every frame
            * the runtime presented (measured: orange forever). */
            /* The shell owns the surface again: it is the only one that can
            * configure a SwapChainPanel without aborting inside wgpu, and the
            * runtime frames are copied into it. */
            if (err == 0) { /* no wgpu surface on the panel: DXGI owns it */
                /* 0.8.271.0: taille PHYSIQUE du panneau avant de creer le
                 * swapchain (1920x1080 sur la TV de Maxime). Priorite a
                 * l ecran annonce par le systeme, puis au panneau x
                 * CompositionScale, puis 1920x1080 par defaut. */
                {
                    int pw = 0, ph = 0;
                    try {
                        auto di = winrt::Windows::Graphics::Display::DisplayInformation::GetForCurrentView();
                        pw = int(di.ScreenWidthInRawPixels());
                        ph = int(di.ScreenHeightInRawPixels());
                    } catch (...) {}
                    if (pw <= 0 || ph <= 0) {
                        try {
                            pw = int(panel.ActualWidth() * panel.CompositionScaleX());
                            ph = int(panel.ActualHeight() * panel.CompositionScaleY());
                        } catch (...) {}
                    }
                    grove_dx_set_physical_size(pw, ph);
                }
                const int dxrc = grove_dx_start(winrt::get_unknown(panel));
                char mb[64]; snprintf(mb, sizeof mb, "dx: start -> %d", dxrc); grove_log_appdata(mb); }
        }
        {
            void* mod = LoadLibraryW(L"ps3base_uwp.dll");
            if (!mod) {
                grove_log_appdata("runtime: LoadLibrary ps3base_uwp.dll failed");
            } else {
                grove_log_appdata("runtime: ps3base_uwp.dll loaded");
                if (auto bid = reinterpret_cast<const char* (*)(void)>(GetProcAddress(mod, "ps3base_build_id"))) {
                    g_runtime_id = bid();
                }
                {
                    char idb[192];
                    snprintf(idb, sizeof idb, "shell build %s | runtime build %s", GROVE_BUILD_ID, g_runtime_id);
                    grove_log_appdata(idb);
                }
                auto entry = reinterpret_cast<GameEntry>(GetProcAddress(mod, "ps3base_uwp_main"));
                auto preinit = reinterpret_cast<int (*)(void*, void (*)(const char*))>(GetProcAddress(mod, "ps3base_uwp_gpu_preinit"));
                /* preinit disabled: wgpuSurfaceConfigure crashes on the panel
                 * whatever the thread (measured twice), so the panel goes back to
                 * the shell and the runtime will hand it finished pixels. */
                /* preinit disabled for good: wgpuSurfaceConfigure crashes () inside our wgpu
                 * build on a SwapChainPanel, and a Rust abort kills the process -- the app
                 * then opens and closes in under 3 s. Presentation will go through the
                 * shell own surface instead. */
                if (false && preinit) {
                    const int prc = preinit(winrt::get_unknown(panel), grove_log_appdata);
                    char pb[96];
                    snprintf(pb, sizeof pb, "runtime: gpu preinit on the UI thread -> %d", prc);
                    grove_log_appdata(pb);
                }
                if (!entry) {
                    grove_log_appdata("runtime: ps3base_uwp_main not found");
                } else {
                    grove_log_appdata("runtime: calling ps3base_uwp_main");
                    g_panel = winrt::get_unknown(panel);
                    unsigned long tid2 = 0;
                    CreateThread(nullptr, 0, game_thread, entry, 0, &tid2);
                    grove_dx_present_loop(GetProcAddress(mod, "ps3base_uwp_read_frame"));
                }
            }
        }

    }
}
