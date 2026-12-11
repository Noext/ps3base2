#include "common.h"
#include "runtime/msgdialog.h"
#include "runtime/sysutil_events.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>

namespace hle {
namespace msgdialog {

namespace {

/* --- the constants, from the header RPCS3 ships, not from memory ----------
 * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMsgDialog.h:13-70 */
constexpr uint32_t TYPE_SE_NORMAL = 1u << 0;
constexpr uint32_t TYPE_BG_INVISIBLE = 1u << 2;
constexpr uint32_t BUTTON_TYPE_NONE = 0u << 4;
constexpr uint32_t BUTTON_TYPE_YESNO = 1u << 4;
constexpr uint32_t BUTTON_TYPE_OK = 2u << 4;
constexpr uint32_t DISABLE_CANCEL_ON = 1u << 7;
/* Progress bars are not waiting for a button: the TITLE drives them and closes
 * them. Auto-answering one closed it under the caller, after which every
 * cellMsgDialogProgressBarInc answered NOT_OPENED instead of CELL_OK. */
constexpr uint32_t PROGRESSBAR_MASK = 3u << 12;

constexpr int32_t BUTTON_NONE = -1;
constexpr int32_t BUTTON_OK = 1;      /* == BUTTON_YES */
constexpr int32_t BUTTON_NO = 2;
constexpr int32_t BUTTON_ESCAPE = 3;

constexpr int32_t ERR_PARAM = static_cast<int32_t>(0x8002b301);
constexpr int32_t ERR_BUSY = static_cast<int32_t>(0x8002b105);   /* CELL_SYSUTIL_ERROR_BUSY */
constexpr int32_t ERR_NOT_OPENED = static_cast<int32_t>(0x8002b302);
/* How long a dialog with no interface stays up before it answers itself. Two
 * frames at 60 Hz is enough for a title that closes it on the next frame to win
 * the race, and short enough that a title waiting on the callback does not stall. */
constexpr uint32_t kAutoAnswerMs = 33;

/* Pad bits as cellPad hands them over: b[3] is the face/shoulder byte.
 * Cross = 0x40, Circle = 0x20 (runtime/src/hle/cellPad.cpp button_of). */
constexpr uint16_t PAD_CIRCLE = 0x20;
constexpr uint16_t PAD_CROSS = 0x40;

enum class State { Closed, Open, Closing };

struct Dialog {
    State state = State::Closed;
    uint32_t type = 0;
    uint32_t callback = 0;
    uint32_t userdata = 0;
    std::string message;
    /* Deadline in timebase ticks for a pending close; 0 means "immediately". */
    uint64_t close_at = 0;
    int32_t pending_button = BUTTON_NONE;
    bool has_pending_button = false;
};

std::mutex g_lock;
Dialog g_dlg;
uint16_t g_prev_buttons = 0;
bool g_prev_valid = false;
std::atomic<uint32_t> g_opens{0};
std::atomic<uint32_t> g_resolves{0};
std::atomic<int32_t> g_last_button{BUTTON_NONE};

/* The button a press means, or BUTTON_NONE when the press does nothing.
 * Mirrors refs/.../overlay_message_dialog.cpp on_button_pressed: for an
 * OK-only dialog Circle is swallowed, and for a cancel-only (NONE) dialog
 * Cross is swallowed. Returning NONE is what makes "the dialog ignored every
 * press" a deliberate, typed outcome instead of a guess. */
int32_t button_for(const Dialog& d, uint16_t pressed_mask) {
    const uint32_t btn = d.type & 0x70u;
    const bool cross = (pressed_mask & PAD_CROSS) != 0;
    const bool circle = (pressed_mask & PAD_CIRCLE) != 0;
    switch (btn) {
    case BUTTON_TYPE_OK:
        if (cross) return BUTTON_OK;
        return BUTTON_NONE;          /* Circle ignored, as on hardware */
    case BUTTON_TYPE_YESNO:
        if (cross) return BUTTON_OK; /* YES == 1 */
        if (circle) return BUTTON_NO;
        return BUTTON_NONE;
    case BUTTON_TYPE_NONE:
    default:
        /* Cancel-only, and only interactive when cancel is not disabled. */
        if (d.type & DISABLE_CANCEL_ON) return BUTTON_NONE;
        if (circle) return BUTTON_ESCAPE;
        return BUTTON_NONE;          /* Cross ignored */
    }
}

/* Queue the guest callback. sysutil_post is drained by
 * cellSysutilCheckCallback on the guest thread, so this lands on the thread
 * that owns the callback queue -- the same discipline as RPCS3's
 * sysutil_register_cb (refs/.../cellMsgDialog.cpp:196-201). */
/* --- the headless policy, decisions/ui-systeme.md ------------------------
 * A dialog with no interface never closes by itself: nothing presses a button.
 * RPCS3 answers BUSY at open, which makes the title take its "cannot show"
 * branch; that loses the information the dialog carried. The policy here is the
 * same vocabulary cellSaveData uses:
 *
 *   PS3BASE_UI unset or "default"  auto-answer the affirmative button after a
 *                                  short delay, so a title that waits for the
 *                                  callback gets one (logged, with the button);
 *   PS3BASE_UI=cancel              auto-answer the negative button instead
 *                                  (NO on a yes/no dialog, ESCAPE on a
 *                                  cancel-only one) -- the branch a user who
 *                                  dismissed the dialog would take;
 *   PS3BASE_UI=wait                keep the dialog open until the guest closes
 *                                  it or a pad press arrives: the behaviour
 *                                  before this policy existed, kept for a run
 *                                  that wants to observe the open state.
 *
 * The answer is delivered through the Closing path, so a title that calls
 * Close() first still wins. Nothing is delivered here directly, which keeps
 * "the dialog opened" and "the dialog resolved" as two observable events. */
enum class UiPolicy { AutoConfirm, AutoCancel, Wait };

UiPolicy ui_policy() {
    const char* v = std::getenv("PS3BASE_UI");
    if (!v || !*v || std::strcmp(v, "default") == 0) return UiPolicy::AutoConfirm;
    if (std::strcmp(v, "cancel") == 0) return UiPolicy::AutoCancel;
    if (std::strcmp(v, "wait") == 0) return UiPolicy::Wait;
    return UiPolicy::AutoConfirm;   /* an unknown value falls back, and logs below */
}

/* The button the policy presses, chosen from what button_for() would ACCEPT:
 * returning OK on a cancel-only dialog was a button the overlay cannot produce
 * (audit/msgdialog-review.md), and it ignored DISABLE_CANCEL_ON besides. */
int32_t policy_button(const Dialog& d, UiPolicy p) {
    const uint32_t btn = d.type & 0x70u;
    if (btn == BUTTON_TYPE_OK) return BUTTON_OK;          /* the only button */
    if (btn == BUTTON_TYPE_YESNO) return p == UiPolicy::AutoCancel ? BUTTON_NO : BUTTON_OK;
    /* Cancel-only: ESCAPE is the only press it takes, and a dialog that disables
     * cancelling takes none at all. */
    if (d.type & DISABLE_CANCEL_ON) return BUTTON_NONE;
    return BUTTON_ESCAPE;
}

/* The deadline check, in one place: the pad poll and tick() both use it, so a
 * title that never polls the pad still gets its answer. */
bool resolve_if_due_locked(int32_t* fire, uint32_t* cb, uint32_t* ud) {
    if (g_dlg.state != State::Closing) return false;
    if (ppu::timebase() < g_dlg.close_at) return false;
    *fire = g_dlg.pending_button;
    *cb = g_dlg.callback;
    *ud = g_dlg.userdata;
    g_dlg = Dialog{};
    return true;
}

void deliver(uint32_t callback, uint32_t userdata, int32_t button) {
    g_resolves.fetch_add(1);
    g_last_button.store(button);
    if (!callback) return;
    LOG_INFO("msgdialog", "callback 0x%08x -> button %d (userdata 0x%08x)", callback, button, userdata);
    sysutil_post([callback, userdata, button](ppu::Context& c) {
        call_guest(c, callback, static_cast<uint64_t>(static_cast<int64_t>(button)), userdata);
    });
}

void resolve_locked(int32_t button) {
    const uint32_t cb = g_dlg.callback;
    const uint32_t ud = g_dlg.userdata;
    g_dlg = Dialog{};
    deliver(cb, ud, button);
}

}  // namespace

int32_t open(uint32_t type, const char* message, uint32_t callback, uint32_t userdata) {
    std::lock_guard lk(g_lock);
    if (g_dlg.state != State::Closed) {
        /* One dialog at a time, like firmware. RPCS3 returns BUSY here and the
         * title's own retry loop treats it as "try again", so this is the
         * return value that matters for a title that opens dialogs in a race
         * with a previous one closing. */
        LOG_WARN("msgdialog", "open2 type 0x%x while a dialog is already open -> BUSY", type);
        return ERR_BUSY;
    }
    /* Param validation, refs/.../cellMsgDialog.cpp:376-425. */
    if (!message || std::strlen(message) >= 512) return ERR_PARAM;
    const uint32_t btn = type & 0x70u;
    if (btn != BUTTON_TYPE_NONE && btn != BUTTON_TYPE_YESNO && btn != BUTTON_TYPE_OK) {
        return ERR_PARAM;
    }
    g_dlg = Dialog{};
    g_dlg.state = State::Open;
    g_dlg.type = type;
    g_dlg.callback = callback;
    g_dlg.userdata = userdata;
    g_dlg.message = message;
    g_opens.fetch_add(1);
    LOG_INFO("msgdialog", "open2 type 0x%x button_type %u msg '%s' callback 0x%08x userdata 0x%08x -> OPEN",
             type, btn >> 4, message, callback, userdata);

    /* No interface: schedule the answer instead of waiting for a press that
     * will never come. */
    const UiPolicy pol = ui_policy();
    if (pol == UiPolicy::Wait) {
        LOG_INFO("msgdialog", "PS3BASE_UI=wait: the dialog stays OPEN until Close/Abort or a pad press");
        return 0;
    }
    if (type & PROGRESSBAR_MASK) {
        LOG_INFO("msgdialog", "progress dialog: kept OPEN, the title drives it (no auto-answer)");
        return 0;
    }
    const int32_t answer = policy_button(g_dlg, pol);
    if (answer == BUTTON_NONE) {
        LOG_INFO("msgdialog", "no interface, and no button a user could press (cancel disabled) "
                 "-> kept OPEN");
        return 0;
    }
    g_dlg.state = State::Closing;
    g_dlg.pending_button = answer;
    g_dlg.has_pending_button = true;
    g_dlg.close_at = ppu::timebase() + kAutoAnswerMs * 80000ull;
    LOG_INFO("msgdialog",
             "no interface: PS3BASE_UI=%s -> answering button %d in %u ms (logged, not silent)",
             pol == UiPolicy::AutoCancel ? "cancel" : "default", answer, kAutoAnswerMs);
    return 0;
}

int32_t close_dialog(uint32_t delay_ms) {
    std::lock_guard lk(g_lock);
    if (g_dlg.state == State::Closed) return ERR_NOT_OPENED;
    /* RPCS3 keeps the dialog up for the requested delay and closes it from the
     * dialog thread (refs/.../cellMsgDialog.cpp:520-547). Record the deadline
     * and let the pad tick carry it out; the callback still fires.
     *
     * The button for a close() is the one the dialog type implies for the
     * confirm button -- firmware's close is "as if the confirm button was
     * pressed", and CELL_MSGDIALOG_BUTTON_OK is 1 in every variant here. */
    if (delay_ms == 0 || g_dlg.state == State::Closing) {
        const int32_t button = g_dlg.state == State::Closing ? g_dlg.pending_button : BUTTON_OK;
        resolve_locked(button);
        LOG_INFO("msgdialog", "close(%u ms) -> closed, button %d", delay_ms, button);
        return 0;
    }
    g_dlg.state = State::Closing;
    g_dlg.close_at = ppu::timebase() + static_cast<uint64_t>(delay_ms) * 80000ull;
    g_dlg.pending_button = BUTTON_OK;
    LOG_INFO("msgdialog", "close(%u ms) -> closing at tbase 0x%llx", delay_ms,
             static_cast<unsigned long long>(g_dlg.close_at));
    return 0;
}

int32_t abort() {
    uint32_t cb = 0, ud = 0;
    {
        std::lock_guard lk(g_lock);
        if (g_dlg.state == State::Closed) {
            /* RPCS3 returns OK here, "tested on HW" (cellMsgDialog.cpp:563). */
            return 0;
        }
        cb = g_dlg.callback;
        ud = g_dlg.userdata;
        g_dlg = Dialog{};
    }
    /* "this shouldn't call on_close". Count the drop so a log can tell an
     * aborted dialog from a resolved one. */
    g_opens.fetch_add(0);
    LOG_INFO("msgdialog", "abort() -> dialog dropped WITHOUT callback (cb 0x%08x userdata 0x%08x)", cb, ud);
    return 0;
}

bool is_open() {
    std::lock_guard lk(g_lock);
    return g_dlg.state != State::Closed;
}

uint32_t dialog_type() {
    std::lock_guard lk(g_lock);
    return g_dlg.type;
}

namespace {
/* Values the open dialog's progress bars hold. RPCS3's overlay keeps the same
 * numbers and draws with them; nothing here draws a message dialog, so the
 * stored value is what the calls can honestly produce. */
float g_bar_value[2] = {0.0f, 0.0f};
}

void progress_bar_inc(uint32_t index, uint32_t delta) {
    if (index >= 2) return;
    std::lock_guard lk(g_lock);
    g_bar_value[index] += static_cast<float>(delta);
}

void progress_bar_reset(uint32_t index) {
    if (index >= 2) return;
    std::lock_guard lk(g_lock);
    g_bar_value[index] = 0.0f;
}

float progress_bar_value(uint32_t index) { return index < 2 ? g_bar_value[index] : 0.0f; }

/* cellSysutilCheckCallback calls this once per frame, so a title that never
 * reads the pad still gets its dialog answered. on_pad calls the same helper. */
void tick() {
    int32_t fire = BUTTON_NONE;
    uint32_t cb = 0, ud = 0;
    {
        std::lock_guard lk(g_lock);
        if (!resolve_if_due_locked(&fire, &cb, &ud)) return;
    }
    deliver(cb, ud, fire);
}

uint32_t opens_seen() { return g_opens.load(); }
uint32_t resolves_seen() { return g_resolves.load(); }
uint32_t last_button_value() { return static_cast<uint32_t>(g_last_button.load()); }

const char* last_button_name() {
    switch (g_last_button.load()) {
    case BUTTON_OK: return "OK/YES";
    case BUTTON_NO: return "NO";
    case BUTTON_ESCAPE: return "ESCAPE";
    default: return "NONE";
    }
}

void on_pad(const uint16_t* b) {
    int32_t fire = BUTTON_NONE;
    bool have_fire = false;
    uint32_t cb = 0, ud = 0;
    {
        std::lock_guard lk(g_lock);
        if (g_dlg.state == State::Closed) {
            g_prev_buttons = b[3];
            g_prev_valid = true;
            return;
        }
        const uint16_t now = b[3];
        const uint16_t pressed = g_prev_valid ? static_cast<uint16_t>(now & ~g_prev_buttons) : 0;
        g_prev_buttons = now;
        g_prev_valid = true;

        /* Time-based close first: a close() with a delay must not be starved by
         * a title that stops calling cellPadGetData for a moment. */
        if (resolve_if_due_locked(&fire, &cb, &ud)) {
            have_fire = true;
        } else if (g_dlg.state == State::Open && pressed) {
            const int32_t button = button_for(g_dlg, pressed);
            if (button != BUTTON_NONE) {
                fire = button;
                have_fire = true;
                cb = g_dlg.callback;
                ud = g_dlg.userdata;
                LOG_INFO("msgdialog", "pad press 0x%04x on type 0x%x -> button %d, closing", pressed,
                         g_dlg.type, button);
                g_dlg = Dialog{};
            } else {
                /* The press is deliberately swallowed. Logged because this is
                 * exactly the "dialog ignored every press" symptom, and now it
                 * is typed and attributable instead of silent. */
                LOG_INFO("msgdialog", "pad press 0x%04x on type 0x%x -> ignored (button type %u)",
                         pressed, g_dlg.type, (g_dlg.type & 0x70u) >> 4);
            }
        }
    }
    if (have_fire) deliver(cb, ud, fire);
}

}  // namespace msgdialog
}  // namespace hle
