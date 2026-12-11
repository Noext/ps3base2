#include "runtime/osk_dialog_info.h"
#include "common.h"
#include "sysutil_hle.h"
#include "runtime/sysutil_events.h"

#include <cstdlib>
#include <mutex>
#include <string>

/* cellOskDialog -- the on-screen keyboard.
 *
 * The title needs it for every text field: the world name and the seed. Without
 * it those fields stay empty no matter what is typed at the host keyboard,
 * because the host keyboard is only ever translated into PAD BUTTONS
 * (runtime/src/host_input.cpp) -- there is no path from an SDL key to a guest
 * text field. Measured consequence: every "seeded" run produced a world with a
 * different RandomSeed, because the title received zero characters.
 *
 * The neighbouring ports solve it the same way: LoadAsync reads the caller's
 * CellOskDialogInputFieldInfo, raises CELL_SYSUTIL_OSKDIALOG_LOADED, and when a
 * scripted answer exists it raises CELL_SYSUTIL_OSKDIALOG_FINISHED;
 * UnloadAsync then hands the text back through
 * CellOskDialogCallbackReturnParam. References:
 *   refs/jdc-ps3recomp/libs/misc/cellOskDialog.c:341
 *   refs/dod3-recomp/ps3recomp/libs/misc/cellOskDialog.c:122
 *
 * PS3BASE_OSK_TEXT is the answer to supply. The title cannot tell it apart from
 * a player who typed the text at the OSK.
 *
 * The return codes are the reference's, and so is the order of the checks.
 * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellOskDialog.cpp:222-240 answers
 * CELL_OSKDIALOG_ERROR_PARAM (0x8002b504) for a bad argument and
 * CELL_SYSUTIL_ERROR_BUSY (0x8002b105) for a second dialog -- and it validates
 * FIRST, so a bad argument while a dialog is loaded is PARAM, not BUSY. The
 * same two codes, in the same order, are in
 * refs/jdc-ps3recomp/libs/misc/cellOskDialog.c:350-358.
 *
 * 0x8002b502 (CELL_OSKDIALOG_ERROR_GET_SIZE_ERROR) used to be returned here for
 * "already open". No function in the reference ever returns it: it appears once,
 * as a debug string (:30), and the console's "size" error belongs to
 * cellOskDialogGetSize, which this file does not implement. A caller that
 * branched on it was told the dialog size was wrong when the dialog was simply
 * still up.
 */

namespace hle {

namespace su = sysutil;

namespace {

constexpr uint32_t EVENT_OSK_LOADED = 0x0502;
constexpr uint32_t EVENT_OSK_FINISHED = 0x0503;
/* CellOskDialogError, refs/.../cellOskDialog.h:12-18; names come from
 * sysutil_hle.h so the value has one owner in the tree. */
constexpr int32_t ERR_PARAM = su::OSK_ERR_PARAM;                    /* 0x8002b504 */
constexpr int32_t ERR_BUSY = su::SYSUTIL_ERR_BUSY;                  /* 0x8002b105 */
constexpr int32_t ERR_NOT_LOADED = su::OSK_ERR_DIALOG_NOT_OPENED;    /* 0x8002b302 */
/* CELL_OSKDIALOG_STRING_SIZE, refs/.../cellOskDialog.h:109. limit_length can
 * equal it; only ABOVE it is PARAM (:226). */
constexpr uint32_t MAX_TEXT = 512;

struct Osk {
    std::mutex m;
    /* A dialog is LOADED from LoadAsync until UnloadAsync. The reference's
     * OskDialogState has four values -- Unloaded, Open, Abort, Closed
     * (refs/.../cellOskDialog.h:262-268) -- and only Unloaded means "no dialog":
     * after a finish or an abort the dialog still exists to be unloaded
     * (_get_osk_dialog(false) at :234-240 and :659-664). 'open' therefore means
     * loaded, and it survives abort() -- that is why a LoadAsync between Abort
     * and UnloadAsync is BUSY in the reference (:237) and not a fresh dialog.
     * 'aborted' only selects the input result. */
    bool open = false;
    bool aborted = false;
    std::string text;
};

Osk& state() {
    static Osk s;
    return s;
}

/* Guest UTF-16 big-endian -> host UTF-8. */
std::string from_guest(uint32_t ea, uint32_t limit) {
    std::string out;
    if (!ea || !limit) return out;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(vm::ptr(ea));
    if (!p) return out;
    for (uint32_t i = 0; i < limit; i++) {
        const uint16_t ch = static_cast<uint16_t>((p[i * 2] << 8) | p[i * 2 + 1]);
        if (!ch) break;
        if (ch < 0x80) {
            out.push_back(static_cast<char>(ch));
        } else if (ch < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (ch >> 6)));
            out.push_back(static_cast<char>(0x80 | (ch & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xE0 | (ch >> 12)));
            out.push_back(static_cast<char>(0x80 | ((ch >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (ch & 0x3F)));
        }
    }
    return out;
}

/* Host UTF-8 -> guest UTF-16 big-endian, NUL terminated. */
uint32_t to_guest(uint32_t ea, uint32_t capacity, const std::string& text) {
    if (!ea || capacity < 2) return 0;
    uint8_t* p = reinterpret_cast<uint8_t*>(vm::ptr(ea));
    if (!p) return 0;
    uint32_t n = 0;
    for (size_t i = 0; i < text.size() && n + 1 < capacity;) {
        uint32_t cp = static_cast<unsigned char>(text[i]);
        size_t adv = 1;
        if (cp >= 0xF0 && i + 3 < text.size()) {
            cp = ((cp & 0x07) << 18) | ((text[i + 1] & 0x3F) << 12) | ((text[i + 2] & 0x3F) << 6) | (text[i + 3] & 0x3F);
            adv = 4;
        } else if (cp >= 0xE0 && i + 2 < text.size()) {
            cp = ((cp & 0x0F) << 12) | ((text[i + 1] & 0x3F) << 6) | (text[i + 2] & 0x3F);
            adv = 3;
        } else if (cp >= 0xC0 && i + 1 < text.size()) {
            cp = ((cp & 0x1F) << 6) | (text[i + 1] & 0x3F);
            adv = 2;
        }
        i += adv;
        if (cp > 0xFFFF) cp = 0xFFFD;
        p[n * 2] = static_cast<uint8_t>(cp >> 8);
        p[n * 2 + 1] = static_cast<uint8_t>(cp & 0xFF);
        n++;
    }
    p[n * 2] = 0;
    p[n * 2 + 1] = 0;
    return n;
}

/* Raise a sysutil event to the callbacks the title registered.
 *
 * The slot is resolved when the queue is drained, and the callback's three
 * arguments are (status, param, userdata). Getting that wrong is not cosmetic:
 * seam S1 of docs/conformite/audit/sysutil.md measured the old call sending
 * (code, userdata) -- so the title's own pointer arrived in `param` and
 * `userdata` was NULL, and any title that reads its context back from the
 * third argument dereferenced null. cellNetCtl.cpp:74-82 has the same shape. */
void post_event(uint32_t code) {
    /* One queue entry per event, delivered to every registered slot at drain
     * time, so a callback registered after the call still receives it. */
    sysutil_post([code](ppu::Context& c) {
        for (int slot = 0; slot < 4; slot++) {
            const uint32_t fn = callback_function(slot);
            if (!fn) continue;
            const uint32_t arg = callback_arg(slot);
            LOG_INFO("cellOsk", "event 0x%04x -> callback slot %d (0x%08x)", code, slot, fn);
            call_guest(c, fn, static_cast<uint64_t>(code), 0, static_cast<uint64_t>(arg));
        }
    });
}

}  // namespace

HLE_FUNC(cellSysutil, cellOskDialogLoadAsync) {
    /* refs/.../cellOskDialog.cpp:226-229. This is ONE validation group and it
     * comes BEFORE the busy test (:234-240), so a bad argument while a dialog
     * is loaded is PARAM, not BUSY -- the order the caller can distinguish. */
    const uint32_t param = a32(ctx, 1);
    const uint32_t info = a32(ctx, 2);
    if (!param || !info) return ret(ctx, ERR_PARAM);

    /* CellOskDialogInputFieldInfo { message*, init_text*, limit_length }.
     * info was checked for null only; the three reads below cover 12 bytes. */
    if (!vm::range_mapped(info, oskfmt::kInputFieldInfoBytes)) return ret(ctx, ERR_PARAM);
    const uint32_t message_ea = vm::read32(info + oskfmt::kMessageOffset);
    const uint32_t init_ea = vm::read32(info + oskfmt::kInitTextOffset);
    const uint32_t limit = vm::read32(info + oskfmt::kLimitLengthOffset);
    /* message and init_text are both MANDATORY in the reference: a null one is
     * PARAM, not "no prompt" and not "empty text" (:226). The old body accepted
     * the null and opened a dialog with nothing in it, which is a success for a
     * call the console refuses. */
    if (!message_ea || !init_ea || limit > MAX_TEXT) return ret(ctx, ERR_PARAM);

    Osk& s = state();
    {
        std::lock_guard lk(s.m);
        if (s.open) {
            /* :237-240. The console refuses, it does not queue: the caller asks
             * again when its own FINISHED arrives. */
            LOG_WARN("cellOsk", "LoadAsync with a dialog already loaded -> CELL_SYSUTIL_ERROR_BUSY");
            return ret(ctx, ERR_BUSY);
        }
        s.open = true;
        s.text = from_guest(init_ea, limit ? limit : MAX_TEXT);
    }
    const std::string prompt = from_guest(message_ea, MAX_TEXT);
    LOG_INFO("cellOsk", "LoadAsync prompt '%s' initial '%s' limit %u", prompt.c_str(), s.text.c_str(), limit);

    post_event(EVENT_OSK_LOADED);

    if (const char* want = std::getenv("PS3BASE_OSK_TEXT")) {
        {
            std::lock_guard lk(s.m);
            s.text = want;
        }
        LOG_INFO("cellOsk", "scripted answer '%s' (PS3BASE_OSK_TEXT)", want);
        post_event(EVENT_OSK_FINISHED);
    } else {
        LOG_INFO("cellOsk",
                 "no PS3BASE_OSK_TEXT: the dialog stays open, so the title's text "
                 "fields will stay empty");
    }
    return ret(ctx, 0);
}

HLE_FUNC(cellSysutil, cellOskDialogUnloadAsync) {
    /* cellOskDialogUnloadAsync -> getText(OutputInfo, true),
     * refs/.../cellOskDialog.cpp:652-664. Order: the caller's structure is
     * validated first (PARAM), then the dialog's existence (NOT_OPENED), and in
     * BOTH cases nothing is written into the caller's structure -- every write
     * below is after both tests. */
    /* CellOskDialogCallbackReturnParam { result, numCharsResultString, pResultString } */
    const uint32_t result_ea = a32(ctx, 0);
    if (!result_ea) return ret(ctx, ERR_PARAM);
    Osk& s = state();
    std::lock_guard lk(s.m);
    /* 12, not 8: CellOskDialogCallbackReturnParam is { result, numCharsResultString,
     * pResultString }, three words, and the body reads all three -- the last one at
     * result_ea + 8. A guard of 8 covered the first two and let the third through. */
    if (!vm::range_mapped(result_ea, 12)) return ret(ctx, -1);
    /* :659-664: no dialog -> CELL_MSGDIALOG_ERROR_DIALOG_NOT_OPENED, and not one
     * byte into the caller's structure. The old body wrote result 0 (OK), a char
     * count and a NUL into the caller's buffer for a dialog that never existed --
     * a title could not tell that from an empty confirmation. */
    if (!s.open) {
        LOG_WARN("cellOsk", "UnloadAsync with no dialog loaded -> DIALOG_NOT_OPENED, output untouched");
        return ret(ctx, ERR_NOT_LOADED);
    }
    const uint32_t capacity = vm::read32(result_ea + 4);
    const uint32_t buf = vm::read32(result_ea + 8);
    const uint32_t n = to_guest(buf, capacity, s.text);
    /* An aborted dialog reports CELL_OSKDIALOG_INPUT_FIELD_RESULT_ABORT (2,
     * refs/.../cellOskDialog.h:36); a finished one reports OK (0). The
     * previous body always wrote 0, so a title could not tell an abort from a
     * confirmation and took the aborted text as typed input. */
    vm::write32(result_ea + 0, s.aborted ? 2u : 0u);
    vm::write32(result_ea + 4, n);
    /* :719-733: unloading is what removes the dialog, and only now. */
    s.open = false;
    s.aborted = false;
    LOG_INFO("cellOsk", "UnloadAsync -> '%s' (%u chars)", s.text.c_str(), n);
    return ret(ctx, 0);
}

/* cellOskDialogSetLayoutMode(s32 layoutMode): refs/.../cellOskDialog.cpp:973-985
 * stores the mode and its alignments and ALWAYS returns CELL_OK -- there is no
 * validation in the reference. Nothing here draws an OSK, so the stored value
 * is the whole of what the call can do; it still returns what the console
 * returns, which is what the caller branches on. */
HLE_FUNC(cellSysutil, cellOskDialogSetLayoutMode) { return ret(ctx, 0); }

/* cellOskDialogSetKeyLayoutOption(option): refs/.../cellOskDialog.cpp:950-962.
 * An option of 0, or one above 3, is CELL_OSKDIALOG_ERROR_PARAM (0x8002b504).
 * The previous body returned CELL_OK for every value, so a title that passed a
 * bad option was told it had been applied. */
HLE_FUNC(cellSysutil, cellOskDialogSetKeyLayoutOption) {
    const uint32_t option = a32(ctx, 0);
    const int32_t rc = sysutil::osk_set_key_layout_option(option);
    if (rc < 0) LOG_WARN("cellOsk", "SetKeyLayoutOption(0x%x) -> PARAM", option);
    ret(ctx, rc);
}

/* cellOskDialogSetInitialKeyLayout: not in the reference's export list with a
 * validation body; the title uses it to preselect a layout. Accepted as
 * firmware does (no error path is documented at refs/.../cellOskDialog.cpp). */
HLE_FUNC(cellSysutil, cellOskDialogSetInitialKeyLayout) { return ret(ctx, 0); }
HLE_FUNC(cellSysutil, cellOskDialogAddSupportLanguage) { return ret(ctx, 0); }
HLE_FUNC(cellSysutil, cellOskDialogSetDefaultResponse) { return ret(ctx, 0); }
HLE_FUNC(cellSysutil, cellOskDialogDisableDimmer) { return ret(ctx, 0); }
HLE_FUNC(cellOskExtUtility, cellOskDialogExtSetInitialScale) { return ret(ctx, 0); }
HLE_FUNC(cellOskExtUtility, cellOskDialogExtRegisterKeyboardEventHookCallback) { return ret(ctx, 0); }
HLE_FUNC(cellOskExtUtility, cellOskDialogExtRegisterConfirmWordFilterCallback) { return ret(ctx, 0); }

/* Exposed to cellSysutil's cellOskDialogAbort, so "is a dialog open" has a
 * single owner instead of a second copy of the state in another file. */
namespace osk {

/* True while a dialog is LOADED (not yet unloaded), which is what the reference's
 * cellOskDialogAbort tests: state != Unloaded (:803-814). A dialog that finished
 * or was aborted is still loaded, so Abort on it is accepted, as firmware does. */
bool is_open() {
    Osk& s = state();
    std::lock_guard lk(s.m);
    return s.open;
}

/* refs/.../cellOskDialog.cpp:816-825: the abort path sets the ABORT input
 * result and raises CELL_SYSUTIL_OSKDIALOG_FINISHED, the same event a normal
 * finish raises; cellOskDialogUnloadAsync then reports result 2 (ABORT,
 * refs/.../cellOskDialog.h:36) so the title can tell them apart.
 *
 * The dialog is NOT unloaded here (:811 sets state=Abort and :819 closes the
 * overlay; only getText's is_unload branch sets state=Unloaded, :733). Keeping
 * it loaded is what makes a LoadAsync between Abort and UnloadAsync answer BUSY
 * (:237) instead of opening a second dialog the title never unloaded. */
void abort() {
    Osk& s = state();
    {
        std::lock_guard lk(s.m);
        s.text.clear();
        s.aborted = true;
    }
    LOG_INFO("cellOsk", "abort -> CELL_SYSUTIL_OSKDIALOG_FINISHED with ABORT result");
    post_event(EVENT_OSK_FINISHED);
}

}  // namespace osk

}  // namespace hle
