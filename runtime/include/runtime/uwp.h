/* ps3base -- the seams a UWP host has to fill.
 *
 * NOT COMPILED YET: this tree has neither MSVC nor the WinRT headers, so the
 * unit behind this header is written from the documented APIs and is expected
 * to need small corrections on its first build on a Windows machine. The
 * contract is what matters here, and it is the one the guide describes.
 *
 * Why a SwapChainPanel and not a CoreWindow: wgpu-native v29 exposes a surface
 * source for a XAML SwapChainPanel (WGPUSurfaceSourceSwapChainPanel in wgpu.h,
 * field panelNative = ISwapChainPanelNative*), and NOT one for CoreWindow.
 * A SwapChainPanel is UWP and is available on Xbox, so the console path needs
 * no patch to wgpu. Measured from the release's own headers and DLL symbols.
 */
#pragma once

#include <cstdint>
#include <string>

namespace ps3base::uwp {

/* The ISwapChainPanelNative* the host created its panel with, or nullptr.
 * gpu::presenter uses it to build its wgpu surface in that mode. */
void* swapchain_panel_native();

/* Pump the XAML/dispatcher queue once. Returns false when the host asked to
 * close (the console can suspend or terminate the app at any time). */
bool pump_messages();

/* Fill the PS3 pad bytes from Windows.Gaming.Input.Gamepad (first gamepad),
 * in the same layout the Win32 path fills from XInput. */
void read_pad(uint16_t* bytes);

/* The two folders a packaged app owns: the package itself (read-only) and the
 * writable local folder. Both are UTF-8 for the rest of the runtime. */
std::string install_folder();
std::string local_folder();

}  // namespace ps3base::uwp
