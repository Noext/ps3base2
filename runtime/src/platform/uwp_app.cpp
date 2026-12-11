/* ps3base -- the UWP shell: a SwapChainPanel and nothing else.
 *
 * WHY THIS FILE EXISTS: a packaged app on Xbox must be a UWP application, and
 * a Win32 executable in a UWP package installs but does not launch (measured
 * on a Series X: 400 'Failed to launch the application.', -2147219190). What
 * the app model activates is the class named by the manifest's EntryPoint, so
 * there has to be an Application subclass in the package.
 *
 * WHY NO XAML FILES: XAML pages need the XAML compiler. A SwapChainPanel can
 * be created in code and set as the window content, which needs no compiler
 * and is the surface wgpu-native can present into (WGPUSurfaceSourceSwapChainPanel).
 *
 * STATE (2026-12-08): the body compiles with clang-cl against the SDK that
 * `xwin` downloads and the C++/WinRT headers it ships, but the MODULE GLUE at
 * the bottom -- the activation factory export that the app model calls -- is
 * not right yet: it was written from memory and clang rejected it
 * (winrt::impl::factory does not exist). cppwinrt.exe generates that file;
 * either run it, or copy the exact shape from a template. Do not guess again.
 */
#if defined(PS3BASE_UWP)

#include <winrt/base.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Gaming.Input.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.h>

#include <cstdio>
#include <windows.h>

#include "runtime/uwp.h"
#include "runtime/uwp_host.h"

namespace {

struct App : winrt::implements<App, winrt::Windows::UI::Xaml::ApplicationT<App>> {
    void OnLaunched(winrt::Windows::ApplicationModel::Activation::LaunchActivatedEventArgs const&) {
        auto panel = winrt::Windows::UI::Xaml::Controls::SwapChainPanel();
        panel.Width(1280.0);
        panel.Height(720.0);
        winrt::Windows::UI::Xaml::Window::Current().Content(panel);
        winrt::Windows::UI::Xaml::Window::Current().Activate();
        ps3base::uwp::attach_panel(panel);
        std::fprintf(stderr, "uwp: panel attached, native %p\n", ps3base::uwp::swapchain_panel_native());
    }
};

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    winrt::Windows::UI::Xaml::Application::Start([](auto&&) { winrt::make<App>(); });
    return 0;
}

#endif  // PS3BASE_UWP
