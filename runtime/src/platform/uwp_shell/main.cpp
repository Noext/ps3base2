// Entry point of the XAML shell: a SwapChainPanel built in code, which is the
// one surface wgpu-native can present into on UWP.
//
// MTA, not STA: measured on the console (2026-12-08), init_apartment(single_threaded)
// before Application::Start makes the start fail with 0x8001010E RPC_E_WRONG_THREAD.
#include "our_app.h"
#include <winrt/base.h>

extern "C" void grove_log_appdata(const char* text);
extern "C" unsigned long __stdcall Sleep(unsigned long);

extern "C" int __stdcall wWinMain(void*, void*, wchar_t*, int)
{
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    try {
        winrt::Windows::UI::Xaml::Application::Start([](auto&&) {
            winrt::make<winrt::Grove::implementation::App>();
        });
        grove_log_appdata("Application::Start returned");
    } catch (winrt::hresult_error const& e) {
        char buf[160];
        snprintf(buf, sizeof buf, "hresult 0x%08x in wWinMain (xaml)", static_cast<unsigned>(e.code()));
        grove_log_appdata(buf);
    } catch (...) {
        grove_log_appdata("unknown exception in wWinMain (xaml)");
    }
    Sleep(2000);
    return 0;
}
