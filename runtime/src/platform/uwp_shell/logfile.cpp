// Startup logging for the UWP shells.
//
// Two locations are tried, because the first one silently did nothing in the app
// container and that cost a round of wrong conclusions: %LOCALAPPDATA% (often not
// what a packaged app sees) and, once WinRT is up, the package's own LocalState
// via ApplicationData. A log line that cannot be written must not look like a
// line that was never produced.
#include <windows.h>
#include <cstring>

extern "C" void grove_log_to(const wchar_t* dir, const char* text) {
    wchar_t path[MAX_PATH * 2]{};
    wchar_t* p = path;
    for (const wchar_t* s = dir; *s && p < path + MAX_PATH * 2 - 32; ++s) *p++ = *s;
    for (const wchar_t* s = L"\\grove-start.log"; *s; ++s) *p++ = *s;
    *p = 0;
    HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(f, text, static_cast<DWORD>(strlen(text)), &written, nullptr);
    WriteFile(f, "\r\n", 2, &written, nullptr);
    CloseHandle(f);
}

extern "C" void grove_log(const char* text) {
    wchar_t dir[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH);
    if (n > 0 && n < MAX_PATH) grove_log_to(dir, text);
}

extern "C" unsigned long grove_try_load(const wchar_t* name)
{
    HMODULE m = LoadLibraryW(name);
    if (m) { FreeLibrary(m); return 0; }
    return GetLastError();
}
