/* ps3base -- cellSearchUtility: the system media search facade.
 *
 * Fiche docs/conformite/scan/search-impl.md (relue dans la reference et
 * committee). Two facts decide the shape of this file:
 *
 *   - the module is DECLAREd under the string "cellSearchUtility", not
 *     "cellSearch" (cellSearch.cpp:2094). The dispatcher keys on the import's
 *     module name, so a handler registered under cellSearch would never be
 *     reached;
 *   - the console with no media database answers "initialised, no results".
 *     Start* hands out a CellSearchId and CELL_OK; the Get* calls answer
 *     OUT_OF_RANGE / CONTENT_NOT_FOUND, never CELL_OK with an unfilled buffer
 *     (a title would read contentType NONE in a buffer it believes is filled).
 *
 * CellSearchContentType is a s32 (cellSearch.h:69), CellSearchContentId is 16
 * bytes of char data (:232), and the system callback is
 * void(event, s32 result, const void* param, void* userData) (:230).
 */
#include "common.h"

namespace hle {

namespace {
constexpr int32_t SEARCH_ERROR_PARAM = static_cast<int32_t>(0x8002C801);
constexpr int32_t SEARCH_ERROR_ALREADY_INITIALIZED = static_cast<int32_t>(0x8002C805);
constexpr int32_t SEARCH_ERROR_NOT_INITIALIZED = static_cast<int32_t>(0x8002C806);
constexpr int32_t SEARCH_ERROR_FINALIZING = static_cast<int32_t>(0x8002C807);
constexpr int32_t SEARCH_ERROR_CONTENT_NOT_FOUND = static_cast<int32_t>(0x8002C80A);
constexpr int32_t SEARCH_ERROR_OUT_OF_RANGE = static_cast<int32_t>(0x8002C80C);
constexpr int32_t SEARCH_ERROR_INVALID_SEARCHID = static_cast<int32_t>(0x8002C80D);
constexpr uint32_t SEARCH_CONTENT_ID_SIZE = 16;

struct State {
    bool initialized = false;
    bool finalizing = false;
    uint32_t callback = 0;
    uint32_t user_data = 0;
    uint32_t next_id = 1;
    uint32_t current_id = 0;   /* the one search this runtime keeps */
};

State& state() {
    static State s;
    return s;
}

/* Every Start* hands out the same single empty search. */
int32_t start_search(uint32_t out_id) {
    State& s = state();
    if (!s.initialized) return SEARCH_ERROR_NOT_INITIALIZED;
    if (s.finalizing) return SEARCH_ERROR_FINALIZING;
    if (!out_id || !vm::range_mapped(out_id, 4)) return SEARCH_ERROR_PARAM;
    s.current_id = s.next_id++;
    vm::write32(out_id, s.current_id);
    return 0;
}

bool id_is_current(uint32_t id) { return id != 0 && id == state().current_id; }
}  // namespace

HLE_FUNC(cellSearchUtility, cellSearchInitialize) {
    State& s = state();
    if (s.initialized) return ret(ctx, SEARCH_ERROR_ALREADY_INITIALIZED);
    s.initialized = true;
    s.finalizing = false;
    s.callback = a32(ctx, 2);
    s.user_data = a32(ctx, 3);
    LOG_INFO("cellSearchUtility", "Initialize(mode %u): empty media database", a32(ctx, 0));
    ret(ctx, 0);
}

HLE_FUNC(cellSearchUtility, cellSearchFinalize) {
    State& s = state();
    if (!s.initialized) return ret(ctx, SEARCH_ERROR_NOT_INITIALIZED);
    s = State{};
    LOG_INFO("cellSearchUtility", "Finalize -> CELL_OK");
    ret(ctx, 0);
}

/* StartContentSearch(type, sortKey, sortOrder, outSearchId) */
HLE_FUNC(cellSearchUtility, cellSearchStartContentSearch) {
    ret(ctx, start_search(a32(ctx, 3)));
}

/* StartListSearch(type, sortOrder, outSearchId) */
HLE_FUNC(cellSearchUtility, cellSearchStartListSearch) {
    ret(ctx, start_search(a32(ctx, 2)));
}

/* StartContentSearchInList(listId, sortKey, sortOrder, outSearchId) */
HLE_FUNC(cellSearchUtility, cellSearchStartContentSearchInList) {
    const uint32_t list = a32(ctx, 0);
    if (!list) return ret(ctx, SEARCH_ERROR_PARAM);
    ret(ctx, start_search(a32(ctx, 3)));
}

/* GetContentInfoByOffset(searchId, offset, infoBuffer, outType, outId):
 * with no content there is no offset to report -- OUT_OF_RANGE, and the
 * caller's buffers are left alone. */
HLE_FUNC(cellSearchUtility, cellSearchGetContentInfoByOffset) {
    const uint32_t id = a32(ctx, 0);
    if (!state().initialized) return ret(ctx, SEARCH_ERROR_NOT_INITIALIZED);
    if (!id_is_current(id)) return ret(ctx, SEARCH_ERROR_INVALID_SEARCHID);
    LOG_INFO("cellSearchUtility", "GetContentInfoByOffset(%u, %d): empty search -> OUT_OF_RANGE", id,
             s32(ctx, 1));
    ret(ctx, SEARCH_ERROR_OUT_OF_RANGE);
}

HLE_FUNC(cellSearchUtility, cellSearchGetContentInfoByContentId) {
    if (!state().initialized) return ret(ctx, SEARCH_ERROR_NOT_INITIALIZED);
    if (!a32(ctx, 0)) return ret(ctx, SEARCH_ERROR_PARAM);
    ret(ctx, SEARCH_ERROR_CONTENT_NOT_FOUND);
}

HLE_FUNC(cellSearchUtility, cellSearchGetOffsetByContentId) {
    const uint32_t id = a32(ctx, 0);
    if (!state().initialized) return ret(ctx, SEARCH_ERROR_NOT_INITIALIZED);
    if (!id_is_current(id)) return ret(ctx, SEARCH_ERROR_INVALID_SEARCHID);
    if (!a32(ctx, 1)) return ret(ctx, SEARCH_ERROR_PARAM);
    ret(ctx, SEARCH_ERROR_CONTENT_NOT_FOUND);
}

HLE_FUNC(cellSearchUtility, cellSearchGetMusicSelectionContext) {
    const uint32_t id = a32(ctx, 0);
    if (!state().initialized) return ret(ctx, SEARCH_ERROR_NOT_INITIALIZED);
    if (!id_is_current(id)) return ret(ctx, SEARCH_ERROR_INVALID_SEARCHID);
    ret(ctx, SEARCH_ERROR_CONTENT_NOT_FOUND);
}

HLE_FUNC(cellSearchUtility, cellSearchEnd) {
    const uint32_t id = a32(ctx, 0);
    if (!state().initialized) return ret(ctx, SEARCH_ERROR_NOT_INITIALIZED);
    if (!id_is_current(id)) return ret(ctx, SEARCH_ERROR_INVALID_SEARCHID);
    state().current_id = 0;
    LOG_INFO("cellSearchUtility", "End(%u) -> CELL_OK", id);
    ret(ctx, 0);
}

}  // namespace hle
