/* The UWP entry of the runtime, exported as a plain C symbol.
 *
 * WHY A DLL AND A C SYMBOL: the UWP shell is built with clang-cl (MSVC ABI) and
 * the runtime with mingw, so the two cannot share C++ objects. A C entry called
 * through LoadLibrary/GetProcAddress crosses that boundary without touching the
 * runtime's own types.
 *
 * MEASURED BEFORE CHOOSING THIS (2026-12-08): a MinGW DLL loads inside the app
 * container (LoadLibrary -> 0, imports KERNEL32 + msvcrt), which is what makes
 * this viable; what failed earlier was wgpu-native's MinGW build, whose imports
 * included api-ms-win-crt-private-l1-1-0.dll and desktop-only DLLs.
 */
#if defined(PS3BASE_UWP)

#include <cstdio>
#include <cstring>

extern "C" void grove_log_appdata(const char* text);

// The runtime's own entry, renamed in the DLL build (see CMakeLists.txt).
extern "C" int ps3base_main(int argc, char** argv);

// Called by the shell on a worker thread once the SwapChainPanel exists.
// panel_native is the ISwapChainPanelNative the shell obtained; kept as void* so
// this file needs no Windows headers.
extern "C" __declspec(dllexport) int ps3base_uwp_main(void* panel_native) {
    char line[128];
    snprintf(line, sizeof line, "runtime: ps3base_uwp_main entered, panel %p", panel_native);
    grove_log_appdata(line);

    // No launcher, no Vulkan: the UWP path exists to boot the machine and, later,
    // to render through wgpu into the panel.
    const char* argv[] = {"ps3base", "--no-launcher", nullptr};
    int rc = ps3base_main(2, const_cast<char**>(argv));

    snprintf(line, sizeof line, "runtime: ps3base_main returned %d", rc);
    grove_log_appdata(line);
    return rc;
}

#endif  // PS3BASE_UWP
