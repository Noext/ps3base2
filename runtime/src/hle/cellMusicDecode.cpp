/* ps3base -- cellMusicDecodeUtility HLE (SSX NPUB30892).
 *
 * Faithful to refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMusicDecode.cpp:
 * cellMusicDecodeInitialize2 validates its parameters, stores the guest
 * callback, registers a sysutil callback that delivers
 * CELL_MUSIC_DECODE_EVENT_INITIALIZE_RESULT (=1) with CELL_OK, and returns
 * CELL_OK. The generic unimplemented stub returned r3=0 without ever
 * registering, so the title that waits for that event looped forever.
 * Only Initialize2 is implemented here; the other imports stay on the
 * generic stub until a title actually calls them.
 */
#include "common.h"
#include "runtime/sysutil_events.h"

#include <mutex>

namespace hle {
namespace {

/* CELL_MUSIC_DECODE_ERROR_PARAM = 0x8002C102 (cellMusicDecode.h:8). */
constexpr int64_t kErrorParam = static_cast<int64_t>(0x8002C102u);
/* CELL_MUSIC_DECODE2_MIN_BUFFER_SIZE = 448*1024 (cellMusicDecode.h:62). */
constexpr uint32_t kMinBufferSize = 448u * 1024u;

std::mutex g_mdecode_lock;
uint32_t g_mdecode_func = 0;
uint32_t g_mdecode_userdata = 0;

}  // namespace

/* cellMusicDecodeInitialize2(mode, container, spuPriority, func, userData,
 * speed, bufSize) -- cellMusicDecode.cpp:464-488. Param error when mode is
 * not NORMAL (0), spuPriority outside 0x10..0xFF, bufSize below the minimum,
 * func null, or speed neither MAX (0) nor 2X (2). On success the callback
 * is stored and an INITIALIZE_RESULT event is queued for delivery through
 * cellSysutilCheckCallback, exactly as RPCS3 registers it. */
HLE_FUNC(cellMusicDecodeUtility, cellMusicDecodeInitialize2) {
    const int32_t mode = s32(ctx, 0);
    const uint32_t spu_priority = a32(ctx, 2);
    const uint32_t func = a32(ctx, 3);
    const uint32_t user_data = a32(ctx, 4);
    const int32_t speed = s32(ctx, 5);
    const int32_t buf_size = s32(ctx, 6);
    if (mode != 0 || (spu_priority - 0x10u > 0xefu) ||
        buf_size < static_cast<int32_t>(kMinBufferSize) || !func ||
        (speed != 0 && speed != 2)) {
        ret(ctx, kErrorParam);
        return;
    }
    {
        std::lock_guard lk(g_mdecode_lock);
        g_mdecode_func = func;
        g_mdecode_userdata = user_data;
    }
    sysutil_post([func, user_data](ppu::Context& c) {
        /* CellMusicDecode2Callback = void(u32 event, ptr param, ptr userData):
         * event 1 = INITIALIZE_RESULT, param = CELL_OK (0). */
        call_guest(c, func, 1, 0, user_data);
    });
    LOG_INFO("cellMusicDecode", "Initialize2 func=0x%08x userData=0x%08x -> OK, INITIALIZE_RESULT queued",
             func, user_data);
    ret(ctx, 0);
}

}  // namespace hle
