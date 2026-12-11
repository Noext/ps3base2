/* ps3base -- the geometry of a cellVdec slot, as a decision a test can drive.
 *
 * A slot holds an item header followed by an info block, and the port writes both through
 * one guest buffer:
 *
 *   slots = min(32, mem_size / kSlotSize)
 *   item  = mem_addr + (n % slots) * kSlotSize
 *   info  = item + kItemSize          <- and then kInfoSize bytes are written there
 *
 * So the three sizes are not independent: kItemSize + kInfoSize must fit in one kSlotSize,
 * or the info block of one slot lands in the next. Nothing checked that. Enlarging
 * kInfoSize by 0x50 would have been accepted silently and the corruption would appear
 * inside the decoder.
 */
#ifndef PS3BASE_RUNTIME_VDEC_SLOTS_H
#define PS3BASE_RUNTIME_VDEC_SLOTS_H

#include <cstdint>

namespace vdecslots {

constexpr uint32_t kItemSize = 0x50;
constexpr uint32_t kInfoSize = 0x160;
constexpr uint32_t kSlotSize = 0x200;
constexpr uint32_t kSlots = 32;
constexpr uint32_t kMemSize = 0x80000;

/* Bytes used by one slot after its item header. */
constexpr uint32_t kUsedPerSlot = kItemSize + kInfoSize;

/* One slot must hold its item and its info block. */
constexpr bool slot_fits() { return kUsedPerSlot <= kSlotSize; }

/* The declared pool must hold every slot the port will carve out of it. */
constexpr bool pool_fits() { return kSlots * kSlotSize <= kMemSize; }

}  // namespace vdecslots

#endif