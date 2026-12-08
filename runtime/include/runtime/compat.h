#pragma once

#ifndef _WIN32
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>

#define _stat64 stat
#define _S_IFDIR S_IFDIR
#define _ftelli64 ftello
#define _fseeki64 fseeko
#define _fileno fileno

inline int _chsize_s(int fd, int64_t size) { return ftruncate(fd, size); }
inline void* _aligned_malloc(size_t size, size_t align) { return aligned_alloc(align, (size + align - 1) & ~(align - 1)); }
inline void _aligned_free(void* p) { free(p); }
#else
/* The other direction: POSIX spellings the runtime and its tests use, which the
 * Windows CRT does not provide. _putenv_s is the UCRT's setenv, including its
 * "empty string unsets" rule; the overwrite flag is what setenv adds. */
#include <cstdlib>

inline int setenv(const char* name, const char* value, int overwrite) {
    if (!overwrite && std::getenv(name)) return 0;
    return _putenv_s(name, value);
}
inline int unsetenv(const char* name) { return _putenv_s(name, ""); }
#endif
