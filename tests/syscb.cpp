/* ps3base -- the cellSysutil EVENT QUEUE contract, driven through
 * cellSysutilCheckCallback itself.
 *
 * Three things this file exists to check, none of which any other test could:
 *   - ORDER: entries leave the queue in the order they were posted, and one
 *     CheckCallback call drains all of them (refs/rpcs3/rpcs3/Emu/Cell/Modules/
 *     cellSysutil.cpp:691);
 *   - the READ COUNTER is incremented BEFORE the callback runs (:697-702), so a
 *     title that terminates from inside one is still seen to have reacted;
 *   - an EMPTY queue is CELL_OK, never an error and never a callback (:716);
 *   - the queue is BOUNDED (SYSUTIL_QUEUE_MAX) and CLOSED once the title is
 *     gone, so the per-frame producer in runtime/src/main.cpp cannot grow it
 *     without limit or post into a runtime that is past the guest.
 *
 * The module is included and its services (msgdialog, osk, vfs, cbwatch) are
 * stubbed, so this is a host program: no game, no GPU, no network, no threads.
 */
#include "ppu/context.h"
#include "runtime/hle.h"
#include "runtime/memory.h"
#include "runtime/sysutil_events.h"
#include "runtime/vfs.h"

#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

/* --- stubs for the services the module calls ---------------------------- */
namespace hle {
namespace msgdialog {
namespace {
bool g_open = false;
uint32_t g_type = 0;
float g_bar[2] = {0, 0};
}  // namespace
int32_t open(uint32_t, const char*, uint32_t, uint32_t) { return 0; }
int32_t close_dialog(uint32_t) { return 0; }
/* CheckCallback calls msgdialog::tick() before draining; this test drives no
 * dialog, so it is a no-op -- and the stub is what keeps the linker honest
 * about the call existing. */
void tick() {}
int32_t abort() { return 0; }
bool is_open() { return g_open; }
uint32_t dialog_type() { return g_type; }
void progress_bar_inc(uint32_t index, uint32_t delta) { if (index < 2) g_bar[index] += static_cast<float>(delta); }
void progress_bar_reset(uint32_t index) { if (index < 2) g_bar[index] = 0; }
float progress_bar_value(uint32_t index) { return index < 2 ? g_bar[index] : 0.f; }
uint32_t opens_seen() { return 0; }
uint32_t resolves_seen() { return 0; }
uint32_t last_button_value() { return 0; }
const char* last_button_name() { return "NONE"; }
void on_pad(const uint16_t*) {}
namespace testhooks {
void set(bool open, uint32_t type) { g_open = open; g_type = type; }
float bar(uint32_t i) { return i < 2 ? g_bar[i] : 0.f; }
}
}

namespace osk {
bool is_open() { return false; }
void abort() {}
}
}

namespace cbwatch {
bool enabled() { return false; }
void note_import(const char*, const char*, uint64_t, uint32_t, bool) {}
void note_register(const char*, uint32_t, uint32_t) {}
void note_call(const char*, uint32_t, uint64_t) {}
void dump(const char*) {}
}

namespace vfs {
std::string host_path(const std::string&) { return {}; }
const Psf& patch_sfo() { static Psf s; return s; }
void remount(const std::string&, const std::string&) {}
const Psf& disc_sfo() {
    static Psf s;
    s.strings["TITLE_ID"] = "BLES00680";
    return s;
}
/* The real Psf::str only reads the parsed maps (runtime/src/vfs.cpp:140-150);
 * this test never loads a file, so the same lookup is enough. */
std::string Psf::str(const std::string& key) const {
    const auto it = strings.find(key);
    return it == strings.end() ? std::string() : it->second;
}
}

namespace hle {
/* No guest code runs here: the deliveries this test posts record themselves and
 * never reach call_guest. The definition is what the module's other handlers
 * need to link. */
void call_guest(ppu::Context&, uint32_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t) {}

/* hle::Reg normally registers into the import table (runtime/src/ppu_runtime.cpp
 * :81-83). This test calls the handler directly, so the constructor records the
 * key in a local map instead of pulling in the whole PPU runtime. */
std::map<std::string, Fn>& test_registry() {
    static std::map<std::string, Fn> m;
    return m;
}

Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
}  // namespace hle

/* Included AFTER the stubs above and OUTSIDE namespace hle: the module's own
 * "#include <atomic>" and friends must land in the global namespace, not inside
 * hle, or every name from the standard library resolves relative to it. */
#include "hle/cellSysutil.cpp"

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {

/* One call to the handler, with no arguments; r3 is what the title receives. */
int64_t check_callback(ppu::Context& ctx) {
    ctx = ppu::Context{};
    ctx.gpr[1] = 0x30000000;   /* a stack pointer, in case a delivery reads one */
    hle::hle_cellSysutil_cellSysutilCheckCallback(ctx, vm::g_base);
    return static_cast<int64_t>(ctx.gpr[3]);
}

/* The producer's rule, exactly as runtime/src/main.cpp states it: one pair per
 * flip, and only when the queue is empty. Returns the deepest the queue got. */
std::size_t run_producer(uint32_t ticks, bool drain_each_tick, uint64_t& delivered) {
    uint64_t last = 0;
    bool posted = false;
    uint64_t flips = 0;
    std::size_t deepest = 0;
    ppu::Context ctx;
    for (uint32_t tick = 0; tick < ticks; tick++) {
        flips++;                                   /* one flip per 16 ms tick */
        if (!(posted && flips == last)) {
            if (hle::sysutil_queue_depth() == 0) {
                last = flips;
                posted = true;
                hle::sysutil_post([&delivered](ppu::Context&) { delivered++; });
                hle::sysutil_post([&delivered](ppu::Context&) { delivered++; });
            }
        }
        if (hle::sysutil_queue_depth() > deepest) deepest = hle::sysutil_queue_depth();
        if (drain_each_tick && hle::sysutil_queue_depth() != 0) check_callback(ctx);
    }
    return deepest;
}

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;

    /* --- empty queue: CELL_OK, no callback, counter untouched ------------ */
    {
        const uint64_t before = hle::sysutil_read_counter();
        CHECK(hle::sysutil_queue_depth() == 0, "a fresh queue is empty");
        CHECK(check_callback(ctx) == 0, "an empty queue returns CELL_OK (cellSysutil.cpp:716)");
        CHECK(hle::sysutil_read_counter() == before, "and no callback ran, so the counter did not move");
    }

    /* --- FIFO order, and the counter BEFORE each callback ---------------- */
    {
        std::vector<int> order;
        std::vector<uint64_t> counter_at_entry;
        const uint64_t base = hle::sysutil_read_counter();
        for (int i = 1; i <= 3; i++) {
            hle::sysutil_post([&order, &counter_at_entry, i](ppu::Context&) {
                order.push_back(i);
                /* Read at the TOP of the callback: RPCS3 increments before the
                 * call (:697-702), so the first callback already sees base+1. */
                counter_at_entry.push_back(hle::sysutil_read_counter());
            });
        }
        CHECK(hle::sysutil_queue_depth() == 3, "three posts are three queued entries");
        CHECK(check_callback(ctx) == 0, "a non-empty drain still returns CELL_OK");
        CHECK(order.size() == 3 && order[0] == 1 && order[1] == 2 && order[2] == 3,
              "the queue is FIFO: 1, 2, 3 in the order they were posted");
        CHECK(hle::sysutil_queue_depth() == 0, "one CheckCallback drains the whole queue");
        CHECK(counter_at_entry.size() == 3 && counter_at_entry[0] == base + 1 &&
                  counter_at_entry[1] == base + 2 && counter_at_entry[2] == base + 3,
              "the read counter is already incremented when the callback runs");
        CHECK(hle::sysutil_read_counter() == base + 3, "and it counts deliveries, not posts");
    }

    /* --- the bound: the queue refuses entries past SYSUTIL_QUEUE_MAX ------ */
    {
        uint32_t delivered = 0;
        for (std::size_t i = 0; i < hle::SYSUTIL_QUEUE_MAX; i++)
            hle::sysutil_post([&delivered](ppu::Context&) { delivered++; });
        CHECK(hle::sysutil_queue_depth() == hle::SYSUTIL_QUEUE_MAX,
              "the queue holds exactly SYSUTIL_QUEUE_MAX entries");
        hle::sysutil_post([&delivered](ppu::Context&) { delivered++; });
        CHECK(hle::sysutil_queue_depth() == hle::SYSUTIL_QUEUE_MAX,
              "entry SYSUTIL_QUEUE_MAX+1 is refused, not queued: the queue cannot grow");
        const uint64_t before = hle::sysutil_read_counter();
        CHECK(check_callback(ctx) == 0, "draining a full queue returns CELL_OK");
        CHECK(hle::sysutil_read_counter() == before + hle::SYSUTIL_QUEUE_MAX,
              "and delivers exactly the SYSUTIL_QUEUE_MAX entries that were accepted");
        CHECK(delivered == hle::SYSUTIL_QUEUE_MAX, "the refused entry never ran");
    }

    /* --- the producer cannot outrun the consumer ------------------------- */
    {
        /* A title that never polls: the producer's drain gate holds it at one
         * pair. Without the gate this loop posts 2 entries per tick -- 120 a
         * second, 1200 in the ten seconds simulated here. */
        uint64_t delivered = 0;
        const std::size_t deepest = run_producer(600, /*drain_each_tick=*/false, delivered);
        CHECK(deepest == 2, "a title that never drains holds one pair, not 120 entries a second");
        CHECK(hle::sysutil_queue_depth() == 2, "and the pair is still there for when it does poll");

        /* The same producer with a title that polls every tick: still one pair
         * at a time, and every pair delivered. */
        ppu::Context drain_ctx;
        delivered = 0;
        const std::size_t deepest_polling = run_producer(600, /*drain_each_tick=*/true, delivered);
        CHECK(deepest_polling <= 2, "a polling title never sees more than one pair queued");
        CHECK(hle::sysutil_queue_depth() == 0, "and nothing is left over");
        CHECK(delivered > 0, "the polling title did receive events");
    }

    /* --- the stop: mid-drain, and after ---------------------------------- */
    {
        const uint64_t before = hle::sysutil_read_counter();
        std::vector<int> ran;
        hle::sysutil_post([&ran](ppu::Context&) {
            ran.push_back(1);
            /* A callback that ends the process closes the queue from inside the
             * drain -- the reference's case at :710-713, where the thread is
             * stopped by the callback and the rest of the queue is not run. */
            hle::sysutil_stop();
        });
        hle::sysutil_post([&ran](ppu::Context&) { ran.push_back(2); });
        hle::sysutil_post([&ran](ppu::Context&) { ran.push_back(3); });
        CHECK(hle::sysutil_queue_depth() == 3, "three entries queued before the stop");
        CHECK(check_callback(ctx) == 0, "a drain interrupted by the stop still returns CELL_OK");
        CHECK(ran.size() == 1 && ran[0] == 1, "the callbacks after the one that stopped are not run");
        CHECK(hle::sysutil_read_counter() == before + 1, "and only the one callback that ran is counted");
        CHECK(hle::sysutil_stopped(), "the queue reports itself closed");
        CHECK(hle::sysutil_queue_depth() == 0, "the undelivered entries are dropped, not held");

        /* From here on the queue is closed for the rest of the process. */
        hle::sysutil_post([&ran](ppu::Context&) { ran.push_back(4); });
        CHECK(hle::sysutil_queue_depth() == 0, "a post after the stop is refused");
        CHECK(check_callback(ctx) == 0, "draining a closed queue is CELL_OK, as an empty one is");
        CHECK(ran.size() == 1 && hle::sysutil_read_counter() == before + 1,
              "no callback ran and no counter moved after the stop");
        hle::sysutil_stop();   /* idempotent: the producer and the exit path both call it */
        CHECK(hle::sysutil_stopped(), "a second stop changes nothing");
    }

    std::printf("syscb: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
