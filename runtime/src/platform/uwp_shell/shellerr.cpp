/* Catch the shell's own stderr in a file.
 *
 * WHY: a Rust panic inside wgpu writes to the process stderr handle and aborts.
 * Without this the shell dies silently and the last 'gpu:' line is the only
 * evidence -- measured on the console, where the app died inside
 * wgpuSurfaceConfigure and left no message at all. */
#include <windows.h>
#include <io.h>
#include <cstdio>
#include <string>

#include <winrt/Windows.Storage.h>

extern "C" void grove_redirect_stderr() {
    static bool once = false;
    if (once) return;
    once = true;
    try {
        auto dir = winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path();
        std::wstring f = std::wstring(dir) + L"\\shell-stderr.log";
        HANDLE h = CreateFileW(f.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            SetStdHandle(STD_ERROR_HANDLE, h);
            SetStdHandle(STD_OUTPUT_HANDLE, h);
        }
        FILE* fp = nullptr;
        if (_wfopen_s(&fp, f.c_str(), L"w") == 0 && fp) _dup2(_fileno(fp), 2);
    } catch (...) {
    }
}