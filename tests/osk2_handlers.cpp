/* ps3base -- cellOskDialogLoadAsync/UnloadAsync: the two return codes and the
 * two states, plus "nothing is written into the caller's structure on failure".
 *
 * The contract is the reference's, not a recollection:
 *
 *   refs/rpcs3/rpcs3/Emu/Cell/Modules/cellOskDialog.cpp
 *     :226-229  one validation group -> CELL_OSKDIALOG_ERROR_PARAM (0x8002b504):
 *               null dialogParam, null inputFieldInfo, null message, null
 *               init_text, limit_length > 512. It runs BEFORE the busy test, so
 *               a bad argument while a dialog is loaded is PARAM, not BUSY.
 *     :234-240  a dialog that exists and whose state is not Unloaded ->
 *               CELL_SYSUTIL_ERROR_BUSY (0x8002b105).
 *     :652-664  UnloadAsync -> getText: caller structure first (PARAM), then the
 *               dialog's existence (CELL_MSGDIALOG_ERROR_DIALOG_NOT_OPENED,
 *               0x8002b302). In both cases NO write reaches the caller.
 *     :733      only UnloadAsync sets the state back to Unloaded.
 *   refs/.../cellOskDialog.h:12-18  the four CellOskDialogError values.
 *
 * Two codes are pinned here because they were confused in this tree:
 *   0x8002b502 is CELL_OSKDIALOG_ERROR_GET_SIZE_ERROR. No function in the
 *   reference ever returns it -- it appears once, as a debug string (:30). A
 *   dialog that is already open is BUSY (0x8002b105), and a size the dialog
 *   cannot hold is PARAM (0x8002b504): "get size" is cellOskDialogGetSize, a
 *   different call this module does not implement.
 *
 * The module is included and called with a real ppu::Context and real guest
 * memory; the sysutil queue and the guest trampoline are local and record what
 * was called with what. No game, no GPU, no threads.
 *
 * Build (the module under test is a parameter on purpose, so the same test can
 * be pointed at the patched file and at the unpatched one):
 *   g++ -std=c++17 -O0 -I runtime/include -I runtime/src -I runtime/src/hle \
 *       -DOSK2_MODULE='"/path/to/cellOskDialog.cpp"' osk2_test.cpp \
 *       runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp \
 *       runtime/src/reservation.cpp runtime/src/codewatch.cpp \
 *       runtime/src/symbols.cpp runtime/src/backtrace_port.cpp \
 *       runtime/src/host.cpp runtime/src/log.cpp -ldl -lpthread -o osk2_test
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

#ifdef OSK2_MODULE
#include OSK2_MODULE
#else
#error "compile with -DOSK2_MODULE=\"<path to cellOskDialog.cpp>\""
#endif

namespace {
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
std::vector<std::function<void(ppu::Context&)>> g_queue;

struct GuestCall {
    uint32_t fn = 0;
    uint64_t a0 = 0, a1 = 0, a2 = 0, a3 = 0;
};
std::vector<GuestCall> g_calls;
}

/* The queue and the trampoline, as osk_event.cpp provides them: the callback
 * slot resolves at DRAIN time, and the three arguments are
 * (status, param, userdata). */
namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
uint32_t callback_function(int slot) { return slot == 0 ? 0x00100000u : 0u; }
uint32_t callback_arg(int) { return 0x42424242u; }
void sysutil_post(std::function<void(ppu::Context&)> fn) { g_queue.push_back(std::move(fn)); }
void call_guest(ppu::Context&, uint32_t opd, uint64_t a0, uint64_t a1, uint64_t a2,
                uint64_t a3, uint64_t) {
    g_calls.push_back({opd, a0, a1, a2, a3});
}
}

namespace cbwatch {
void note_register(const char*, uint32_t, uint32_t) {}
void note_call(const char*, uint32_t, uint64_t) {}
}

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {

/* The four codes under test, spelled out so a wrong constant cannot hide behind
 * a name that looks right. */
constexpr uint32_t OK = 0u;
constexpr uint32_t ERR_GET_SIZE_ERROR = 0x8002b502u;  /* CELL_OSKDIALOG_ERROR_GET_SIZE_ERROR */
constexpr uint32_t ERR_PARAM = 0x8002b504u;           /* CELL_OSKDIALOG_ERROR_PARAM */
constexpr uint32_t ERR_SYSUTIL_BUSY = 0x8002b105u;    /* CELL_SYSUTIL_ERROR_BUSY */
constexpr uint32_t ERR_NOT_OPENED = 0x8002b302u;      /* CELL_MSGDIALOG_ERROR_DIALOG_NOT_OPENED */

constexpr uint32_t INFO = 0x20000000u;      /* CellOskDialogInputFieldInfo */
constexpr uint32_t PROMPT = 0x20000200u;    /* message, UTF-16BE + NUL */
constexpr uint32_t INIT = 0x20000300u;      /* init_text, UTF-16BE + NUL */
constexpr uint32_t OUT = 0x20000400u;       /* CellOskDialogCallbackReturnParam */
constexpr uint32_t TEXT = 0x20000500u;      /* pResultString, UTF-16BE */

int64_t call(ppu::Context& ctx, void (*fn)(ppu::Context&, uint8_t*),
             uint64_t a0 = 0, uint64_t a1 = 0, uint64_t a2 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}
uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }

int64_t load(ppu::Context& ctx, uint32_t dialog_param = 0x20000100u, uint32_t info = INFO) {
    return call(ctx, hle::hle_cellSysutil_cellOskDialogLoadAsync, 0, dialog_param, info);
}
int64_t unload(ppu::Context& ctx, uint32_t out = OUT) {
    return call(ctx, hle::hle_cellSysutil_cellOskDialogUnloadAsync, out);
}

void drain(ppu::Context& ctx) {
    for (auto& fn : g_queue) fn(ctx);
    g_queue.clear();
}
void reset_queue() {
    g_queue.clear();
    g_calls.clear();
}

/* UTF-16BE, NUL terminated, in guest memory. */
void put_utf16(uint32_t ea, const char* ascii) {
    uint8_t* p = reinterpret_cast<uint8_t*>(vm::ptr(ea));
    size_t i = 0;
    for (; ascii[i]; i++) {
        p[i * 2] = 0;
        p[i * 2 + 1] = static_cast<uint8_t>(ascii[i]);
    }
    p[i * 2] = 0;
    p[i * 2 + 1] = 0;
}

void put_info(uint32_t message_ea, uint32_t init_ea, uint32_t limit) {
    vm::write32(INFO + 0, message_ea);
    vm::write32(INFO + 4, init_ea);
    vm::write32(INFO + 8, limit);
}

/* The caller's output structure, prefilled with a byte no handler could produce
 * by accident, so "was it written?" is a byte test and not a guess.
 * Only `result` (offset 0) and the string buffer are candidates for a write:
 * numCharsResultString and pResultString are INPUTS, and a poison in them would
 * send the handler's copy to an address nobody mapped. */
void poison_out(uint8_t v) {
    uint8_t* t = reinterpret_cast<uint8_t*>(vm::ptr(TEXT));
    std::memset(t, v, 64);
    vm::write32(OUT + 0, 0xEEEEEEEEu);
    vm::write32(OUT + 4, 16);
    vm::write32(OUT + 8, TEXT);
}
bool out_untouched(uint8_t v) {
    if (vm::read32(OUT + 0) != 0xEEEEEEEEu) return false;
    if (vm::read32(OUT + 4) != 16u) return false;
    if (vm::read32(OUT + 8) != TEXT) return false;
    const uint8_t* t = reinterpret_cast<const uint8_t*>(vm::ptr(TEXT));
    for (int i = 0; i < 64; i++) if (t[i] != v) return false;
    return true;
}
bool state_loaded() {
    std::lock_guard lk(hle::state().m);
    return hle::state().open;
}
std::string state_text() {
    std::lock_guard lk(hle::state().m);
    return hle::state().text;
}
/* Put the module back to "no dialog" without going through the handler, so one
 * failing case cannot cascade. */
void force_unloaded() {
    std::lock_guard lk(hle::state().m);
    hle::state().open = false;
    hle::state().aborted = false;
    hle::state().text.clear();
}

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    CHECK(vm::map(0x20000000u, 0x1000), "guest memory for the OSK structures and strings");
    put_utf16(PROMPT, "name");
    put_utf16(INIT, "abc");
    put_info(PROMPT, INIT, 16);

    /* ---- 1. no dialog, a valid call: CELL_OK, one LOADED event --------- */
    {
        force_unloaded();
        reset_queue();
        const uint32_t rc = low32(load(ctx));
        CHECK(rc == OK, "LoadAsync with no dialog loaded -> CELL_OK");
        CHECK(rc != ERR_GET_SIZE_ERROR, "CELL_OK is not 0x8002b502");
        CHECK(state_loaded(), "the dialog is loaded after LoadAsync");
        CHECK(state_text() == "abc", "the dialog holds the caller's init_text");
        CHECK(g_queue.size() == 1, "LoadAsync raised exactly one event");
        drain(ctx);
        CHECK(g_calls.size() == 1 && g_calls[0].a0 == 0x0502u,
              "the event is CELL_SYSUTIL_OSKDIALOG_LOADED (0x0502)");
        reset_queue();
    }

    /* ---- 2. second LoadAsync while loaded: BUSY, and 0x8002b502 is gone - */
    {
        const uint32_t rc = low32(load(ctx));
        CHECK(rc == ERR_SYSUTIL_BUSY, "a second LoadAsync -> CELL_SYSUTIL_ERROR_BUSY (0x8002b105)");
        CHECK(rc != ERR_GET_SIZE_ERROR,
              "and NOT 0x8002b502 (CELL_OSKDIALOG_ERROR_GET_SIZE_ERROR)");
        /* Non-writing on failure: the retry must not touch the dialog that is up. */
        CHECK(g_queue.empty(), "the refused LoadAsync posted no event");
        CHECK(state_loaded(), "the dialog that was up is still loaded");
        CHECK(state_text() == "abc", "and still holds ITS text, not the retry's");
    }

    /* ---- 3. bad size while loaded: PARAM, because validation is first --- */
    {
        put_info(PROMPT, INIT, 513);   /* > CELL_OSKDIALOG_STRING_SIZE (512) */
        const uint32_t rc = low32(load(ctx));
        CHECK(rc == ERR_PARAM, "limit_length 513 while a dialog is loaded -> PARAM (0x8002b504)");
        CHECK(rc != ERR_SYSUTIL_BUSY,
              "PARAM wins over BUSY: the reference validates at :226 before :237");
        CHECK(rc != ERR_GET_SIZE_ERROR, "an oversize limit is PARAM, not 0x8002b502");
        CHECK(g_queue.empty(), "the refused call posted no event");
        CHECK(state_text() == "abc", "the loaded dialog's text is untouched");
        put_info(PROMPT, INIT, 16);
    }

    /* ---- 4. the limit boundary: 512 is accepted, only 513 is PARAM ------ */
    {
        force_unloaded();
        reset_queue();
        put_info(PROMPT, INIT, 512);
        CHECK(low32(load(ctx)) == OK, "limit_length == CELL_OSKDIALOG_STRING_SIZE (512) is accepted");
        CHECK(low32(load(ctx)) == ERR_SYSUTIL_BUSY, "and it really loaded the dialog (second call is BUSY)");
        force_unloaded();
        reset_queue();
        put_info(PROMPT, INIT, 16);
    }

    /* ---- 5. a null message or a null init_text is PARAM, not a dialog --- */
    {
        put_info(0, INIT, 16);
        const uint32_t a = low32(load(ctx));
        CHECK(a == ERR_PARAM, "a null message -> PARAM (:226)");
        CHECK(a != ERR_GET_SIZE_ERROR && a != ERR_SYSUTIL_BUSY, "and it is neither 0x8002b502 nor BUSY");
        CHECK(!state_loaded(), "a refused LoadAsync does not load a dialog");

        put_info(PROMPT, 0, 16);
        const uint32_t b = low32(load(ctx));
        CHECK(b == ERR_PARAM, "a null init_text -> PARAM (:226)");
        CHECK(!state_loaded(), "still no dialog loaded");

        put_info(PROMPT, INIT, 16);
        const uint32_t c = low32(call(ctx, hle::hle_cellSysutil_cellOskDialogLoadAsync, 0, 0, INFO));
        CHECK(c == ERR_PARAM, "a null dialogParam -> PARAM");
        const uint32_t d = low32(call(ctx, hle::hle_cellSysutil_cellOskDialogLoadAsync, 0, 0x20000100u, 0));
        CHECK(d == ERR_PARAM, "a null inputFieldInfo -> PARAM");
        CHECK(g_queue.empty(), "none of the four refusals posted an event");
    }

    /* ---- 6. a good call now still succeeds (nothing was left half-done) - */
    {
        reset_queue();
        CHECK(low32(load(ctx)) == OK, "a valid LoadAsync after four refusals -> CELL_OK");
        CHECK(state_text() == "abc", "with the caller's text");
        reset_queue();
    }

    /* ---- 7. UnloadAsync while loaded: writes result, count and text ----- */
    {
        poison_out(0xEE);
        const uint32_t rc = low32(unload(ctx));
        CHECK(rc == OK, "UnloadAsync with a loaded dialog -> CELL_OK");
        CHECK(vm::read32(OUT + 0) == 0u, "result is CELL_OSKDIALOG_INPUT_FIELD_RESULT_OK (0)");
        CHECK(vm::read32(OUT + 4) == 3u, "numCharsResultString is 3");
        const uint8_t* t = reinterpret_cast<const uint8_t*>(vm::ptr(TEXT));
        CHECK(t[0] == 0 && t[1] == 'a' && t[2] == 0 && t[3] == 'b' &&
              t[4] == 0 && t[5] == 'c' && t[6] == 0 && t[7] == 0,
              "pResultString is \"abc\" in UTF-16BE, NUL terminated");
        CHECK(!state_loaded(), "UnloadAsync is what unloads the dialog (:733)");
    }

    /* ---- 8. the same call with no dialog: NOT_OPENED, nothing written --- */
    {
        poison_out(0xEE);
        const uint32_t rc = low32(unload(ctx));
        CHECK(rc == ERR_NOT_OPENED,
              "UnloadAsync with no dialog -> CELL_MSGDIALOG_ERROR_DIALOG_NOT_OPENED (0x8002b302)");
        CHECK(rc != OK, "and not a fake CELL_OK with an empty confirmation");
        CHECK(rc != ERR_GET_SIZE_ERROR, "and not 0x8002b502 either");
        CHECK(out_untouched(0xEE),
              "not one byte of CellOskDialogCallbackReturnParam or of pResultString was written");
    }

    /* ---- 9. bad size with no dialog: PARAM, and still no dialog -------- */
    {
        force_unloaded();
        reset_queue();
        put_info(PROMPT, INIT, 513);
        const uint32_t rc = low32(load(ctx));
        CHECK(rc == ERR_PARAM, "an oversize limit with no dialog -> PARAM (0x8002b504)");
        CHECK(rc != ERR_GET_SIZE_ERROR, "0x8002b502 is never the answer");
        CHECK(!state_loaded(), "it did not open a dialog");
        CHECK(g_queue.empty(), "and posted no event");
        CHECK(low32(unload(ctx)) == ERR_NOT_OPENED, "UnloadAsync confirms nothing was loaded");
        put_info(PROMPT, INIT, 16);
    }

    /* ---- 10. abort keeps the dialog loaded until UnloadAsync ------------ */
    {
        reset_queue();
        CHECK(low32(load(ctx)) == OK, "LoadAsync before the abort case -> CELL_OK");
        reset_queue();
        hle::osk::abort();
        CHECK(hle::osk::is_open(), "after abort the dialog is still LOADED (Abort is not Unload)");
        CHECK(g_queue.size() == 1, "abort raised CELL_SYSUTIL_OSKDIALOG_FINISHED");
        drain(ctx);
        CHECK(g_calls.size() == 1 && g_calls[0].a0 == 0x0503u, "the event is 0x0503");
        reset_queue();

        const uint32_t rc = low32(load(ctx));
        CHECK(rc == ERR_SYSUTIL_BUSY,
              "LoadAsync between Abort and UnloadAsync -> BUSY (:237, state is Closed, not Unloaded)");
        CHECK(g_queue.empty(), "and it posted no event");

        poison_out(0xEE);
        const uint32_t u = low32(unload(ctx));
        CHECK(u == OK, "UnloadAsync after the abort -> CELL_OK");
        CHECK(vm::read32(OUT + 0) == 2u,
              "result is CELL_OSKDIALOG_INPUT_FIELD_RESULT_ABORT (2)");
        CHECK(!state_loaded(), "and the dialog is unloaded");
    }

    /* ---- 11. after a full unload a new dialog opens --------------------- */
    {
        reset_queue();
        const uint32_t rc = low32(load(ctx));
        CHECK(rc == OK, "LoadAsync after UnloadAsync -> CELL_OK, not BUSY");
        CHECK(state_loaded(), "loaded again");
        poison_out(0xEE);
        CHECK(low32(unload(ctx)) == OK, "and it unloads");
    }

    std::printf("osk2_test: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
