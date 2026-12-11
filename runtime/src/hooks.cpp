#include "ppu/ops.h"
#include "runtime/codewatch.h"
#include "runtime/host.h"
#include "runtime/force.h"
#include "runtime/thread.h"
#include "runtime/hle.h"
#include "runtime/critpath.h"
#include "runtime/hooks.h"
#include "runtime/game_profile.h"
#include "runtime/log.h"
#include <map>
#include <mutex>
#include <tuple>
#include "runtime/memory.h"
#include "runtime/jobsys.h"
#include "jobsys/jobs_graph.h"
#include "runtime/image.h"
#include "runtime/kernel.h"
#include "runtime/reservation.h"
#include "runtime/trace.h"
#include "jobsys/edge_consumer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif
#include <filesystem>

namespace spu {
void status_dump();
std::string brief();
}

namespace lv2 {
void rsx_status();
}

namespace guest {
void status_dump();
}

namespace hooks {

namespace {

/* Set an image's flag byte for an address. The one place that writes the flags,
 * so a bad address is reported once, loudly, instead of silently indexing past
 * an array. Returns false when the address belongs to no image. */
static bool set_hook_flag(uint32_t addr) {
    uint8_t* f = ppu::hook_flag_for(addr);
    if (!f) {
        LOG_WARN("hook", "no image owns 0x%08x: hook flag NOT set (this is a lift/layout bug, not a game bug)", addr);
        return false;
    }
    /* The flag alone is not enough. hook_flag_for() returns a valid byte for
     * ANY address inside an image text segment, but the lifted code only ever
     * TESTS the flag at a function entry -- one "if (hook_flags[i][addr >> 2])"
     * per function, 20082 of them. A hook placed mid-function therefore sets a
     * byte nobody reads and silently never fires.
     *
     * All four game patches were in exactly that state: 0x39ea58, 0x41c480,
     * 0x2d0258 and 0x397540 are each inside a function (at +0x2c, +0x618,
     * +0x70, +0x168), so none of them could ever run. Nothing warned, because
     * the flag was set successfully. Refuse the address and say so instead. */
    /* A site the lifter gave an inline hook is reachable even though it is not a
     * function entry: the emitter placed a flag test before that instruction.
     * Accept it. Without this the guard refuses the very sites the inline-hook
     * feature exists to enable. */
    bool inline_site = false;
    if (&image::inline_hook_site_count) {
        for (uint32_t i = 0; i < image::inline_hook_site_count; i++) {
            if (image::inline_hook_sites[i] == addr) { inline_site = true; break; }
        }
    }
    if (!inline_site && !lv2::has_code_at(addr)) {
        /* The codegen emits its hook check once per function, at f.entry, and
         * nowhere else (recomp/ppu/codegen.py). A caller that wants a
         * mid-function hook therefore has no mechanism for it: the flag is set
         * successfully, but no generated code ever tests that index. Say so,
         * because the flag going in silently is what hid this for four patches
         * and all 23 add_guard sites. */
        LOG_WARN("hook", "0x%08x is not a function entry: hook flag NOT set, this hook could never fire", addr);
        return false;
    }
    *f = 1;
    return true;
}

struct Dump {
    int reg;
    uint32_t len;
    uint32_t ptr = 0;
    int derefs = 1;
};

struct Hook {
    uint32_t addr = 0;
    bool ring = false;
    bool panic = false;
    uint8_t cp = 0;
    bool quiet = false;
    bool (*guard)(ppu::Context&) = nullptr;
    std::vector<Dump> dumps;
    std::atomic<uint64_t> calls{0};
    std::atomic<uint32_t> logged{0};
};

std::unordered_map<uint32_t, Hook*> g_hooks;
std::unordered_map<uint32_t, std::string> g_names;
uint32_t g_max = 40;
double g_at = 0.0;
bool g_count_only = false;
thread_local int t_depth = 0;

struct RingEntry {
    double t;
    uint32_t addr;
    uint32_t lr;
    uint32_t tid;
    uint32_t dump_ea;
    uint64_t r[6];
    uint32_t data[16];
};

constexpr uint32_t RING_SIZE = 8192;
RingEntry g_ring[RING_SIZE];
std::atomic<uint64_t> g_ring_pos{0};
std::atomic<int> g_panics{0};
std::mutex g_capture_lock;

uint32_t dump_target(const Dump& d, const ppu::Context& ctx) {
    if (d.reg >= 0) return static_cast<uint32_t>(ctx.gpr[d.reg]);
    uint32_t ea = d.ptr;
    for (int k = 0; k < d.derefs && ea; k++) ea = vm::is_mapped(ea) ? vm::read32(ea) : 0;
    return ea;
}

void record(const Hook* h, const ppu::Context& ctx) {
    uint64_t i = g_ring_pos.fetch_add(1, std::memory_order_relaxed);
    RingEntry& e = g_ring[i % RING_SIZE];
    e.t = logging::uptime();
    e.addr = h->addr;
    e.lr = static_cast<uint32_t>(ctx.lr);
    e.tid = host::tid();
    for (int r = 0; r < 6; r++) e.r[r] = ctx.gpr[3 + r];
    e.dump_ea = 0;
    if (!h->dumps.empty()) {
        uint32_t ea = dump_target(h->dumps[0], ctx);
        if (ea && vm::range_mapped(ea, 64)) {
            e.dump_ea = ea;
            for (int k = 0; k < 16; k++) e.data[k] = vm::read32(ea + k * 4);
        }
    }
}

std::string guest_string(uint32_t ea) {
    std::string out;
    while (ea && out.size() < 200 && vm::is_mapped(ea)) {
        char ch = static_cast<char>(vm::g_base[ea++]);
        if (!ch) break;
        out += ch;
    }
    return out;
}

void guest_backtrace(const ppu::Context& ctx) {
    std::string bt;
    char b[32];
    std::snprintf(b, sizeof b, " lr %08x", static_cast<uint32_t>(ctx.lr));
    bt += b;
    uint32_t sp = static_cast<uint32_t>(ctx.gpr[1]);
    for (int i = 0; i < 32 && sp && vm::range_mapped(sp, 24); i++) {
        uint32_t next = static_cast<uint32_t>(vm::read64(sp));
        if (!next || next <= sp || !vm::range_mapped(next, 24)) break;
        uint32_t lr = static_cast<uint32_t>(vm::read64(next + 16));
        std::snprintf(b, sizeof b, " %08x", lr);
        bt += b;
        sp = next;
    }
    LOG_INFO("blackbox", "guest backtrace:%s", bt.c_str());
}

std::string thread_name() {
    return host::thread_name();
}

std::string hex_dump(uint32_t ea, uint32_t len) {
    std::string s;
    char b[12];
    for (uint32_t i = 0; i < len; i += 4) {
        if (!vm::is_mapped(ea + i)) {
            s += " ??";
            break;
        }
        std::snprintf(b, sizeof b, " %08x", vm::read32(ea + i));
        s += b;
    }
    return s;
}

void load_names(const char* path) {
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream ss(line);
        std::string a, n;
        if (!(ss >> a >> n) || a.empty() || a[0] == '#') continue;
        g_names[static_cast<uint32_t>(std::strtoul(a.c_str(), nullptr, 16))] = n;
    }
}

bool benign_game_error(const std::string& msg) { return msg.rfind("BATCHJOB: AddJob: waiting for room", 0) == 0; }


/* Generic lifted-call tracer for ONE thread: every entry and exit with depth,
 * r3 in, r3 out and duration. PS3BASE_CALL_TRACE=<thread name>. The tree is
 * what shows which branch a worker actually took, and what made it leave. */
namespace calltrace {
struct Frame {
    uint32_t addr;
    uint64_t r3_in;
    uint64_t t0;
};
thread_local std::vector<Frame> t_stack;

bool enabled_for_current() {
    static const std::string want = std::getenv("PS3BASE_CALL_TRACE")
                                        ? std::getenv("PS3BASE_CALL_TRACE")
                                        : std::string();
    if (want.empty()) return false;
    guest::Thread* t = guest::current();
    return t && t->name == want;
}

void enter(uint32_t addr, uint64_t r3) {
    const int depth = static_cast<int>(t_stack.size());
    static std::atomic<uint64_t> n{0};
    const uint64_t k = n.fetch_add(1) + 1;
    if (k <= 20000)
        LOG_INFO("calltree", "%*s-> f_%08x #%llu r3=0x%llx", depth * 2, "", addr,
                 static_cast<unsigned long long>(k), static_cast<unsigned long long>(r3));
    t_stack.push_back({addr, r3, ppu::timebase()});
}

void peek(uint32_t addr, ppu::Context& ctx) {
    if (addr != 0x188428u) return;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    if (!vm::range_mapped(obj + 28, 1)) return;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1);
    {
        /* Decode the two head-of-loop exit tests exactly.
         * L1084: bc_cond(12,2) with cr0.eq = (byte==0) -> exits when byte==0
         * L1088: bc_cond(4,2)  -> exits when byte!=0                             */
        const unsigned b28 = vm::ptr(obj)[28];
        const unsigned g = vm::range_mapped(0xc82601, 1) ? vm::ptr(0xc82601)[0] : 0xff;
        static std::atomic<int> m{0};
        if (m.fetch_add(1) < 40)
            LOG_INFO("loopdec", "#%d obj=0x%x b28=%u -> L1084 %s ; global=%u -> L1088 %s",
                     m.load(), obj, b28, b28 == 0 ? "EXIT" : "continue",
                     g, g != 0 ? "EXIT" : "continue");
    }
    if (k == 0 && vm::range_mapped(obj, 0x200))
        LOG_INFO("looppeek", "TRAPADDR obj=0x%x quit_ea=0x%x", obj, obj + 28);
    if (k < 60)
        LOG_INFO("looppeek", "#%d obj=0x%x bytes24..31=%02x%02x%02x%02x%02x%02x%02x%02x "
                 "b28=%u b29=%u global=0x%x",
                 k, obj,
                 vm::ptr(obj)[24], vm::ptr(obj)[25], vm::ptr(obj)[26], vm::ptr(obj)[27],
                 vm::ptr(obj)[28], vm::ptr(obj)[29], vm::ptr(obj)[30], vm::ptr(obj)[31],
                 static_cast<unsigned>(vm::ptr(obj)[28]),
                 static_cast<unsigned>(vm::ptr(obj)[29]),
                 vm::range_mapped(0xc82601, 1) ? static_cast<unsigned>(vm::ptr(0xc82601)[0]) : 0xff);
}

void leave(ppu::Context& ctx) {
    if (t_stack.empty()) return;
    Frame f = t_stack.back();
    t_stack.pop_back();
    const int depth = static_cast<int>(t_stack.size());
    const uint64_t us = (ppu::timebase() - f.t0) / 79.8;
    LOG_INFO("calltree", "%*s<- f_%08x r3_out=0x%llx %llu us", depth * 2, "", f.addr,
             static_cast<unsigned long long>(ctx.gpr[3]),
             static_cast<unsigned long long>(us));
}
}  // namespace calltrace

void impl_body(Hook* h, ppu::Context& ctx, uint8_t* base, uint32_t addr, ppu::BodyFn fn);

void impl(ppu::Context& ctx, uint8_t* base, uint32_t addr, ppu::BodyFn fn) {
    if (calltrace::enabled_for_current()) {
        calltrace::enter(addr, ctx.gpr[3]);
        calltrace::peek(addr, ctx);
        fn(ctx, base);
        calltrace::leave(ctx);
        return;
    }
    auto found = g_hooks.find(addr);
    Hook* h = found != g_hooks.end() ? found->second : nullptr;
    if (!h) {
        fn(ctx, base);
        return;
    }
    if (h->cp) {
        critpath::Call c;
        critpath::enter(h->cp, ctx, c);
        impl_body(h, ctx, base, addr, fn);
        critpath::leave(h->cp, ctx, c);
        return;
    }
    impl_body(h, ctx, base, addr, fn);
}

/* Inline hook: the generated code tests the flag before one instruction and calls
 * here. There is no body function to run -- the instruction itself still runs
 * afterwards -- so this only gives the guard a chance to observe or adjust the
 * context. Returns true when a guard ran. */
bool impl_inline(ppu::Context& ctx, uint8_t* base, uint32_t addr) {
    auto found = g_hooks.find(addr);
    if (found == g_hooks.end()) return false;
    Hook* h = found->second;
    if (!h) return false;
    h->calls.fetch_add(1, std::memory_order_relaxed);
    if (h->guard) h->guard(ctx);
    return true;
}

void impl_body(Hook* h, ppu::Context& ctx, uint8_t* base, uint32_t addr, ppu::BodyFn fn) {
    h->calls.fetch_add(1, std::memory_order_relaxed);
    if (h->guard && h->guard(ctx)) return;
    if (h->quiet) {
        fn(ctx, base);
        return;
    }
    if (h->panic) {
        record(h, ctx);
        std::string msg = guest_string(static_cast<uint32_t>(ctx.gpr[3]));
        LOG_WARN("blackbox", "game error call %s lr %08x: '%s' r4=%llx r5=%llx r6=%llx", name_of(addr).c_str(), static_cast<uint32_t>(ctx.lr), msg.c_str(), static_cast<unsigned long long>(ctx.gpr[4]),
                 static_cast<unsigned long long>(ctx.gpr[5]), static_cast<unsigned long long>(ctx.gpr[6]));
        guest_backtrace(ctx);
        if (!benign_game_error(msg) && g_panics.fetch_add(1) < 2) capture("game error");
        fn(ctx, base);
        return;
    }
    if (h->ring) {
        record(h, ctx);
        fn(ctx, base);
        return;
    }
    bool log = !g_count_only && logging::uptime() >= g_at && h->logged.load(std::memory_order_relaxed) < g_max;
    if (!log) {
        fn(ctx, base);
        return;
    }
    uint32_t n = h->logged.fetch_add(1, std::memory_order_relaxed);
    const std::string& name = name_of(addr);
    std::string args;
    char b[64];
    for (int r = 3; r <= 8; r++) {
        std::snprintf(b, sizeof b, " r%d=%llx", r, static_cast<unsigned long long>(ctx.gpr[r]));
        args += b;
    }
    std::snprintf(b, sizeof b, " f1=%g f2=%g", ctx.fpr[1], ctx.fpr[2]);
    args += b;
    LOG_INFO("hook", "%*s-> %s #%u lr %08x [%s]%s", t_depth * 2, "", name.c_str(), n, static_cast<uint32_t>(ctx.lr), thread_name().c_str(), args.c_str());
    for (const Dump& d : h->dumps) {
        if (d.reg < 0) {
            uint32_t ea = d.ptr;
            for (int k = 0; k < d.derefs && ea; k++) ea = vm::is_mapped(ea) ? vm::read32(ea) : 0;
            LOG_INFO("hook", "%*s   *%08x@%08x:%s", t_depth * 2, "", d.ptr, ea, ea && vm::range_mapped(ea, d.len) ? hex_dump(ea, d.len).c_str() : " unmapped");
            continue;
        }
        uint32_t ea = static_cast<uint32_t>(ctx.gpr[d.reg]);
        LOG_INFO("hook", "%*s   r%d@%08x:%s", t_depth * 2, "", d.reg, ea, hex_dump(ea, d.len).c_str());
    }
    uint64_t r1 = ctx.gpr[1];
    t_depth++;
    fn(ctx, base);
    t_depth--;
    LOG_INFO("hook", "%*s<- %s #%u r3=%llx f1=%g%s", t_depth * 2, "", name.c_str(), n, static_cast<unsigned long long>(ctx.gpr[3]), ctx.fpr[1], ctx.gpr[1] != r1 ? " (stack mismatch)" : "");
}



std::string batch_state(uint32_t obj) {
    std::string s;
    char b[160];
    /* Six words are read from obj+0xcc to obj+0xdc before anything checks that obj
     * is a guest address at all, and the spurs block below is read straight out of
     * vm::g_base, which bypasses every accessor and every guard. A diagnostic that
     * faults costs more than the sample is worth. */
    if (!obj || !vm::range_mapped(obj, 0xe0)) {
        return "batch_state: object not mapped";
    }
    std::snprintf(b, sizeof b, "added %u done %u cur %u lists %u mode %u per %u", vm::read32(obj + 0xcc), vm::read32(obj + 0xd0), vm::read32(obj + 0xd4), vm::read32(obj + 0xd8), vm::read32(obj + 0xdc), vm::read32(obj + 0xc8));
    s += b;
    uint32_t hdr = vm::read32(obj);
    if (hdr && vm::range_mapped(hdr, 0x80)) {
        for (uint32_t i = 0; i < 4; i++) {
            uint32_t st = hdr + 0x40 + i * 0x10;
            std::snprintf(b, sizeof b, " | L%u n%u st", i, vm::read32(obj + 0x2c + i * 0x14));
            s += b;
            for (uint32_t k = 0; k < 8; k++) {
                std::snprintf(b, sizeof b, " %04x", vm::read16(st + k * 2));
                s += b;
            }
        }
        std::snprintf(b, sizeof b, " | hdr %08x %08x %08x %08x", vm::read32(hdr), vm::read32(hdr + 4), vm::read32(hdr + 8), vm::read32(hdr + 12));
        s += b;
    }
    const uint32_t spurs = 0x3001ad00;
    /* The spurs block, read only if it exists. Kept as bytes rather than read32
     * because the fields are one byte wide and the region is not documented here. */
    const bool spurs_ok = vm::is_mapped(spurs) && vm::range_mapped(spurs, 0x80);
    const auto sb = [spurs_ok](uint32_t off) -> unsigned {
        return spurs_ok ? unsigned(vm::g_base[spurs + off]) : 0u;
    };
    uint32_t wid = vm::read32(obj + 8) & 31;
    std::snprintf(b, sizeof b, " | wid %u ready %u cont %02x pend %02x idling %02x ssm %02x sig %04x flagrecv %02x", wid, sb((wid & 15) + (wid < 16 ? 0 : 0x10)), sb(0x20 + (wid & 15)),
                  sb(0x30 + (wid & 15)), sb(0x73), sb(0x72), spurs_ok ? vm::read16(spurs + 0x70) : 0u, sb(0x77));
    s += b;
    return s;
}

void batch_diag_thread() {
    using clk = std::chrono::steady_clock;
    std::vector<uint8_t> last;
    auto since = clk::now();
    auto wait_since = clk::now();
    int wait_kind = 0;
    bool reported = false, wait_reported = false;
    int samples = 0;
    double thresh = 20.0;
    if (const char* e = std::getenv("GOWA_BATCH_DIAG")) thresh = (std::max)(1.0, std::atof(e));
    for (;;) {
        std::this_thread::sleep_for(std::chrono::microseconds(500));
        uint32_t obj = vm::is_mapped(0x858c2c) ? vm::read32(0x858c2c) : 0;
        if (!obj || !vm::range_mapped(obj, 0xe0)) continue;
        uint32_t hdr = vm::read32(obj);
        if (!hdr || !vm::range_mapped(hdr, 0x80)) continue;
        uint32_t added = vm::read32(obj + 0xcc), done = vm::read32(obj + 0xd0), mode = vm::read32(obj + 0xdc);
        uint32_t per = vm::read32(obj + 0xc8), lists = vm::read32(obj + 0xd8);
        int kind = 0;
        if (mode == 2 && added != done) kind = 2;
        else if (mode == 1 && per && int32_t((lists + 4) * per - added) <= 0) kind = 1;
        auto now = clk::now();
        if (kind != wait_kind) {
            double ms = std::chrono::duration<double, std::milli>(now - wait_since).count();
            if (wait_kind && ms > thresh) LOG_WARN("batchdiag", "ppu %s wait ended after %.1f ms: %s", wait_kind == 2 ? "finish" : "addjob", ms, batch_state(obj).c_str());
            wait_kind = kind;
            wait_since = now;
            wait_reported = false;
            samples = 0;
        } else if (kind) {
            double ms = std::chrono::duration<double, std::milli>(now - wait_since).count();
            if (ms > thresh && samples < 8 && ms > thresh * (1 << samples)) {
                samples++;
                LOG_WARN("batchdiag", "ppu %s wait %.1f ms: %s |%s", kind == 2 ? "finish" : "addjob", ms, batch_state(obj).c_str(), spu::brief().c_str());
                if (!wait_reported) {
                    wait_reported = true;
                    static std::atomic<int> dumps{0};
                    if (dumps.fetch_add(1) < 4) spu::status_dump();
                }
            }
        }
        std::vector<uint8_t> sig(vm::g_base + hdr + 0x40, vm::g_base + hdr + 0x80);
        sig.push_back(uint8_t(added));
        sig.push_back(uint8_t(done));
        bool pending = added != done;
        if (!pending || sig != last) {
            if (reported) LOG_WARN("batchdiag", "resolved after %.1f ms: %s", std::chrono::duration<double, std::milli>(now - since).count(), batch_state(obj).c_str());
            reported = false;
            last = sig;
            since = now;
            continue;
        }
        double ms = std::chrono::duration<double, std::milli>(now - since).count();
        if (!reported && ms > thresh) {
            reported = true;
            LOG_WARN("batchdiag", "no progress for %.1f ms (mode %u): %s |%s", ms, mode, batch_state(obj).c_str(), spu::brief().c_str());
        }
    }
}

void summary_thread() {
    for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(5));
        std::string s;
        for (auto& [a, h] : g_hooks) {
            char b[96];
            std::snprintf(b, sizeof b, " %s=%llu", name_of(a).c_str(), static_cast<unsigned long long>(h->calls.load()));
            s += b;
        }
        LOG_INFO("hook", "calls:%s", s.c_str());
    }
}

}

const std::string& name_of(uint32_t addr) {
    static std::mutex m;
    static std::unordered_map<uint32_t, std::string> cache;
    std::lock_guard lk(m);
    auto it = g_names.find(addr);
    if (it != g_names.end()) return it->second;
    auto& c = cache[addr];
    if (c.empty()) {
        char b[16];
        std::snprintf(b, sizeof b, "f_%08x", addr);
        c = b;
    }
    return c;
}

void capture(const char* reason) {
    std::lock_guard lk(g_capture_lock);
    static int n = 0;
    LOG_WARN("blackbox", "capture #%d: %s", n, reason);
    uint64_t end = g_ring_pos.load();
    uint64_t start = end > RING_SIZE ? end - RING_SIZE : 0;
    for (uint64_t i = start; i < end; i++) {
        const RingEntry& e = g_ring[i % RING_SIZE];
        std::string data;
        if (e.dump_ea) {
            char b[12];
            data = " @";
            std::snprintf(b, sizeof b, "%08x:", e.dump_ea);
            data += b;
            for (int k = 0; k < 16; k++) {
                std::snprintf(b, sizeof b, " %08x", e.data[k]);
                data += b;
            }
        }
        LOG_INFO("blackbox", "ring %.6f %s lr %08x tid %u r3=%llx r4=%llx r5=%llx r6=%llx r7=%llx r8=%llx%s", e.t, name_of(e.addr).c_str(), e.lr, e.tid, static_cast<unsigned long long>(e.r[0]),
                 static_cast<unsigned long long>(e.r[1]), static_cast<unsigned long long>(e.r[2]), static_cast<unsigned long long>(e.r[3]), static_cast<unsigned long long>(e.r[4]),
                 static_cast<unsigned long long>(e.r[5]), data.c_str());
    }
    spu::status_dump();
    guest::status_dump();
    lv2::rsx_status();
    static const bool no_mem = std::getenv("GOWA_BLACKBOX_NOMEM") != nullptr;
    if (!no_mem && n < 2) {
        std::filesystem::create_directories("blackbox");
        char path[64];
        std::snprintf(path, sizeof path, "blackbox/memory_%d.bin", n);
        trace::dump_memory(path);
    }
    n++;
    LOG_WARN("blackbox", "capture done");
}

bool skip_repeated_mip_eviction(ppu::Context& ctx) {
    uint32_t slot = static_cast<uint32_t>(ctx.gpr[4]);
    if (!vm::range_mapped(slot, 0x48)) return false;
    uint32_t record = vm::read32(slot + 0x44);
    if (!record || !vm::range_mapped(record, 0x20)) return false;
    uint32_t evict = vm::read32(slot + 0x1c);
    uint32_t size = vm::read32(record + 0xc);
    if (size >= evict) return false;
    static std::atomic<uint32_t> logged{0};
    if (logged.fetch_add(1) < 8) LOG_WARN("patch", "skipped repeated top-mip eviction of record 0x%08x (size 0x%x, evict 0x%x)", record, size, evict);
    return true;
}

bool wait_previous_edge_list_started(ppu::Context& ctx) {
    uint32_t cur = vm::read32(0xa0c13c);
    if (cur > 2) return false;
    uint32_t prev = (cur + 2) % 3;
    if (!*vm::ptr(0xa0c12b + prev)) return false;
    uint32_t list = vm::read32(0xa0c11c + prev * 4);
    if (!list || !vm::range_mapped(list, 0x30)) return false;
    uint32_t state = vm::read32(list);
    if (!state || !vm::range_mapped(state + 0x70, 2)) return false;
    if (vm::read16(state + 0x70)) return false;
    auto start = std::chrono::steady_clock::now();
    uint64_t cp0 = critpath::g_on ? __rdtsc() : 0;
    for (uint32_t i = 0; !vm::read16(state + 0x70); i++) {
        if (std::chrono::steady_clock::now() - start > std::chrono::milliseconds(200)) {
            LOG_WARN("patch", "edge list %u did not start within 200 ms", prev);
            return false;
        }
        if (i < 256) std::this_thread::yield();
        else std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    if (cp0) critpath::emit_wait(critpath::K_EDGE_GUARD, cp0, __rdtsc(), prev, list, 0);
    static std::atomic<uint32_t> logged{0};
    if (logged.fetch_add(1) < 8) {
        LOG_WARN("patch", "waited %.3f ms for edge list %u to pass its MeshPrep barrier", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), prev);
    }
    return false;
}

bool restore_post_pass_keys(ppu::Context&) {
    if (const char* e = std::getenv("GOWA_POST_KEYS"); e && std::string(e) == "0") return false;
    uint64_t base = vm::read32(0x83d004) ? 0 : vm::read64(0x397400);
    struct Slot {
        uint32_t addr;
        uint64_t pass;
    };
    static const Slot slots[] = {{0x9abfb8, 4}, {0x9abfa0, 6}};
    static const bool blur = [] {
        const char* e = std::getenv("GOWA_MOTION_BLUR");
        return !(e && std::string(e) == "0");
    }();
    for (const Slot& s : slots) {
        if (s.pass == 4 && !blur) continue;
        if (vm::read64(s.addr)) continue;
        uint64_t key = (base & 0x0c3ffffffffffff0ull) | 0x9000000000000000ull | (uint64_t(5) << 54) | s.pass;
        vm::write64(s.addr, key);
        LOG_INFO("patch", "render pass key 0x%08x = 0x%016llx", s.addr, static_cast<unsigned long long>(key));
    }
    return false;
}

/* --- Cadence 30 images/s : le mode NTSC pour lequel le titre est aussi concu --
 *
 * Ce titre se cadence lui-meme. Le cadencer f_00628348 choisit sa cible dans son
 * cas 9 :
 *     cible = 30;
 *     if (ld8(0xA4E89B) != 0) cible = 25;    // drapeau PAL
 *     st32(0xB89288, cible);
 * et f_003e0798 met ce drapeau a 1 (st8(0xA50000 - 5989, 1)) dans le chemin du
 * mode video : en jeu le titre bascule donc de lui-meme a 25 images/s.
 *
 * Ce correctif ne reecrit AUCUNE instruction du jeu. Il observe l'empreinte du
 * code de cette version, puis tient la variable du titre a 0 pour que la cible
 * reste 30. Mesure (docs/perf/0032-seance.md du port) : sur 157 compteurs de
 * monde, 95,5 % avancent au meme rythme en temps reel a 30 qu'a 25 images/s, et
 * les 3,8 % restants sont le compteur d'images lui-meme -- le jeu ne va donc pas
 * plus vite.
 *
 * GOWA_PAL_30=1 active ; absent ou "0" = inactif, comportement inchange.
 * Un fichier `cadence30.off` dans le repertoire courant rend la main au jeu
 * sans redemarrer.
 */
namespace {
constexpr uint32_t PAL30_WRITER = 0x3e0798;    // f_003e0798 : met le drapeau a 1
constexpr uint32_t PAL30_CADENCER = 0x628348;  // f_00628348 : lit le drapeau
constexpr uint32_t PAL30_FLAG = 0xa4e89b;
constexpr uint64_t PAL30_WRITER_HASH = 0x7e84d740bf875bc6ull;
constexpr uint64_t PAL30_CADENCER_HASH = 0x59986011905729edull;

uint64_t pal30_hash(uint32_t ea, size_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; i++) {
        uint32_t w = vm::read32(ea + static_cast<uint32_t>(i) * 4);
        for (int k = 3; k >= 0; k--) h = (h ^ ((w >> (8 * k)) & 0xffu)) * 0x100000001b3ull;
    }
    return h;
}
}  // namespace

void pal_cadence_30_tick() {
    static const bool wanted = [] {
        const char* e = std::getenv("GOWA_PAL_30");
        return e && *e && std::string(e) != "0";
    }();
    if (!wanted) return;

    static int state = 0;  // 0 = pas encore verifie, 1 = verifie, -1 = refuse
    if (state == 0) {
        const bool ok = vm::range_mapped(PAL30_WRITER, 32) && vm::range_mapped(PAL30_FLAG, 4) &&
                        pal30_hash(PAL30_WRITER, 8) == PAL30_WRITER_HASH && pal30_hash(PAL30_CADENCER, 4) == PAL30_CADENCER_HASH;
        state = ok ? 1 : -1;
        if (!ok) LOG_WARN("cadence", "cadence 30 refusee : le code a 0x%08x n'est pas celui de cette version", PAL30_WRITER);
        else LOG_INFO("cadence", "cadence 30 : 0x%08x tenu a 0, cible 30 images/s", PAL30_FLAG);
    }
    if (state < 0) return;

    static const std::string off_marker = "cadence30.off";
    std::error_code ec;
    if (std::filesystem::exists(off_marker, ec) && !ec) return;

    if (vm::ptr(PAL30_FLAG)[0] != 0) vm::write8(PAL30_FLAG, 0);
}

namespace {
/* --- Cible d'images forcee, pour mesurer la marge du port ---------------- *
 *
 * Le cas 9 du cadencer choisit sa cible (30, ou 25 si le drapeau PAL est pose)
 * puis calcule la periode DEPUIS SON REGISTRE : ecrire 0xB89288 ne change rien.
 * Le seul point ou la valeur peut etre substituee est le st32 lui-meme, a
 * 0x6287d8 (l'appel suivant est a 0x6287dc, une instruction PS3 fait 4 octets).
 *
 * Ce guard pose la cible voulue dans gpr[3] juste avant ce store : le jeu
 * ecrit alors lui-meme la valeur, sans course avec un poke externe.
 *
 * Desactive par defaut. GOWA_PAL_60=<n> l'active avec la cible n (20..240) ;
 * GOWA_PAL_60=1 vaut 60. Refuse si le code du cadencer n'est pas celui de cette
 * version du disque -- meme empreinte que pal_cadence_30_tick.
 */
constexpr uint32_t PAL60_SITE = 0x6287d8;
constexpr uint64_t PAL60_CADENCER_HASH = 0x59986011905729edull;

unsigned int pal60_cible() {
    static const unsigned int v = [] {
        const char* e = std::getenv("GOWA_PAL_60");
        if (!e || !*e || std::string(e) == "0") return 0u;
        int n = std::atoi(e);
        if (n <= 1) return 60u;
        return (n >= 20 && n <= 240) ? static_cast<unsigned int>(n) : 0u;
    }();
    return v;
}

bool pal60_guard(ppu::Context& ctx) {
    /* L'empreinte ne peut PAS etre verifiee a l'installation : install_patches() tourne
     * a t=0.0125 s et les images ne se chargent qu'a t=0.0169 s, donc range_mapped
     * repond non. La verification est faite ici, au premier appel, quand la memoire existe. */
    static const bool ok = [] {
        return vm::range_mapped(0x628348, 16) && pal30_hash(0x628348, 4) == PAL60_CADENCER_HASH;
    }();
    if (!ok) return false;
    /* Bascule a chaud, comme le mode 30 : un fichier `cadence60.off` dans le repertoire
     * courant rend la main au jeu SANS redemarrer. Le guard laisse alors gpr[3] tel que
     * le jeu l a calcule, donc la cible redevient 30 (ou 25 avec le drapeau PAL).
     *
     * Le marqueur est lu a chaque appel : c est ce qui rend la bascule immédiate plutot
     * que figee au demarrage. Le cout est un `exists()` par image, soit 60 par seconde,
     * mesure comme negligeable devant le sleep du cadencier.
     */
    /* The marker is looked up in the working directory AND under GOWA_ROOT, because the
     * game chdir()s while loading its data: a relative path alone was measured to miss a
     * marker that provably existed. Both places are cheap to try and the second is where
     * the port keeps its files. */
    static const std::string off_rel = "cadence60.off";
    static const std::string off_abs = [] {
        const char* root = std::getenv("GOWA_ROOT");
        return root ? std::string(root) + "/cadence60.off" : std::string();
    }();
    static bool off_seen = false;
    std::error_code ec;
    const bool is_off = (std::filesystem::exists(off_rel, ec) && !ec) ||
                        (!off_abs.empty() && std::filesystem::exists(off_abs, ec) && !ec);
    if (is_off != off_seen) {
        off_seen = is_off;
        LOG_INFO("cadence", "bascule a chaud : mode 60 %s", is_off ? "DESACTIVE (le jeu reprend sa cible)" : "actif");
    }
    if (is_off) return false;
    ctx.gpr[3] = pal60_cible();
    return false;
}
}  // namespace

void tick_patches() {

    static const bool off = [] {
        const char* e = std::getenv("GOWA_GAME_PATCHES");
        return e && std::string(e) == "0";
    }();
    struct Boost {
        uint32_t wid;
        uint8_t prio[8];
        bool done;
    };
    static std::vector<Boost> boosts = [] {
        std::vector<Boost> v;
        std::string spec = std::getenv("GOWA_SPURS_PRIO") ? std::getenv("GOWA_SPURS_PRIO") : "";
        size_t pos = 0;
        while (pos < spec.size()) {
            size_t end = spec.find(';', pos);
            if (end == std::string::npos) end = spec.size();
            std::string item = spec.substr(pos, end - pos);
            size_t colon = item.find(':');
            if (colon != std::string::npos) {
                Boost b{static_cast<uint32_t>(std::atoi(item.substr(0, colon).c_str())), {}, false};
                std::string rest = item.substr(colon + 1);
                size_t q = 0;
                for (int i = 0; i < 8 && q <= rest.size(); i++) {
                    size_t c = rest.find(',', q);
                    if (c == std::string::npos) c = rest.size();
                    b.prio[i] = static_cast<uint8_t>(std::atoi(rest.substr(q, c - q).c_str()));
                    q = c + 1;
                }
                v.push_back(b);
            }
            pos = end + 1;
        }
        return v;
    }();
    pal_cadence_30_tick();
    if (off) return;
    const uint32_t spurs = 0x3001ad00;
    /* 0x1200, not 0x1100. The loop below reaches spurs + 0x1000 + 15*0x20 for a worker
     * id of 31, which is 0x11E0, and reads a 64-bit word at info+0x18, ending at 0x1200.
     * The old extent stopped at 0x1100 and left the last 0x100 bytes unchecked -- the
     * exact tail the largest worker id touches. */
    if (!vm::range_mapped(spurs, 0x1200)) return;
    bool changed = false;
    for (Boost& b : boosts) {
        if (b.done || b.wid >= 32) continue;
        if ((vm::read32(spurs + 0xB0) & (0x80000000u >> b.wid)) == 0) continue;
        uint32_t info = spurs + (b.wid < 16 ? 0xB00 : 0x1000) + (b.wid & 15) * 0x20;
        if (!vm::read32(info + 4)) continue;
        uint64_t prio = vm::read64(info + 0x18);
        if (!prio) continue;
        uint8_t old[8];
        for (int i = 0; i < 8; i++) old[i] = uint8_t(prio >> (56 - 8 * i));
        bool ok = true;
        for (int i = 0; i < 8; i++) {
            if ((old[i] == 0) != (b.prio[i] == 0)) ok = false;
        }
        b.done = true;
        if (!ok) {
            LOG_WARN("patch", "SPURS workload %u priority layout differs, not changed", b.wid);
            continue;
        }
        rsv::store_locked(info + 0x18, b.prio, 8);
        changed = true;
        LOG_WARN("patch", "SPURS workload %u priority %u,%u,%u,%u,%u,%u -> %u,%u,%u,%u,%u,%u", b.wid, old[0], old[1], old[2], old[3], old[4], old[5], b.prio[0], b.prio[1], b.prio[2], b.prio[3], b.prio[4], b.prio[5]);
    }
    if (changed) {
        uint8_t ff = 0xFF;
        rsv::store_locked(spurs + 0xBD, &ff, 1);
        rsv::store_locked(spurs + 0x72, &ff, 1);
    }
}

void install_critpath() {
    if (!critpath::g_on) return;
    int n = 0;
    const critpath::Hook* t = critpath::hook_table(n);
    for (int i = 0; i < n; i++) {
        Hook*& h = g_hooks[t[i].addr];
        if (!h) {
            h = new Hook;
            h->addr = t[i].addr;
            h->quiet = true;
        }
        h->cp = t[i].kind;
        set_hook_flag(t[i].addr);
    }
}

void install_patches() {
    if (const char* e = std::getenv("GOWA_GAME_PATCHES"); e && std::string(e) == "0") return;
    struct Patch {
        uint32_t addr;
        bool (*guard)(ppu::Context&);
    };
    static const Patch patches[] = {{0x39ea58, skip_repeated_mip_eviction}, {0x41c480, wait_previous_edge_list_started}, {0x2d0258, fps_unlock_timestep}, {0x397540, restore_post_pass_keys}};
    for (const Patch& p : patches) {
        Hook*& h = g_hooks[p.addr];
        if (!h) {
            h = new Hook;
            h->addr = p.addr;
            h->ring = true;
        }
        h->guard = p.guard;
        set_hook_flag(p.addr);
    }
    if (const unsigned int cible = pal60_cible()) {
        {
            Hook*& h = g_hooks[PAL60_SITE];
            if (!h) { h = new Hook; h->addr = PAL60_SITE; h->ring = true; }
            h->guard = pal60_guard;
            set_hook_flag(PAL60_SITE);
            {
                /* The verrou: set_hook_flag writes through hook_flag_for(addr); the lifted
                 * code reads hook_flags[image][index]. Print BOTH the byte that was set and
                 * the index the emitter used, so a mismatch names itself. */
                uint8_t* fb = ppu::hook_flag_for(PAL60_SITE);
                LOG_INFO("cadence", "flag posé: octet=%u, index emitter attendu 0x186176",
                         unsigned(fb ? *fb : 255));
                if (fb) {
                    const uint32_t idx = static_cast<uint32_t>(fb - ppu::hook_flags[0]);
                    LOG_INFO("cadence", "index calcule par le runtime = 0x%x (attendu 0x%x)", idx, 0x186176u);
                }
            }
            LOG_INFO("cadence", "cible d'images forcee a %u, guard sur 0x%08x", cible, PAL60_SITE);
        }
    }
    /* hook_inline_impl must be non-null for ppu::hook_inline() to dispatch.
     * A patch is armed by set_hook_flag(), and the generated code then tests
     * the flag and calls hook_inline -- but if this pointer is null the call
     * returns false and the guard never runs. Same shape as the trap add_guard()
     * already guards against for hook_impl: registration succeeds, code never
     * reached. All four patches were in that state after the inline-hook work
     * made their flags reachable. */
    if (!ppu::hook_inline_impl) ppu::hook_inline_impl = impl_inline;
}

void add_guard(uint32_t addr, bool (*guard)(ppu::Context&)) {
    Hook*& h = g_hooks[addr];
    if (!h) {
        h = new Hook;
        h->addr = addr;
        h->quiet = true;
    }
    if (h->guard) LOG_WARN("hook", "guard at 0x%08x replaced by jobsys", addr);
    h->guard = guard;
    set_hook_flag(addr);
    /* MEASURED TRAP, guarded here rather than at each call site: a guard added
     * after hooks::init() left hook_impl null, and the lifted code only consults
     * hook_flags when hook_impl is set, so the guard was registered and never
     * called. Setting it here makes add_guard self-sufficient. */
    if (!ppu::hook_impl) ppu::hook_impl = impl;
    if (!ppu::hook_inline_impl) ppu::hook_inline_impl = impl_inline;
}

void install_ppujobs() {
    jobsys::wws::install(add_guard);
    wj::install(add_guard);
}

void install_jobsys_edge() {
    if (!jsedge::enabled()) return;
    jsedge::init();
    Hook*& h = g_hooks[0x41cbdc];
    if (!h) {
        h = new Hook;
        h->addr = 0x41cbdc;
        h->quiet = true;
    }
    jsedge::set_prev_guard(h->guard);
    h->guard = jsedge::on_wait_previous;
    set_hook_flag(0x41cbdc);
    Hook*& sp = g_hooks[0x49cd6c];
    if (!sp) {
        sp = new Hook;
        sp->addr = 0x49cd6c;
        sp->quiet = true;
    }
    sp->guard = jsedge::on_set_priorities;
    set_hook_flag(0x49cd6c);
}

void hog_thread(int lp, int on_ms, int off_ms, double from) {
    host::set_affinity({lp});
    host::set_thread_name("test hog");
    while (logging::uptime() < from) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    LOG_WARN("hog", "normal-priority hog on lp %d (%d ms on, %d ms off)", lp, on_ms, off_ms);
    volatile uint64_t x = 0;
    for (;;) {
        auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(on_ms);
        while (std::chrono::steady_clock::now() < end) {
            for (int i = 0; i < 1000; i++) x = x + 1;
        }
        if (off_ms > 0) std::this_thread::sleep_for(std::chrono::milliseconds(off_ms));
    }
}

void start_hogs(const char* spec) {
    double from = std::getenv("GOWA_TEST_HOG_FROM") ? std::atof(std::getenv("GOWA_TEST_HOG_FROM")) : 90.0;
    std::string s = spec;
    size_t pos = 0;
    while (pos < s.size()) {
        size_t end = s.find(';', pos);
        if (end == std::string::npos) end = s.size();
        int lp = -1, on = 1000, off = 0;
        std::sscanf(s.substr(pos, end - pos).c_str(), "%d:%d:%d", &lp, &on, &off);
        if (lp >= 0 && lp < 64) std::thread(hog_thread, lp, on, off, from).detach();
        pos = end + 1;
    }
}

/* PS3BASE_MORTON_TRACE=1: when the Morton copy for the glyph atlas runs, log the
 * object and the source pointer it reads. The writer of that buffer is the
 * rasteriser, and this finds it without guessing. */
static void morton_trace(ppu::Context& ctx)
{
    static const bool on = std::getenv("PS3BASE_MORTON_TRACE") != nullptr;
    if (!on) return;
    static std::atomic<uint32_t> n{0};
    if (n.fetch_add(1) > 60) return;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    LOG_INFO("morton", "obj 0x%08x  [obj+24]=0x%08x [obj+28]=0x%08x  [obj+0]=0x%08x",
             obj,
             obj ? vm::read32(obj + 24) : 0,
             obj ? vm::read32(obj + 28) : 0,
             obj ? vm::read32(obj + 0) : 0);
}

/* PS3BASE_LIST_GUARD=1: before f_0064c044 passes a node to f_004e2ac0, check
 * that the node is mapped and that its +28/+32 fields are not pointers into the
 * title's own text. When one of them IS, the walk has left the structure: the
 * crash that follows is a SIGSEGV two levels down inside ppu::ld32, in the
 * wrong thread's frames, readable only from a memory dump taken afterwards.
 * This names the node and both values at the moment it happens. Off by default.
 *
 * The title's text runs 0x10000..0xba3688 (bin/mc/mc.elf, first LOAD). A data
 * pointer never lands there; an instruction word copied into a pointer field
 * always does. That is exactly what the two dumps show: +28 held 0x00721f30
 * ('stw r3,0(r26)') in one and 0x00730100 in the other. */
/* The guard also ARMS the line watch. Every node the walk reaches is a line of
 * memory whose writer matters, and arming it here means the writer is already
 * being recorded before the corruption is seen -- the log then contains the
 * exact store, with its thread, guest lr and value. This is the "permanent watch
 * on the word" the investigation needed; it is free at run time (one bit set per
 * new line, then one array read on each store). */
static bool list_guard(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_LIST_GUARD") != nullptr;
    if (!on) return false;
    /* Entry census. The walk is NOT called during ordinary play -- measured:
     * 0 invocations in 400 s of a healthy run -- so arming lines from it can
     * never pre-empt the crash. Naming *when* it runs is what makes the watch
     * usable: the corruption happens around a save or a chunk update, so the
     * window to instrument is that call, not the whole session. */
    static std::atomic<uint32_t> calls{0};
    {
        const uint32_t n = calls.fetch_add(1, std::memory_order_relaxed);
        if (n < 40) {
            guest::Thread* t = guest::current();
            LOG_INFO("listguard", "call #%u t=%.2f thread %s r30=0x%08x r29=0x%08x lr=0x%08x",
                     n, logging::uptime(), t ? t->name.c_str() : "?",
                     static_cast<uint32_t>(ctx.gpr[30]), static_cast<uint32_t>(ctx.gpr[29]),
                     static_cast<uint32_t>(ctx.lr));
        }
    }
    /* THE NODE IS NOT IN r30 AT ENTRY. Measured, and it invalidated the guard:
     *
     *   f_0064c044_body:  save r29, save r31, r29 = r3, r31 = r4,
     *                     ld32[r29+40], SAVE r30, ld32[r29+52],
     *                     r30 = ld32[r29+36]      <-- the node, this late
     *
     *   f_004e2ac0_body:  r30 = r3, r31 = r4, ld32[r30+0] ...
     *
     * so at entry r30 still holds the caller's saved r30, and r29 holds the
     * *caller's* frame pointer (0xd0xxxxxx = a guest stack address), not the
     * object. The guard read both at entry and therefore inspected unrelated
     * stack memory. That is why it "never fired" in the earlier runs and why,
     * once it finally ran, it reported 8 nodes whose +28/+32 were UTF-16 text
     * ("\0.\00", "\0i\0\0"): a stack frame, not a list node.
     *
     * The object IS available at entry: it is r3, and the walk starts from
     * ld32[obj+52] + ld32[obj+36]*4. Reading the first node from there is what
     * the lifted code does four instructions later, and it is exact. */
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    if (!obj || !vm::range_mapped(obj, 56)) return false;
    const uint32_t count = vm::read32(obj + 36);
    const uint32_t table = vm::read32(obj + 52);
    /* `table + count * 4` must be evaluated in 64 bits. In uint32_t, a guest
     * count of 0x40000001 makes count * 4 == 4, so the sum lands back inside
     * the mapped window, range_mapped() says yes, and read32() -- which does no
     * bounds check of its own -- reads at an unrelated address. Reproduced:
     * table 0xd0000000 with that count wraps to 0xd0000004 while the true
     * address is 0x1d0000004, past the 4 GiB window. */
    const uint64_t slot = uint64_t(table) + uint64_t(count) * 4u;
    if (!table || slot > 0x100000000ull || !vm::range_mapped(static_cast<uint32_t>(slot), 4)) return false;
    const uint32_t head = vm::read32(static_cast<uint32_t>(slot));
    const uint32_t node = head ? head - 32 : 0;
    cw::note_line(obj);
    cw::note_line(table);
    if (!node) return false;
    if (vm::range_mapped(node, 40)) {
        cw::note_line(node);
        cw::note_line(node + 32);
    }
    if (!vm::range_mapped(node, 36)) {
        LOG_ERROR("listguard", "node 0x%08x (head 0x%08x) is not mapped (obj=0x%08x table=0x%08x count=%u)",
                  node, head, obj, table, count);
        return false;
    }
    const uint32_t f28 = vm::read32(node + 28);
    const uint32_t f32 = vm::read32(node + 32);
    /* A word of the title's code is 4-aligned, inside the executable range, and
     * NOT bit-identical to UTF-16 text. 0x002e0030 (".0") and 0x0046006c ("lF")
     * are text; 0x00721f30 is an instruction. Requiring the low half not to be
     * printable ASCII is what separates them -- measured on all seven dumps. */
    auto is_code = [](uint32_t v) {
        if ((v & 3) != 0) return false;
        if (v < 0x00010200u || v >= 0x008aa674u) return false;
        const uint32_t hi = v >> 16, lo = v & 0xFFFF;
        auto printable = [](uint32_t h) { return h >= 0x20 && h <= 0x7E; };
        if ((hi == 0 || printable(hi)) && (lo == 0 || printable(lo))) return false;
        return true;
    };
    if (is_code(f28)) {
        LOG_ERROR("listguard", "node 0x%08x [28]=0x%08x is a CODE WORD, not an object (obj=0x%08x next=0x%08x)",
                  node, f28, obj, f32);
    }
    if (is_code(f32)) {
        LOG_ERROR("listguard", "node 0x%08x [32]=0x%08x is a CODE WORD, not a next pointer (obj=0x%08x obj28=0x%08x)",
                  node, f32, obj, f28);
    }
    return false;   /* observe only: this must never change what the guest sees */
}

/* piste 43 -- the load-state probe.
 *
 * f_002eee64 is the arbiter of the world-load path: it dispatches on
 * obj+2924 and, in state 5 ONLY, computes the OPD 0xbc0000-6152 = 0xbbe7f8
 * and calls f_002e8ae8. That OPD is the record for f_002eeae4, the sole
 * writer of the thumbnail size/pointer at obj+168/+172 -- so if the state
 * never reaches 5, the thumbnail is never registered and f_002e8ae8 takes
 * its hard-coded (0,0) branch. This probe reports the state and the four
 * fields the state-5 arm reads, without changing anything the guest sees.
 *
 * Environment: PS3BASE_LOAD_PROBE=1 */
/* PS3BASE_THREAD_PROBE: is the RAGE worker entry actually executed, and how far
 * does it get?
 *
 * Red Dead Redemption creates its pool threads through the OPD table at
 * 0x01356420, well above the title text_hi (0x010d9f74). call_opd reads the pair
 * and lookup() finds f_00533064, so the machinery should work -- but the thread
 * exits within a millisecond through f_005331e0 -> _sys_ppu_thread_exit(0xdead
 * 0xc0de), and a constant search finds nothing because the title builds that
 * value with lis+oris. This probe answers the question by measurement instead of
 * by reading: both entry and exit are hooked, and the register state at entry is
 * printed, so a missing work item is visible as a null queue pointer. */
static bool thread_entry_probe(ppu::Context& ctx) {
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 16) {
        const uint32_t ws = static_cast<uint32_t>(ctx.gpr[3]);
        char buf[640];
        int off = 0;
        off += std::snprintf(buf + off, sizeof(buf) - off,
                 "ENTRY 0x533064 #%d th=0x%x r3=0x%08x lr=0x%08x r2=0x%08x t=%.6f",
                 k, ctx.thread_id, ws, static_cast<uint32_t>(ctx.lr),
                 static_cast<uint32_t>(ctx.gpr[2]), ppu::timebase() / 79.8e6);
        if (ws && vm::range_mapped(ws, 0x2c)) {
            off += std::snprintf(buf + off, sizeof(buf) - off,
                     " ws[]=%08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x",
                     vm::read32(ws), vm::read32(ws + 4), vm::read32(ws + 8), vm::read32(ws + 12),
                     vm::read32(ws + 16), vm::read32(ws + 20), vm::read32(ws + 24),
                     vm::read32(ws + 28), vm::read32(ws + 32), vm::read32(ws + 36),
                     vm::read32(ws + 40));
            /* 0x5331a4: r5 = ws[0]; lwz r4,0(r5); mtctr r4; bctrl -- the work
             * function is the FIRST WORD of the object ws[0] points at. */
            const uint32_t obj = vm::read32(ws);
            if (obj && vm::range_mapped(obj, 16))
                off += std::snprintf(buf + off, sizeof(buf) - off,
                         " ws0=0x%08x ws0[0]=0x%08x (work fn) ws0[4]=0x%08x ws0[8]=0x%08x",
                         obj, vm::read32(obj), vm::read32(obj + 4), vm::read32(obj + 8));
            else
                off += std::snprintf(buf + off, sizeof(buf) - off, " ws0=0x%08x UNMAPPED", obj);
        }
        LOG_INFO("threadprobe", "%s", buf);
    }
    return false;
}

/* The three work functions the worker entry dispatches to through
 * f_00533064_body's call_indirect at 0x5331ac, named by the ledger above. If
 * they are entered, the beq at 0x533148 was NOT taken and the work ran. */
static bool work_probe(ppu::Context& ctx, const char* what) {
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 24) {
        const uint32_t a = static_cast<uint32_t>(ctx.gpr[3]);
        char buf[512];
        int off = 0;
        off += std::snprintf(buf + off, sizeof(buf) - off, "WORK %s #%d th=0x%x r3=0x%08x t=%.6f",
                             what, k, ctx.thread_id, a, ppu::timebase() / 79.8e6);
        if (vm::range_mapped(0x165d460u, 8))
            off += std::snprintf(buf + off, sizeof(buf) - off, " LIST count=%u head=0x%08x",
                     vm::read32(0x165d460u), vm::read32(0x165d464u));
        if (a && vm::range_mapped(a, 0x2c)) {
            const unsigned b32 = vm::ptr(a + 32)[0];
            off += std::snprintf(buf + off, sizeof(buf) - off,
                     " [32]=0x%02x bit7=%u a[]=%08x %08x %08x %08x %08x %08x %08x %08x",
                     b32, unsigned(b32 >> 7 & 1),
                     vm::read32(a), vm::read32(a + 4), vm::read32(a + 8), vm::read32(a + 12),
                     vm::read32(a + 16), vm::read32(a + 20), vm::read32(a + 24), vm::read32(a + 28));
        }
        /* The exact location the gate tests. f_00533064 spilled the low 32 bits
         * of its own r3 to r1+0xd8 at 0x5330b4 and reloads them at 0x533140;
         * the work function pushes its own frame, so when this guard runs r1 is
         * still the worker frame and r1+0xd8 is untouched since the spill. */
        const uint32_t slot_ea = static_cast<uint32_t>(ctx.gpr[1]) + 0xd8u;
        if (vm::range_mapped(slot_ea, 4))
            off += std::snprintf(buf + off, sizeof(buf) - off,
                     " GATE_SLOT[r1+0xd8=0x%08x]=0x%08x", slot_ea, vm::read32(slot_ea));
        LOG_INFO("threadprobe", "%s", buf);
    }
    return false;
}
static bool work_27e564(ppu::Context& ctx) { return work_probe(ctx, "f_0027e564"); }
static bool work_545d54(ppu::Context& ctx) { return work_probe(ctx, "f_00545d54"); }
static bool work_546724(ppu::Context& ctx) { return work_probe(ctx, "f_00546724"); }
/* f_0054b67c is LoadThread's work. It reads three global flags and, if ANY is
 * set, parks forever in li r3,1000 / sys_timer_usleep at 0x54b6dc. If all
 * three are clear it takes the real path at 0x54b6e8 and calls f_005339a8.
 * Reading the three bytes and hooking f_005339a8 separates the two outcomes
 * with values instead of an inference. */
static bool work_54b67c(ppu::Context& ctx) {
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 8) {
        auto b = [](uint32_t ea) { return vm::range_mapped(ea, 1) ? unsigned(vm::ptr(ea)[0]) : 0xffu; };
        const unsigned f0 = b(0x1669dccu), f1 = b(0x17197f8u), f2 = b(0x17197f9u);
        LOG_INFO("threadgate",
                 "LOADTHREAD work f_0054b67c #%d th=0x%x flag[0x1669dcc]=%u flag[0x17197f8]=%u flag[0x17197f9]=%u -> %s t=%.6f",
                 k, ctx.thread_id, f0, f1, f2, (f0 || f1 || f2) ? "PARK (sleep loop)" : "REAL WORK at 0x54b6e8",
                 ppu::timebase() / 79.8e6);
    }
    return false;
}
static bool loadthread_real(ppu::Context& ctx) {
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 8)
        LOG_INFO("threadgate", "LOADTHREAD REAL PATH f_005339a8 #%d th=0x%x t=%.6f", k, ctx.thread_id,
                 ppu::timebase() / 79.8e6);
    return false;
}
static bool work_54a450(ppu::Context& ctx) { return work_probe(ctx, "f_0054a450"); }
static bool work_54b360(ppu::Context& ctx) { return work_probe(ctx, "f_0054b360"); }

/* The decisive site. f_00533064_body:
 *   0x5330ac clrldi r3,r31,32   ; r31 = the entry's r3 argument (the work struct)
 *   0x5330b4 stw    r3,0xd8(r1) ; spill its low 32 bits
 *   0x533140 lwz    r6,0xd8(r1) ; reload
 *   0x533144 cmpwi  r6,0
 *   0x533148 beq    0x53316c    ; skip the block when r6 == 0
 *   0x53314c lis r7,0x166 / addi r7,-0x33e0 -> 0x165cc20
 *   0x533154 lwz r8,0x844(r7)   ; [0x165d464] = list head
 *   0x533158 stw r8,0(r6)       ; ws->next = head
 *   0x533160 stw r6,0x844(r7)   ; head = ws
 *   0x533164 lwz r8,0x840(r7)   ; [0x165d460] = count
 *   0x533168 stw r8+1,0x840(r7) ; count++
 *
 * So the branch guards a LINKED-LIST REGISTRATION of the work structure, not the
 * work itself -- the work is the call_indirect at 0x5331ac, which is after the
 * rejoin at 0x53316c. Reaching 0x53314c proves the beq was not taken, and the
 * printed r6 is the exact value the test compared. */
static bool thread_gate_probe(ppu::Context& ctx) {
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 16) {
        const uint32_t r6 = static_cast<uint32_t>(ctx.gpr[6]);
        const uint32_t head_before = vm::range_mapped(0x165d464u, 4) ? vm::read32(0x165d464u) : 0;
        const uint32_t cnt = vm::range_mapped(0x165d460u, 4) ? vm::read32(0x165d460u) : 0;
        LOG_INFO("threadgate", "#%d th=0x%x r6=0x%08x (test value) r7=0x%08x head_before=0x%08x count=%u",
                 k, ctx.thread_id, r6, static_cast<uint32_t>(ctx.gpr[7]), head_before, cnt);
    }
    return false;
}

/* A direct experiment on the meaning of the beq at 0x533148.
 *
 * The tested value is not a field. It is the worker entry's own r3 argument,
 * copied through 0x5330ac (clrldi r3,r31,32) and 0x5330b4 (stw r3,0xd8(r1)) and
 * reloaded at 0x533140 (lwz r6,0xd8(r1)). It is therefore the ADDRESS of the
 * per-worker structure the thread was created with (0x165cc20 / 0x165cc4c),
 * and it is never zero in this title -- a thread created with a null argument
 * would be the only way to take the branch.
 *
 * PS3BASE_THREAD_ZERO_ARG=1 proves that reading by forcing the value: it zeroes
 * ws[0] instead, which is the field the call_indirect at 0x5331a4 reads
 * (lwz r5,0(r5); lwz r4,0(r5); mtctr r4). With it set, the work function is
 * skipped and the thread must fall through to _sys_ppu_thread_exit. That is the
 * difference between the branch guarding the work and it guarding a list link. */
static bool thread_exit_probe(ppu::Context& ctx) {
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 8)
        LOG_INFO("threadprobe", "EXIT  0x5331e0 #%d th=0x%x r3=0x%08x r31=0x%08x lr=0x%08x",
                 k, ctx.thread_id, static_cast<uint32_t>(ctx.gpr[3]),
                 static_cast<uint32_t>(ctx.gpr[31]), static_cast<uint32_t>(ctx.lr));
    return false;
}
/* PS3BASE_LOOP_FLAG: the guest byte that decides whether f_00550b34 works or
 * sleeps forever.
 *
 * f_00550b34 loads one byte from guest 0x1669DCC at entry and branches on it:
 * non-zero runs the real work, zero falls into L_550c10 -> usleep(1000) -> goto,
 * an unconditional back-edge with no test of its own. So that byte IS the exit
 * condition, and if nothing sets it the title idles forever.
 *
 * The fcntl fix opened this path once; it came back through a different caller
 * (f_005544d0 -> f_00550b34), so the flag is what to watch, not the caller. */
/* SSX round 105: registers at the entry of f_300043c4 (liblv2
 * sys_initialize_tls body). The boot registers are proven intact at
 * call_opd and the remap in f_30000088_body is sound in the disassembly,
 * yet f_300043c4 writes zeros into the TLS descriptor. This guard
 * separates "entered with zeros" from "zeroed in the prologue".
 * Environment: PS3BASE_TLS_ENTRY_PROBE=1 */
static bool tls_entry_probe(ppu::Context& ctx) {
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 8) {
        LOG_INFO("tlsentry", "#%d th=0x%x lr=0x%08x r3=0x%llx r4=0x%llx r5=0x%llx r6=0x%llx r7=0x%llx r8=0x%llx r9=0x%llx r10=0x%llx",
                 k, ctx.thread_id, static_cast<uint32_t>(ctx.lr),
                 static_cast<unsigned long long>(ctx.gpr[3]),
                 static_cast<unsigned long long>(ctx.gpr[4]),
                 static_cast<unsigned long long>(ctx.gpr[5]),
                 static_cast<unsigned long long>(ctx.gpr[6]),
                 static_cast<unsigned long long>(ctx.gpr[7]),
                 static_cast<unsigned long long>(ctx.gpr[8]),
                 static_cast<unsigned long long>(ctx.gpr[9]),
                 static_cast<unsigned long long>(ctx.gpr[10]));
    }
    return false;
}

/* SSX round 111: entry of f_30004278 (pool creation). Its header store
 * writes a byte-swapped word into the descriptor head; read desc+16
 * (the TLS memsz field the header is computed from) before the body runs.
 * Environment: PS3BASE_TLS_ENTRY_PROBE=1 (same guard env as above) */
static bool tls_pool_entry_probe(ppu::Context& ctx) {
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 8) {
        const uint32_t toc_desc = vm::range_mapped(static_cast<uint32_t>(ctx.gpr[2]) - 32620u, 4)
            ? vm::read32(static_cast<uint32_t>(ctx.gpr[2]) - 32620u) : 0;
        const uint64_t d16 = (toc_desc && vm::range_mapped(toc_desc + 16, 8)) ? vm::read64(toc_desc + 16) : 0;
        const uint64_t d0 = (toc_desc && vm::range_mapped(toc_desc, 8)) ? vm::read64(toc_desc) : 0;
        LOG_INFO("tlspool", "#%d th=0x%x lr=0x%08x r2=0x%llx desc=0x%08x desc+0=0x%llx desc+16=0x%llx r3=0x%llx r4=0x%llx",
                 k, ctx.thread_id, static_cast<uint32_t>(ctx.lr),
                 static_cast<unsigned long long>(ctx.gpr[2]), toc_desc,
                 static_cast<unsigned long long>(d0),
                 static_cast<unsigned long long>(d16),
                 static_cast<unsigned long long>(ctx.gpr[3]),
                 static_cast<unsigned long long>(ctx.gpr[4]));
    }
    return false;
}

/* SSX round 114: entry of f_00a6b7e0, the EA lock tail that tests
 * ([arg+40]>>4)&0xf against 2. Log the arg object and the field it reads,
 * first hits per thread name only, so the first moment the field becomes
 * 2 (if any) is identifiable. Environment: PS3BASE_TLS_ENTRY_PROBE=1 */
static bool arg40_probe(ppu::Context& ctx) {
    /* SSX FGGameSim is thread 0x1000014 in this runtime (stable since the
     * first census). Filter to it only (no global cap: the main thread's
     * lock traffic consumed 2000 hits before FGGameSim in round 116), and
     * emit one line only when (object, value) changes, so a single pass
     * shows FGGameSim's object and its field evolution. */
    /* Manche 204: elargi a main_thread (0x1000000) + FG, fenetre 0-45 s
     * (uptime), agrege par (seconde, thread, arg, field) vide une ligne
     * par seconde -- meme patron que condagg, aucun log par evenement. */
    if (ctx.thread_id != 0x1000014u && ctx.thread_id != 0x1000000u) return false;
    const double up = logging::uptime();
    if (up >= 45.0) return false;
    const uint32_t arg = static_cast<uint32_t>(ctx.gpr[3]);
    const uint32_t v40 = arg && vm::range_mapped(arg + 40, 4) ? vm::read32(arg + 40) : 0xdeadbeefu;
    /* Manche 229: compteurs des deux pools EA lus une fois par seconde
     * (tetes [0x1af0000-8648]=A, [0x1af0000-8644]=B ; champs +0/+4/+8).
     * Agreges par (seconde, thread, arg, field) avec max observes. */
    static uint32_t s_last_pool_sec = 0xffffffffu;
    static uint32_t s_pa = 0, s_pb = 0, s_a0 = 0, s_a1 = 0, s_b0 = 0, s_b1 = 0, s_b2 = 0;
    static uint32_t s_maxa1 = 0, s_maxb1 = 0;
    {
        const int psec = static_cast<int>(up);
        static std::mutex pool_m;
        std::lock_guard plk(pool_m);
        if (static_cast<uint32_t>(psec) != s_last_pool_sec) {
            if (s_last_pool_sec != 0xffffffffu)
                LOG_INFO("poolagg", "sec=%u pa=0x%08x a0=0x%08x maxa1=0x%08x pb=0x%08x b0=0x%08x maxb1=0x%08x b2=0x%08x", s_last_pool_sec, s_pa, s_a0, s_maxa1, s_pb, s_b0, s_maxb1, s_b2);
            s_last_pool_sec = static_cast<uint32_t>(psec);
            s_maxa1 = 0; s_maxb1 = 0;
            auto rd = [](uint32_t ea) { return ea && vm::range_mapped(ea, 4) ? vm::read32(ea) : 0xdeadbeefu; };
            s_pa = rd(0x1aede38u); s_pb = rd(0x1aede3cu);
            s_a0 = rd(s_pa); s_a1 = rd(s_pa + 4);
            s_b0 = rd(s_pb); s_b1 = rd(s_pb + 4); s_b2 = rd(s_pb + 8);
        }
        if (s_a1 > s_maxa1) s_maxa1 = s_a1;
        if (s_b1 > s_maxb1) s_maxb1 = s_b1;
    }
    /* SSX manche 292 (consigne superviseur) : le mot que la boucle d attente
     * de main teste avant chaque usleep est [arg+40] (f_00a6b7e0 ne lit que
     * ce mot, verifie dans le lift). On journalise une fois par seconde la
     * DERNIERE lecture de la seconde + l etat de la file de jobs SPU autour
     * de 0x41dfe680 (32 mots), pour comparer au poll RPCS3 seconde par
     * seconde. Aucune remontee d appelant. */
    if (ctx.thread_id == 0x1000000u) {
        static int w_sec = -1;
        static uint32_t w_arg = 0, w_word = 0;
        static std::mutex w_m;
        const int usec = static_cast<int>(up);
        std::lock_guard wl(w_m);
        if (usec != w_sec) {
            if (w_sec >= 0) {
                char q[32 * 9 + 8]; int p = 0; q[0] = 0;
                for (int i = 0; i < 32; i++) {
                    const uint32_t ea = 0x41dfe680u + 4u * static_cast<uint32_t>(i);
                    const uint32_t v = vm::range_mapped(ea, 4) ? vm::read32(ea) : 0xdeadbeefu;
                    p += std::snprintf(q + p, sizeof(q) - static_cast<size_t>(p), "%08x ", v);
                }
                LOG_INFO("waitword", "sec=%d arg=0x%08x word=0x%08x q=%s", w_sec, w_arg, w_word, q);
            }
            w_sec = usec;
        }
        w_arg = arg;
        w_word = v40;
    }
    /* SSX manche 291: etat du singleton EA [0x1ADBF54] -> vtable -> +44
     * (le method Update que les wrappers f_005cb5bc/f_005cb5f8 appellent,
     * = f_006f82c0). Echantillonne par main a chaque passage (325/s) mais
     * journalise une ligne par seconde, pour voir si le pointeur/vtable
     * change pendant le trou sec4-17. */
    if (ctx.thread_id == 0x1000000u) {
        auto rd = [](uint32_t ea) { return (ea && vm::range_mapped(ea, 4)) ? vm::read32(ea) : 0u; };
        (void)rd;
        static int u_sec = -1;
        static uint32_t u_ptr = 0, u_vt = 0, u_m44 = 0;
        const int usec = static_cast<int>(up);
        if (usec != u_sec) {
            if (u_sec >= 0)
                LOG_INFO("updstate", "sec=%d ptr=0x%08x vt=0x%08x m44=0x%08x", u_sec, u_ptr, u_vt, u_m44);
            u_sec = usec;
        }
        u_ptr = rd(0x1ADBF54u);
        u_vt = rd(u_ptr);
        u_m44 = rd(u_vt ? (u_vt + 44) : 0);
    }
    const uint32_t field = (v40 >> 28) & 0xf;  /* rotl32(v,4)&0xf = top nibble */
    struct AKey { int sec; uint32_t th; uint32_t arg; uint32_t field; bool operator<(AKey const& o) const { return std::tie(sec,th,arg,field) < std::tie(o.sec,o.th,o.arg,o.field); } };
    static std::map<AKey,unsigned long long> agg;
    static std::mutex agg_m;
    static int last_sec = -1;
    const int sec = static_cast<int>(up);
    {
        std::lock_guard lk(agg_m);
        if (last_sec < 0) last_sec = sec;
        while (last_sec < sec) {
            for (auto& [kk,vv] : agg) {
                if (kk.sec == last_sec)
                    LOG_INFO("argagg", "sec=%d th=0x%x arg=0x%08x field=%u n=%llu", kk.sec, kk.th, kk.arg, kk.field, vv);
            }
            for (auto it = agg.begin(); it != agg.end(); ) {
                if (it->first.sec <= last_sec) it = agg.erase(it); else ++it;
            }
            ++last_sec;
        }
        agg[{sec,ctx.thread_id,arg,field}]++;
    }
    return false;
}

/* SSX manche 241: entree du wrapper cond f_00a7e258 pour Translate
 * (th 0x100000e) seul, fenetre 0-45 s, agregee par (seconde, ecart de
 * file r29) : r29 = ([[r4arg+24]+4] - [[r4arg+24]+0])>>2 signe, lu
 * aux registres d entree (r4 = objet file passe par l appelant).
 * Aucun log par wake : une ligne par (seconde, r29) videe ensuite.
 * Environment: PS3BASE_TLS_ENTRY_PROBE=1 */
static bool transwait_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x100000eu) return false;
    const double up = logging::uptime();
    if (up >= 45.0) return false;
    auto rd32 = [](uint32_t ea) { return ea && vm::range_mapped(ea, 4) ? vm::read32(ea) : 0xdeadbeefu; };
    /* Manche 242: l objet est en r3 a l entree de f_012eaad8 (r31=r3
     * dans le corps) ; la file est a [obj+24]. Manche 241 lisait r4 a
     * l entree de f_00a7e258 : artefact 0x3FF80000, seul le comptage
     * des wakes etait valide. */
    const uint32_t a4 = static_cast<uint32_t>(ctx.gpr[3]);
    const uint32_t fq = rd32(a4 + 24);
    static uint32_t s_obj = 0, s_file = 0, s_f0 = 0, s_f4 = 0;
    s_obj = a4; s_file = fq; s_f0 = rd32(fq + 0); s_f4 = rd32(fq + 4);
    const int32_t gap = static_cast<int32_t>((s_f4 - s_f0) >> 2);
    struct WKey { int sec; int32_t gap; bool operator<(WKey const& o) const { return std::tie(sec,gap) < std::tie(o.sec,o.gap); } };
    static std::map<WKey,unsigned long long> agg;
    static std::mutex agg_m;
    static int last_sec = -1;
    const int sec = static_cast<int>(up);
    std::lock_guard lk(agg_m);
    if (last_sec < 0) last_sec = sec;
    while (last_sec < sec) {
        for (auto& [kk,vv] : agg) {
            if (kk.sec == last_sec)
                LOG_INFO("transwait", "sec=%d gap=%d n=%llu obj=0x%08x file=0x%08x f0=0x%08x f4=0x%08x", kk.sec, kk.gap, vv, s_obj, s_file, s_f0, s_f4);
        }
        for (auto it = agg.begin(); it != agg.end(); ) {
            if (it->first.sec <= last_sec) it = agg.erase(it); else ++it;
        }
        ++last_sec;
    }
    agg[{sec,gap}]++;
    return false;
}
/* SSX manche 254: entree de f_00a6ed98 pour Unpack (th 0x100000d)
 * seul, fenetre 0-45 s, agregee par (seconde, bit7) : bit7 = bit 7
 * du mot lu via le pointeur global [0x1BE42F4]->[+0] (test interne
 * de f_00a6ed98 avant insertion, manche 253). Une ligne par
 * (seconde, bit7) videe ensuite. Env: PS3BASE_TLS_ENTRY_PROBE=1 */
static bool unpackgate_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x100000du) return false;
    const double up = logging::uptime();
    if (up >= 45.0) return false;
    auto rd32 = [](uint32_t ea) { return ea && vm::range_mapped(ea, 4) ? vm::read32(ea) : 0xdeadbeefu; };
    /* Manche 254 artefact corrige : base 29229056 dec (0x1BE0000) +17140 = 0x1BE42F4, pas 0x1BE42AC. */
    /* Manche 256: chaine exacte du lift (L_a6ee48) : 4 derefs apres le global. */
    const uint32_t d1 = rd32(0x1BE42F4u);
    const uint32_t d2 = rd32(d1);
    const uint32_t d3 = rd32(d2);
    const uint32_t desc = d3;
    const uint32_t word = rd32(d3);
    /* word lu ci-dessus via la chaine complete. */
    const int bit7 = static_cast<int>((word >> 7) & 1u);
    struct GKey { int sec; int b7; bool operator<(GKey const& o) const { return std::tie(sec,b7) < std::tie(o.sec,o.b7); } };
    static std::map<GKey,unsigned long long> agg;
    static std::mutex agg_m;
    static int last_sec = -1;
    const int sec = static_cast<int>(up);
    std::lock_guard lk(agg_m);
    if (last_sec < 0) last_sec = sec;
    while (last_sec < sec) {
        for (auto& [kk,vv] : agg) {
            if (kk.sec == last_sec)
                LOG_INFO("unpackgate", "sec=%d bit7=%d n=%llu desc=0x%08x word=0x%08x", kk.sec, kk.b7, vv, desc, word);
        }
        for (auto it = agg.begin(); it != agg.end(); ) {
            if (it->first.sec <= last_sec) it = agg.erase(it); else ++it;
        }
        ++last_sec;
    }
    agg[{sec,bit7}]++;
    return false;
}
/* SSX manche 259: entrees de f_00a70e98 (site d insertion lr a6f638 de
 * f_00a6ed98, manche 253) pour Unpack (0x100000d) seul, fenetre 0-45 s,
 * agregees par seconde : compte les passages reels au site d insertion.
 * Env: PS3BASE_TLS_ENTRY_PROBE=1 */
static bool unpackins_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x100000du) return false;
    const double up = logging::uptime();
    if (up >= 45.0) return false;
    static std::map<int,unsigned long long> agg;
    static std::mutex agg_m;
    static int last_sec = -1;
    const int sec = static_cast<int>(up);
    std::lock_guard lk(agg_m);
    if (last_sec < 0) last_sec = sec;
    while (last_sec < sec) {
        auto it = agg.find(last_sec);
        if (it != agg.end()) LOG_INFO("unpackins", "sec=%d n=%llu", it->first, it->second);
        agg.erase(last_sec);
        ++last_sec;
    }
    agg[sec]++;
    return false;
}
/* SSX manche 262: entrees de f_00a6d2e0 (boucle EA) pour main_thread
 * (0x1000000) seul, fenetre 0-45 s, agregees par (seconde, field) : arg
 * en r3 a l entree (manche 261), field = ([arg+40]>>28)&0xf lu a l entree.
 * Env: PS3BASE_TLS_ENTRY_PROBE=1 */
/* SSX manche 284: poses d etat de tache EA via f_00a6be54 (r4=valeur
 * d etat, quartet haut de [r3+40]) comptees par (seconde, thread,
 * valeur) pour Load/Translate/Unpack/main, fenetre 0-45 s, agregees :
 * debit de production 1->2->4 (manche 283 : meme sequence des deux
 * cotes, reste le debit global). Env: PS3BASE_TLS_ENTRY_PROBE=1 */
static bool setstate_probe(ppu::Context& ctx) {
    const uint32_t th = ctx.thread_id;
    if (th != 0x100000cu && th != 0x100000du && th != 0x100000eu && th != 0x1000000u) return false;
    const double up = logging::uptime();
    if (up >= 45.0) return false;
    const uint32_t val = static_cast<uint32_t>(ctx.gpr[4]) & 0xfu;
    struct PKey { int sec; uint32_t th; uint32_t val; bool operator<(PKey const& o) const { return std::tie(sec,th,val) < std::tie(o.sec,o.th,o.val); } };
    static std::map<PKey,unsigned long long> agg;
    static std::mutex agg_m;
    static int last_sec = -1;
    const int sec = static_cast<int>(up);
    std::lock_guard lk(agg_m);
    if (last_sec < 0) last_sec = sec;
    while (last_sec < sec) {
        for (auto& [kk,vv] : agg) {
            if (kk.sec == last_sec)
                LOG_INFO("setstate", "sec=%d th=0x%x val=%u n=%llu", kk.sec, kk.th, kk.val, vv);
        }
        for (auto it = agg.begin(); it != agg.end(); ) {
            if (it->first.sec <= last_sec) it = agg.erase(it); else ++it;
        }
        ++last_sec;
    }
    agg[{sec,th,val}]++;
    return false;
}
static bool mainloop_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000000u) return false;
    const double up = logging::uptime();
    if (up >= 45.0) return false;
    auto rd32 = [](uint32_t ea) { return ea && vm::range_mapped(ea, 4) ? vm::read32(ea) : 0xdeadbeefu; };
    const uint32_t arg = static_cast<uint32_t>(ctx.gpr[3]);
    const uint32_t field = (rd32(arg + 40) >> 28) & 0xfu;
    struct MKey { int sec; uint32_t arg; uint32_t lr; bool operator<(MKey const& o) const { return std::tie(sec,arg,lr) < std::tie(o.sec,o.arg,o.lr); } };
    static std::map<MKey,unsigned long long> agg;
    static std::mutex agg_m;
    static int last_sec = -1;
    const int sec = static_cast<int>(up);
    std::lock_guard lk(agg_m);
    if (last_sec < 0) last_sec = sec;
    while (last_sec < sec) {
        for (auto& [kk,vv] : agg) {
            if (kk.sec == last_sec)
                LOG_INFO("mainloop", "sec=%d arg=0x%08x lr=0x%08x n=%llu", kk.sec, kk.arg, kk.lr, vv);
        }
        for (auto it = agg.begin(); it != agg.end(); ) {
            if (it->first.sec <= last_sec) it = agg.erase(it); else ++it;
        }
        ++last_sec;
    }
    (void)field; agg[{sec,arg,static_cast<uint32_t>(ctx.lr)}]++;
    return false;
}
/* SSX manche 266: entrees de f_00a6c978 (thunk vers f_00a6d2e0) pour
 * main_thread (0x1000000) seul, fenetre 0-45 s, agregees par (seconde,
 * arg, lr) : nomme l appelant qui parcourt la liste des descripteurs.
 * Env: PS3BASE_TLS_ENTRY_PROBE=1 */
static bool thunkcall_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000000u) return false;
    const double up = logging::uptime();
    if (up >= 45.0) return false;
    const uint32_t arg = static_cast<uint32_t>(ctx.gpr[3]);
    struct TKey { int sec; uint32_t arg; uint32_t lr; bool operator<(TKey const& o) const { return std::tie(sec,arg,lr) < std::tie(o.sec,o.arg,o.lr); } };
    static std::map<TKey,unsigned long long> agg;
    static std::mutex agg_m;
    static int last_sec = -1;
    const int sec = static_cast<int>(up);
    std::lock_guard lk(agg_m);
    if (last_sec < 0) last_sec = sec;
    while (last_sec < sec) {
        for (auto& [kk,vv] : agg) {
            if (kk.sec == last_sec)
                LOG_INFO("thunkcall", "sec=%d arg=0x%08x lr=0x%08x n=%llu", kk.sec, kk.arg, kk.lr, vv);
        }
        for (auto it = agg.begin(); it != agg.end(); ) {
            if (it->first.sec <= last_sec) it = agg.erase(it); else ++it;
        }
        ++last_sec;
    }
    agg[{sec,arg,static_cast<uint32_t>(ctx.lr)}]++;
    return false;
}
/* SSX manche 270: entrees de f_00d16f64 (thunk vers f_00d17940) pour
 * main_thread (0x1000000) seul, fenetre 0-45 s, agregees par (seconde,
 * lr) : nomme ses appelants reels chez nous. Env: PS3BASE_TLS_ENTRY_PROBE=1 */
static bool thunk2_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000000u) return false;
    const double up = logging::uptime();
    if (up >= 45.0) return false;
    struct UKey { int sec; uint32_t lr; bool operator<(UKey const& o) const { return std::tie(sec,lr) < std::tie(o.sec,o.lr); } };
    static std::map<UKey,unsigned long long> agg;
    static std::mutex agg_m;
    static int last_sec = -1;
    const int sec = static_cast<int>(up);
    std::lock_guard lk(agg_m);
    if (last_sec < 0) last_sec = sec;
    while (last_sec < sec) {
        for (auto& [kk,vv] : agg) {
            if (kk.sec == last_sec)
                LOG_INFO("thunk2", "sec=%d lr=0x%08x n=%llu", kk.sec, kk.lr, vv);
        }
        for (auto it = agg.begin(); it != agg.end(); ) {
            if (it->first.sec <= last_sec) it = agg.erase(it); else ++it;
        }
        ++last_sec;
    }
    agg[{sec,static_cast<uint32_t>(ctx.lr)}]++;
    return false;
}
/* SSX manche 273: entrees des deux boucles de parcours f_00d1645c et
 * f_00d16668 pour main_thread (0x1000000) seul, fenetre 0-45 s, agregees
 * par (seconde, fn) : cadence reelle des scans de liste (manche 272).
 * Env: PS3BASE_TLS_ENTRY_PROBE=1 */
static bool scanloop_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000000u) return false;
    const double up = logging::uptime();
    if (up >= 45.0) return false;
    const uint32_t fn = static_cast<uint32_t>(ctx.lr);
    /* Manche 281: a lr 0x16ecc4 (site d appel direct de f_0016ec4c vers
     * f_00d16668), [sp+304] est le lr d entree sauvegarde par le prologue
     * de f_0016ec4c = appelant indirect reel (aucun direct, manche 276).
     * Une seule garde par adresse (add_guard ecrase), donc ce meme garde
     * compte ET lit la pile. */
    if (fn == 0x0016ecc4u) {
        const uint32_t sp = static_cast<uint32_t>(ctx.gpr[1]);
        auto rd64lo2 = [](uint32_t ea) { return ea && vm::range_mapped(ea, 8) ? vm::read32(ea) : 0xdeadbeefu; };
        static std::atomic<int> stk_n{0};
        if (stk_n.fetch_add(1) < 40)
            LOG_INFO("ec4cstack", "t=%.3f caller_lr=0x%08x arg_saved=0x%08x sp=0x%08x r3=0x%08x", up, rd64lo2(sp + 304), rd64lo2(sp + 232), sp, static_cast<uint32_t>(ctx.gpr[3]));
    }
    struct SKey { int sec; uint32_t fn; bool operator<(SKey const& o) const { return std::tie(sec,fn) < std::tie(o.sec,o.fn); } };
    static std::map<SKey,unsigned long long> agg;
    static std::mutex agg_m;
    static int last_sec = -1;
    const int sec = static_cast<int>(up);
    std::lock_guard lk(agg_m);
    if (last_sec < 0) last_sec = sec;
    while (last_sec < sec) {
        for (auto& [kk,vv] : agg) {
            if (kk.sec == last_sec)
                LOG_INFO("scanloop", "sec=%d fn=0x%08x n=%llu", kk.sec, kk.fn, vv);
        }
        for (auto it = agg.begin(); it != agg.end(); ) {
            if (it->first.sec <= last_sec) it = agg.erase(it); else ++it;
        }
        ++last_sec;
    }
    agg[{sec,fn}]++;
    return false;
}
/* SSX manche 277: entrees de f_0016ec4c (appelant des deux boucles de
 * parcours, aucun appelant direct dans le lift manche 276) pour
 * main_thread (0x1000000) seul, fenetre 0-45 s, agregees par (seconde,
 * lr) : nomme l appel indirect reel. Env: PS3BASE_TLS_ENTRY_PROBE=1 */
static bool ec4c_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000000u) return false;
    const double up = logging::uptime();
    if (up >= 45.0) return false;
    struct EKey { int sec; uint32_t lr; bool operator<(EKey const& o) const { return std::tie(sec,lr) < std::tie(o.sec,o.lr); } };
    static std::map<EKey,unsigned long long> agg;
    static std::mutex agg_m;
    static int last_sec = -1;
    const int sec = static_cast<int>(up);
    std::lock_guard lk(agg_m);
    if (last_sec < 0) last_sec = sec;
    while (last_sec < sec) {
        for (auto& [kk,vv] : agg) {
            if (kk.sec == last_sec)
                LOG_INFO("ec4c", "sec=%d lr=0x%08x n=%llu", kk.sec, kk.lr, vv);
        }
        for (auto it = agg.begin(); it != agg.end(); ) {
            if (it->first.sec <= last_sec) it = agg.erase(it); else ++it;
        }
        ++last_sec;
    }
    agg[{sec,static_cast<uint32_t>(ctx.lr)}]++;
    return false;
}
/* SSX manche 286/287: entrees des sept fonctions hotes qui appellent
 * f_00a6c978 pour main (manche 285 : quatre s arretent apres sec4).
 * Agregees par (seconde, fonction, thread, lr, r4) : le lr a l entree est
 * l adresse de retour de l invocateur (appel indirect, table OPD), donc
 * il nomme le site qui appelle ; r4 est le second argument du job/callback
 * (identifiant de type). Flush partage entre toutes les fonctions, donc
 * une fonction appelee une seule fois est quand meme journalisee.
 * Les adresses sont celles des sites mesures, pas des chaines d appel.
 * Environment: PS3BASE_TLS_ENTRY_PROBE=1 */
struct ProdKey {
    int sec; unsigned id; uint32_t th; uint32_t lr; uint32_t r4;
    bool operator<(ProdKey const& o) const {
        return std::tie(sec,id,th,lr,r4) < std::tie(o.sec,o.id,o.th,o.lr,o.r4);
    }
};
static std::map<ProdKey,unsigned long long> g_prod_agg;
static std::mutex g_prod_m;
static int g_prod_last = -1;
template<unsigned ID>
static bool producer_entry_probe(ppu::Context& ctx) {
    const double up = logging::uptime();
    if (up >= 45.0) return false;
    const int sec = static_cast<int>(up);
    std::lock_guard lk(g_prod_m);
    if (g_prod_last < 0) g_prod_last = sec;
    while (g_prod_last < sec) {
        for (auto& [kk,vv] : g_prod_agg) {
            if (kk.sec == g_prod_last)
                LOG_INFO("producer", "sec=%d fn=%u th=0x%x lr=0x%08x r4=0x%08x n=%llu",
                         kk.sec, kk.id, kk.th, kk.lr, kk.r4, vv);
        }
        for (auto it = g_prod_agg.begin(); it != g_prod_agg.end(); ) {
            if (it->first.sec <= g_prod_last) it = g_prod_agg.erase(it); else ++it;
        }
        ++g_prod_last;
    }
    g_prod_agg[{sec,ID,ctx.thread_id,static_cast<uint32_t>(ctx.lr),static_cast<uint32_t>(ctx.gpr[4])}]++;
    return false;
}
/* SSX manche 208: entrees des fonctions qui posent l etat de la tache
 * EA 0x13aa3f18 (f_00a6be54 set-state lr a6be7c, f_00a6b96c set-4 lr
 * a6b9ac), filtrees sur arg==0x13aa3f18, fenetre 0-45 s, agregees par
 * (seconde, thread, fonction, argvaleur r4/r5) -- aucun log par appel.
 * A l entree : be54 r3=objet dest, r4=valeur d etat ; b96c r3=objet,
 * r5=valeur comparee a 5. Environment: PS3BASE_TLS_ENTRY_PROBE=1 */
static bool taskobj_probe(ppu::Context& ctx) {
    const double up = logging::uptime();
    if (up >= 45.0) return false;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    const uint32_t pc = static_cast<uint32_t>(ctx.cia);
    /* ctx.cia n est pas fiable a l entree de garde (manches 273/209 : il
     * peut designer l appelant). Le site d appel est le lr : be54 a trois
     * sites connus (a6d14c/a6e58c/a6ead4), b96c trois autres. */
    const bool is_be54 = (ctx.lr == 0xa6d14cu || ctx.lr == 0xa6e58cu || ctx.lr == 0xa6ead4u);
    const bool is_b96c = (ctx.lr == 0xa6bb34u || ctx.lr == 0xa6e528u || ctx.lr == 0xa6ed3cu);
    const uint32_t val = is_be54 ? static_cast<uint32_t>(ctx.gpr[4]) : static_cast<uint32_t>(ctx.gpr[5]);
    /* b96c est appelee aussi sur d autres objets (verrous/queues) : ne
     * compter une pose 4 que si l objet porte encore l etat 2, seul cas
     * d une vraie transition 2->4 d une tache. */
    bool count4 = false;
    if (is_b96c) {
        const uint32_t ea = obj + 40;
        if (vm::range_mapped(ea, 4))
            count4 = (((vm::read32(ea) >> 28) & 0xfu) == 2u);
    }
    /* SSX manche 284/287: debit global des poses d etat (plusieurs adresses
     * d objet, pas seulement 0x13aa3f18) pour Load/Unpack/Translate/main.
     * be54 pose 0/1/2 (valeur en r4), b96c pose la fin de tache 4 (manche
     * 283) : les deux sont comptes ici pour voir si le 2->4 tient le debit.
     * add_guard n accepte qu une garde par adresse : la sonde setstate est
     * fusionnee ici car taskobj_probe est enregistree apres elle. */
    if (is_be54 || count4) {
        const uint32_t th = ctx.thread_id;
        if (th == 0x100000cu || th == 0x100000du || th == 0x100000eu || th == 0x1000000u) {
            struct SKey { int sec; uint32_t th; uint32_t val; bool operator<(SKey const& o) const { return std::tie(sec,th,val) < std::tie(o.sec,o.th,o.val); } };
            static std::map<SKey,unsigned long long> sagg;
            static std::mutex sagg_m;
            static int slast_sec = -1;
            const int sec = static_cast<int>(up);
            std::lock_guard slk(sagg_m);
            if (slast_sec < 0) slast_sec = sec;
            while (slast_sec < sec) {
                for (auto& [kk,vv] : sagg) {
                    if (kk.sec == slast_sec)
                        LOG_INFO("setstate", "sec=%d th=0x%x val=%u n=%llu", kk.sec, kk.th, kk.val, vv);
                }
                for (auto it = sagg.begin(); it != sagg.end(); ) {
                    if (it->first.sec <= slast_sec) it = sagg.erase(it); else ++it;
                }
                ++slast_sec;
            }
            sagg[{sec,th,count4 ? 4u : (val & 0xfu)}]++;
        }
    }
    if (obj != 0x13aa3f18u) return false;
    struct TKey { int sec; uint32_t th; uint32_t fn; uint32_t val; bool operator<(TKey const& o) const { return std::tie(sec,th,fn,val) < std::tie(o.sec,o.th,o.fn,o.val); } };
    static std::map<TKey,unsigned long long> agg;
    static std::mutex agg_m;
    static int last_sec = -1;
    const int sec = static_cast<int>(up);
    std::lock_guard lk(agg_m);
    if (last_sec < 0) last_sec = sec;
    while (last_sec < sec) {
        for (auto& [kk,vv] : agg) {
            if (kk.sec == last_sec)
                LOG_INFO("taskobj", "sec=%d th=0x%x fn=0x%08x val=0x%08x n=%llu", kk.sec, kk.th, kk.fn, kk.val, vv);
        }
        for (auto it = agg.begin(); it != agg.end(); ) {
            if (it->first.sec <= last_sec) it = agg.erase(it); else ++it;
        }
        ++last_sec;
    }
    agg[{sec,ctx.thread_id,pc,val}]++;
    return false;
}
/* SSX round 120: entry of f_005a2a14, the caller whose indirect call
 * (lr 0x5a2ad4) guards the sceNpLookupInit+sceNpManagerGetStatus site that
 * our FGGameSim executes and RPCS3 never does (round 119 diff). At entry
 * r3 is the site object; the indirect chain is read from [obj+1648] here,
 * before f_0022e274 runs. Filter FGGameSim only, emit on chain change.
 * Environment: PS3BASE_NPGATE_PROBE=1 */
static bool npgate_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000014u) return false;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    auto rd = [&](uint32_t base, uint32_t off) {
        return (base && vm::range_mapped(base + off, 4)) ? vm::read32(base + off) : 0xdeadbeefu;
    };
    const uint32_t p1648 = rd(obj, 1648);
    const uint32_t s0 = rd(p1648, 0);
    const uint32_t s8 = rd(s0, 8);
    const uint32_t ctr = rd(s8, 0);
    static uint32_t last_obj = 0xffffffffu, last_ctr = 0xffffffffu;
    if (obj == last_obj && ctr == last_ctr) return false;
    last_obj = obj;
    last_ctr = ctr;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    LOG_INFO("npgate", "#%d th=0x%x lr=0x%08x obj=0x%08x [obj+1648]=0x%08x [+0]=0x%08x [+8]=0x%08x ctr=0x%08x",
             k, ctx.thread_id, static_cast<uint32_t>(ctx.lr), obj, p1648, s0, s8, ctr);
    return false;
}

/* SSX round 125: entry of f_00c32ccc, the function whose cascade calls
 * sys_net_initialize_network_ex on our FGGameSim and is never entered on
 * RPCS3's FGGameSim (rounds 121-124). At entry lr names the caller among
 * 0x5a309c / 0x9ef960 / 0xb75bdc. Filter FGGameSim only, emit on lr change.
 * Environment: PS3BASE_NPGATE_PROBE=1 (same gate as npgate above) */
static bool netchain_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000014u) return false;
    const uint32_t lr = static_cast<uint32_t>(ctx.lr);
    static uint32_t last_lr = 0xffffffffu;
    if (lr == last_lr) return false;
    last_lr = lr;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    const uint32_t glob = vm::range_mapped(0x1af0f68u, 4) ? vm::read32(0x1af0f68u) : 0xdeadbeefu;
    LOG_INFO("netchain", "#%d th=0x%x lr=0x%08x r3=0x%08x r4=0x%08x glob3944=0x%08x",
             k, ctx.thread_id, lr, static_cast<uint32_t>(ctx.gpr[3]),
             static_cast<uint32_t>(ctx.gpr[4]), glob);
    return false;
}

/* SSX round 134: entry of f_00f87cd4, the Lua lock wrapper whose
 * get_id/lock loop FGGameSim repeats after LoadModule(0x16) instead of
 * reaching the Lua syscall in f_00f86f84 (rounds 132-133). At entry
 * r3 is the lock object: [obj+0]=counter, [obj+8]=owner thread id.
 * Filter FGGameSim only, emit on (obj,counter,owner) change.
 * Environment: PS3BASE_NPGATE_PROBE=1 (same gate as npgate above) */
static bool lualock_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000014u) return false;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    auto rd32 = [&](uint32_t ea) { return (ea && vm::range_mapped(ea, 4)) ? vm::read32(ea) : 0xdeadbeefu; };
    auto rd64 = [&](uint32_t ea) { return (ea && vm::range_mapped(ea, 8)) ? static_cast<uint32_t>(vm::read64(ea)) : 0xdeadbeefu; };
    const uint32_t cnt = rd32(obj);
    const uint32_t own = rd64(obj + 8);
    static uint32_t last_obj = 0xffffffffu, last_cnt = 0xffffffffu, last_own = 0xffffffffu;
    if (obj == last_obj && cnt == last_cnt && own == last_own) return false;
    last_obj = obj; last_cnt = cnt; last_own = own;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    LOG_INFO("lualock", "#%d th=0x%x lr=0x%08x obj=0x%08x [obj+0]=0x%08x [obj+8]=0x%08x r4=0x%08x",
             k, ctx.thread_id, static_cast<uint32_t>(ctx.lr), obj, cnt, own,
             static_cast<uint32_t>(ctx.gpr[4]));
    return false;
}

/* SSX round 137: same gate, also walk the full guest stack at the first
 * lualock entries so the looping caller above f_00f775f4 is named (the
 * fs parent f_00f6bc80 is never entered on our FGGameSim, rounds 135-136).
 * Environment: PS3BASE_NPGATE_PROBE=1 */
static bool lualock_stack_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000014u) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 4) return false;
    std::string bt;
    char b[40];
    std::snprintf(b, sizeof b, "lr %08x", static_cast<uint32_t>(ctx.lr));
    bt += b;
    uint32_t sp = static_cast<uint32_t>(ctx.gpr[1]);
    for (int i = 0; i < 48 && sp && vm::range_mapped(sp, 24); i++) {
        const uint32_t next = static_cast<uint32_t>(vm::read64(sp));
        if (!next || next <= sp || !vm::range_mapped(next, 24)) break;
        const uint32_t flr = static_cast<uint32_t>(vm::read64(next + 16));
        std::snprintf(b, sizeof b, " %08x", flr);
        bt += b;
        sp = next;
    }
    LOG_INFO("lualockstack", "#%d th=0x%x r3=0x%08x stack:%s", k, ctx.thread_id,
             static_cast<uint32_t>(ctx.gpr[3]), bt.c_str());
    return false;
}
/* SSX round 126: full guest stack at the sys_net_initialize_network_ex
 * import, captured through its tap (args + result, live thread context).
 * The back-chain walk ([r1] next frame, LR at [next+16]) is the same walk
 * guest_backtrace already uses; here it is taken at the exact import the
 * round 123-125 diff isolated, so one RPCS3 pass can breakpoint every
 * call site of the chain. Environment: PS3BASE_NETSTACK=1 */
static void netstack_tap(const uint64_t* args, uint64_t result) {
    (void)args; (void)result;
    static std::atomic<int> n{0};
    if (n.fetch_add(1, std::memory_order_relaxed) >= 4) return;
    guest::Thread* t = guest::current();
    if (!t || t->id != 0x1000014u) return;
    std::string bt;
    char b[40];
    std::snprintf(b, sizeof b, "lr %08x", static_cast<uint32_t>(t->ctx.lr));
    bt += b;
    uint32_t sp = static_cast<uint32_t>(t->ctx.gpr[1]);
    for (int i = 0; i < 48 && sp && vm::range_mapped(sp, 24); i++) {
        const uint32_t next = static_cast<uint32_t>(vm::read64(sp));
        if (!next || next <= sp || !vm::range_mapped(next, 24)) break;
        const uint32_t flr = static_cast<uint32_t>(vm::read64(next + 16));
        std::snprintf(b, sizeof b, " %08x", flr);
        bt += b;
        sp = next;
    }
    LOG_INFO("netstack", "th=0x%x r1=0x%08x ret=0x%llx stack:%s", t->id,
             static_cast<uint32_t>(t->ctx.gpr[1]),
             static_cast<unsigned long long>(result), bt.c_str());
}
static hle::TapReg netstack_reg("sys_net", "sys_net_initialize_network_ex", netstack_tap);

/* SSX round 139: entries of the linear chain in f_00f62310 (lock ->
 * f_00f6ba90 -> fs parent f_00f6bc80, rounds 137-138). Name which link
 * never runs or returns without calling on our FGGameSim. Filter
 * FGGameSim only, emit on (site,args) change, capped.
 * Environment: PS3BASE_NPGATE_PROBE=1 (same gate as npgate above) */
static bool luaentry_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000014u) return false;
    const uint32_t pc = static_cast<uint32_t>(ctx.cia);
    static uint32_t last3 = 0xffffffffu, last4 = 0xffffffffu, last5 = 0xffffffffu, last6 = 0xffffffffu;
    const uint32_t a3 = static_cast<uint32_t>(ctx.gpr[3]);
    const uint32_t a4 = static_cast<uint32_t>(ctx.gpr[4]);
    const uint32_t a5 = static_cast<uint32_t>(ctx.gpr[5]);
    const uint32_t a6 = static_cast<uint32_t>(ctx.gpr[6]);
    if (a3 == last3 && a4 == last4 && a5 == last5 && a6 == last6) return false;
    last3 = a3; last4 = a4; last5 = a5; last6 = a6;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 40) return false;
    LOG_INFO("luaentry", "#%d th=0x%x pc=0x%08x lr=0x%08x r3=0x%08x r4=0x%08x r5=0x%08x r6=0x%08x",
             k, ctx.thread_id, pc, static_cast<uint32_t>(ctx.lr), a3, a4, a5, a6);
    return false;
}
/* SSX manche 160: entree de f_003ad748, corps des deux threads anonymes
 * crees par FGGameSim. Logge les champs du descripteur (r3=arg) que le
 * corps lit : [arg+0] (objet des deux appels indirects), [arg+4] (file
 * passee a l attente syscall 107 dans f_0045c9a4), [arg+16]/[arg+28]
 * (pairesse OPD des appels lr 3ad7dc/3ad808), [arg+24] (bit arme au
 * demarrage). Filtre : seulement ces deux threads (ids 0x1000018/19),
 * emission sur changement du tuple, cap 20.
 * Environment: PS3BASE_NPGATE_PROBE=1 (same gate as luaentry above) */
static bool anondesc_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000018u && ctx.thread_id != 0x1000019u) return false;
    const uint32_t arg = static_cast<uint32_t>(ctx.gpr[3]);
    auto rd = [&](uint32_t off) {
        return (arg && vm::range_mapped(arg + off, 4)) ? vm::read32(arg + off) : 0xdeadbeefu;
    };
    const uint32_t v0 = rd(0), v4 = rd(4), v16 = rd(16), v24 = rd(24), v28 = rd(28);
    /* Etat separe par thread (manche 163) : le tuple global masquait le
     * second anonyme derriere le premier. */
    static uint32_t last18[5] = {0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu};
    static uint32_t last19[5] = {0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu};
    uint32_t* last = (ctx.thread_id == 0x1000018u) ? last18 : last19;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 40) return false;
    if (v0 == last[0] && v4 == last[1] && v16 == last[2] && v24 == last[3] && v28 == last[4]) return false;
    last[0] = v0; last[1] = v4; last[2] = v16; last[3] = v24; last[4] = v28;
    LOG_INFO("anondesc", "#%d th=0x%x lr=0x%08x arg=0x%08x [+0]=0x%08x [+4]=0x%08x [+16]=0x%08x [+24]=0x%08x [+28]=0x%08x", k, ctx.thread_id, static_cast<uint32_t>(ctx.lr), arg, v0, v4, v16, v24, v28);
    return false;
}
/* SSX manche 172: predicat de l attente des anonymes (f_003ac97c,
 * syscall 107, lr 3aca20). A son entree, r4 pointe le descripteur
 * source : compteurs lus par le lift = attendu = [[r4+16]+16],
 * drapeau = octet [[[r4+16]+16]+4], actuel = [[[r4+16]+16]+8]
 * (+ le compteur [desc+16] lui-meme). Filtre : seuls les anonymes
 * (ids 0x1000018/19), emission sur changement, cap 30.
 * Environment: PS3BASE_NPGATE_PROBE=1 */
static bool condpred_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000018u && ctx.thread_id != 0x1000019u) return false;
    const uint32_t src = static_cast<uint32_t>(ctx.gpr[4]);
    auto rd32 = [&](uint32_t ea) {
        return (ea && vm::range_mapped(ea, 4)) ? vm::read32(ea) : 0xdeadbeefu;
    };
    auto rd8 = [&](uint32_t ea) {
        return (ea && vm::range_mapped(ea, 1)) ? vm::ptr(ea)[0] : 0xffu;
    };
    const uint32_t d16 = rd32(src + 16);
    const uint32_t attendu = d16 ? rd32(d16 + 16) : 0xdeadbeefu;
    const uint32_t flag = d16 ? rd8(d16 + 4) : 0xffu;
    const uint32_t actuel = d16 ? rd32(d16 + 16) : 0xdeadbeefu;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 30) return false;
    LOG_INFO("condpred", "#%d th=0x%x lr=0x%08x src=0x%08x desc16=0x%08x attendu=0x%08x drapeau=0x%02x actuel=0x%08x r3=0x%08x r5=0x%08x", k, ctx.thread_id, static_cast<uint32_t>(ctx.lr), src, d16, attendu, flag, actuel, static_cast<uint32_t>(ctx.gpr[3]), static_cast<uint32_t>(ctx.gpr[5]));
    return false;
}
/* SSX manche 178: compte les entrees des deux wrappers du compteur
 * de la cond des anonymes : f_003f3c08 (0->1, lr du store 003f3c5c)
 * et f_003acb10 (1->0 a l entree de f_003ac97c). Tous threads, cap
 * par fonction, pour comparer le nombre d appels avant chaque
 * entree d anonyme a RPCS3 (2 paires 0->1->0 avant les stats).
 * Environment: PS3BASE_NPGATE_PROBE=1 */
static bool ctrwrap_inc_probe(ppu::Context& ctx) {
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 60)
        LOG_INFO("ctrwrap", "inc #%d th=0x%x lr=0x%08x r3=0x%08x r4=0x%08x r5=0x%08x", k, ctx.thread_id, static_cast<uint32_t>(ctx.lr), static_cast<uint32_t>(ctx.gpr[3]), static_cast<uint32_t>(ctx.gpr[4]), static_cast<uint32_t>(ctx.gpr[5]));
    return false;
}
static bool ctrwrap_dec_probe(ppu::Context& ctx) {
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 60)
        LOG_INFO("ctrwrap", "dec #%d th=0x%x lr=0x%08x r3=0x%08x r4=0x%08x r5=0x%08x", k, ctx.thread_id, static_cast<uint32_t>(ctx.lr), static_cast<uint32_t>(ctx.gpr[3]), static_cast<uint32_t>(ctx.gpr[4]), static_cast<uint32_t>(ctx.gpr[5]));
    return false;
}
/* SSX manche 182: entrees de l emetteur FG (f_003f2a40) et de son
 * appelant (f_003f2bd0), filtree FGGameSim seulement. Logge les
 * conditions lues dans le lift : pour f_003f2bd0 r4arg et
 * [[r3+12]+44] ; pour f_003f2a40 octet [r3+60], [r3+16], tete de
 * file [r3+24]. Cap 80 par fonction.
 * Environment: PS3BASE_NPGATE_PROBE=1 */
static bool emitgate_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000014u) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 80) return false;
    const uint32_t r3 = static_cast<uint32_t>(ctx.gpr[3]);
    const uint32_t r4 = static_cast<uint32_t>(ctx.gpr[4]);
    auto rd32 = [&](uint32_t ea) {
        return (ea && vm::range_mapped(ea, 4)) ? vm::read32(ea) : 0xdeadbeefu;
    };
    auto rd8 = [&](uint32_t ea) {
        return (ea && vm::range_mapped(ea, 1)) ? vm::ptr(ea)[0] : 0xffu;
    };
    const uint32_t pc = static_cast<uint32_t>(ctx.cia);
    if (pc == 0x003f2a40u) {
        LOG_INFO("emitgate", "in #%d lr=0x%08x obj=0x%08x b60=0x%02x c16=0x%08x tete24=0x%08x arg4=0x%08x", k, static_cast<uint32_t>(ctx.lr), r3, rd8(r3 + 60), rd32(r3 + 16), rd32(r3 + 24), r4);
    } else {
        const uint32_t o12 = rd32(r3 + 12);
        const uint32_t c44 = o12 ? rd32(o12 + 44) : 0xdeadbeefu;
        LOG_INFO("emitgate", "bd0 #%d lr=0x%08x obj=0x%08x r4=0x%08x plus12=0x%08x plus44=0x%08x b60=0x%02x", k, static_cast<uint32_t>(ctx.lr), r3, r4, o12, c44, rd8(r3 + 60));
    }
    return false;
}
/* SSX manche 184: entrees de f_003b5ff0 (appelant indirect de
 * f_003f2bd0 via OPD lu dans [r3+24]), filtree FGGameSim.
 * A l entree : obj=r3 d origine, arg=r4 d origine ; condition du
 * lift = [obj+24] != 0, cible = [[[obj+24]+8]+0] (code),
 * TOC = [[[obj+24]+8]+4]. Cap 500 (appels rares dans run182).
 * Environment: PS3BASE_NPGATE_PROBE=1 */
static bool bd0caller_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000014u) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 500) return false;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    const uint32_t arg = static_cast<uint32_t>(ctx.gpr[4]);
    auto rd32 = [&](uint32_t ea) {
        return (ea && vm::range_mapped(ea, 4)) ? vm::read32(ea) : 0xdeadbeefu;
    };
    const uint32_t f24 = rd32(obj + 24);
    const uint32_t opd = f24 ? rd32(f24 + 8) : 0xdeadbeefu;
    const uint32_t codeaddr = (opd && opd != 0xdeadbeefu) ? rd32(opd + 0) : 0xdeadbeefu;
    const uint32_t tocaddr = (opd && opd != 0xdeadbeefu) ? rd32(opd + 4) : 0xdeadbeefu;
    LOG_INFO("bd0caller", "#%d lr=0x%08x obj=0x%08x arg=0x%08x f24=0x%08x opd8=0x%08x code=0x%08x toc=0x%08x", k, static_cast<uint32_t>(ctx.lr), obj, arg, f24, opd, codeaddr, tocaddr);
    return false;
}
/* SSX manche 188: entrees de la chaine stat gfx (f_003ae78c ->
 * f_00456094 -> f_00f86b7c syscall 808), filtree FGGameSim.
 * A l entree de 00456094/003ae78c : r3=objet dest, r4=source
 * ([[r4+0]&~3]+8 = chemin pour 00456094). Cap 120 par site.
 * Environment: PS3BASE_NPGATE_PROBE=1 */
static bool statchain_probe(ppu::Context& ctx) {
    if (ctx.thread_id != 0x1000014u) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 120) return false;
    const uint32_t pc = static_cast<uint32_t>(ctx.cia);
    const char* what = (pc == 0x003ae78cu) ? "ae78c" : (pc == 0x00456094u) ? "456094" : "f86b7c";
    LOG_INFO("statchain", "%s #%d lr=0x%08x r3=0x%08x r4=0x%08x", what, k, static_cast<uint32_t>(ctx.lr), static_cast<uint32_t>(ctx.gpr[3]), static_cast<uint32_t>(ctx.gpr[4]));
    return false;
}
static bool loop_flag_probe(ppu::Context& ctx) {
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 12) {
        constexpr uint32_t kFlagEA = 0x01669DCCu;
        const uint8_t v = vm::range_mapped(kFlagEA, 1) ? vm::ptr(kFlagEA)[0] : 0xFFu;
        LOG_INFO("loopflag", "#%d th=0x%x flag[0x%08x]=0x%02x lr=0x%08x r3=0x%08x",
                 k, ctx.thread_id, kFlagEA, static_cast<unsigned>(v),
                 static_cast<uint32_t>(ctx.lr), static_cast<uint32_t>(ctx.gpr[3]));
    }
    return false;
}

/* PS3BASE_COPIER_PROBE=1: SSX FileCopier true entry, observation only.
 *
 * The journal entry 0x1a76d90 is an OPD slot: call_opd reads code+TOC and
 * dispatches to 0xa7f944 (measured in the EBOOT). f_00a7f944 reads the
 * work object r3 fields +16/+20/+24/+36, branches on the +24 byte, calls a
 * +36/vtable pointer, decrements +40, then f_00028518 (call_import 318).
 * The earlier guards on 0x1a7594/0x1a76c8/0x1aed38 were generic EA helpers
 * (run17-18: filtered, zero hits on FileCopier); they are kept filtered
 * below only as a cross-check and must stay silent on this thread. */
static bool copier_true_entry_probe(ppu::Context& ctx) {
    /* f_00a7f944(work object in r3): log every field it branches on. */
    const guest::Thread* self = guest::current();
    if (!self || self->name.find("FileCopier") == std::string::npos) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 16) return false;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    auto rd = [&](uint32_t off) { return (obj && vm::range_mapped(obj + off, 4)) ? vm::read32(obj + off) : 0xdeadbeefu; };
    auto rb = [&](uint32_t off) { return (obj && vm::range_mapped(obj + off, 1)) ? vm::ptr(obj + off)[0] : 0xffu; };
    const uint32_t p36 = rd(36);
    const uint32_t p16 = rd(16);
    LOG_INFO("copierprobe", "true-entry #%d th=0x%x '%s' lr=0x%08x obj=0x%08x [+8]=0x%08x [+12]=0x%08x [+16]=0x%08x [+20]=0x%08x [+24]=0x%02x [+32]=0x%08x [+36]=0x%08x [+40]=0x%08x [+44]=0x%08x p36[+0]=0x%08x p16[+0]=0x%08x p16[+8]=0x%08x",
             k, ctx.thread_id, self->name.c_str(), static_cast<uint32_t>(ctx.lr), obj,
             rd(8), rd(12), p16, rd(20), rb(24), rd(32), p36, rd(40), rd(44),
             (p36 && vm::range_mapped(p36, 4)) ? vm::read32(p36) : 0xdeadbeefu,
             (p16 && vm::range_mapped(p16, 4)) ? vm::read32(p16) : 0xdeadbeefu,
             (p16 && vm::range_mapped(p16 + 8, 4)) ? vm::read32(p16 + 8) : 0xdeadbeefu);
    return false;
}
static bool copier_branch_probe(ppu::Context& ctx) {
    /* Inside f_00a7f944: r30=work obj, r31=[obj+16]=p16. bc_cond(12,2) is true
     * iff the compared field is ZERO (ops.h:130-134: EQ bit set when equal).
     * Guards sit on the three indirect-call blocks; the one that fires names
     * the taken branch and the ctr it dispatch­es through. */
    const guest::Thread* self = guest::current();
    if (!self || self->name.find("FileCopier") == std::string::npos) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 16) return false;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[30]);
    const uint32_t p16 = static_cast<uint32_t>(ctx.gpr[31]);
    auto rd = [&](uint32_t base, uint32_t off) { return (base && vm::range_mapped(base + off, 4)) ? vm::read32(base + off) : 0xdeadbeefu; };
    LOG_INFO("copierprobe", "branch #%d th=0x%x cia=0x%08x lr=0x%08x ctr=0x%08x obj(r30)=0x%08x p16(r31)=0x%08x r3=0x%08x r4=0x%08x r5=0x%08x obj[+24]=0x%08x obj[+36]=0x%08x p16[+0]=0x%08x p16[+4]=0x%08x p16[+8]=0x%08x",
             k, ctx.thread_id, static_cast<uint32_t>(ctx.cia), static_cast<uint32_t>(ctx.lr),
             static_cast<uint32_t>(ctx.ctr), obj, p16,
             static_cast<uint32_t>(ctx.gpr[3]), static_cast<uint32_t>(ctx.gpr[4]), static_cast<uint32_t>(ctx.gpr[5]),
             rd(obj, 24), rd(obj, 36), rd(p16, 0), rd(p16, 4), rd(p16, 8));
    return false;
}
static bool sysutil_dispatch_probe(ppu::Context& ctx) {
    /* f_00028340 entry: log ctr/r3 so the bo=12 branch truth table is measured,
     * not assumed. Unfiltered but capped: this callback may be entered often. */
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 32) return false;
    const guest::Thread* self = guest::current();
    LOG_INFO("sysdispatch", "entry #%d th=0x%x '%s' lr=0x%08x ctr=0x%08x r3=%llu r4=0x%x",
             k, ctx.thread_id, self ? self->name.c_str() : "?",
             static_cast<uint32_t>(ctx.lr), static_cast<uint32_t>(ctx.ctr),
             static_cast<unsigned long long>(ctx.gpr[3]), static_cast<uint32_t>(ctx.gpr[4]));
    return false;
}
static bool copier_vtable_probe(ppu::Context& ctx) {
    /* f_00f236ac(r3=p16): r31=[r3+4] decides early return L_f236fc. */
    const guest::Thread* self = guest::current();
    if (!self || self->name.find("FileCopier") == std::string::npos) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 16) return false;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    auto rd = [&](uint32_t base, uint32_t off) { return (base && vm::range_mapped(base + off, 4)) ? vm::read32(base + off) : 0xdeadbeefu; };
    const uint32_t field4 = rd(obj, 4);
    LOG_INFO("copierprobe", "vtable236 #%d th=0x%x lr=0x%08x r3(p16)=0x%08x r4=0x%08x r5=0x%08x [+0]=0x%08x [+4]=0x%08x %s [+8]=0x%08x [+12]=0x%08x [+16]=0x%08x",
             k, ctx.thread_id, static_cast<uint32_t>(ctx.lr), obj,
             static_cast<uint32_t>(ctx.gpr[4]), static_cast<uint32_t>(ctx.gpr[5]),
             rd(obj, 0), field4, field4 == 0 ? "EARLY-RETURN" : "WORK",
             rd(obj, 8), rd(obj, 12), rd(obj, 16));
    return false;
}
static bool copier_creator_probe(ppu::Context& ctx) {
    /* Filter first, count second: run17 showed f_001a7594 is a generic EA
     * spawner called in a loop by LoopSimulation (obj 0x407ff438); the
     * FileCopier object is 0x1be55b0. Counting every call burned the whole
     * budget on the wrong thread before 3 s. */
    const uint32_t want = static_cast<uint32_t>(ctx.gpr[3]);
    const guest::Thread* self = guest::current();
    const bool is_copier = (want == 0x01be55b0u) || (self && self->name.find("FileCopier") != std::string::npos);
    if (!is_copier) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 16) return false;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    auto rd = [&](uint32_t off) { return (obj && vm::range_mapped(obj + off, 4)) ? vm::read32(obj + off) : 0xdeadbeefu; };
    LOG_INFO("copierprobe", "creator #%d th=0x%x lr=0x%08x r3(obj)=0x%08x r4=0x%08x r5=0x%08x obj[+0]=0x%08x [+4]=0x%08x [+8]=0x%08x [+16]=0x%08x [+20]=0x%08x",
             k, ctx.thread_id, static_cast<uint32_t>(ctx.lr), obj,
             static_cast<uint32_t>(ctx.gpr[4]), static_cast<uint32_t>(ctx.gpr[5]),
             rd(0), rd(4), rd(8), rd(16), rd(20));
    return false;
}

static bool copier_entry_probe(ppu::Context& ctx) {
    const uint32_t want = static_cast<uint32_t>(ctx.gpr[3]);
    const guest::Thread* self = guest::current();
    const bool is_copier = (want == 0x01be55b0u) || (self && self->name.find("FileCopier") != std::string::npos);
    if (!is_copier) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 16) return false;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    auto rd = [&](uint32_t off) { return (obj && vm::range_mapped(obj + off, 4)) ? vm::read32(obj + off) : 0xdeadbeefu; };
    LOG_INFO("copierprobe", "entry #%d th=0x%x lr=0x%08x r3(obj)=0x%08x obj[+0]=0x%08x [+4]=0x%08x [+8]=0x%08x [+16]=0x%08x [+20]=0x%08x [+24]=0x%08x",
             k, ctx.thread_id, static_cast<uint32_t>(ctx.lr), obj,
             rd(0), rd(4), rd(8), rd(16), rd(20), rd(24));
    return false;
}

static bool copier_pop_probe(ppu::Context& ctx) {
    /* f_001aed38(obj, queue, timeout=0): r3=object, r4=queue ptr, r5=timeout. */
    const guest::Thread* self = guest::current();
    if (!self || self->name.find("FileCopier") == std::string::npos) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 32) return false;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    const uint32_t q = static_cast<uint32_t>(ctx.gpr[4]);
    auto rd = [&](uint32_t base, uint32_t off) { return (base && vm::range_mapped(base + off, 4)) ? vm::read32(base + off) : 0xdeadbeefu; };
    LOG_INFO("copierprobe", "pop #%d th=0x%x lr=0x%08x obj=0x%08x q=0x%08x timeout=%lld obj[+20]=0x%08x q[+20]=0x%08x q[+24]=0x%08x",
             k, ctx.thread_id, static_cast<uint32_t>(ctx.lr), obj, q,
             static_cast<long long>(ctx.gpr[5]), rd(obj, 20), rd(q, 20), rd(q, 24));
    return false;
}
static bool cache_build_probe(ppu::Context& ctx) {
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 6) LOG_INFO("cachebuild", "#%d th=0x%x r3=0x%08x r30=0x%08x lr=0x%08x", k, ctx.thread_id,
        static_cast<uint32_t>(ctx.gpr[3]), static_cast<uint32_t>(ctx.gpr[30]), static_cast<uint32_t>(ctx.lr));
    return false;
}

static bool load_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_LOAD_PROBE") != nullptr;
    if (!on) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 200) return false;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    if (!obj || !vm::range_mapped(obj + 2924, 16)) {
        LOG_INFO("loadprobe", "obj 0x%08x unmapped lr=0x%08x", obj, static_cast<uint32_t>(ctx.lr));
        return false;
    }
    auto rd = [&](uint32_t off) { return vm::range_mapped(obj + off, 4) ? vm::read32(obj + off) : 0xdeadbeefu; };
    LOG_INFO("loadprobe", "#%d lr=0x%08x obj=0x%08x state=%u cnt=%u lim=%u thumb_size=%u thumb_ptr=0x%08x [324]=%u",
             k, static_cast<uint32_t>(ctx.lr), obj, rd(2924), rd(2928), rd(2900),
             rd(168), rd(172), rd(324));
    return false;   /* observe only */
}

/* piste 43 -- the two candidates named by piste 32, observed.
 *
 * f_002e4120 (mc_028.cpp:31505) is the thunk that calls f_002e8ae8 with the
 * hard-coded object 0xbc0000-11016 = 0xd0d4f8. f_002eeb78 is the state
 * setter called just before UserAutoLoad in thread_autoload (mc_029.cpp:4190,
 * 4215), which stores its argument into obj+324 -- the very field the state-5
 * arm of f_002eee64 tests first. If +324 is 0, the state-5 arm exits at once
 * and f_002eeae4 is never reached. Environment: PS3BASE_LOAD_PROBE=1 */
static bool load_arm_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_LOAD_PROBE") != nullptr;
    if (!on) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 60)
        LOG_INFO("loadprobe", "ARM f_002e4120 #%d lr=0x%08x r3=0x%08x", k,
                 static_cast<uint32_t>(ctx.lr), static_cast<unsigned>(ctx.gpr[3]));
    return false;
}

static bool load_setter_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_LOAD_PROBE") != nullptr;
    if (!on) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    const uint32_t val = static_cast<uint32_t>(ctx.gpr[4]);
    if (k < 60)
        LOG_INFO("loadprobe", "SETTER f_002eeb78 #%d lr=0x%08x obj=0x%08x arg=%u (state <- %u)",
                 k, static_cast<uint32_t>(ctx.lr), obj, val, val);
    return false;
}

/* piste 43 -- the ONLY writer that can put obj+2924 into state 5.
 *
 * f_002ea564 reaches L_2ea500, which stores 5 into obj+2924 -- but only when
 * gpr30 (loaded from obj+16 by the preceding call) is ZERO. If gpr30 is
 * non-zero the same block stores 8 or 9 instead, and state 5 is unreachable,
 * so f_002eee64 can never take the arm that materialises OPD 0xbbe7f8 and
 * calls f_002eeae4. This probe reports which one happens and the gate value.
 * Environment: PS3BASE_LOAD_PROBE=1 */
static bool load_advance_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_LOAD_PROBE") != nullptr;
    if (!on) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 40) return false;
    const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
    auto rd = [&](uint32_t off) { return vm::range_mapped(obj + off, 4) ? vm::read32(obj + off) : 0xdeadbeefu; };
    LOG_INFO("loadprobe", "ADVANCE f_002ea564 #%d lr=0x%08x obj=0x%08x state=%u [16]=0x%08x lim=%u cnt=%u",
             k, static_cast<uint32_t>(ctx.lr), obj, rd(2924), rd(16), rd(2900), rd(2928));
    return false;
}

/* PS3BASE_USLEEP_PROBE=1: WHO asks for a one-second sleep, forever?
 *
 * The title's main thread parks in sys_timer_usleep(1000000) with lr
 * 0x002a9180, i.e. inside f_002a9168 -- an eight-instruction wrapper that
 * multiplies its argument by 1000 and issues syscall 141. The wrapper has 70
 * call sites in the lifted tree, so the address of the wrapper says nothing
 * about which loop is spinning. This probe reports the GUEST LR (the site's
 * return address, unique per call site) and the guest thread, and separates the
 * 1000 ms requests from the 1/10/16/100 ms noise.
 *
 * It also reads, on each such request, the guest word the loop is about to
 * test, so the loop's gate is measured rather than inferred: PS3BASE_USLEEP_EA
 * names that address.
 *
 * Environment: PS3BASE_USLEEP_PROBE=1 (optional PS3BASE_USLEEP_EA=0x...) */
static uint32_t usleep_ea() {
    static const uint32_t ea = [] {
        const char* e = std::getenv("PS3BASE_USLEEP_EA");
        return e ? static_cast<uint32_t>(std::strtoul(e, nullptr, 16)) : 0u;
    }();
    return ea;
}

/* PS3BASE_WAITLOOP_PROBE=1: what does the main thread's f_010c9190 loop
 * actually read? f_010c9190 saves gpr3, reads the halfword at [gpr3+42]
 * into gpr31 (the target), then loops f_010c5cf8: word=[gpr3],
 * table = ((3<<4)&~15) + word + 64, seven halfwords at table+2..14 must
 * climb to the target for the loop to exit. Log the REAL registers at loop
 * entry so the waited addresses are measured, not derived from constants. */
static bool waitloop_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_WAITLOOP_PROBE") != nullptr;
    if (!on) return false;
    static std::atomic<int> n{0};
    static std::atomic<int> logged{0};
    static std::atomic<double> next_due{0.0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    /* Sample by uptime, not call count: the loop runs per frame, so a call
     * cap is spent in the first seconds. Keep the first few boot samples,
     * then one sample every ~20 s of uptime across the whole run. */
    const double now = logging::uptime();
    if (logged.load(std::memory_order_relaxed) >= 6) {
        double due = next_due.load(std::memory_order_relaxed);
        if (now < due) return false;
        if (!next_due.compare_exchange_weak(due, now + 20.0, std::memory_order_relaxed)) return false;
    }
    logged.fetch_add(1, std::memory_order_relaxed);
    const uint32_t g3 = static_cast<uint32_t>(ctx.gpr[3]);
    const uint32_t w0 = (g3 && vm::range_mapped(g3, 4)) ? vm::read32(g3) : 0xDEADBEEFu;
    const uint32_t derived = ((3u << 4) & 0xFFFFFFF0u) + w0 + 64u;
    const uint32_t tgt = (g3 && vm::range_mapped(g3 + 42, 2)) ? (vm::ptr(g3 + 42)[0] << 8) | vm::ptr(g3 + 43)[0] : 0xFFFFu;
    uint16_t h[7] = {0xFFFFu, 0xFFFFu, 0xFFFFu, 0xFFFFu, 0xFFFFu, 0xFFFFu, 0xFFFFu};
    if (derived && vm::range_mapped(derived + 2, 14)) {
        const uint8_t* p = vm::ptr(derived + 2);
        for (int i = 0; i < 7; i++) h[i] = static_cast<uint16_t>((p[2 * i] << 8) | p[2 * i + 1]);
    }
    const guest::Thread* t = guest::current();
    LOG_INFO("waitloop", "#%d t=%.3f th=0x%x '%s' lr=0x%08x gpr3=0x%08x word=0x%08x derived=0x%08x target[-42]=%u h=%u,%u,%u,%u,%u,%u,%u",
             k, logging::uptime(), t ? t->id : 0u, t ? t->name.c_str() : "?",
             static_cast<uint32_t>(ctx.lr), g3, w0, derived, tgt,
             unsigned(h[0]), unsigned(h[1]), unsigned(h[2]), unsigned(h[3]),
             unsigned(h[4]), unsigned(h[5]), unsigned(h[6]));
    return false;
}

/* PS3BASE_AFTERLOOP_PROBE=1: what happens right after f_010c9190 exits?
 * f_010c6988 loops while word [gpr3+4] == 0 (bc_cond 12,30 at L_10c69a8),
 * then calls import 153 twice. Sample entries sparsely by uptime with the
 * header words it waits on, so the post-loop wait is measured. */
static bool afterloop_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_AFTERLOOP_PROBE") != nullptr;
    if (!on) return false;
    static std::atomic<int> n{0};
    static std::atomic<int> logged{0};
    static std::atomic<double> next_due{0.0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    const double now = logging::uptime();
    if (logged.load(std::memory_order_relaxed) >= 6) {
        double due = next_due.load(std::memory_order_relaxed);
        if (now < due) return false;
        if (!next_due.compare_exchange_weak(due, now + 20.0, std::memory_order_relaxed)) return false;
    }
    logged.fetch_add(1, std::memory_order_relaxed);
    const uint32_t g3 = static_cast<uint32_t>(ctx.gpr[3]);
    const uint32_t w4 = (g3 && vm::range_mapped(g3 + 4, 4)) ? vm::read32(g3 + 4) : 0xDEADBEEFu;
    const uint32_t w8 = (g3 && vm::range_mapped(g3 + 8, 4)) ? vm::read32(g3 + 8) : 0xDEADBEEFu;
    const guest::Thread* t = guest::current();
    LOG_INFO("afterloop", "#%d t=%.3f th=0x%x '%s' lr=0x%08x gpr3=0x%08x w4=0x%08x w8=0x%08x calls=%d",
             k, now, t ? t->id : 0u, t ? t->name.c_str() : "?",
             static_cast<uint32_t>(ctx.lr), g3, w4, w8, k);
    return false;
}

static bool usleep_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_USLEEP_PROBE") != nullptr;
    if (!on) return false;
    const uint32_t ms = static_cast<uint32_t>(ctx.gpr[3]);
    /* Only the long sleeps: the 1 ms ticks are irrelevant noise. */
    if (ms < 500) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 240) return false;
    const uint32_t lr = static_cast<uint32_t>(ctx.lr);
    const guest::Thread* t = guest::current();
    const uint32_t ea = usleep_ea();
    std::string held;
    if (ea) {
        char b[96];
        if (vm::range_mapped(ea, 4))
            std::snprintf(b, sizeof b, " [0x%08x]=0x%08x (%u)", ea, vm::read32(ea), vm::read32(ea));
        else
            std::snprintf(b, sizeof b, " [0x%08x]=UNMAPPED", ea);
        held = b;
    }
    LOG_INFO("usleepprobe", "#%d t=%.3f th=0x%x '%s' ms=%u lr=0x%08x r1=0x%08x%s",
             k, logging::uptime(), t ? t->id : 0u, t ? t->name.c_str() : "?",
             ms, lr, static_cast<uint32_t>(ctx.gpr[1]), held.c_str());
    return false;
}

/* PS3BASE_USLEEP_SHORT: the OTHER half of the picture. The 24 ips come from ~2.6 million
 * sleeps under 300 us in 377 s, not from a long cadencer sleep; usleep_probe above keeps
 * only sleeps >= 500 ms, so it cannot see them. This names the caller of the short ones. */
static bool usleep_short_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_USLEEP_SHORT") != nullptr;
    if (!on) return false;
    const uint32_t ms = static_cast<uint32_t>(ctx.gpr[3]);
    if (ms > 1) return false;          /* only the short ones */
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 60) return false;
    const guest::Thread* t = guest::current();
    const uint32_t lr = static_cast<uint32_t>(ctx.lr);
    LOG_INFO("usleepshort", "#%d t=%.3f th=0x%x '%s' ms=%u lr=0x%08x r3=0x%llx",
             k, logging::uptime(), t ? t->id : 0u, t ? t->name.c_str() : "?",
             ms, lr, (unsigned long long)ctx.gpr[3]);
    return false;
}

/* PS3BASE_USLEEP_EA + this probe: the leaf of the 1 s idle loop.
 *
 * main_thread parks in f_00550b34 (rdr_053.cpp:24883), whose L_550c10 is an
 * UNCONDITIONAL "sleep 1000 ms; goto L_550c10" -- there is no memory word in
 * that back-edge at all. The only test that decides whether the thread enters
 * it is the return code of import 210 (sys_fs/cellFsFsync) at L_550ba0:
 *   == 0x8001002A (CELL_FS_EBADF) -> L_550bc4 -> log "simulating infinite retry"
 *                                    -> L_550c10 -> the loop
 *   == 0x8001002B                -> L_550c1c -> return normally
 * This probe reports the fd handed to cellFsFsync and the code it came back
 * with, so the leaf is a measured number rather than a reading of the branch.
 *
 * Environment: PS3BASE_FSYNC_PROBE=1 */
static bool fsync_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_FSYNC_PROBE") != nullptr;
    if (!on) return false;
    const uint32_t fd = static_cast<uint32_t>(ctx.gpr[3]);
    const guest::Thread* t = guest::current();
    LOG_INFO("fsyncprobe", "cellFsFsync(fd=%u) called from lr=0x%08x th=0x%x '%s'",
             fd, static_cast<uint32_t>(ctx.lr), t ? t->id : 0u, t ? t->name.c_str() : "?");
    /* Observe only: the syscall still runs and its own return code is what the
     * caller sees. Reading it here would mean re-implementing the handler. */
    return false;
}

/* PS3BASE_FSYNC_PROBE=1: read the return code the loop's own branch consumes.
 *
 * f_00550b34 (rdr_053.cpp:24883) is reached with 5 arguments. It calls import
 * 210 at L_550ba0, then compares the code against 0x8001002A and 0x8001002B:
 * either value falls into L_550bc4, which logs and hangs in L_550c10 forever.
 * Only a code that equals NEITHER returns. Guarding 0x550bc4 (the error arm)
 * prints the exact code that trapped this thread -- the leaf, measured. */
static bool loop_arm_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_FSYNC_PROBE") != nullptr;
    if (!on) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 16) return false;
    const guest::Thread* t = guest::current();
    LOG_INFO("loopprobe", "#%d L_550bc4 (error arm) r3=0x%08x r4=0x%08x r5=0x%08x r6=0x%08x r7=0x%08x th=0x%x '%s'",
             k, static_cast<uint32_t>(ctx.gpr[3]), static_cast<uint32_t>(ctx.gpr[4]),
             static_cast<uint32_t>(ctx.gpr[5]), static_cast<uint32_t>(ctx.gpr[6]),
             static_cast<uint32_t>(ctx.gpr[7]), t ? t->id : 0u, t ? t->name.c_str() : "?");
    return false;
}

static bool loop_import_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_FSYNC_PROBE") != nullptr;
    if (!on) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 16) return false;
    const guest::Thread* t = guest::current();
    LOG_INFO("loopprobe", "#%d L_550ba4 import-210 return r3=0x%08x th=0x%x '%s'",
             k, static_cast<uint32_t>(ctx.gpr[3]), t ? t->id : 0u, t ? t->name.c_str() : "?");
    return false;
}

/* PS3BASE_FSYNC_PROBE=1: the gate byte the loop function tests on entry, and
 * the code cellFsFsync actually handed back. Hooked at the caller's own return
 * address so the value read is the one the branch consumes. */
static bool fsync_result_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_FSYNC_PROBE") != nullptr;
    if (!on) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 32) return false;
    const uint32_t rc = static_cast<uint32_t>(ctx.gpr[3]);
    const uint32_t gate_ea = usleep_ea() ? usleep_ea() : 0x1669dccu;
    const unsigned gate = vm::range_mapped(gate_ea, 1) ? vm::ptr(gate_ea)[0] : 0xff;
    const guest::Thread* t = guest::current();
    LOG_INFO("fsyncprobe", "cellFsFsync -> 0x%08x %s (gate[0x%08x]=%u, ld8 at f_00550b34 entry) th=0x%x '%s'",
             rc, rc == 0x8001002au ? "CELL_FS_EBADF" : rc == 0x8001002bu ? "CELL_FS_EPERM?" : "",
             gate_ea, gate, t ? t->id : 0u, t ? t->name.c_str() : "?");
    return false;
}

/* PS3BASE_FSYNC_PROBE=1: the two files of the failure, read as guest strings.
 *
 * f_34010b28 is the LLE body of cellFsAllocateFileAreaWithoutZeroFill; r3 is
 * the guest path. This names the file the title wanted to allocate before it
 * started writing, so "the cache file" is a string from the title, not an
 * inference from the log line above it.
 *
 * Environment: PS3BASE_FSYNC_PROBE=1 */
static bool alloc_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_FSYNC_PROBE") != nullptr;
    if (!on) return false;
    static std::atomic<int> n{0};
    if (n.fetch_add(1) >= 8) return false;
    const uint32_t p = static_cast<uint32_t>(ctx.gpr[3]);
    std::string s;
    if (vm::range_mapped(p, 1))
        for (uint32_t i = 0; i < 256 && vm::range_mapped(p + i, 1) && vm::ptr(p)[i]; i++) s += char(vm::ptr(p)[i]);
    LOG_INFO("allocprobe", "cellFsAllocateFileAreaWithoutZeroFill(path='%s', size=0x%llx) lr=0x%08x",
             s.c_str(), static_cast<unsigned long long>(ctx.gpr[4]), static_cast<uint32_t>(ctx.lr));
    return false;
}

/* PS3BASE_FSYNC_PROBE=1: the loop function's own entry, with its arguments and
 * the byte it tests before doing anything.
 *
 * f_00550b34 (rdr_053.cpp:24883) is the function main_thread parks in. Its very
 * first act is `ld8 r7, -25140(r8)` with r8 = 0x1670000, i.e. the byte at
 * 0x01669dcc, and `cmpwi r7, 0`: non-zero goes to L_550b80 (the real work),
 * zero hangs in L_550b74 at 1000 ms per turn. Reporting r3..r7 AND that byte at
 * entry is what says which arm the thread took and with what arguments.
 *
 * Environment: PS3BASE_FSYNC_PROBE=1 */
static bool loop_entry_probe(ppu::Context& ctx) {
    static const bool on = std::getenv("PS3BASE_FSYNC_PROBE") != nullptr;
    if (!on) return false;
    static std::atomic<int> n{0};
    const int k = n.fetch_add(1, std::memory_order_relaxed);
    if (k >= 12) return false;
    const uint32_t gate_ea = 0x01669dcc;
    const unsigned gate = vm::range_mapped(gate_ea, 1) ? vm::ptr(gate_ea)[0] : 0xff;
    const guest::Thread* t = guest::current();
    LOG_INFO("loopentry", "#%d f_00550b34 th=0x%x '%s' r3=0x%08x r4=0x%08x r5=0x%08x r6=0x%08x r7=0x%08x gate[0x%08x]=%u",
             k, t ? t->id : 0u, t ? t->name.c_str() : "?",
             static_cast<uint32_t>(ctx.gpr[3]), static_cast<uint32_t>(ctx.gpr[4]),
             static_cast<uint32_t>(ctx.gpr[5]), static_cast<uint32_t>(ctx.gpr[6]),
             static_cast<uint32_t>(ctx.gpr[7]), gate_ea, gate);
    return false;
}

void init() {
    /* Everything below is title-specific: patches by guest address, job
     * intercepts, the jobsys edge, the critical-path hooks. A profile with
     * nothing to declare gets none of it, and its guest runs on the generic
     * runtime alone. This is the whole point of the seam -- the runtime must
     * not know a game name, and a foreign disc must not inherit one. */
    const game::Profile& profile = game::current();
    for (const game::AddressHook& h : profile.address_hooks()) {
        LOG_INFO("hooks", "profile '%s': hook %s at 0x%08x",
                 profile.name(), h.what, h.guest_addr);
        /* The map holds Hook* values; an address hook is a named watchpoint
         * with no code of its own, so it registers with a null Hook and the
         * name is only for the log. */
        g_hooks[h.guest_addr] = nullptr;
    }
    profile.install_ppu_shims();
    /* Force and call-trace modes need every lifted call to funnel through impl
     * so a return value can be overridden or recorded. They must still honour
     * GOWA_HOOK specs, so the flags are filled and the parse continues. */
    const bool route_all = std::getenv("PS3BASE_FORCE") || std::getenv("PS3BASE_CALL_TRACE");
    if (route_all) {
        for (uint32_t i = 0; i < ppu::hook_flag_image_count; i++) {
            const auto& im = image::images[i];
            std::memset(ppu::hook_flags[i], 1, (im.text_hi - im.text_lo + 3) / 4);
        }
        ppu::hook_impl = impl;
    }
    /* hook_impl must be non-null for hook_call to dispatch anything. Assign it
     * here AND again after the diagnostics below register their hooks: a guard
     * added after this line would otherwise never be reached, which is exactly
     * how PS3BASE_LIST_GUARD ended up inert. */
    if (!g_hooks.empty() && !ppu::hook_impl) ppu::hook_impl = impl;
    /* The list guard is generic: it observes the node pointer a walk is about to
     * pass, and needs no title-specific address beyond the text range it tests
     * against. Installed before the early return below so it also works on a run
     * that does not enable the title's other hooks.
     *
     * MEASURED BUG, fixed here: add_guard sets a hook_flags bit, but the lifted
     * code only consults hook_flags when ppu::hook_impl is non-null. hook_impl
     * was assigned ABOVE this block, while g_hooks was still empty, so with
     * PS3BASE_GAME_HOOKS unset -- which is the documented way to run this guard
     * -- the guard was installed, logged "guard installed", and never called.
     * That is why earlier runs reported "0 false alarms": it was not watching.
     * Assign it again after the guard is registered. */
    if (std::getenv("GOWA_CADENCE_PROBE")) {
        /* Qui ecrit le drapeau PAL ? Trois sites le touchent dans le code lifté de
         * cette version : 0x3e0798 le met a 1 (chemin du mode video), 0x3e2648
         * l'ecrit avec r24, 0x2b6040 le remet a 0 avec tout un bloc de drapeaux
         * d'affichage. Sans cette sonde, une bascule observee ne dit pas QUI l'a
         * faite. */
        add_guard(0x3e0798, [](ppu::Context& ctx) -> bool {
            LOG_INFO("cadwho", "0x3e0798 (pose le drapeau) th=0x%x lr=0x%08x flag(avant)=%u", ctx.thread_id,
                     static_cast<uint32_t>(ctx.lr), unsigned(vm::ptr(0xA4E89B)[0]));
            return false;
        });
        add_guard(0x3e2648, [](ppu::Context& ctx) -> bool {
            LOG_INFO("cadwho", "0x3e2648 (ecrit r24) th=0x%x lr=0x%08x r24=%llu flag(avant)=%u", ctx.thread_id,
                     static_cast<uint32_t>(ctx.lr), (unsigned long long)ctx.gpr[24], unsigned(vm::ptr(0xA4E89B)[0]));
            return false;
        });
        add_guard(0x2b6040, [](ppu::Context& ctx) -> bool {
            LOG_INFO("cadwho", "0x2b6040 (remet le bloc a 0) th=0x%x lr=0x%08x flag(avant)=%u", ctx.thread_id,
                     static_cast<uint32_t>(ctx.lr), unsigned(vm::ptr(0xA4E89B)[0]));
            return false;
        });
        add_guard(0x2b6518, [](ppu::Context& ctx) -> bool {
            LOG_INFO("cadwho", "0x2b6518 (efface via 0x3e2648) lr=0x%08x (site appelant) flag(avant)=%u",
                     static_cast<uint32_t>(ctx.lr), unsigned(vm::ptr(0xA4E89B)[0]));
            return false;
        });
        add_guard(0x2b6744, [](ppu::Context& ctx) -> bool {
            LOG_INFO("cadwho", "0x2b6744 (redispatch mode video) lr=0x%08x flag(avant)=%u",
                     static_cast<uint32_t>(ctx.lr), unsigned(vm::ptr(0xA4E89B)[0]));
            return false;
        });
        add_guard(0x3e2d08, [](ppu::Context& ctx) -> bool {
            LOG_INFO("cadwho", "0x3e2d08 (dispatch mode video) th=0x%x lr=0x%08x flag(avant)=%u", ctx.thread_id,
                     static_cast<uint32_t>(ctx.lr), unsigned(vm::ptr(0xA4E89B)[0]));
            return false;
        });
        LOG_INFO("cadwho", "writer probes armed");
    }
    if (std::getenv("PS3BASE_CACHE_PROBE")) add_guard(0x5074a4, cache_build_probe);
    if (std::getenv("PS3BASE_SYSDISPATCH_PROBE")) add_guard(0x28340, sysutil_dispatch_probe);
    if (std::getenv("PS3BASE_COPIER_PROBE")) {
        add_guard(0xa7f944, copier_true_entry_probe);
        add_guard(0xa7f9a8, copier_branch_probe);
        add_guard(0xa7f9bc, copier_branch_probe);
        add_guard(0xa7f9e8, copier_branch_probe);
        add_guard(0xf236ac, copier_vtable_probe);
        add_guard(0x1a7594, copier_creator_probe);
        add_guard(0x1a76c8, copier_entry_probe);
        add_guard(0x1aed38, copier_pop_probe);
        LOG_INFO("copierprobe", "guards installed: f_00a7f944 (true FileCopier entry), f_001a7594 (creator xcheck), f_001a76c8 (entry xcheck), f_001aed38 (pop xcheck)");
    }
    if (std::getenv("PS3BASE_LOOP_FLAG")) add_guard(0x550b34, loop_flag_probe);
    if (std::getenv("PS3BASE_TLS_ENTRY_PROBE")) {
        add_guard(0x300043c4, tls_entry_probe);
        add_guard(0x30004278, tls_pool_entry_probe);
        add_guard(0x00a6b7e0, arg40_probe);
        add_guard(0x00a6be54, setstate_probe);
        add_guard(0x00a6be54, taskobj_probe);
        add_guard(0x00a6b96c, taskobj_probe);
        add_guard(0x012eaad8, transwait_probe);
        add_guard(0x00a6ed98, unpackgate_probe);
        add_guard(0x00a70e98, unpackins_probe);
        add_guard(0x00a6d2e0, mainloop_probe);
        add_guard(0x00a6c978, thunkcall_probe);
        // f_XXX deduites du corps contenant le site, pas du wrapper le plus
        // proche (manche 286 : premier essai sur f_006f8224 = 0 entree).
        add_guard(0x006f82c0, producer_entry_probe<1>);
        add_guard(0x006f9694, producer_entry_probe<2>);
        add_guard(0x011cb180, producer_entry_probe<3>);
        add_guard(0x0022d294, producer_entry_probe<4>);
        add_guard(0x0039a894, producer_entry_probe<5>);
        add_guard(0x006f9054, producer_entry_probe<6>);
        add_guard(0x006f8c74, producer_entry_probe<7>);
        add_guard(0x00d162fc, producer_entry_probe<8>);
        LOG_INFO("producer", "guards: fn1=0x006f82c0 fn2=0x006f9694 fn3=0x011cb180 fn4=0x0022d294 fn5=0x0039a894 fn6=0x006f9054 fn7=0x006f8c74 fn8=0x00d162fc");
        add_guard(0x00d16f64, thunk2_probe);
        add_guard(0x00d1645c, scanloop_probe);
        add_guard(0x00d16668, scanloop_probe);
        add_guard(0x0016ec4c, ec4c_probe);
    }
    if (std::getenv("PS3BASE_NPGATE_PROBE")) {
        add_guard(0x005a2a14, npgate_probe);
        add_guard(0x00c32ccc, netchain_probe);
        add_guard(0x00f87cd4, lualock_probe);
        add_guard(0x00f87cd4, lualock_stack_probe);
        add_guard(0x00f62310, luaentry_probe);
        add_guard(0x00f6ba90, luaentry_probe);
        add_guard(0x00f6bc80, luaentry_probe);
        add_guard(0x003ad748, anondesc_probe);
        add_guard(0x003ac97c, condpred_probe);
        add_guard(0x003f3c08, ctrwrap_inc_probe);
        add_guard(0x003acb10, ctrwrap_dec_probe);
        add_guard(0x003f2a40, emitgate_probe);
        add_guard(0x003f2bd0, emitgate_probe);
        add_guard(0x003b5ff0, bd0caller_probe);
        add_guard(0x003ae78c, statchain_probe);
        add_guard(0x00456094, statchain_probe);
        add_guard(0x00f86b7c, statchain_probe);
    }
    if (std::getenv("PS3BASE_THREAD_PROBE")) {
        add_guard(0x533064, thread_entry_probe);
        add_guard(0x5331e0, thread_exit_probe);
        /* The call_indirect at 0x5331ac uses ctr = [ws[0]] (the work object's
         * first word). Hook the three targets the measured runs use, so
         * "the work never ran" and "the work ran and returned" are different
         * lines rather than an inference. */
        add_guard(0x27e564, work_27e564);
        add_guard(0x545d54, work_545d54);
        add_guard(0x546724, work_546724);
        add_guard(0x5339a8, loadthread_real);
        add_guard(0x54b67c, work_54b67c);
        add_guard(0x54a450, work_54a450);
        add_guard(0x54b360, work_54b360);
    }
    if (std::getenv("PS3BASE_LOAD_PROBE")) {
        add_guard(0x2eee64, load_probe);
        add_guard(0x2e4120, load_arm_probe);
        add_guard(0x2eeb78, load_setter_probe);
        if (!ppu::hook_impl) ppu::hook_impl = impl;
        for (uint32_t a : {0x2eee64u, 0x2e4120u, 0x2eeb78u}) set_hook_flag(a);
        add_guard(0x2ea564, load_advance_probe);
        set_hook_flag(0x2ea564);
        LOG_INFO("loadprobe", "probes installed: f_002eee64 (arbiter), f_002e4120 (arm), f_002eeb78 (setter), f_002ea564 (state-5 writer)");
    }
    if (std::getenv("PS3BASE_R29_PROBE")) {
        /* f_00418d18 crashes at guest 0x4ae = 1192 + 6, i.e. ld32(base, r29 + 1192) with
         * r29 = 6. Two hypotheses were reasoned about and one was refuted by measurement;
         * this probe stops the guessing. It names r29, the argument registers and the
         * caller at entry, so the source of the 6 is a value and not an idea. */
        add_guard(0x418d18, [](ppu::Context& ctx) -> bool {
            static std::atomic<int> n{0};
            const int k = n.fetch_add(1, std::memory_order_relaxed);
            if (k < 10)
                LOG_INFO("r29", "#%d f_00418d18 r29=0x%llx r3=0x%llx r31=0x%llx r1=0x%llx lr=0x%08x th=0x%x",
                         k, (unsigned long long)ctx.gpr[29], (unsigned long long)ctx.gpr[3],
                         (unsigned long long)ctx.gpr[31], (unsigned long long)ctx.gpr[1],
                         static_cast<uint32_t>(ctx.lr), ctx.thread_id);
            /* The fatal read is ld32(r31 + 16) then ld32(that + 1192). Read the source
             * HERE, at entry, so the value is named before the function can change it. */
            if (k < 3) {
                const uint32_t g31 = static_cast<uint32_t>(ctx.gpr[31]);
                if (g31 && vm::range_mapped(g31, 0x20)) {
                    LOG_INFO("r29", "  [r31+0x10] = 0x%08x   autour:", vm::read32(g31 + 16));
                    for (int i = 0; i < 8; i++)
                        LOG_INFO("r29", "    [r31+%2d] = 0x%08x", i * 4, vm::read32(g31 + i * 4));
                } else {
                    LOG_WARN("r29", "  r31=0x%08x is not mapped, the object does not exist", g31);
                }
            }
            return false;
        });
        set_hook_flag(0x418d18);
        LOG_INFO("r29", "probe armed on f_00418d18 (entry), flag=%u",
                 unsigned(ppu::hook_flag_for(0x418d18) ? *ppu::hook_flag_for(0x418d18) : 0));
    }
    if (std::getenv("GOWA_SPIN_ENTRY")) {
        /* f_000570d4 is the RenderQueue spin. The earlier dump sat in the syscall helper, two
         * calls deep, so r30/r31 there were not the ones the loop tests. This one is at the
         * function the loop lives in. */
        add_guard(0x570d4, [](ppu::Context& ctx) -> bool {
            if (ctx.thread_id != 0x1000007u) return false;
            static std::atomic<int> n{0};
            const int k = n.fetch_add(1, std::memory_order_relaxed);
            if (k < 12)
                LOG_INFO("spinentry", "#%d r26=0x%llx r27=0x%llx r28=0x%llx r29=0x%llx r30=0x%llx r31=0x%llx r3=0x%llx lr=0x%08x",
                         k, (unsigned long long)ctx.gpr[26], (unsigned long long)ctx.gpr[27],
                         (unsigned long long)ctx.gpr[28], (unsigned long long)ctx.gpr[29],
                         (unsigned long long)ctx.gpr[30], (unsigned long long)ctx.gpr[31],
                         (unsigned long long)ctx.gpr[3], (unsigned)ctx.lr);
            /* The loop reads these offsets on its object; print them all so a field that never
             * changes can be named instead of guessed. */
            const uint32_t obj = static_cast<uint32_t>(ctx.gpr[31]);
            if (obj && vm::range_mapped(obj, 0x2C0)) {
                LOG_INFO("spinentry", "  obj=0x%08x  +636=%u +637=%u +640=0x%08x +644=%u +652=0x%08x +656=%u +660=0x%08x +664=0x%08x",
                         obj, unsigned(ppu::ld8(vm::g_base, obj + 636)), unsigned(ppu::ld8(vm::g_base, obj + 637)),
                         vm::read32(obj + 640), vm::read32(obj + 644), vm::read32(obj + 652),
                         unsigned(ppu::ld8(vm::g_base, obj + 656)), vm::read32(obj + 660), vm::read32(obj + 664));
                /* Walk the call chain the caller used: obj+32 -> sub-object, +0 -> vtable,
                 * +0 -> method. If it lands on 0x570d4 the dispatch is sound and only the
                 * queue state is missing; if not, the vtable is wrong. */
                const uint32_t sub = vm::read32(obj + 32);
                const uint32_t vt = (sub && vm::range_mapped(sub, 8)) ? vm::read32(sub) : 0;
                const uint32_t fn = (vt && vm::range_mapped(vt, 8)) ? vm::read32(vt) : 0;
                LOG_INFO("spinentry", "  chain: obj+32=0x%08x vtbl=0x%08x method=0x%08x %s",
                         sub, vt, fn, fn == 0x570d4u ? "-> f_000570d4 (sound)" : "-> NOT 0x570d4");
            } else {
                LOG_WARN("spinentry", "  obj=0x%08x not mapped", obj);
            }
            return false;
        });
        set_hook_flag(0x570d4);
        LOG_INFO("spinentry", "armed on f_000570d4 entry, flag=%u",
                 unsigned(ppu::hook_flag_for(0x570d4) ? *ppu::hook_flag_for(0x570d4) : 0));
    }
    /* GOWA_HANDLERS_PROBE=1: does the title ever register its GCM handlers?
     * f_00017d88 calls cellGcmSetVBlankHandler(0x750EE8) and cellGcmSetFlipHandler(0x750EF0).
     * Neither import exists in this runtime, and no "unimplemented" line appears in any log,
     * so either the function never runs or those imports are filtered. This answers which. */
    if (std::getenv("GOWA_HANDLERS_PROBE")) {
        add_guard(0x17d88, [](ppu::Context& ctx) -> bool {
            static std::atomic<int> n{0};
            const int k = n.fetch_add(1, std::memory_order_relaxed);
            if (k < 4) LOG_WARN("handl", "f_00017d88 entered (#%d)", k + 1);
            return false;
        });
        set_hook_flag(0x17d88);
        /* The two call_import calls inside f_00017d88 are not reached: the handlers never
         * register. These mark how far down its body the run gets. 0x55a80 is the first call
         * it makes, 0x63bc28 the last one before the imports. */
        for (uint32_t addr : {0x55938u, 0x62ee88u, 0x6309b8u, 0x63bc28u}) {
            add_guard(addr, [](ppu::Context& ctx) -> bool {
                static std::atomic<int> n{0};
                const int k = n.fetch_add(1, std::memory_order_relaxed);
                if (k == 0) LOG_WARN("handl", "reached lr=0x%08x", static_cast<uint32_t>(ctx.lr));
                return false;
            });
            set_hook_flag(addr);
            const uint8_t* f = ppu::hook_flag_for(addr);
            LOG_WARN("handl", "arm 0x%08x flag=%s", addr,
                     f ? (f[0] ? "1" : "0") : "absent");
        }
        LOG_INFO("handl", "probe armed on 0x17d88, flag=%u",
                 unsigned(ppu::hook_flag_for(0x17d88) ? *ppu::hook_flag_for(0x17d88) : 0));
    }
    if (std::getenv("PS3BASE_FLAG_PROBE")) {
        /* f_0001a734 (gta_000.cpp:14375) is the ONLY writer of 0x7CD558, the byte f_00056eec
         * spins on. Measured: the byte is zero for 300 s while draw stays 0.2%, so the writer
         * either never runs or its store is lost. This says which. */
        add_guard(0x1a734, [](ppu::Context& ctx) -> bool {
            static std::atomic<int> n{0};
            const int k = n.fetch_add(1, std::memory_order_relaxed);
            if (k < 5)
                LOG_INFO("flagprobe", "#%d f_0001a734 ENTER th=0x%x lr=0x%08x",
                         k, ctx.thread_id, static_cast<uint32_t>(ctx.lr));
            return false;
        });
        set_hook_flag(0x1a734);
        LOG_INFO("flagprobe", "probe armed on f_0001a734, flag=%u",
                 unsigned(ppu::hook_flag_for(0x1a734) ? *ppu::hook_flag_for(0x1a734) : 0));
    }
    if (std::getenv("PS3BASE_WAITLOOP_PROBE")) {
        add_guard(0x10c9190, waitloop_probe);
        if (!ppu::hook_impl) ppu::hook_impl = impl;
        set_hook_flag(0x10c9190);
        LOG_INFO("waitloop", "guard installed on f_010c9190: hook_impl=%s flag=%u",
                 ppu::hook_impl ? "set" : "NULL",
                 unsigned(ppu::hook_flag_for(0x10c9190) ? *ppu::hook_flag_for(0x10c9190) : 0));
    }
    if (std::getenv("PS3BASE_AFTERLOOP_PROBE")) {
        add_guard(0x10c6988, afterloop_probe);
        if (!ppu::hook_impl) ppu::hook_impl = impl;
        set_hook_flag(0x10c6988);
        LOG_INFO("afterloop", "guard installed on f_010c6988: hook_impl=%s flag=%u",
                 ppu::hook_impl ? "set" : "NULL",
                 unsigned(ppu::hook_flag_for(0x10c6988) ? *ppu::hook_flag_for(0x10c6988) : 0));
    }
    if (std::getenv("PS3BASE_USLEEP_PROBE")) {
        /* 0x2a9168 is the title's own usleep(ms) wrapper: it multiplies r3 by
         * 1000 and issues syscall 141. Guarding the WRAPPER rather than the
         * syscall keeps this a lifted-code hook, so ctx.lr is the guest return
         * address of the site that asked for the sleep. */
        add_guard(0x2a9168, usleep_probe);
        add_guard(0x2a9168, usleep_short_probe);
        if (!ppu::hook_impl) ppu::hook_impl = impl;
        set_hook_flag(0x2a9168);
        LOG_INFO("usleepprobe", "guard installed on f_002a9168 (usleep wrapper), hook_impl=%s flag=%u",
                 ppu::hook_impl ? "set" : "NULL",
                 unsigned(ppu::hook_flag_for(0x2a9168) ? *ppu::hook_flag_for(0x2a9168) : 0));
    }
    if (std::getenv("PS3BASE_FSYNC_PROBE")) {
        /* f_3400144c is the lifted cellFsFsync: it sets r11=820 and issues the
         * syscall. f_00550b34 is the loop function; guarding it reports the fd
         * and rc at the site that branches on them. */
        add_guard(0x550b34, loop_entry_probe);
        set_hook_flag(0x550b34);
        add_guard(0x34010b28, alloc_probe);
        set_hook_flag(0x34010b28);
        add_guard(0x550ba4, loop_import_probe);
        add_guard(0x550bc4, loop_arm_probe);
        if (!ppu::hook_impl) ppu::hook_impl = impl;
        set_hook_flag(0x550ba4);
        set_hook_flag(0x550bc4);
        LOG_INFO("fsyncprobe", "guards installed: f_3400144c (cellFsFsync) and 0x550ba4 (its return site), hook_impl=%s",
                 ppu::hook_impl ? "set" : "NULL");
    }
    if (std::getenv("PS3BASE_LIST_GUARD")) {
        add_guard(0x64c044, list_guard);
        if (!ppu::hook_impl) ppu::hook_impl = impl;
        set_hook_flag(0x64c044);
        /* Prove the wiring, do not assume it: a guard that is never called and a
         * guard that is called and finds nothing are opposite results. */
        LOG_INFO("listguard", "guard installed on f_0064c044: hook_impl=%s flag=%u, node +28/+32 are checked against the text range 0x00010000..0x00ba3688",
                 ppu::hook_impl ? "set" : "NULL",
                 unsigned(ppu::hook_flag_for(0x64c044) ? *ppu::hook_flag_for(0x64c044) : 0));
    }
    /* Any hook or guard registered above needs the dispatcher, whether or not
     * the title-specific hook set is enabled. */
    if (ppu::hook_impl == nullptr) {
        bool any = !g_hooks.empty();
        for (uint32_t i = 0; i < ppu::hook_flag_image_count && !any; i++)
            for (uint32_t a = 0; a < (image::images[i].text_hi - image::images[i].text_lo + 3) / 4 && !any; a++)
                any = ppu::hook_flags[i][a] != 0;
        if (any) ppu::hook_impl = impl;
    }
    if (std::getenv("PS3BASE_GAME_HOOKS") == nullptr) return;
    if (std::getenv("GOWA_BATCH_DIAG")) std::thread(batch_diag_thread).detach();
    if (const char* h = std::getenv("GOWA_TEST_HOG")) start_hogs(h);
    if (const char* n = std::getenv("GOWA_SYMBOLS")) load_names(n);
    else load_names("../docs/re/symbols.txt");
    std::string combined = std::getenv("GOWA_HOOK") ? std::getenv("GOWA_HOOK") : "";
    const char* bb = std::getenv("GOWA_BLACKBOX");
    if (!bb) bb = "52bd7c:panic,3a2adc:ring,3a2690:ring,3a12a0:ring,3a0000:ring:p9b26ac*=0x40,39f3c4:ring,39f06c:ring,39b6f4:ring:d3=0x40";
    if (*bb && std::string(bb) != "0") combined += (combined.empty() ? "" : ",") + std::string(bb);
    const char* spec = combined.c_str();
    if (!*spec) {
        install_patches();
        install_ppujobs();
        install_jobsys_edge();
        install_critpath();
        if (!g_hooks.empty()) ppu::hook_impl = impl;
        return;
    }
    if (const char* m = std::getenv("GOWA_HOOK_MAX")) g_max = static_cast<uint32_t>(std::atoi(m));
    if (const char* a = std::getenv("GOWA_HOOK_AT")) g_at = std::atof(a);
    g_count_only = std::getenv("GOWA_HOOK_COUNT") != nullptr;
    std::string all(spec);
    size_t pos = 0;
    while (pos <= all.size()) {
        size_t comma = all.find(',', pos);
        std::string item = all.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
        pos = comma == std::string::npos ? all.size() + 1 : comma + 1;
        if (item.empty()) continue;
        std::vector<std::string> parts;
        size_t p = 0;
        while (true) {
            size_t c = item.find(':', p);
            parts.push_back(item.substr(p, c == std::string::npos ? std::string::npos : c - p));
            if (c == std::string::npos) break;
            p = c + 1;
        }
        uint32_t addr = 0;
        for (auto& [a, nm] : g_names) {
            if (nm == parts[0]) addr = a;
        }
        if (!addr) addr = static_cast<uint32_t>(std::strtoul(parts[0].c_str() + (parts[0].rfind("f_", 0) == 0 ? 2 : 0), nullptr, 16));
        if (!addr || !ppu::hook_flag_for(addr)) {
            LOG_WARN("hook", "bad hook '%s'", item.c_str());
            continue;
        }
        if (g_hooks.count(addr)) continue;
        Hook* h = new Hook;
        h->addr = addr;
        for (size_t i = 1; i < parts.size(); i++) {
            if (parts[i] == "ring") h->ring = true;
            else if (parts[i] == "panic") h->panic = true;
            else if (parts[i].size() > 2 && parts[i][0] == 'd') {
                size_t eq = parts[i].find('=');
                int reg = std::atoi(parts[i].substr(1, eq - 1).c_str());
                uint32_t len = eq == std::string::npos ? 0x40 : static_cast<uint32_t>(std::strtoul(parts[i].c_str() + eq + 1, nullptr, 0));
                if (reg >= 0 && reg < 32) h->dumps.push_back({reg, len});
            } else if (parts[i].size() > 2 && parts[i][0] == 'p') {
                size_t eq = parts[i].find('=');
                std::string a = parts[i].substr(1, eq == std::string::npos ? std::string::npos : eq - 1);
                int derefs = 1;
                while (!a.empty() && a.back() == '*') {
                    derefs++;
                    a.pop_back();
                }
                uint32_t ptr = static_cast<uint32_t>(std::strtoul(a.c_str(), nullptr, 16));
                uint32_t len = eq == std::string::npos ? 0x40 : static_cast<uint32_t>(std::strtoul(parts[i].c_str() + eq + 1, nullptr, 0));
                h->dumps.push_back({-1, len, ptr, derefs});
            }
        }
        g_hooks[addr] = h;
        set_hook_flag(addr);
        if (!h->ring && !h->panic) LOG_INFO("hook", "hooked %s at 0x%08x", name_of(addr).c_str(), addr);
    }
    install_patches();
    install_ppujobs();
    install_jobsys_edge();
    install_critpath();
    if (g_hooks.empty()) return;
    ppu::hook_impl = impl;
    if (g_count_only) std::thread(summary_thread).detach();
}

}
