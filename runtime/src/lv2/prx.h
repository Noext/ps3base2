#pragma once

#include <cstdint>

/* What _sys_prx_load_module_list must refuse, pulled out of the handler so a test
 * can drive the REAL code.
 *
 * Two defects lived in these guards:
 *
 *   1. A negative `count` fell straight through the loop and returned CELL_OK
 *      having loaded nothing -- the caller was told its modules were in when they
 *      were not.
 *   2. `list + i * 8` and `ids + i * 4` were computed in uint32_t, so a large i
 *      wrapped back into mapped space while the real address was past 4 GiB.
 *
 * Returns 0 when the call may proceed, or the SCE error to return. A count of 0
 * is a legal no-op, not an error. */
namespace prx {

enum : int32_t { kOk = 0, kInvalid = static_cast<int32_t>(0x80010002), kFault = static_cast<int32_t>(0x8001000A) };

inline int32_t load_list_check(int32_t count, uint32_t list, uint32_t ids) {
    if (count < 0) return kInvalid;
    if (count == 0) return kOk;
    /* Each entry is 8 bytes in `list` (a 64-bit guest address) and 4 in `ids`. */
    if (!list || uint64_t(list) + uint64_t(count) * 8ull > 0x100000000ull) return kFault;
    if (!ids || uint64_t(ids) + uint64_t(count) * 4ull > 0x100000000ull) return kFault;
    return kOk;
}

}  // namespace prx
