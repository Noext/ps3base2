/* ps3base -- UWP seams, written but not compiled (see runtime/uwp.h).
 *
 * Every function here is one the Win32 path also fills, so the difference
 * between the two hosts stays in one file: the game, the renderer and the
 * memory layer never ask which host they run on.
 */
#if defined(PS3BASE_UWP)

#include "runtime/uwp.h"
#include "runtime/uwp_host.h"

#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Gaming.Input.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.Controls.h>

#include <windows.ui.xaml.media.dxinterop.h>

namespace {

void* g_panel_native = nullptr;
winrt::Windows::UI::Xaml::Controls::SwapChainPanel g_panel{nullptr};
winrt::Windows::UI::Core::CoreDispatcher g_dispatcher{nullptr};
winrt::Windows::Gaming::Input::Gamepad g_pad{nullptr};
bool g_closing = false;

std::string to_utf8(winrt::hstring const& s) {
    const int n = ::WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(n > 1 ? size_t(n - 1) : 0, '\0');
    if (n > 1) ::WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, out.data(), n, nullptr, nullptr);
    return out;
}

}  // namespace

namespace ps3base::uwp {

/* Called by the host once the XAML page is loaded: it keeps the panel, asks it
 * for its native interop interface, and takes the first gamepad. */
void attach_panel(winrt::Windows::UI::Xaml::Controls::SwapChainPanel const& panel) {
    g_panel = panel;
    g_dispatcher = panel.Dispatcher();
    auto interop = panel.as<ISwapChainPanelNative>();
    g_panel_native = reinterpret_cast<void*>(interop.get());
    auto pads = winrt::Windows::Gaming::Input::Gamepad::Gamepads();
    g_pad = pads.Size() > 0 ? pads.GetAt(0) : nullptr;
}

void request_close() { g_closing = true; }

void* swapchain_panel_native() { return g_panel_native; }

bool pump_messages() {
    if (g_dispatcher) {
        g_dispatcher.ProcessEvents(winrt::Windows::UI::Core::CoreProcessEventsOption::ProcessAllIfPresent);
    }
    return !g_closing;
}

void read_pad(uint16_t* b) {
    using winrt::Windows::Gaming::Input::GamepadButtons;
    using winrt::Windows::Gaming::Input::GamepadReading;
    if (!g_pad) return;
    const GamepadReading r = g_pad.GetCurrentReading();
    auto has = [&](GamepadButtons bit) {
        return (static_cast<uint32_t>(r.Buttons) & static_cast<uint32_t>(bit)) != 0;
    };
    if (has(GamepadButtons::View)) b[2] |= 0x01;
    if (has(GamepadButtons::Menu)) b[2] |= 0x08;
    if (has(GamepadButtons::DPadUp)) b[2] |= 0x10;
    if (has(GamepadButtons::DPadRight)) b[2] |= 0x20;
    if (has(GamepadButtons::DPadDown)) b[2] |= 0x40;
    if (has(GamepadButtons::DPadLeft)) b[2] |= 0x80;
    if (has(GamepadButtons::LeftShoulder)) b[3] |= 0x04;
    if (has(GamepadButtons::RightShoulder)) b[3] |= 0x08;
    if (has(GamepadButtons::Y)) b[3] |= 0x10;
    if (has(GamepadButtons::B)) b[3] |= 0x20;
    if (has(GamepadButtons::A)) b[3] |= 0x40;
    if (has(GamepadButtons::X)) b[3] |= 0x80;
    if (r.LeftTrigger > 0.3) { b[3] |= 0x01; b[18] = uint16_t(r.LeftTrigger * 255.0); }
    if (r.RightTrigger > 0.3) { b[3] |= 0x02; b[19] = uint16_t(r.RightTrigger * 255.0); }
    b[4] = uint16_t((r.RightThumbstickX * 0.5 + 0.5) * 255.0);
    b[5] = uint16_t((r.RightThumbstickY * -0.5 + 0.5) * 255.0);
    b[6] = uint16_t((r.LeftThumbstickX * 0.5 + 0.5) * 255.0);
    b[7] = uint16_t((r.LeftThumbstickY * -0.5 + 0.5) * 255.0);
}

std::string install_folder() {
    return to_utf8(winrt::Windows::ApplicationModel::Package::Current().InstalledLocation().Path());
}

std::string local_folder() {
    return to_utf8(winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path());
}

}  // namespace ps3base::uwp

#endif  // PS3BASE_UWP

// The host hands its panel over once, before the runtime starts. The pointer is
// an ISwapChainPanelNative; the wgpu backend reads it back through
// swapchain_panel_native() when it builds its surface.
namespace {
void* g_uwp_panel = nullptr;
}

namespace ps3base::uwp {
void set_swapchain_panel(void* panel_native) { g_uwp_panel = panel_native; }

void* swapchain_panel_native() { return g_uwp_panel; }
}  // namespace ps3base::uwp
