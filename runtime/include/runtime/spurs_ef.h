/* ps3base -- the cellSpurs event-flag structure, as a decision a test can drive.
 *
 * Seven handlers guard the caller's pointer with EF_GUEST_SIZE (0x80). That guard is worth
 * what the field table is worth: if a field were later added or moved past 0x80, every one
 * of those guards would still pass while the read or write ran off the end.
 *
 * Offsets from libs/spurs/cellSpurs.c:239-257.
 */
#ifndef PS3BASE_RUNTIME_SPURS_EF_H
#define PS3BASE_RUNTIME_SPURS_EF_H

#include <cstdint>

namespace spursef {

constexpr uint32_t kEvents = 0x00;      /* be u16: event bits */
constexpr uint32_t kSpuUsedSlots = 0x08;/* be u16: wait slots in use */
constexpr uint32_t kSpuWaitMode = 0x0A; /* be u16: per-slot mode */
constexpr uint32_t kIsIwl = 0x0D;       /* u8: addr is wkl, not taskset */
constexpr uint32_t kDirection = 0x0E;   /* u8: direction */
constexpr uint32_t kClearMode = 0x0F;   /* u8: 0 = AUTO, 1 = MANUAL */
constexpr uint32_t kSpuWaitMaskArr = 0x10;
constexpr uint32_t kSpuWaitMaskArrBytes = 0x10;  /* sixteen per-slot bytes */
constexpr uint32_t kAddr = 0x70;        /* be u64: taskset EA */

constexpr uint32_t kGuestSize = 0x80;

struct Field {
    const char* name;
    uint32_t at;
    uint32_t bytes;
};

/* Every field this port touches, with its width. */
inline constexpr Field kFields[] = {
    {"events", kEvents, 2},
    {"spu_used_slots", kSpuUsedSlots, 2},
    {"spu_wait_mode", kSpuWaitMode, 2},
    {"is_iwl", kIsIwl, 1},
    {"direction", kDirection, 1},
    {"clear_mode", kClearMode, 1},
    {"spu_wait_mask_arr", kSpuWaitMaskArr, kSpuWaitMaskArrBytes},
    {"addr", kAddr, 8},
};
constexpr unsigned kFieldCount = sizeof(kFields) / sizeof(kFields[0]);

}  // namespace spursef

#endif