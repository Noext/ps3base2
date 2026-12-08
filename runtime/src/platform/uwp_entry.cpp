/* The UWP entry of the runtime, exported as a plain C symbol.
 *
 * WHY A DLL AND A C SYMBOL: the UWP shell is built with clang-cl (MSVC ABI) and
 * the runtime with mingw, so the two cannot share C++ objects. A C entry called
 * through LoadLibrary/GetProcAddress crosses that boundary without touching the
 * runtime's own types, and the shell passes its logging function rather than
 * letting the DLL guess where it may write.
 *
 * MEASURED BEFORE CHOOSING THIS (2026-12-08): a MinGW DLL loads inside the app
 * container (LoadLibrary -> 0, imports KERNEL32 + msvcrt), which is what makes
 * this viable; what failed earlier was wgpu-native's MinGW build, whose imports
 * included api-ms-win-crt-private-l1-1-0.dll and desktop-only DLLs.
 */
#if defined(PS3BASE_UWP)

#include <cstdio>
#include <cstring>

// The runtime's own entry, renamed by -Dmain=ps3base_main. C++ linkage, so it is
// declared without extern "C" -- that mismatch cost one build.
int ps3base_main(int argc, char** argv);

namespace {
void (*g_log)(const char*) = nullptr;

void say(const char* text) {
    if (g_log) g_log(text);
}
}  // namespace

// Called by the shell on a worker thread once the SwapChainPanel exists.
// panel_native is the ISwapChainPanelNative the shell obtained; log_fn is the
// shell's logger (it knows where a packaged app may write).
extern "C" __declspec(dllexport) int ps3base_uwp_main(void* panel_native,
                                                     void (*log_fn)(const char*)) {
    g_log = log_fn;
    char line[160];
    snprintf(line, sizeof line, "runtime: ps3base_uwp_main entered, panel %p", panel_native);
    say(line);

    const char* argv[] = {"ps3base", "--no-launcher", nullptr};
    int rc = ps3base_main(2, const_cast<char**>(argv));

    snprintf(line, sizeof line, "runtime: ps3base_main returned %d", rc);
    say(line);
    return rc;
}

#endif  // PS3BASE_UWP
