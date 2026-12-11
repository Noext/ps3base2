/* ps3base -- the layout of the save-data scratch buffer, as a decision a test can drive.
 *
 * One 0x1000-byte allocation holds five regions. They must not overlap and must all fit:
 * an overlap would corrupt one structure with another and the damage would surface in the
 * title, not here. The values were checked by hand once, in a session that has since ended;
 * this header makes the check permanent.
 */
#ifndef PS3BASE_RUNTIME_SAVEDATA_SCRATCH_H
#define PS3BASE_RUNTIME_SAVEDATA_SCRATCH_H

#include <cstdint>

namespace sdscratch {

constexpr uint32_t kScratchSize = 0x1000;

constexpr uint32_t kCbResult = 0x0;
constexpr uint32_t kCbResultBytes = 0x20;

constexpr uint32_t kStatGet = 0x100;
constexpr uint32_t kStatGetBytes = 0x6A8;   /* CellSaveDataStatGet */

constexpr uint32_t kStatSet = 0x800;
constexpr uint32_t kStatSetBytes = 0x10;

constexpr uint32_t kFileGet = 0x900;
constexpr uint32_t kFileGetBytes = 0x44;

constexpr uint32_t kFileSet = 0xA00;
constexpr uint32_t kFileSetBytes = 0x10;

/* CellSaveDataDoneGet (cellSaveData.h:320-327) is 0x6C bytes. It used to live
 * at 0xC00 as a local constant in cellSaveData.cpp; declaring it here keeps the
 * overlap test able to see it. */
constexpr uint32_t kDoneGet = 0xC00;
constexpr uint32_t kDoneGetBytes = 0x6C;

/* Regions used by cellSaveDataAutoSave2, carved out of the same buffer. */
constexpr uint32_t kListGet = 0x40;
constexpr uint32_t kListGetBytes = 0x60;
constexpr uint32_t kFixedSet = kListGet + kListGetBytes;
/* Two handlers carve this same slot: cellSaveDataAutoSave2 fills 0x10 bytes and calls it
 * fixed_set, cellSaveDataListDelete fills 0x18 and calls it list_set. The region must be
 * declared for the LARGER use -- declaring 0x10 would leave the overlap check blind to the
 * other eight bytes. */
constexpr uint32_t kFixedSetBytes = 0x18;

struct Region {
    const char* name;
    uint32_t at;
    uint32_t bytes;
};

inline constexpr Region kRegions[] = {
    {"cb_result", kCbResult, kCbResultBytes},
    {"list_get", kListGet, kListGetBytes},
    {"fixed_set", kFixedSet, kFixedSetBytes},
    {"stat_get", kStatGet, kStatGetBytes},
    {"stat_set", kStatSet, kStatSetBytes},
    {"file_get", kFileGet, kFileGetBytes},
    {"file_set", kFileSet, kFileSetBytes},
    {"done_get", kDoneGet, kDoneGetBytes},
};
constexpr unsigned kRegionCount = sizeof(kRegions) / sizeof(kRegions[0]);

}  // namespace sdscratch

#endif