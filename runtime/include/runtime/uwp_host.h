/* ps3base -- what the UWP host itself calls (WinRT types, host-only header).
 *
 * Separate from runtime/uwp.h on purpose: the rest of the runtime includes that
 * one and must not drag WinRT headers in. Only the UWP host unit -- the one
 * that owns the XAML page -- includes this.
 *
 * NOT COMPILED YET (see runtime/uwp.h).
 */
#pragma once

#include <winrt/Windows.UI.Xaml.Controls.h>

namespace ps3base::uwp {

/* Keep the panel, take its ISwapChainPanelNative and the first gamepad. Call
 * once, after the page is loaded and before the renderer starts. */
void attach_panel(winrt::Windows::UI::Xaml::Controls::SwapChainPanel const& panel);

/* Ask the runtime to stop (app suspension or the user closing the page). */
void request_close();

}  // namespace ps3base::uwp
