/* ps3base -- the cellSysutil callback contract, as cellOskDialog actually
 * raises it.
 *
 * The property: a system event delivered to the title is
 *   func(u64 status, u64 param, void* userdata)
 * with the event/status FIRST, an unused param SECOND and the pointer the
 * title registered THIRD. The old post_event called
 *   call_guest(c, fn, code, arg)
 * which put the title's own pointer in `param` and left `userdata` NULL -- a
 * title that reads its context back from the third argument dereferenced null.
 * Seam S1 of docs/conformite/audit/sysutil.md is exactly this line.
 *
 * Second property, same as cellNetCtl: the callback slot is resolved when the
 * sysutil queue is DRAINED, not when the event is posted, so a title that
 * registers its callback after LoadAsync still receives the events.
 *
 * No game, no GPU, no threads: the module is included and called with a real
 * ppu::Context and real guest memory; the queue and the guest trampoline are
 * local, and they record what was called with what.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../runtime/src/hle/cellOskDialog.cpp"

namespace {
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
bool g_registered = true;
std::vector<std::function<void(ppu::Context&)>> g_queue;

struct GuestCall {
    uint32_t fn = 0;
    uint64_t a0 = 0, a1 = 0, a2 = 0, a3 = 0;
};
std::vector<GuestCall> g_calls;
}

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
uint32_t callback_function(int slot) {
    return (g_registered && slot == 0) ? 0x00100000u : 0u;
}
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

int64_t call(ppu::Context& ctx, void (*fn)(ppu::Context&, uint8_t*),
             uint64_t a0 = 0, uint64_t a1 = 0, uint64_t a2 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}

uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }

void drain(ppu::Context& ctx) {
    for (auto& fn : g_queue) fn(ctx);
    g_queue.clear();
}

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    const uint32_t info = 0x20000000u;
    CHECK(vm::map(info, 0x1000), "guest memory for CellOskDialogInputFieldInfo");
    /* message and init_text are MANDATORY (refs/.../cellOskDialog.cpp:226): a
     * null one is CELL_OSKDIALOG_ERROR_PARAM, not an empty string. The previous
     * fixture passed 0 for both and asserted CELL_OK, which the console would
     * refuse. */
    const uint32_t prompt_ea = 0x20000200u;
    const uint32_t init_ea = 0x20000300u;
    {
        const uint16_t prompt[] = {'n', 'a', 'm', 'e', 0};
        const uint16_t initial[] = {'a', 'b', 'c', 0};
        uint8_t* p = reinterpret_cast<uint8_t*>(vm::ptr(prompt_ea));
        uint8_t* q = reinterpret_cast<uint8_t*>(vm::ptr(init_ea));
        for (size_t i = 0; i < sizeof prompt / sizeof prompt[0]; i++) {
            p[i * 2] = static_cast<uint8_t>(prompt[i] >> 8);
            p[i * 2 + 1] = static_cast<uint8_t>(prompt[i] & 0xFF);
        }
        for (size_t i = 0; i < sizeof initial / sizeof initial[0]; i++) {
            q[i * 2] = static_cast<uint8_t>(initial[i] >> 8);
            q[i * 2 + 1] = static_cast<uint8_t>(initial[i] & 0xFF);
        }
    }
    vm::write32(info + 0, prompt_ea);  /* message */
    vm::write32(info + 4, init_ea);    /* initial text */
    vm::write32(info + 8, 16);         /* limit_length */

    /* ---- 1. LoadAsync raises LOADED, and its three arguments are right --- */
    {
        g_calls.clear();
        CHECK(low32(call(ctx, hle::hle_cellSysutil_cellOskDialogLoadAsync, 0, 0x20000100u, info)) == 0,
              "LoadAsync -> CELL_OK");
        CHECK(g_queue.size() == 1, "LoadAsync raised exactly one event (no scripted answer)");
        drain(ctx);
        CHECK(g_calls.size() == 1, "the queued event reached the callback once");
        if (g_calls.size() == 1) {
            const GuestCall& c = g_calls[0];
            CHECK(c.fn == 0x00100000u, "the callback delivered is the one the slot resolves to");
            CHECK(c.a0 == hle::EVENT_OSK_LOADED, "argument 0 is the event (CELL_SYSUTIL_OSKDIALOG_LOADED, 0x0502)");
            CHECK(c.a1 == 0, "argument 1 (param) is zero, not the title's pointer");
            CHECK(c.a2 == 0x42424242u, "argument 2 is the title's userdata");
        }
        /* Leave the dialog closed for the next case. Abort lives in
         * cellSysutil.cpp, not here, so the state is closed directly. */
        g_queue.clear();
        g_calls.clear();
        { std::lock_guard lk(hle::state().m); hle::state().open = false; }
    }

    /* ---- 2. a callback registered AFTER the call still receives it ------ */
    {
        g_registered = false;
        g_calls.clear();
        CHECK(low32(call(ctx, hle::hle_cellSysutil_cellOskDialogLoadAsync, 0, 0x20000100u, info)) == 0,
              "LoadAsync with no callback registered yet -> CELL_OK");
        CHECK(g_calls.empty(), "nothing is delivered at post time");
        g_registered = true;
        drain(ctx);
        CHECK(g_calls.size() == 1,
              "an event posted before registration is still delivered when the queue drains");
        if (!g_calls.empty()) {
            CHECK(g_calls[0].a2 == 0x42424242u,
                  "the late delivery still carries the registered userdata in slot 3");
        }
        g_queue.clear();
        { std::lock_guard lk(hle::state().m); hle::state().open = false; }
    }

    /* ---- 3. the registration name is what the dispatcher looks up ------- */
    {
        const auto& reg = test_registry();
        CHECK(reg.count("cellSysutil::cellOskDialogLoadAsync") == 1,
              "LoadAsync is registered under cellSysutil, the module the import names");
        CHECK(reg.count("cellSysutil::cellOskDialogUnloadAsync") == 1,
              "UnloadAsync is registered under cellSysutil");
    }

    std::printf("osk_event: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
