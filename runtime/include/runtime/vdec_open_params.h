/* ps3base -- the two caller structures cellVdecOpen reads, as testable decisions.
 *
 * open() checked `res` and `cb` for null, then read three words from res
 * (mem_addr, mem_size, priority) and two from cb (func, arg). Both extents were
 * implicit in the reads, so a caller passing a 4-byte pointer had the rest read past
 * it and nothing failed.
 *
 * CellVdecCb:
 *   +0x0 u32 cb_func
 *   +0x4 u32 cb_arg
 *
 * CellVdecResource (the prefix this port reads):
 *   +0x0 u32 mem_addr
 *   +0x4 u32 mem_size
 *   +0x8 s32 priority
 */
#ifndef PS3BASE_RUNTIME_VDEC_OPEN_PARAMS_H
#define PS3BASE_RUNTIME_VDEC_OPEN_PARAMS_H

#include <cstdint>

namespace vdecopen {

constexpr uint32_t kResMemAddrOffset = 0x0;
constexpr uint32_t kResMemSizeOffset = 0x4;
constexpr uint32_t kResPriorityOffset = 0x8;
constexpr uint32_t kResBytes = kResPriorityOffset + 4;

constexpr uint32_t kCbFuncOffset = 0x0;
constexpr uint32_t kCbArgOffset = 0x4;
constexpr uint32_t kCbBytes = kCbArgOffset + 4;

inline bool resource_fits(uint32_t mapped_bytes) { return mapped_bytes >= kResBytes; }
inline bool callback_fits(uint32_t mapped_bytes) { return mapped_bytes >= kCbBytes; }

}  // namespace vdecopen

#endif