/* ps3base -- the message dialog's headless policy.
 *
 * decisions/ui-systeme.md: a service with no interface must still answer, and
 * the answer must be configurable and logged. A dialog used to stay OPEN
 * forever with no way to press a button, so a title waiting on its callback
 * waited for the whole run (audit/ui-politique-audit.md).
 *
 * Three settings, tested here:
 *   PS3BASE_UI unset or "default" -> the affirmative button after 33 ms;
 *   PS3BASE_UI=cancel             -> the negative one (NO / ESCAPE);
 *   PS3BASE_UI=wait               -> stays open, the old behaviour.
 *
 * The answer goes through the Closing path, so Close() still wins the race.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../runtime/src/hle/msgdialog.cpp"

namespace {
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
struct Delivered {
    int64_t button;
    uint32_t userdata;
};
std::vector<Delivered> g_delivered;
}  // namespace

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
void sysutil_post(std::function<void(ppu::Context&)> fn) {
    ppu::Context c;
    fn(c);
}
void call_guest(ppu::Context&, uint32_t, uint64_t a0, uint64_t a1, uint64_t, uint64_t, uint64_t) {
    g_delivered.push_back({static_cast<int64_t>(a0), static_cast<uint32_t>(a1)});
}
}  // namespace hle

/* ppu_ops.cpp's timebase reads the host clock; the test owns a counter instead,
 * so a 33 ms deadline is reached by adding 33 ms worth of ticks and the run is
 * instant and deterministic. 80000 ticks per millisecond is the rate the dialog
 * uses (msgdialog.cpp). */
static uint64_t g_ticks = 1000;
namespace ppu {
uint64_t timebase() { return g_ticks; }
}

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {
/* The dialog resolves on a pad tick once its deadline passes. timebase() moves
 * with the host clock, so the tick is called after the deadline is set; the
 * loop below advances the clock by doing nothing but is bounded, which keeps the
 * test from hanging if the policy ever stops scheduling a close. */
/* The frame call every title makes: no pad poll, so this also proves the answer
 * does not depend on the title reading the pad. */
void drain(ppu::Context& ctx) {
    g_ticks += 40 * 80000ull;
    hle::msgdialog::tick();
    (void)ctx;
}

/* Buttons, from cellMsgDialog.h:13-48. */
constexpr uint32_t TYPE_BUTTON_OK = 2u << 4;      /* 0x20 */
constexpr uint32_t TYPE_BUTTON_YESNO = 1u << 4;   /* 0x10 */
constexpr uint32_t TYPE_BUTTON_NONE = 0u << 4;    /* 0x00 */
constexpr uint32_t TYPE_PROGRESSBAR_SINGLE = 1u << 12;
constexpr uint32_t TYPE_DISABLE_CANCEL_ON = 1u << 7;
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;

    /* --- default: the affirmative button, delivered --------------------- */
    unsetenv("PS3BASE_UI");
    g_delivered.clear();
    const uint32_t ud = 0x1234;
    CHECK(hle::msgdialog::open(TYPE_BUTTON_OK, "hello", 0x1000, ud) == 0,
          "open2 with no interface -> CELL_OK (the dialog exists, it just is not drawn)");
    CHECK(hle::msgdialog::is_open(), "and it is open right after the call");
    drain(ctx);
    CHECK(!hle::msgdialog::is_open(), "the default policy answered it without a pad press");
    CHECK(g_delivered.size() == 1, "the guest callback was delivered exactly once");
    if (!g_delivered.empty()) {
        CHECK(g_delivered[0].button == 1, "the default answer is button 1 (OK/YES)");
        CHECK(g_delivered[0].userdata == ud, "the caller's userdata is carried through");
    }

    /* --- cancel: the negative button ----------------------------------- */
    setenv("PS3BASE_UI", "cancel", 1);
    g_delivered.clear();
    /* A YES/NO dialog: cancel is NO (2). */
    CHECK(hle::msgdialog::open(TYPE_BUTTON_YESNO, "sure?", 0x1000, ud) == 0,
          "open2 under PS3BASE_UI=cancel -> CELL_OK");
    drain(ctx);
    CHECK(g_delivered.size() == 1 && g_delivered[0].button == 2,
          "PS3BASE_UI=cancel answers NO (2) on a yes/no dialog");

    /* A cancel-only dialog: cancel is ESCAPE (3). */
    g_delivered.clear();
    CHECK(hle::msgdialog::open(TYPE_BUTTON_NONE, "press o", 0x1000, ud) == 0,
          "open2 for a cancel-only dialog -> CELL_OK");
    drain(ctx);
    CHECK(g_delivered.size() == 1 && g_delivered[0].button == 3,
          "PS3BASE_UI=cancel answers ESCAPE (3) on a cancel-only dialog");

    /* --- wait: it stays open ------------------------------------------- */
    setenv("PS3BASE_UI", "wait", 1);
    g_delivered.clear();
    CHECK(hle::msgdialog::open(TYPE_BUTTON_OK, "stays", 0x1000, ud) == 0,
          "open2 under PS3BASE_UI=wait -> CELL_OK");
    drain(ctx);
    CHECK(hle::msgdialog::is_open(), "PS3BASE_UI=wait leaves it open, as before the policy");
    CHECK(g_delivered.empty(), "and nothing was delivered");
    /* Close() still resolves it, so the old path is not lost. */
    CHECK(hle::msgdialog::close_dialog(0) == 0, "Close() under wait -> CELL_OK");
    CHECK(g_delivered.size() == 1 && g_delivered[0].button == 1,
          "Close() delivers the confirm button");

    /* --- the dialog type decides which button the policy may press ----- */
    unsetenv("PS3BASE_UI");
    /* A cancel-only dialog has no OK: the only press it takes is ESCAPE. */
    g_delivered.clear();
    CHECK(hle::msgdialog::open(TYPE_BUTTON_NONE, "only cancel", 0x1000, ud) == 0,
          "a cancel-only dialog opens");
    drain(ctx);
    CHECK(g_delivered.size() == 1 && g_delivered[0].button == 3,
          "the default policy presses ESCAPE (3) on a cancel-only dialog, never OK");

    /* With cancelling disabled there is no button at all: leave it open. */
    g_delivered.clear();
    CHECK(hle::msgdialog::open(TYPE_BUTTON_NONE | TYPE_DISABLE_CANCEL_ON, "no button", 0x1000,
                               ud) == 0,
          "a dialog with cancelling disabled opens");
    drain(ctx);
    CHECK(hle::msgdialog::is_open() && g_delivered.empty(),
          "and stays OPEN: pressing a button it does not accept would be invented");
    hle::msgdialog::abort();

    /* A progress bar is not waiting for a button: the title drives it. */
    g_delivered.clear();
    CHECK(hle::msgdialog::open(TYPE_BUTTON_OK | TYPE_PROGRESSBAR_SINGLE, "loading", 0x1000, ud) == 0,
          "a progress dialog opens");
    drain(ctx);
    CHECK(hle::msgdialog::is_open() && g_delivered.empty(),
          "a progress dialog is NOT auto-answered: the title closes it");
    CHECK(hle::msgdialog::progress_bar_value(0) == 0.0f,
          "and its bar is still usable");
    hle::msgdialog::abort();

    /* The answer is not early: before the deadline it is still open. */
    g_delivered.clear();
    CHECK(hle::msgdialog::open(TYPE_BUTTON_OK, "not yet", 0x1000, ud) == 0, "a dialog opens");
    g_ticks += 1;   /* one tick: far short of 33 ms */
    hle::msgdialog::tick();
    CHECK(hle::msgdialog::is_open(), "a tick before the deadline leaves it open");
    drain(ctx);
    CHECK(g_delivered.size() == 1, "and the deadline then answers it");

    /* The pad path still works: one press resolves it, no double callback. */
    g_delivered.clear();
    CHECK(hle::msgdialog::open(TYPE_BUTTON_OK, "press", 0x1000, ud) == 0, "a dialog opens");
    {
        uint16_t buttons[8] = {0};
        buttons[3] = 0x40;   /* Cross */
        hle::msgdialog::on_pad(buttons);
        buttons[3] = 0;
        hle::msgdialog::on_pad(buttons);
        g_ticks += 40 * 80000ull;
        hle::msgdialog::tick();
    }
    CHECK(g_delivered.size() == 1, "a pad press answers it once; the later tick does not repeat it");

    /* --- one dialog at a time ------------------------------------------ */
    unsetenv("PS3BASE_UI");
    setenv("PS3BASE_UI", "wait", 1);
    CHECK(hle::msgdialog::open(TYPE_BUTTON_OK, "a", 0, 0) == 0, "first dialog opens");
    CHECK(hle::msgdialog::open(TYPE_BUTTON_OK, "b", 0, 0) == 0x8002b105u,
          "a second open while one is up -> BUSY (0x8002b105)");
    hle::msgdialog::abort();

    std::printf("msgdialog_policy: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
