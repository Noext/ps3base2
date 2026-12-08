#include "runtime/symbols.h"

#include <cstdint>
#include <cstdio>

#if defined(__wasm__) || defined(__EMSCRIPTEN__)

/* A wasm module has no loader to ask, and the browser exposes no address-to-
 * name mapping. "?" is a truthful answer: the caller prints it as unknown
 * rather than inventing a frame. */
namespace symbols {
std::string of(const void*) { return "?"; }
std::string module_offset(const void*) { return "?"; }
}  // namespace symbols

#elif defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstring>
#include <vector>

namespace symbols {

namespace {

/* The module that CONTAINS the address, and its base. GetModuleHandleExW with
 * FROM_ADDRESS asks the loader directly; the alternative -- walking the module
 * list -- is more code for the same answer. */
bool module_of(const void* addr, HMODULE* out_module, uintptr_t* out_base) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(addr), &m))
        return false;
    *out_module = m;
    *out_base = reinterpret_cast<uintptr_t>(m);
    return true;
}

std::string module_name(HMODULE m) {
    wchar_t path[MAX_PATH];
    const DWORD n = GetModuleFileNameW(m, path, MAX_PATH);
    if (!n) return "?";
    /* The last backslash or slash starts the file name; a full path in a log
     * line is noise and, on a console, a path that means nothing to the
     * reader. */
    const wchar_t* base = path;
    for (DWORD i = 0; i < n; i++)
        if (path[i] == L'\\' || path[i] == L'/') base = path + i + 1;
    char utf8[MAX_PATH * 3];
    const int got = WideCharToMultiByte(CP_UTF8, 0, base, -1, utf8, sizeof utf8, nullptr, nullptr);
    if (got <= 0) return "?";
    return std::string(utf8);
}

}  // namespace

std::string module_offset(const void* addr) {
    HMODULE m = nullptr;
    uintptr_t base = 0;
    if (!module_of(addr, &m, &base)) {
        char b[32];
        std::snprintf(b, sizeof b, "%p", addr);
        return b;
    }
    char b[320];
    std::snprintf(b, sizeof b, "%s+0x%llx", module_name(m).c_str(),
                  static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(addr) - base));
    return b;
}

/* No symbol names without dbghelp: see the header. */
std::string of(const void* addr) { return module_offset(addr); }

}  // namespace symbols

#else

#include <cstdlib>
#include <cstring>

#include <cxxabi.h>
#include <dlfcn.h>

namespace symbols {

namespace {

const char* base_name(const char* path) {
    const char* slash = path ? std::strrchr(path, '/') : nullptr;
    return slash ? slash + 1 : path;
}

}  // namespace

std::string module_offset(const void* addr) {
    Dl_info info{};
    if (!dladdr(addr, &info) || !info.dli_fname) {
        char b[32];
        std::snprintf(b, sizeof b, "%p", addr);
        return b;
    }
    char b[320];
    std::snprintf(b, sizeof b, "%s+0x%llx", base_name(info.dli_fname),
                  static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(addr) - reinterpret_cast<uintptr_t>(info.dli_fbase)));
    return b;
}

std::string of(const void* addr) {
    Dl_info info{};
    if (!dladdr(addr, &info)) {
        char b[32];
        std::snprintf(b, sizeof b, "%p", addr);
        return b;
    }
    if (info.dli_sname) {
        int status = 0;
        char* demangled = abi::__cxa_demangle(info.dli_sname, nullptr, nullptr, &status);
        const char* name = status == 0 && demangled ? demangled : info.dli_sname;
        char b[512];
        std::snprintf(b, sizeof b, "%s+0x%llx", name,
                      static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(addr) - reinterpret_cast<uintptr_t>(info.dli_saddr)));
        std::free(demangled);
        return b;
    }
    return module_offset(addr);
}

}  // namespace symbols

#endif