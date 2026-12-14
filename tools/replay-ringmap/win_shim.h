/* Offline replay support: just enough Windows vocabulary for
 * wgpu_backend.cpp to compile on Linux. Nothing here is linked into the
 * shipped DLL.
 *
 * Taken from the ffifast replay harness (same tree, tools/replay-ringmap)
 * and kept identical so both levers are replayed the same way. */
#pragma once
#if !defined(_WIN32)
#include <chrono>
#include <cstdint>
#include <thread>

typedef void* HMODULE;
typedef void* HANDLE;
typedef int BOOL;
typedef unsigned long DWORD;
typedef uintptr_t DWORD_PTR;
typedef unsigned short WORD;
#define WINAPI
#define TRUE 1
#define FALSE 0
typedef unsigned (*LPTHREAD_START_ROUTINE)(void*);

inline HMODULE GetModuleHandleW(const wchar_t*) { return nullptr; }
inline void* GetProcAddress(HMODULE, const char*) { return nullptr; }
inline HMODULE LoadLibraryW(const wchar_t*) { return nullptr; }
inline void Sleep(unsigned ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
inline HANDLE GetCurrentProcess() { return nullptr; }
inline HANDLE GetCurrentThread() { return nullptr; }
inline BOOL GetProcessAffinityMask(HANDLE, DWORD_PTR* p, DWORD_PTR* s) { *p = 1; *s = 1; return 0; }
inline DWORD_PTR SetThreadAffinityMask(HANDLE, DWORD_PTR) { return 0; }
inline HANDLE CreateThread(void*, size_t, LPTHREAD_START_ROUTINE fn, void* arg, unsigned, unsigned*) {
    std::thread(fn, arg).detach();
    return nullptr;
}
#endif
