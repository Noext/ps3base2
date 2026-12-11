/* ps3base -- cellSearchUtility HLE (SSX NPUB30892).
 *
 * Faithful to refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSearch.cpp for the two
 * lifecycle entry points the title calls during boot:
 *   cellSearchInitialize(mode, container, func, userData) :464-455 --
 *     unknown mode -> CELL_SEARCH_ERROR_UNKNOWN_MODE (0x8002C804), null func
 *     -> CELL_SEARCH_ERROR_PARAM (0x8002C801), wrong state -> BUSY / FINALIZING /
 *     ALREADY_INITIALIZED; on success stores the callback, posts
 *     INITIALIZE_RESULT (1) with CELL_OK via the sysutil callback queue,
 *     state goes initializing -> idle on delivery, returns CELL_OK.
 *   cellSearchFinalize() :457-484 -- idle -> finalizing, posts
 *     FINALIZE_RESULT (2) with CELL_OK, state -> not_initialized.
 * The generic stub returned r3=0 without registering either callback, so a
 * title waiting for INITIALIZE_RESULT looped forever. Search operations
 * themselves (list/content/scene search) are not implemented here; the
 * title never reaches them in this boot path yet.
 */
#include "common.h"
#include "runtime/sysutil_events.h"

#include <mutex>

namespace hle {
namespace {

enum SearchState : int {
    kNotInitialized = 0,
    kIdle = 1,
    kInProgress = 2,
    kInitializing = 3,
    kCanceling = 4,
    kFinalizing = 5,
};

struct SearchInfo {
    SearchState state = kNotInitialized;
    uint32_t func = 0;
    uint32_t user_data = 0;
};
SearchInfo g_search;
std::mutex g_search_lock;

/* check_search_state(state, action) -- cellSearch.cpp:121-... the two arms
 * used by Initialize (action=initializing) and Finalize (action=finalizing).
 * Returns 0 on the allowed predecessor state, else the RPCS3 error code.
 * UNKNOWN_MODE and PARAM are checked by the callers before this, in the
 * same order RPCS3 checks them. */
int64_t check_state(SearchState state, SearchState action) {
    if (action == kInitializing) {
        switch (state) {
            case kNotInitialized: return 0;
            case kInitializing: return static_cast<int64_t>(0x8002C802u); /* BUSY */
            case kFinalizing: return static_cast<int64_t>(0x8002C807u);   /* FINALIZING */
            default: return static_cast<int64_t>(0x8002C805u);            /* ALREADY_INITIALIZED */
        }
    }
    /* action == kFinalizing */
    switch (state) {
        case kIdle: return 0;
        case kNotInitialized: return static_cast<int64_t>(0x8002C806u); /* NOT_INITIALIZED */
        case kFinalizing: return static_cast<int64_t>(0x8002C807u);     /* FINALIZING */
        default: return static_cast<int64_t>(0x8002C802u);              /* BUSY: in_progress/initializing/canceling */
    }
}

}  // namespace

/* cellSearchInitialize(mode, container, func, userData). */
HLE_FUNC(cellSearchUtility, cellSearchInitialize) {
    const int32_t mode = s32(ctx, 0);
    const uint32_t func = a32(ctx, 2);
    const uint32_t user_data = a32(ctx, 3);
    if (mode != 0) { /* CELL_SEARCH_MODE_NORMAL */
        ret(ctx, static_cast<int64_t>(0x8002C804u)); /* UNKNOWN_MODE */
        return;
    }
    if (!func) {
        ret(ctx, static_cast<int64_t>(0x8002C801u)); /* PARAM */
        return;
    }
    {
        std::lock_guard lk(g_search_lock);
        const int64_t err = check_state(g_search.state, kInitializing);
        if (err) { ret(ctx, err); return; }
        g_search.state = kInitializing;
        g_search.func = func;
        g_search.user_data = user_data;
    }
    sysutil_post([func, user_data](ppu::Context& c) {
        { std::lock_guard lk(g_search_lock); g_search.state = kIdle; }
        /* CellSearchSystemCallback = void(event, result, param, userData):
         * event 1 = INITIALIZE_RESULT, result CELL_OK, param null. */
        call_guest(c, func, 1, 0, 0, user_data);
    });
    LOG_INFO("cellSearch", "Initialize func=0x%08x userData=0x%08x -> OK, INITIALIZE_RESULT queued",
             func, user_data);
    ret(ctx, 0);
}

/* cellSearchFinalize(). */
HLE_FUNC(cellSearchUtility, cellSearchFinalize) {
    uint32_t func = 0, user_data = 0;
    {
        std::lock_guard lk(g_search_lock);
        const int64_t err = check_state(g_search.state, kFinalizing);
        if (err) { ret(ctx, err); return; }
        g_search.state = kFinalizing;
        func = g_search.func;
        user_data = g_search.user_data;
    }
    if (func) {
        sysutil_post([func, user_data](ppu::Context& c) {
            { std::lock_guard lk(g_search_lock); g_search.state = kNotInitialized; }
            /* event 2 = FINALIZE_RESULT, result CELL_OK, param null. */
            call_guest(c, func, 2, 0, 0, user_data);
        });
    } else {
        std::lock_guard lk(g_search_lock);
        g_search.state = kNotInitialized;
    }
    LOG_INFO("cellSearch", "Finalize -> OK, FINALIZE_RESULT queued");
    ret(ctx, 0);
}

}  // namespace hle
