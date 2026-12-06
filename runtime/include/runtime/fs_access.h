/* ps3base -- what cellFsAccess answers, as a decision a test can drive.
 *
 * sys_fs_access used to return CELL_OK unconditionally. That tells a caller a file it
 * cannot see exists and is readable -- the 'never a fake success' case: the failure then
 * surfaces later, when the open the probe was guarding fails instead.
 *
 * The access bits are POSIX R_OK|W_OK|X_OK|F_OK, which are the same values on the guest
 * side. This port serves files read-only from the VFS, so a write request on an existing
 * path is refused rather than promised.
 */
#ifndef PS3BASE_RUNTIME_FS_ACCESS_H
#define PS3BASE_RUNTIME_FS_ACCESS_H

#include <cstdint>

namespace fsaccess {

/* The four POSIX access bits, as the guest passes them. */
constexpr int32_t kExecute = 1;
constexpr int32_t kWrite = 2;
constexpr int32_t kRead = 4;

/* Read from kernel.h, never retyped: the first draft of this header guessed 0x80010002 and
 * 0x8001000D from memory, and both were wrong. */
constexpr int32_t kOk = 0;
constexpr int32_t kEnoent = 0x80010006;   /* CELL_ENOENT, kernel.h */
constexpr int32_t kEacces = 0x80010029;   /* CELL_EACCES, kernel.h */

/* The VFS is read-only, so any write bit is refused for an existing path. */
inline bool wants_write(int32_t mode) { return (mode & kWrite) != 0; }

inline int32_t answer(bool exists, int32_t mode) {
    if (!exists) return kEnoent;
    if (wants_write(mode)) return kEacces;
    return kOk;
}

}  // namespace fsaccess

#endif