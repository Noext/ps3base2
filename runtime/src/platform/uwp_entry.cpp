/* The UWP entry of the runtime, exported as a plain C symbol.
 *
 * WHY A DLL AND A C SYMBOL: the UWP shell is built with clang-cl (MSVC ABI) and
 * the runtime with mingw, so the two cannot share C++ objects. A C entry called
 * through LoadLibrary/GetProcAddress crosses that boundary without touching the
 * runtime's own types, and the shell passes its logger and its writable folder
 * rather than letting the DLL guess.
 *
 * MEASURED BEFORE CHOOSING THIS (2026-12-08): a MinGW DLL loads inside the app
 * container (LoadLibrary -> 0, imports KERNEL32 + msvcrt), which is what makes
 * this viable; what failed earlier was wgpu-native's MinGW build, whose imports
 * included api-ms-win-crt-private-l1-1-0.dll and desktop-only DLLs.
 */
#if defined(PS3BASE_UWP)

#include <cstdio>
#include <cstdlib>
#include <cstring>

// The runtime's own entry, renamed by -Dmain=ps3base_main. C++ linkage, so it is
// declared without extern "C" -- that mismatch cost one build.
int ps3base_main(int argc, char** argv);

namespace {
void (*g_log)(const char*) = nullptr;

void say(const char* text) {
    if (g_log) g_log(text);
}

// <windows.h> is avoided on purpose: its macros clash with the C++/WinRT headers
// in the rest of the shell, and all that is needed here are three calls.
extern "C" int __stdcall SetEnvironmentVariableW(const wchar_t* name, const wchar_t* value);
extern "C" unsigned long __stdcall GetEnvironmentVariableW(const wchar_t* name, wchar_t* buf, unsigned long n);

constexpr int MAX_PATH_LIKE = 1024;
extern "C" int _putenv_s(const char*, const char*);


void set_env_crt(const char* name, const wchar_t* dir, const wchar_t* leaf) {
    char value[2048];
    int i = 0;
    for (const wchar_t* s = dir; *s && i < 1800; ++s) value[i++] = static_cast<char>(*s);
    for (const wchar_t* s = leaf; *s && i < 2046; ++s) value[i++] = static_cast<char>(*s);
    value[i] = 0;
    // getenv() reads the CRT's own copy: SetEnvironmentVariableW alone was
    // invisible to the runtime, which is why the first attempt produced no log.
    _putenv_s(name, value);
}
void set_env(const wchar_t* name, const wchar_t* dir, const wchar_t* leaf) {
    wchar_t value[MAX_PATH_LIKE];
    int i = 0;
    for (const wchar_t* s = dir; *s && i < MAX_PATH_LIKE - 64; ++s) value[i++] = *s;
    for (const wchar_t* s = leaf; *s && i < MAX_PATH_LIKE - 1; ++s) value[i++] = *s;
    value[i] = 0;
    SetEnvironmentVariableW(name, value);
}
}  // namespace

// Called by the shell on a worker thread once the SwapChainPanel exists.
// panel_native  : the ISwapChainPanelNative (kept as void*, no Windows headers).
// log_fn        : the shell's logger, which knows where a packaged app may write.
// writable_dir  : that folder, e.g. ...\LocalState\ (with a trailing backslash).
extern "C" __declspec(dllexport) int ps3base_uwp_main(void* panel_native,
                                                     void (*log_fn)(const char*),
                                                     const wchar_t* writable_dir) {
    g_log = log_fn;
    char line[160];
    snprintf(line, sizeof line, "runtime: ps3base_uwp_main entered, panel %p", panel_native);
    say(line);

    // The packaged working directory is read-only, so both the log and the game
    // data have to be pointed at the one folder the app may write.
    if (writable_dir) {
        set_env(L"PS3BASE_LOG_FILE", writable_dir, L"gowa.log");
        set_env(L"PS3BASE_DISC_DIR", writable_dir, L"disc");
        set_env_crt("PS3BASE_LOG_FILE", writable_dir, L"gowa.log");
        set_env_crt("PS3BASE_DISC_DIR", writable_dir, L"disc");
        say("runtime: PS3BASE_LOG_FILE and PS3BASE_DISC_DIR pointed at the writable folder");
    }
    SetEnvironmentVariableW(L"PS3BASE_LOG", L"info");
    _putenv_s("PS3BASE_LOG", "info");

    const char* argv[] = {"ps3base", "--no-launcher", nullptr};
    int rc = ps3base_main(2, const_cast<char**>(argv));

    snprintf(line, sizeof line, "runtime: ps3base_main returned %d", rc);
    say(line);
    return rc;
}

#endif  // PS3BASE_UWP
