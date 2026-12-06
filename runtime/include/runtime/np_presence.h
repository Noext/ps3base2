/* ps3base -- the extent of the presence-details structure, as a decision a test can drive.
 *
 * sceNpBasicSetPresenceDetails2 checked `pres` for null only, then read `pres` and
 * `pres + 0x208`. That is 520 bytes past a pointer nobody had bounded -- the largest
 * overrun found in this series.
 *
 * Layout (what this port reads):
 *   +0x000 u32 struct_size
 *   +0x208 u32 size          <- last word read, so the extent is 0x20C
 */
#ifndef PS3BASE_RUNTIME_NP_PRESENCE_H
#define PS3BASE_RUNTIME_NP_PRESENCE_H

#include <cstdint>

namespace nppresence {

constexpr uint32_t kStructSizeOffset = 0x000;
constexpr uint32_t kPayloadSizeOffset = 0x208;
constexpr uint32_t kWordWidth = 4;

/* The structure ends after the payload-size word. */
constexpr uint32_t kPresenceBytes = kPayloadSizeOffset + kWordWidth;

inline bool details_fit(uint32_t mapped_bytes) { return mapped_bytes >= kPresenceBytes; }

}  // namespace nppresence

#endif