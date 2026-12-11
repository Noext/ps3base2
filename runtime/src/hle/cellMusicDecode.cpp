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
#include <vector>

namespace hle {
namespace {

/* CELL_MUSIC_DECODE_ERROR_PARAM = 0x8002C102 (cellMusicDecode.h:8). */
constexpr int64_t kErrorParam = static_cast<int64_t>(0x8002C102u);
/* CELL_MUSIC_DECODE2_MIN_BUFFER_SIZE = 448*1024 (cellMusicDecode.h:62). */
constexpr uint32_t kMinBufferSize = 448u * 1024u;

/* The remaining codes this module returns (cellMusicDecode.h:6-22). */
/* GetContentsId2 reports CELL_SEARCH_ERROR_CONTENT_NOT_FOUND (0x8002C80A),
 * not the CELL_MUSIC_DECODE_ERROR_NO_MATCH_FOUND next to it: find_content_id
 * ends on the cellSearch code (cellSearch.cpp:2296). */
constexpr int64_t kErrorContentNotFound = static_cast<int64_t>(0x8002C80Au);
constexpr int64_t kErrorNoMoreContent = static_cast<int64_t>(0x8002C108u);
constexpr int64_t kErrorNoLpcmData = static_cast<int64_t>(0x8002C10Bu);
constexpr int64_t kErrorGeneric = static_cast<int64_t>(0x8002C1FFu);

/* Event ids (cellMusicDecode.h:25-33) and command/status values (:35-45). */
constexpr uint32_t kEventFinalizeResult = 2;
constexpr uint32_t kEventSetDecodeCommandResult = 4;
constexpr uint32_t kEventSetSelectionContextResult = 5;
constexpr int32_t kCmdStop = 0, kCmdStart = 1, kCmdNext = 2, kCmdPrev = 3;
constexpr int32_t kStatusDormant = 0, kStatusDecoding = 1;
/* CellMusicSelectionContext is 2048 opaque bytes (cellMusic.h:132-141). */
constexpr uint32_t kSelectionContextSize = 2048;

std::mutex g_mdecode_lock;
uint32_t g_mdecode_func = 0;
uint32_t g_mdecode_userdata = 0;
int32_t g_mdecode_status = kStatusDormant;
int32_t g_mdecode_command = kCmdStop;
std::vector<uint8_t> g_mdecode_context;   /* empty until SetSelectionContext2 */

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

/* cellMusicDecodeFinalize2() -- cellMusicDecode.cpp:514-532. Always CELL_OK:
 * the decoder is stopped, status back to DORMANT, command to STOP, and if a
 * callback was registered it gets FINALIZE_RESULT (=2) with CELL_OK. The
 * reference does not clear the callback, so a second Finalize2 would deliver
 * again; that is reproduced rather than "improved". */
HLE_FUNC(cellMusicDecodeUtility, cellMusicDecodeFinalize2) {
    uint32_t func = 0, user_data = 0;
    {
        std::lock_guard lk(g_mdecode_lock);
        g_mdecode_status = kStatusDormant;
        g_mdecode_command = kCmdStop;
        func = g_mdecode_func;
        user_data = g_mdecode_userdata;
    }
    if (func) {
        sysutil_post([func, user_data](ppu::Context& c) {
            call_guest(c, func, kEventFinalizeResult, 0, user_data);
        });
    }
    LOG_INFO("cellMusicDecode", "Finalize2 func=0x%08x -> OK, FINALIZE_RESULT queued", func);
    ret(ctx, 0);
}

/* cellMusicDecodeSetDecodeCommand2(s32 command) -- :541-565. Out of range is
 * PARAM; no registered callback is GENERIC. The command itself is applied:
 * STOP parks the decoder, START marks it decoding, and NEXT/PREV without a
 * playlist answers NO_MORE_CONTENT with the status back to DORMANT. Whatever
 * the result, SET_DECODE_COMMAND_RESULT (=4) carries it to the guest. */
HLE_FUNC(cellMusicDecodeUtility, cellMusicDecodeSetDecodeCommand2) {
    const int32_t command = s32(ctx, 0);
    if (command < kCmdStop || command > kCmdPrev) return ret(ctx, kErrorParam);
    uint32_t func = 0, user_data = 0;
    int64_t result = 0;
    {
        std::lock_guard lk(g_mdecode_lock);
        if (!g_mdecode_func) return ret(ctx, kErrorGeneric);
        func = g_mdecode_func;
        user_data = g_mdecode_userdata;
        g_mdecode_command = command;
        switch (command) {
        case kCmdStop: g_mdecode_status = kStatusDormant; result = 0; break;
        case kCmdStart: g_mdecode_status = kStatusDecoding; result = 0; break;
        default:   /* NEXT / PREV: no playlist to advance to */
            g_mdecode_status = kStatusDormant;
            result = kErrorNoMoreContent;
            break;
        }
    }
    sysutil_post([func, user_data, result](ppu::Context& c) {
        call_guest(c, func, kEventSetDecodeCommandResult, static_cast<uint32_t>(result), user_data);
    });
    LOG_INFO("cellMusicDecode", "SetDecodeCommand2(%d) -> OK, result %d queued", command,
             static_cast<int32_t>(result));
    ret(ctx, 0);
}

/* cellMusicDecodeGetDecodeStatus2(s32* status) -- :567-580. A null pointer is
 * PARAM; otherwise the current status is written (DORMANT 0 / DECODING 1). */
HLE_FUNC(cellMusicDecodeUtility, cellMusicDecodeGetDecodeStatus2) {
    const uint32_t status = a32(ctx, 0);
    if (!status || !vm::range_mapped(status, 4)) return ret(ctx, kErrorParam);
    std::lock_guard lk(g_mdecode_lock);
    vm::write32(status, static_cast<uint32_t>(g_mdecode_status));
    LOG_INFO("cellMusicDecode", "GetDecodeStatus2 -> %d", g_mdecode_status);
    ret(ctx, 0);
}

/* cellMusicDecodeRead2(buf, startTime, reqSize, readSize, position) -- :582-587
 * over cell_music_decode_read (:178-204). Note the argument SLOTS: reqSize is a
 * u64 in r5, so readSize is r7 and position r8, not r6 and r7. A null pointer or
 * a zero request is PARAM. Then the three outputs are cleared and, with no
 * decoded LPCM, the answer is NO_LPCM_DATA -- which is what a console that has
 * not decoded anything answers, not a refusal of ours. */
HLE_FUNC(cellMusicDecodeUtility, cellMusicDecodeRead2) {
    const uint32_t buf = a32(ctx, 0);
    const uint32_t start_time = a32(ctx, 1);
    const uint64_t req_size = a64(ctx, 2);
    const uint32_t read_size = a32(ctx, 4);
    const uint32_t position = a32(ctx, 5);
    if (!buf || !start_time || !position || !req_size || !read_size)
        return ret(ctx, kErrorParam);
    /* The three outputs are cleared BEFORE the NO_LPCM_DATA answer, so they are
     * written on a call that reports a failure: a null pointer is PARAM above
     * and a pointer that is not mapped for its own size is the same caller
     * mistake, answered the same way as GetDecodeStatus2 does for `status`. */
    if (!vm::range_mapped(start_time, 4) || !vm::range_mapped(read_size, 8) ||
        !vm::range_mapped(position, 4))
        return ret(ctx, kErrorParam);
    vm::write32(position, 0);   /* CELL_MUSIC_DECODE_POSITION_NONE */
    vm::write64(read_size, 0);
    vm::write32(start_time, 0);
    LOG_INFO("cellMusicDecode",
             "Read2(req %llu): no decoded LPCM -> NO_LPCM_DATA, position NONE, readSize 0",
             static_cast<unsigned long long>(req_size));
    ret(ctx, kErrorNoLpcmData);
}

/* cellMusicDecodeSetSelectionContext2(const CellMusicSelectionContext* ctx)
 * -- :605-630. Null is PARAM, no callback is GENERIC. The 2048 bytes are
 * opaque to us (the reference hijacks them with its own "SUS" format, which is
 * an emulator detail, so we store them verbatim instead of inventing a layout),
 * and SET_SELECTION_CONTEXT_RESULT (=5) carries CELL_OK. Deviation, stated: the
 * reference validates its own blob and reports INVALID_CONTEXT for anything it
 * did not produce, which would reject a genuine console context; we accept it
 * rather than claim a failure the console would not. The stored bytes are never
 * interpreted. */
HLE_FUNC(cellMusicDecodeUtility, cellMusicDecodeSetSelectionContext2) {
    const uint32_t context = a32(ctx, 0);
    if (!context || !vm::range_mapped(context, kSelectionContextSize))
        return ret(ctx, kErrorParam);
    uint32_t func = 0, user_data = 0;
    {
        std::lock_guard lk(g_mdecode_lock);
        if (!g_mdecode_func) return ret(ctx, kErrorGeneric);
        func = g_mdecode_func;
        user_data = g_mdecode_userdata;
        g_mdecode_context.resize(kSelectionContextSize);
        const uint8_t* src = vm::ptr(context);
        std::copy(src, src + kSelectionContextSize, g_mdecode_context.begin());
    }
    sysutil_post([func, user_data](ppu::Context& c) {
        call_guest(c, func, kEventSetSelectionContextResult, 0, user_data);
    });
    LOG_INFO("cellMusicDecode", "SetSelectionContext2 -> OK, 2048 bytes stored, event 5 queued");
    ret(ctx, 0);
}

/* cellMusicDecodeGetContentsId2(CellSearchContentId* id) -- :632-641 over
 * music_selection_context::find_content_id (cellSearch.cpp:2120). Null is
 * PARAM. With no playlist resolved there is no content to name, so the answer
 * is CONTENT_NOT_FOUND (a cellSearch code: find_content_id ends there,
 * cellSearch.cpp:2296) and the caller's 16 bytes are left untouched -- never
 * CELL_OK with a buffer that was not written. */
HLE_FUNC(cellMusicDecodeUtility, cellMusicDecodeGetContentsId2) {
    const uint32_t contents_id = a32(ctx, 0);
    if (!contents_id || !vm::range_mapped(contents_id, 16)) return ret(ctx, kErrorParam);
    std::lock_guard lk(g_mdecode_lock);
    LOG_INFO("cellMusicDecode", "GetContentsId2: %s -> CONTENT_NOT_FOUND",
             g_mdecode_context.empty() ? "no selection" : "context stored, no track resolved");
    ret(ctx, kErrorContentNotFound);
}

}  // namespace hle
