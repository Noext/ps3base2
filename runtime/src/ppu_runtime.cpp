#include "../gpu/overlay.h"
#include "ppu/ops.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <set>
#include "runtime/critpath.h"
#include "runtime/export_link.h"
#include "runtime/hle.h"
#include "runtime/image.h"
#include "runtime/pgwrite.h"
#include "runtime/kernel.h"
#include "runtime/loader.h"
#include "runtime/log.h"
#include "runtime/var_link.h"
#include "runtime/cbwatch.h"
#include "runtime/force.h"
#include "runtime/trace.h"
#include <atomic>
#include "runtime/thread.h"
#include "runtime/stacks.h"
#include "runtime/memory.h"
#include "runtime/symbols.h"
#include "runtime/fibertrace.h"

#include <algorithm>
#include <chrono>
#include <atomic>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "syscall_table.h"

namespace lv2 {

namespace {

struct SyscallSlot {
    const char* name = nullptr;
    SyscallFn fn = nullptr;
};

SyscallSlot* table() {
    static SyscallSlot slots[1024];
    return slots;
}

std::atomic<uint8_t> g_warned[1024];

}

SyscallReg::SyscallReg(uint32_t number, const char* name, SyscallFn fn) {
    table()[number & 1023] = {name, fn};
}

const char* syscall_name(uint32_t number) {
    const char* n = table()[number & 1023].name;
    return n ? n : "?";
}

const char* spec_name(uint32_t number) {
    /* The generated table is the LV2 specification: it lists every number the
     * console dispatches, with the name the specification gives it. An
     * unimplemented number still has a name here, which is what makes the
     * ENOSYS log actionable. */
    for (unsigned i = 0; i < k_syscall_spec_count; i++)
        if (k_syscall_spec[i].num == number) return k_syscall_spec[i].name;
    return nullptr;
}

}

namespace hle {

namespace {

std::map<std::string, Fn>& registry() {
    static std::map<std::string, Fn> r;
    return r;
}

}

Reg::Reg(const char* module, const char* name, Fn fn) {
    const std::string key = std::string(module) + "::" + name;
    auto it = registry().find(key);
    if (it != registry().end() && it->second != fn) {
        /* Two translation units registered the same export. The assignment
         * below silently keeps the LAST one, so which handler a title gets
         * depends on link order: sceNpTrophyGetRequiredDiskSpace is registered
         * by sceNpTrophy.cpp (faithful) and by np.cpp (stub, writes 0), and the
         * winner decided whether GTA saw a missing TROPHY.TRP and declared the
         * disk full. Logged, not refused: refusing the second would flip the
         * winner for every existing title, which is a behaviour change that
         * needs its own measurement. */
        std::fprintf(stderr, "hle: duplicate handler for %s (%p then %p), the last one wins\n",
                     key.c_str(), (void*)it->second, (void*)fn);
        std::fflush(stderr);
    }
    registry()[key] = fn;
}

Fn find(const char* module, const char* name) {
    auto it = registry().find(std::string(module) + "::" + name);
    if (it == registry().end()) return nullptr;
    /* PS3BASE_HLE_RESOLVE: name every handler this title actually imports. An
     * import that never resolves here cannot be called at all, so this line is
     * the difference between "that stub is latent" and "that stub is dead for
     * this title". Resolution happens once per import, when a module loads, so
     * the cost is irrelevant. */
    static const bool trace = std::getenv("PS3BASE_HLE_RESOLVE") != nullptr;
    if (trace) LOG_INFO("hle", "resolved %s::%s", module, name);
    return it->second;
}

namespace {

std::map<std::string, Tap>& taps() {
    static std::map<std::string, Tap> r;
    return r;
}

}

TapReg::TapReg(const char* module, const char* name, Tap tap) {
    taps()[std::string(module) + "::" + name] = tap;
}

Tap find_tap(const char* module, const char* name) {
    auto it = taps().find(std::string(module) + "::" + name);
    return it == taps().end() ? nullptr : it->second;
}

}

#include "runtime/menu_marker.h"
std::atomic<uint32_t> g_menu_thread_creations{0};
std::atomic<uint32_t> g_ui_thread_creations{0};
namespace ppu {
/* How many times the guest created the main-menu screen thread. It is the one
 * behavioural marker specific to the menu and shared with the native reference,
 * which is why the milestone-3 log line is keyed on it. */

namespace {

struct Range {
    uint32_t lo;
    uint32_t hi;
    std::vector<Func> table;
};

std::vector<Range> g_ranges;
std::once_flag g_dispatch_once;

void build_dispatch() {
    for (uint32_t i = 0; i < image::image_count; i++) {
        g_ranges.push_back({image::images[i].text_lo, image::images[i].text_hi, std::vector<Func>((image::images[i].text_hi - image::images[i].text_lo) / 4)});
    }
    for (uint32_t i = 0; i < image::function_count; i++) {
        uint32_t a = image::functions[i].addr;
        for (auto& r : g_ranges) {
            if (a >= r.lo && a < r.hi) {
                r.table[(a - r.lo) / 4] = image::functions[i].fn;
                break;
            }
        }
    }
    /* PS3BASE_IMPORT_LIST: what this title DECLARES, independent of what it
     * calls. A symbol absent from this list cannot be reached at all, so it is
     * the static half of the question the per-call probe (PS3BASE_HLE_RESOLVE)
     * answers for the dynamic half: declared and never called is dead code for
     * this title, undeclared is unreachable however often it is called. */
    if (std::getenv("PS3BASE_IMPORT_LIST")) {
        for (uint32_t i = 0; i < image::import_count; i++) {
            const image::ImportEntry& imp = image::imports[i];
            LOG_INFO("import", "declared %s::%s nid 0x%08x",
                     imp.module ? imp.module : "?",
                     (imp.name && *imp.name) ? imp.name : "?", imp.nid);
        }
    }
}

/* getenv returns null under Emscripten without -sENV, so every PS3BASE_* knob is
 * inert in the wasm build. This probe is therefore a compile-time constant rather
 * than an environment variable: it is a diagnosis, not a runtime option, and it
 * has to work in the build that actually fails. Flip it to true to run it. */
#ifndef PS3BASE_NULL_PROBE
#define PS3BASE_NULL_PROBE 0
#endif
constexpr bool kNullProbe = PS3BASE_NULL_PROBE != 0;

/* The knobs read on the PER-IMPORT path, resolved once.
 *
 * getenv walks the environment block and compares every name, so it is not a
 * cheap test: measured on the in-game run, 50% of the main PPU thread's stack
 * samples landed in getenv, reached from call_import. The title makes tens of
 * millions of imports per second, and every one of them was asking the
 * environment whether a trace was on.
 *
 * A knob is read once, at the first import, and never changes afterwards --
 * which is what every other PS3BASE_* gate in this file already does with a
 * function-local static. These are file-scope so the branch is a load of a
 * constant, not a call.
 */
namespace env {
inline const bool toc_trace = std::getenv("PS3BASE_TOC_TRACE") != nullptr;
inline const bool spurs_trace = std::getenv("PS3BASE_SPURS_TRACE") != nullptr;
inline const bool lle_trace = std::getenv("PS3BASE_LLE_TRACE") != nullptr;
inline const bool exit_trace = std::getenv("PS3BASE_EXIT_TRACE") != nullptr;
inline const bool badptr_log = std::getenv("PS3BASE_BADPTR_LOG") != nullptr;
/* Read on the PER-INDIRECT-CALL path, for the same reason. */
inline const bool vtarget = std::getenv("PS3BASE_VTARGET") != nullptr;
inline const bool ctr_probe = std::getenv("PS3BASE_CTR_PROBE") != nullptr;
inline const bool bc_dump = std::getenv("PS3BASE_BC_DUMP") != nullptr;
}  // namespace env

Func lookup(uint32_t addr) {
    std::call_once(g_dispatch_once, build_dispatch);
    if (addr & 3) return nullptr;
    for (auto& r : g_ranges) {
        if (addr >= r.lo && addr < r.hi) return r.table[(addr - r.lo) / 4];
    }
    return nullptr;
}


enum : int32_t { kUnresolved = -3, kNone = -2, kHle = -1 };

struct ImportSlot {
    std::atomic<int32_t> state{kUnresolved};
    hle::Fn hle = nullptr;
    std::atomic<bool> warned{false};
    bool log_args = false;
    hle::Tap tap = nullptr;
};

std::vector<ImportSlot>& import_slots() {
    static std::vector<ImportSlot> v(image::import_count);
    return v;
}

int32_t resolve(uint32_t index, ImportSlot& slot) {
    const image::ImportEntry& imp = image::imports[index];
    if (const char* list = std::getenv("GOWA_IMPORT_ARGS")) {
        std::string l = std::string(",") + list + ",";
        if (imp.name && *imp.name && l.find(std::string(",") + imp.name + ",") != std::string::npos) slot.log_args = true;
    }
    if (imp.name && *imp.name) slot.tap = hle::find_tap(imp.module, imp.name);
    /* Two cellGcmSys callbacks must resolve to the HLE even though liblv2 exports them.
     * Measured: the title registers both at t=0.113 (r3=0x750EE8 and 0x750EF0), liblv2's
     * f_33007f98 takes the early-return branch and stores neither -- a scan of the whole
     * guest memory finds 0 occurrences of either address afterwards. The callbacks are lost,
     * and RenderQueue waits for a signal nobody sends. Kept to these two NIDs: making the HLE
     * win everywhere would change the target of dozens of imports at once, unmeasured. */
    const bool gcm_callback =
        imp.module && std::strcmp(imp.module, "cellGcmSys") == 0 && imp.name &&
        (std::strcmp(imp.name, "cellGcmSetFlipHandler") == 0 ||
         std::strcmp(imp.name, "cellGcmSetVBlankHandler") == 0);
    /* sys_ppu_thread_get_id is called 5 434 times per second from the main loop and the lifted
     * libsysPrxForUser version costs far more than the load this returns (docs/perf/0091). */
    const bool cheap_hle = imp.module && std::strcmp(imp.module, "sysPrxForUser") == 0 && imp.name &&
                          std::strcmp(imp.name, "sys_ppu_thread_get_id") == 0;
    for (uint32_t i = 0; !gcm_callback && !cheap_hle && i < image::export_count; i++) {
        const image::ExportEntry& e = image::exports[i];
        if (e.nid == imp.nid && std::strcmp(e.module, imp.module) == 0 && loader::image_loaded(static_cast<int>(e.image))) {
            return static_cast<int32_t>(i);
        }
    }
    if (imp.name && *imp.name) {
        if (hle::Fn fn = hle::find(imp.module, imp.name)) {
            slot.hle = fn;
            return kHle;
        }
    }
    /* PS3BASE_RESOLVE_LOG: name the imports that resolve nowhere. A title that
     * faults through a bogus address usually has one of these behind it. */
    if (std::getenv("PS3BASE_RESOLVE_LOG")) {
        LOG_WARN("import", "unresolved %s::%s (0x%08x)", imp.module, *imp.name ? imp.name : "?", imp.nid);
    }
    return kNone;
}

/* Patch the ref lists of the variable imports whose provider is loaded.
 *
 * A data import is not called, so it cannot be resolved lazily by call_import:
 * the importing image reads the address as a global at an arbitrary later time.
 * The only correct moment is after the provider image is mapped, and the only
 * correct value is the provider export's `opd` -- the address of the data, not
 * the code word that a function export's OPD holds.
 *
 * Runs on every load_image pass because a module may be loaded before its
 * provider and the other way round; the done[] bit makes the write happen once.
 * A table from a lift that predates data imports has none of these symbols
 * (they are weak), so this degrades to a no-op.
 *
 * The ref encoding is RPCS3's ppu_patch_refs (PPUModule.cpp:607-664):
 *   1  -> 32-bit address
 *   4  -> 16-bit low half
 *   6  -> 16-bit high half
 *   57 -> 16-bit TOC-relative
 * On the 4.91 firmware all 28 refs are type 1 in a writable file-backed
 * segment, so the 16-bit forms are implemented but not measured; an unknown
 * type is refused by name rather than written. */

}


#if defined(PS3BASE_COVERAGE) && PS3BASE_COVERAGE
/* One bit per 4 bytes of guest text: a 64 MiB window covers every image. */
uint8_t g_cov[0x10000000u / 4 / 8] = {};
void coverage_report() {
    uint64_t hit = 0;
    for (uint8_t b : g_cov) hit += static_cast<uint64_t>(__builtin_popcount(b));
    LOG_INFO("coverage", "%llu distinct lifted functions executed of %u in the table",
             (unsigned long long)hit, image::function_count);
}

/* Emit the address of every function this run executed, one per line. That file is
 * the keep-set for profile-driven dead-code elimination: feeding it back to the
 * table generator removes the 92 % of the module the boot never reaches.
 * A file, not an env var: getenv is inert under wasm, and this needs to leave the
 * process. */
void coverage_dump(const char* tag) {
    (void)tag;
    /* One line to stdout, prefixed so it can be sliced out of the boot log: the
     * emscripten FS does not survive the process, and this profile has to. */
    uint64_t n = 0;
    std::fputs("COVERAGE-BEGIN\n", stdout);
    for (uint32_t bit = 0; bit < sizeof(g_cov) * 8; bit++) {
        if (!(g_cov[bit >> 3] & (1u << (bit & 7)))) continue;
        std::fprintf(stdout, "%08x\n", bit << 2);
        n++;
    }
    std::fputs("COVERAGE-END\n", stdout);
    std::fflush(stdout);
    LOG_INFO("coverage", "printed %llu addresses", (unsigned long long)n);
}
#endif

bool has_code_at(uint32_t addr) { return lookup(addr) != nullptr; }

/* The lifted function whose instruction range contains `addr`, or 0.
 *
 * has_code_at() answers a narrower question than a report needs: it asks for a
 * function ENTRY, because that is what the dispatch table is keyed by. Every
 * return address in the guest is therefore "not lifted", which is how Red Dead's
 * SPURS abort reported the frame that raised it. Measured on that frame:
 *
 *     lr=0x3000c7e8 (not lifted)   but 0x3000c7e4 is "bl 0x3000fad0" inside
 *                                  f_3000c790, whose span is 0x3000c790-0x3000c820
 *
 * The interval test is what turns that into "liblv2+0xc7e8, _sys_panic+0x58".
 */
uint32_t span_entry_at(uint32_t addr) {
    if (!&image::function_span_count) return 0;
    uint32_t lo = 0, hi = image::function_span_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        const image::FunctionSpan& s = image::function_spans[mid];
        if (addr < s.lo) {
            hi = mid;
        } else if (addr > s.hi + 3) {
            lo = mid + 1;
        } else {
            return s.entry;
        }
    }
    return 0;
}

void link_variable_imports() {
    if (!&image::import_var_count || !&image::import_var_ref_count) return;
    if (!image::import_vars || !image::import_var_refs) return;
    const uint32_t count = image::import_var_count;
    if (!count) return;

    static std::mutex lock;
    static std::vector<uint8_t> done;
    std::lock_guard lk(lock);
    if (done.size() < count) done.resize(count, 0);
    if (done.size() > count) done.resize(count);

    for (uint32_t i = 0; i < count; i++) {
        if (done[i]) continue;
        const image::ImportVarEntry& v = image::import_vars[i];
        if (v.image >= image::image_count) {
            LOG_WARN("import", "variable import #%u names image %u of %u; refusing", i, v.image, image::image_count);
            done[i] = 1;
            continue;
        }
        if (!loader::image_loaded(static_cast<int>(v.image))) continue;

        /* The provider may not be loaded yet: leave the line for the next pass
         * rather than writing an address into an image that is not mapped. */
        int32_t st = -1;
        for (uint32_t j = 0; j < image::export_count; j++) {
            const image::ExportEntry& e = image::exports[j];
            if (e.nid == v.vnid && v.module && std::strcmp(e.module, v.module) == 0 &&
                loader::image_loaded(static_cast<int>(e.image))) {
                st = static_cast<int32_t>(j);
                break;
            }
        }
        if (st < 0) continue;
        const image::ExportEntry& e = image::exports[st];
        if (static_cast<image::ExportKind>(e.kind) != image::kExportVariable) {
            /* A NID matched but the provider table says function. Writing its
             * OPD where the importer expects a data address would hand it the
             * descriptor's first word as if it were the object. Refuse, name it,
             * and stop retrying -- the table itself is the thing to fix. */
            LOG_WARN("import", "variable import %s::%s (0x%08x): provider export is %s, not a variable; refusing",
                     v.module ? v.module : "?", (v.name && *v.name) ? v.name : "?", v.vnid,
                     export_kind_name(static_cast<image::ExportKind>(e.kind)));
            done[i] = 1;
            continue;
        }
        if (!vm::range_mapped(e.opd, 1)) {
            LOG_WARN("import", "variable import %s::%s (0x%08x): provider address 0x%08x is not mapped; refusing",
                     v.module ? v.module : "?", (v.name && *v.name) ? v.name : "?", v.vnid, e.opd);
            done[i] = 1;
            continue;
        }
        if (v.ref_count && (v.ref_first > image::import_var_ref_count ||
                            v.ref_count > image::import_var_ref_count - v.ref_first)) {
            LOG_WARN("import", "variable import %s::%s: ref range %u+%u exceeds %u; refusing",
                     v.module ? v.module : "?", (v.name && *v.name) ? v.name : "?",
                     v.ref_first, v.ref_count, image::import_var_ref_count);
            done[i] = 1;
            continue;
        }

        uint32_t written = 0;
        bool refused = false;
        for (uint32_t r = 0; r < v.ref_count; r++) {
            const image::ImportVarRef& ref = image::import_var_refs[v.ref_first + r];
            const uint32_t value = e.opd + ref.addend;
            /* The arithmetic lives in runtime/src/var_link.cpp so a test can
             * drive it: ppu_runtime.cpp is one TU with the dispatch table. */
            const uint32_t toc = image::images[v.image].toc;
            const var_link::Result res = var_link::apply(ref.type, ref.addr, value, toc);
            switch (res.outcome) {
            case var_link::Outcome::Written:
                written++;
                break;
            case var_link::Outcome::RefusedUnmapped:
                LOG_WARN("import", "variable import %s::%s: ref %u at 0x%08x is not mapped; refusing",
                         v.module ? v.module : "?", (v.name && *v.name) ? v.name : "?",
                         v.ref_first + r, ref.addr);
                refused = true;
                break;
            case var_link::Outcome::RefusedType:
                LOG_WARN("import", "variable import %s::%s: ref %u has type %u, not one of %s; refusing",
                         v.module ? v.module : "?", (v.name && *v.name) ? v.name : "?",
                         v.ref_first + r, ref.type, var_link::known_types());
                refused = true;
                break;
            }
            if (refused) break;
        }
        if (refused) {
            done[i] = 1;
            continue;
        }
        LOG_INFO("import", "%s::%s -> &0x%08x (%u ref%s, image %s)",
                 v.module ? v.module : "?", (v.name && *v.name) ? v.name : "?", e.opd,
                 written, written == 1 ? "" : "s", image::images[v.image].name);
        done[i] = 1;
    }
}

}  // namespace ppu

namespace lv2 {

/* Render a guest address the way a report should read it: which image, which
 * landmark, and which lifted function with how far into it.
 *
 *     "liblv2+0xc7e8 spurs-abort-tail _sys_panic+0x58"   <- a landmark, labelled
 *     "liblv2+0x1234 f_30001234+0x28"                     <- any lifted function
 *     "0x00d1bbec (no lifted code)"                       <- genuinely unknown
 *
 * Deliberately returns a string rather than logging: the caller decides whether
 * this is an INFO line, a FATAL, or part of a multi-frame dump. */
std::string describe_address(uint32_t addr) {
    char buf[192];
    const char* image_name = nullptr;
    uint32_t image_base = 0;
    if (&image::image_count) {
        for (uint32_t i = 0; i < image::image_count; i++) {
            if (addr >= image::images[i].text_lo && addr < image::images[i].text_hi) {
                image_name = image::images[i].name;
                image_base = image::images[i].text_lo;
                break;
            }
        }
    }
    /* A landmark names this exact byte and says why it matters. It is checked
     * before the function span because the label is the point: a caller that
     * wrote the seed down wants the label back, not f_3000c790. */
    if (&image::landmark_count) {
        for (uint32_t i = 0; i < image::landmark_count; i++) {
            const image::LandmarkEntry& l = image::landmarks[i];
            if (l.addr != addr) continue;
            const unsigned off = image_name ? addr - image_base : addr;
            if (l.entry && *l.symbol) {
                std::snprintf(buf, sizeof(buf), "%s+0x%x %s (%s+0x%x)",
                              l.image, off, *l.label ? l.label : "", l.symbol, l.offset);
            } else if (l.entry) {
                std::snprintf(buf, sizeof(buf), "%s+0x%x %s (f_%08x+0x%x)",
                              l.image, off, *l.label ? l.label : "", l.entry, l.offset);
            } else {
                std::snprintf(buf, sizeof(buf), "%s+0x%x %s (no lifted function)",
                              l.image, off, *l.label ? l.label : "");
            }
            return buf;
        }
    }
    const uint32_t entry = ppu::span_entry_at(addr);
    if (entry) {
        if (image_name)
            std::snprintf(buf, sizeof(buf), "%s+0x%x f_%08x+0x%x",
                          image_name, addr - image_base, entry, addr - entry);
        else
            std::snprintf(buf, sizeof(buf), "f_%08x+0x%x (no image owns this range)",
                          entry, addr - entry);
        return buf;
    }
    if (image_name)
        std::snprintf(buf, sizeof(buf), "%s+0x%x (no lifted code)", image_name, addr - image_base);
    else
        std::snprintf(buf, sizeof(buf), "0x%08x (no lifted code)", addr);
    return buf;
}

}  // namespace lv2

namespace ppu {

/* The last few indirect calls, kept so a crash report can say what was called
 * through a pointer. RDR has a rare crash at rip = 0 -- a NULL HOST CODE POINTER
 * -- and the crash dump cannot show which guest call produced it: the fault is in
 * the host dispatcher, not in guest code. A small ring of (lr, target, ctr) is
 * enough to name the call that led there.
 *
 * It is a ring in memory, written on every indirect call, so it costs one store
 * per call and nothing per sample. crash_posix.cpp prints it. */
namespace {
constexpr int kIndirectRing = 16;
struct IndirectRec {
    uint32_t lr, target, ctr, r3;
};
IndirectRec g_indirect_ring[kIndirectRing];
std::atomic<unsigned> g_indirect_next{0};
}  // namespace

void indirect_history(void (*emit)(uint32_t lr, uint32_t target, uint32_t ctr, uint32_t r3)) {
    const unsigned end = g_indirect_next.load(std::memory_order_relaxed);
    for (unsigned k = 0; k < kIndirectRing; k++) {
        const unsigned i = (end + k) % kIndirectRing;
        const IndirectRec& r = g_indirect_ring[i];
        if (r.lr | r.target) emit(r.lr, r.target, r.ctr, r.r3);
    }
}

void call_indirect(Context& ctx, uint8_t* base, uint32_t addr) {
    {
        const unsigned i = g_indirect_next.fetch_add(1, std::memory_order_relaxed) % kIndirectRing;
        g_indirect_ring[i] = {static_cast<uint32_t>(ctx.lr), addr,
                              static_cast<uint32_t>(ctx.ctr),
                              static_cast<uint32_t>(ctx.gpr[3])};
    }
    /* PS3BASE_CTR_PROBE: print ctr at entry to call_indirect for one lr. An
     * indirect call whose ctr does not match the word the guest just loaded
     * from the pointer register means the register file and the dispatch
     * disagree, and the crash report alone cannot show that. */
    if (env::ctr_probe) {
        static std::atomic<int> n{0};
        if (static_cast<uint32_t>(ctx.lr) == 0x3000c9f0u && n.fetch_add(1) < 4)
            LOG_INFO("ctr", "entry lr=0x%08x addr=0x%08x ctr=0x%08x r0=0x%08x r29=0x%08x",
                     static_cast<uint32_t>(ctx.lr), addr, static_cast<uint32_t>(ctx.ctr),
                     static_cast<uint32_t>(ctx.gpr[0]), static_cast<uint32_t>(ctx.gpr[29]));
    }
    /* PS3BASE_BC_DUMP: the RAGE script interpreter f_00d19278 reads its opcode
     * byte with lbzx r3, r6, r28 -- r28 is the bytecode cursor. Dumping around
     * it answers whether the interpreter is executing real script bytes or a
     * buffer nobody filled, and that decides which layer is broken. */
    if (env::bc_dump) {
        static std::atomic<int> n{0};
        const uint32_t lr32 = static_cast<uint32_t>(ctx.lr);
        const bool at_call = (lr32 == 0x0085c000u);
        if (at_call && n.fetch_add(1) < 8) {
            const uint32_t ptr = static_cast<uint32_t>(ctx.gpr[28]);
            const uint32_t r6v = static_cast<uint32_t>(ctx.gpr[6]);
            LOG_INFO("bc", "lr=0x%08x r28(cursor)=0x%08x r6=0x%08x r3=0x%08x r16=0x%08x",
                     lr32, ptr, r6v, static_cast<uint32_t>(ctx.gpr[3]),
                     static_cast<uint32_t>(ctx.gpr[16]));
            for (int base_off = -32; base_off < 224; base_off += 32) {
                char hex[3 * 33 + 1]; char asc[33];
                int h = 0;
                for (int k = 0; k < 32; k++) {
                    const uint32_t ea = ptr + base_off + k;
                    const uint8_t v = (ea < 0xC0000000u ? reinterpret_cast<const uint8_t*>(vm::g_base)[ea] : 0xCCu);
                    h += std::snprintf(hex + h, sizeof hex - h, "%02x ", v);
                    asc[k] = (v >= 0x20 && v < 0x7f) ? char(v) : '.';
                }
                asc[32] = 0;
                LOG_INFO("bc", "  [0x%08x] %s |%s|", ptr + base_off, hex, asc);
            }
        }
    }
    force::tick();
    /* PS3BASE_DISPATCH_PROBE=<hex lr>: name the generated dispatch site that
     * reached call_indirect for calls whose guest lr is that value.
     *
     * Measured need. A switch emitted from a recovered table covers the targets
     * the table lists; every other target falls through to the default arm,
     * which calls here. When one lifted function contains many dispatches that
     * can each produce the same target, the target alone does not identify the
     * site -- the crash registers reproduced identically whichever of
     * f_00d19208's 163 bcctr ran. The host return address does identify it:
     * the symbol lookup turns it into a file offset, and addr2line into one line
     * of generated code, which carries the guest block address as its label.
     *
     * The guest lr is part of the key because call_indirect is on the hot path:
     * without it this costs a getenv and a symbol lookup per indirect call in
     * the program. */
    static const char* dispatch_probe = std::getenv("PS3BASE_DISPATCH_PROBE");
    if (dispatch_probe && static_cast<uint32_t>(ctx.lr) == static_cast<uint32_t>(std::strtoul(dispatch_probe, nullptr, 0))) {
        const void* ra = __builtin_return_address(0);
        static std::atomic<int> n{0};
        if (n.fetch_add(1) < 40)
            LOG_INFO("dispatch", "target 0x%08x ctr=0x%08x ra=%p sym=%s r16=0x%08x r28=0x%08x r30=0x%08x",
                     addr, static_cast<uint32_t>(ctx.ctr), ra, symbols::of(ra).c_str(),
                     static_cast<uint32_t>(ctx.gpr[16]), static_cast<uint32_t>(ctx.gpr[28]),
                     static_cast<uint32_t>(ctx.gpr[30]));
    }
    /* Log the vtable target and its owners just before dispatch from
     * f_0006ee9c (lr 0x6eec4): the target is what returns the decisive 0. */
    if (env::vtarget) {
        const uint32_t lr0 = static_cast<uint32_t>(ctx.lr);
        if (lr0 == 0x749e8u || lr0 == 0x74a1cu || lr0 == 0x6eec4u)
            LOG_INFO("vchain", "lr=0x%08x -> ctr=0x%08x r3=0x%x r4=0x%x",
                     lr0, static_cast<uint32_t>(ctx.ctr),
                     static_cast<unsigned>(ctx.gpr[3]), static_cast<unsigned>(ctx.gpr[4]));
        /* The leaf f_00216258 reads one byte; capture its address and value. */
        if (lr0 == 0x749e8u) {
            const uint32_t obj = static_cast<uint32_t>(ctx.gpr[3]);
            const uint32_t ea = obj + 593u;
            LOG_INFO("vleaf", "obj=0x%08x ea=0x%08x mapped=%d value=0x%02x",
                     obj, ea, int(vm::range_mapped(ea, 1)),
                     vm::range_mapped(ea, 1) ? static_cast<unsigned>(vm::ptr(ea)[0]) : 0xff);
        }
    }
    if (env::vtarget && static_cast<uint32_t>(ctx.lr) == 0x6eec4u) {
        const uint32_t g = vm::range_mapped(0xc00000u - 4596u, 4) ? vm::read32(0xc00000u - 4596u) : 0;
        const uint32_t o = g && vm::range_mapped(g, 4) ? vm::read32(g) : 0;
        const uint32_t s1 = o && vm::range_mapped(o + 72, 4) ? vm::read32(o + 72) : 0;
        LOG_INFO("vtarget", "global=0x%08x obj=0x%08x slot=0x%08x fn=0x%08x ctr=0x%08x r3=0x%x",
                 g, o, s1, addr, static_cast<uint32_t>(ctx.ctr),
                 static_cast<unsigned>(ctx.gpr[3]));
    }
    /* PS3BASE_TOC_TRACE=1: name the image each indirect target belongs to and
     * report r2 against that image's TOC. r2 is the table-of-contents register;
     * a global reached through it faults at an address like 0xffff.... when it
     * holds a return value instead of a TOC. Diluting this into the crash dump
     * costs a round trip per hypothesis, so it is measured here, at the
     * transition, while the caller is still on the stack. */
    if (env::toc_trace) {
        static std::atomic<uint64_t> n{0};
        if (n.fetch_add(1) < 4000) {
            for (uint32_t i = 0; i < image::image_count; i++) {
                const image::ImageEntry& im = image::images[i];
                if (addr >= im.text_lo && addr < im.text_hi) {
                    const uint32_t r2 = static_cast<uint32_t>(ctx.gpr[2]);
                    LOG_INFO("toc", "call 0x%08x img=%-12s r2=0x%08x img_toc=0x%08x %s lr=0x%08x th=0x%x",
                             addr, im.name, r2, im.toc, r2 == im.toc ? "OK" : "MISMATCH",
                             static_cast<uint32_t>(ctx.lr), ctx.thread_id);
                    break;
                }
            }
        }
    }
    Func fn = lookup(addr);
    if (!fn && kNullProbe) {
        /* r31 is the object the caller is dereferencing. Read the member that
         * yielded the null function pointer so the diagnosis is a value, not a
         * guess: r31+12 -> r9, then [r9+0] is the vtable slot. */
        const uint32_t o = static_cast<uint32_t>(ctx.gpr[31]);
        const uint32_t r9 = static_cast<uint32_t>(ctx.gpr[9]);
        std::fprintf(stderr, "[nullprobe] r31=0x%08x r9=0x%08x", o, r9);
        /* r31 is the object, r9 comes from [r31+12]. The null function pointer is
         * [r9+0], so r9 is a table the guest never populated. Print both so the
         * next reader knows which structure is empty. */
        if (o && vm::range_mapped(o, 0x40)) {
            std::fprintf(stderr, " obj:");
            for (int i = 0; i < 32; i++) std::fprintf(stderr, "%02x", vm::ptr(o)[i]);
        }
        if (r9 && vm::range_mapped(r9, 0x20)) {
            std::fprintf(stderr, " r9bytes:");
            for (int i = 0; i < 16; i++) std::fprintf(stderr, "%02x", vm::ptr(r9)[i]);
        }
        std::fprintf(stderr, "\n");
    }
    if (!fn) {
        /* A target the lifter never produced. Two ways to be wrong here, and the
         * wrong one was the default for too long:
         *
         *   - aborting. Correct for a player, useless for a port in progress: the
         *     one address needed to make progress is the one address nobody
         *     records, so every discovery costs a hand-driven diagnosis.
         *   - returning silently. That tells the caller its call happened when it
         *     did not, and the failure surfaces later, somewhere else.
         *
         * PS3BASE_DISCOVERY=<file> takes the third road: write the address down
         * once, stop the run cleanly (exit code 3, which says 'discovery' and not
         * 'crash'), and let the lifter seed the next lift from that file. The
         * loop is lift -> run -> seeds until a run adds nothing.
         *
         * The seed is only ever added for an address that lies inside a known
         * image's code range: an address outside every image is not a missed
         * function, it is a corrupted pointer, and recording it would send the
         * lifter chasing nonsense. */
        /* getenv is inert under wasm, so the discovery seed has to be decided at
         * compile time there. -DPS3BASE_DISCOVERY_FILE=\"...\" makes the runtime
         * append every indirect target the lift never produced, which is the
         * input the lifter needs for a second pass. */
#if defined(PS3BASE_DISCOVERY_FILE)
        const char* disc = PS3BASE_DISCOVERY_FILE;
#else
        const char* disc = std::getenv("PS3BASE_DISCOVERY");
#endif
        uint32_t img_lo = 0, img_hi = 0;
        bool in_image = false;
        for (uint32_t i = 0; i < image::image_count; i++) {
            const image::ImageEntry& im = image::images[i];
            if (addr >= im.text_lo && addr < im.text_hi) {
                img_lo = im.text_lo;
                img_hi = im.text_hi;
                in_image = true;
                break;
            }
        }
        if (disc && *disc && in_image) {
            /* Once per address across the whole process: the same miss fires on
             * every visit, and a file with thousands of duplicate lines is one
             * nobody reads. */
            static std::mutex m;
            static std::set<uint32_t> seen;
            bool fresh = false;
            {
                std::lock_guard lk(m);
                fresh = seen.insert(addr).second;
            }
            if (fresh) {
                if (FILE* f = std::fopen(disc, "a")) {
                    std::fprintf(f, "0x%08x %s\n", addr, image::images[0].name);
                    std::fclose(f);
                }
                LOG_WARN("ppu", "discovery: indirect target 0x%08x in [0x%08x,0x%08x) recorded to %s (lr=0x%08llx)",
                         addr, img_lo, img_hi, disc, static_cast<unsigned long long>(ctx.lr));
            }
            LOG_WARN("ppu", "discovery: stopping so the lift can add 0x%08x", addr);
            std::exit(3);
        }
        /* Name the object the vtable came from: the null is a field of a structure
         * the guest never initialised, and the register holding it says which. */
        /* Every register that holds a plausible guest address, plus the words
         * around each. An indirect target that is the MIDDLE of an instruction
         * means the pointer came from somewhere wrong, and the register holding
         * that pointer is the only way to find where: the ctr value alone says
         * nothing about which structure it was read from. */
        for (int r = 0; r < 32; r++) {
            const uint64_t v = ctx.gpr[r];
            if (v < 0x10000 || v > 0xC0000000ull) continue;
            const uint32_t a = static_cast<uint32_t>(v);
            if (!vm::range_mapped(a, 4)) continue;
            char words[160];
            int n = 0;
            for (int k = -4; k < 4 && n < 150; k++) {
                const uint32_t ea = a + k * 4;
                n += std::snprintf(words + n, sizeof words - n, " %08x",
                                   vm::range_mapped(ea, 4) ? vm::read32(ea) : 0u);
            }
            LOG_INFO("ppu", "  r%-2d = 0x%08x  around:%s", r, a, words);
        }
        /* The dump above reads through vm::read32; the generated code reads
         * through the base pointer it was handed. If those disagree, every
         * memory dump in this program describes a different address than the
         * one the guest read. Print both, same address, same place. */
        {
            const uint32_t ea29 = static_cast<uint32_t>(ctx.gpr[29]);
            LOG_INFO("ppu", "  base=%p vm_g_base=%p same=%d",
                     static_cast<void*>(base), static_cast<void*>(vm::g_base),
                     base == vm::g_base ? 1 : 0);
            if (vm::range_mapped(ea29, 8))
                LOG_INFO("ppu", "  r29_read vm32=%08x %08x ld32=%08x %08x",
                         vm::read32(ea29), vm::read32(ea29 + 4),
                         ppu::ld32(base, ea29), ppu::ld32(base, ea29 + 4));
        }
        /* The target is the thing that could not be resolved, so name it the
         * same way a frame is named: image, landmark, containing function. An
         * address that names no lifted function says so, which is the signal
         * that a seed is missing rather than that the guest went wrong. */
        LOG_FATAL("ppu",
                  "unknown indirect target 0x%08x -- %s (lr=0x%08llx, thread 0x%x) r3=0x%llx r4=0x%llx "
                  "r9=0x%llx r31=0x%llx ctr=0x%llx",
                  addr, lv2::describe_address(addr).c_str(),
                  static_cast<unsigned long long>(ctx.lr), ctx.thread_id,
                  static_cast<unsigned long long>(ctx.gpr[3]), static_cast<unsigned long long>(ctx.gpr[4]),
                  static_cast<unsigned long long>(ctx.gpr[9]), static_cast<unsigned long long>(ctx.gpr[31]),
                  static_cast<unsigned long long>(ctx.ctr));

    }
    /* Coverage: count distinct lifted functions the boot actually executes. That
     * number decides whether dead-code elimination is worth the plumbing: near
     * 90 % means nothing to recover, near 10 % means the module can shrink 10x.
     * A flat bitmap over the whole text window is enough and needs no allocation
     * per call. Compile-time switch because getenv is inert under wasm. */
#if defined(PS3BASE_COVERAGE) && PS3BASE_COVERAGE
    if (addr < 0x10000000u) {
        const uint32_t bit = addr >> 2;
        if (!(g_cov[bit >> 3] & (1u << (bit & 7)))) g_cov[bit >> 3] |= uint8_t(1u << (bit & 7));
    }
#endif
    force::on_call(addr);
    const uint32_t saved_lr = static_cast<uint32_t>(ctx.lr);
    /* PS3BASE_TOC_TRACE=2: bracket every lifted call and report the ones that
     * change r2. A restored TOC that comes back wrong points at the frame that
     * saved it, which is the function whose lifting is wrong -- the crash alone
     * only ever names the reader, never the writer. */
    static const int toc_depth = std::getenv("PS3BASE_TOC_TRACE")
        ? std::atoi(std::getenv("PS3BASE_TOC_TRACE")) : 0;
    const uint32_t toc_in = static_cast<uint32_t>(ctx.gpr[2]);
    fn(ctx, base);
    if (toc_depth >= 2 && static_cast<uint32_t>(ctx.gpr[2]) != toc_in) {
        static std::atomic<int> n{0};
        if (n.fetch_add(1) < 40)
            LOG_WARN("toc", "call 0x%08x changed r2 0x%08x -> 0x%08x (lr=0x%08x th=0x%x)",
                     addr, toc_in, static_cast<uint32_t>(ctx.gpr[2]),
                     saved_lr, ctx.thread_id);
    }
    force::on_return(addr, saved_lr, ctx.gpr[3]);
}

void call_import_body(Context& ctx, uint8_t* base, uint32_t index, ImportSlot& slot, int32_t st, const image::ImportEntry& imp);

void call_import(Context& ctx, uint8_t* base, uint32_t index) {
    /* GOWA_IMPORT_PROBE=49,52: log the first call of each listed import index. The probes
     * placed on lifted functions said the title registers its GCM handlers and that the
     * imports are then never reached; this asks the runtime directly, which cannot be misled
     * by a hook flag that is set but not read. */
    if (const char* pl = std::getenv("GOWA_IMPORT_PROBE")) {
        static std::atomic<uint64_t> seen[1024];
        if (index < 1024 && seen[index].fetch_add(1, std::memory_order_relaxed) == 0) {
            char buf[128];
            std::snprintf(buf, sizeof buf, ",%u,", index);
            if (std::strstr(pl, buf)) {
                const image::ImportEntry& e = image::imports[index];
                LOG_WARN("improbe", "first call of index %u = %s::%s r3=0x%llx", index, e.module,
                         e.name ? e.name : "?", static_cast<unsigned long long>(ctx.gpr[3]));
            }
        }
    }
    ImportSlot& slot = import_slots()[index];
    int32_t st = slot.state.load(std::memory_order_acquire);
    if (st == kUnresolved || st == kNone) {
        st = resolve(index, slot);
        slot.state.store(st, std::memory_order_release);
    }
    const image::ImportEntry& imp = image::imports[index];
    /* PS3BASE_TOC_TRACE=1: report the first import reached with r2 not matching
     * the caller's image TOC. This is the boundary where the table-of-contents
     * register goes bad, and it is earlier than any fault it causes. */
    if (env::toc_trace) {
        const uint32_t lr = static_cast<uint32_t>(ctx.lr);
        for (uint32_t i = 0; i < image::image_count; i++) {
            const image::ImageEntry& im = image::images[i];
            if (lr >= im.text_lo && lr < im.text_hi && static_cast<uint32_t>(ctx.gpr[2]) != im.toc) {
                static std::atomic<int> n{0};
                if (n.fetch_add(1) < 30)
                    LOG_WARN("toc", "import %s::%s reached with r2=0x%08x but caller img=%-12s toc=0x%08x (lr=0x%08x)",
                             imp.module, imp.name ? imp.name : "?", static_cast<uint32_t>(ctx.gpr[2]),
                             im.name, im.toc, lr);
                break;
            }
        }
    }
    if (trace::on(trace::IMPORT)) {
        static std::atomic<uint32_t> names[16384];
        uint32_t id = names[index & 16383].load(std::memory_order_relaxed);
        if (!id) {
            id = trace::intern(std::string(imp.module) + "::" + (*imp.name ? imp.name : "?"));
            names[index & 16383].store(id, std::memory_order_relaxed);
        }
        uint64_t a0 = ctx.gpr[3], a1 = ctx.gpr[4], a2 = ctx.gpr[5];
        uint32_t lr = static_cast<uint32_t>(ctx.lr);
        uint64_t t0 = trace::now_ns();
        call_import_body(ctx, base, index, slot, st, imp);
        uint64_t us = (trace::now_ns() - t0) / 1000;
        trace::emit(trace::T_IMPORT, id, a0, a1, a2, ctx.gpr[3], (uint64_t(lr) << 32) | (us > 0xFFFFFFFFull ? 0xFFFFFFFFull : us));
        cbwatch::note_import(imp.module, *imp.name ? imp.name : "?", ctx.gpr[3], lr, st >= 0);
        return;
    }
    const uint32_t lr = static_cast<uint32_t>(ctx.lr);
    call_import_body(ctx, base, index, slot, st, imp);
    cbwatch::note_import(imp.module, *imp.name ? imp.name : "?", ctx.gpr[3], lr, st >= 0);
}

void call_import_inner(Context& ctx, uint8_t* base, uint32_t index, ImportSlot& slot, int32_t st, const image::ImportEntry& imp);

void call_import_body(Context& ctx, uint8_t* base, uint32_t index, ImportSlot& slot, int32_t st, const image::ImportEntry& imp) {
    if (!slot.tap) return call_import_inner(ctx, base, index, slot, st, imp);
    uint64_t a[8];
    for (int i = 0; i < 8; i++) a[i] = ctx.gpr[3 + i];
    call_import_inner(ctx, base, index, slot, st, imp);
    slot.tap(a, ctx.gpr[3]);
}

void call_import_inner(Context& ctx, uint8_t* base, uint32_t index, ImportSlot& slot, int32_t st, const image::ImportEntry& imp) {
    /* PS3BASE_FIBER_TRACE=1: every cellFiber import, with the guest stack
     * pointer r1 before and after, recorded in a ring the crash handler dumps.
     *
     * Why this exists: the RDR host SIGSEGV at guest 0x10 is a null+0x10 read
     * inside LLE libfiber, and libfiber is only reachable through a cellFiber
     * import. The hypothesis under test is "a fibre switch precedes the crash",
     * and a switch is exactly the case where r1 going in and r1 coming out
     * differ -- the fibre runs on its own guest stack. So r1 before/after is the
     * measurement, not a reading of the lifted switch code.
     *
     * The events go to memory and not to the log: logging every one of them is
     * 24 000 lines in 36 s, which slows the run and buries the last few events
     * -- and the last few are the only ones that matter. */
    struct FiberScope {
        bool on;
        ppu::Context& ctx;
        const image::ImportEntry& imp;
        uint32_t index;
        uint32_t r1_in;
        uint32_t lr_in;
        FiberScope(ppu::Context& c, uint8_t*, const image::ImportEntry& i, uint32_t idx)
            : on(fibertrace::enabled() && i.module && std::strcmp(i.module, "cellFiber") == 0),
              ctx(c), imp(i), index(idx), r1_in(static_cast<uint32_t>(c.gpr[1])),
              lr_in(static_cast<uint32_t>(c.lr)) {
            if (!on) return;
            guest::Thread* t = guest::current();
            fibertrace::note(fibertrace::Kind::Enter, t ? t->id : 0u, 0,
                             imp.name ? imp.name : "?", lr_in, r1_in, c.gpr[3]);
            /* Every cellFiber import EXCEPT the yield is a rare setup or a
             * switch, and these are the ones whose arguments decide what the
             * fibre is: CreateFiber carries the entry, the stack and its size,
             * RunFibers is the switch. Logging them cannot cost the run -- there
             * are five of them -- and the ring only keeps the last 512 events,
             * which a 90 000-event run of yields would otherwise bury. */
            if (std::strcmp(imp.name ? imp.name : "", "cellFiberPpuYield") != 0) {
                LOG_INFO("fiber", "-> %s(0x%llx,0x%llx,0x%llx,0x%llx,0x%llx,0x%llx,0x%llx,0x%llx) "
                         "r1=0x%08x lr=0x%08x th=0x%x '%s'",
                         imp.name ? imp.name : "?",
                         static_cast<unsigned long long>(c.gpr[3]), static_cast<unsigned long long>(c.gpr[4]),
                         static_cast<unsigned long long>(c.gpr[5]), static_cast<unsigned long long>(c.gpr[6]),
                         static_cast<unsigned long long>(c.gpr[7]), static_cast<unsigned long long>(c.gpr[8]),
                         static_cast<unsigned long long>(c.gpr[9]), static_cast<unsigned long long>(c.gpr[10]),
                         r1_in, lr_in, t ? t->id : 0u, t ? t->name.c_str() : "?");
            }
        }
        ~FiberScope() {
            if (!on) return;
            const uint32_t r1_out = static_cast<uint32_t>(ctx.gpr[1]);
            guest::Thread* t = guest::current();
            fibertrace::note(fibertrace::Kind::Leave, t ? t->id : 0u, 0,
                             imp.name ? imp.name : "?", lr_in, r1_out, ctx.gpr[3],
                             r1_out != r1_in);
        }
    } fiber_scope(ctx, base, imp, index);
    /* r2 is the caller's table-of-contents register and an import is transparent
     * to it: on console the callee preserves it and the caller's own
     * `lwz r2, 40(r1)` reloads the same value. A HLE handler is C++ code that
     * simply never touches r2, and a LLE callee restores its own image's TOC,
     * so either way the caller gets back something that is not its own.
     *
     * Measured on GTA SA: f_00018490 saves r2, calls cellAudioOutConfigure
     * (HLE), reloads r2, calls cellAudioInit, reloads again -- and the reload
     * yields 1, because the HLE path had overwritten the register with the
     * previous return value. The next global read through r2 faults at
     * 0x1 + (-30324) = 0xffff898d, five frames away from the import. */
    /* Every import stub on the disc opens with the same three instructions:
     *
     *     li r12, 0 ; oris r12, r12, 0x75 ; lwz r12, 0xNNN(r12)
     *     std r2, 0x28(r1)        <- save the CALLER's TOC into its own frame
     *     lwz r0, 0(r12) ; lwz r2, 4(r12) ; mtctr r0 ; bctr
     *
     * and returns to a caller that does `ld r2, 0x28(r1)`. The lifter replaces
     * the whole stub with a call to this function, so the `std` above has to
     * be performed HERE or the slot keeps whatever the previous frame left.
     *
     * Measured on GTA SA: the LLE path already did this store, the HLE path did
     * not, so every HLE import left the caller restoring a stale TOC. At
     * gta 0x184dc (`bl` cellAudioInit, then `ld r2, 0x28(r1)`) the reload
     * produced 0x1 and the next global read faulted at 0x1 + (-30324).
     * Doing it once, for both paths, is what the ABI asks for. */
    {
        const uint32_t frame_sp = static_cast<uint32_t>(ctx.gpr[1]);
        st64(base, frame_sp + 0x28, ctx.gpr[2]);
    }
    /* Arguments must be captured BEFORE the handler runs: afterwards r3 holds
     * the return value, which is how an earlier SPURS probe read 0. */
    if (env::spurs_trace && imp.name && std::strstr(imp.name, "cellSpursInitialize")) {
        LOG_INFO("spurs", "Initialize args spurs=0x%08x attr=0x%08x",
                 static_cast<unsigned>(ctx.gpr[3]), static_cast<unsigned>(ctx.gpr[4]));
    }
    /* PS3BASE_IMPORT_THREAD=<id>: every HLE import called BY ONE THREAD, with
     * arguments and return value. A thread that exits early is diagnosed by
     * what it called, not by its exit code. */
    bool import_thread_match = false;
    {
        static const uint32_t only = std::getenv("PS3BASE_IMPORT_THREAD")
            ? static_cast<uint32_t>(std::strtoul(std::getenv("PS3BASE_IMPORT_THREAD"), nullptr, 0)) : 0;
        /* The thread id differs between runs, so a name filter is the stable
         * way to follow one worker. */
        static const std::string only_name = std::getenv("PS3BASE_IMPORT_NAME")
            ? std::getenv("PS3BASE_IMPORT_NAME") : std::string();
        if (only || !only_name.empty()) {
            guest::Thread* t = guest::current();
            import_thread_match = t && ((only && t->id == only) ||
                                        (!only_name.empty() && t->name == only_name));
            if (import_thread_match) {
                static std::atomic<uint64_t> n{0};
                LOG_INFO("impthr", "#%llu %s::%s(0x%llx,0x%llx,0x%llx,0x%llx) lr=0x%08x",
                         static_cast<unsigned long long>(n.fetch_add(1) + 1),
                         imp.module, imp.name,
                         static_cast<unsigned long long>(ctx.gpr[3]),
                         static_cast<unsigned long long>(ctx.gpr[4]),
                         static_cast<unsigned long long>(ctx.gpr[5]),
                         static_cast<unsigned long long>(ctx.gpr[6]),
                         static_cast<unsigned>(ctx.lr));
            }
        }
    }
    if (env::exit_trace && imp.name && std::strstr(imp.name, "ppu_thread_exit")) {
        guest::Thread* t = guest::current();
        const uint32_t desc = static_cast<uint32_t>(ctx.gpr[31]);
        uint32_t opd = 0, code = 0, name_ea = 0;
        if (vm::range_mapped(desc, 48)) {
            opd = vm::read32(desc + 4);
            name_ea = desc + 12;
            if (vm::range_mapped(opd, 4)) code = vm::read32(opd);
        }
        LOG_INFO("threadexit", "thread=%s(0x%x) t=%.6f lr=0x%08x desc=0x%08x opd=0x%08x entry=0x%08x "
                 "entry_ret=0x%x reason=0x%llx name='%s'",
                 t ? t->name.c_str() : "?", t ? t->id : 0,
                 double(ppu::timebase()) / 80000000.0,
                 static_cast<unsigned>(ctx.lr), desc, opd, code,
                 vm::range_mapped(desc + 80, 4) ? vm::read32(desc + 80) : 0xFFFFFFFFu,
                 static_cast<unsigned long long>(ctx.gpr[3]),
                 vm::range_mapped(name_ea, 32) ?
                     reinterpret_cast<const char*>(vm::ptr(name_ea)) : "");
    }
    if (slot.log_args) {
        LOG_INFO("import", "%s::%s(0x%llx, 0x%llx, 0x%llx, 0x%llx) lr 0x%llx", imp.module, imp.name, static_cast<unsigned long long>(ctx.gpr[3]),
                 static_cast<unsigned long long>(ctx.gpr[4]), static_cast<unsigned long long>(ctx.gpr[5]), static_cast<unsigned long long>(ctx.gpr[6]),
                 static_cast<unsigned long long>(ctx.lr));
    }
    /* A pointer argument below the guest's first mapped page is never valid.
     * Naming the caller and the import is what turns "fault at 0x38" into a
     * writer. */
    const bool ptr_taking = imp.name &&
        (std::strstr(imp.name, "lwmutex") || std::strstr(imp.name, "lwcond") ||
         std::strstr(imp.name, "event")   || std::strstr(imp.name, "semaphore"));
    if (env::badptr_log && ptr_taking && ctx.gpr[3] && ctx.gpr[3] < 0x10000) {
        /* Capped: an uncapped log here produced a million lines and starved the
         * run to 224 flips in five minutes, which measures nothing. The guest
         * stack walker is deliberately absent until its frame layout is
         * validated against a known frame. */
        static std::atomic<int> budget{200};
        if (budget.fetch_sub(1) > 0) {
            LOG_WARN("import", "low-pointer arg r3=0x%llx to %s::%s lr=0x%llx r4=0x%llx r5=0x%llx",
                     static_cast<unsigned long long>(ctx.gpr[3]), imp.module, *imp.name ? imp.name : "?",
                     static_cast<unsigned long long>(ctx.lr),
                     static_cast<unsigned long long>(ctx.gpr[4]),
                     static_cast<unsigned long long>(ctx.gpr[5]));
        }
    }
    if (st >= 0) {
        const image::ExportEntry& e = image::exports[st];
        /* A variable's opd is the address of the data, not an OPD. Reading it
         * would take the object's first word as a code pointer; measured on
         * libdmuxpamf that word is a valid OPD, so the call would land on a
         * real function with the wrong signature and report nothing. A data
         * export reached through a call stub is therefore a named ENOSYS, and
         * an unclassified one the same. */
        const ExportLink link = link_export(e, base);
        if (!link.callable) {
            LOG_WARN("import", "call to %s::%s resolved to a %s export (0x%08x); "
                     "not a code address -> CELL_ENOSYS (lr=0x%08x)",
                     imp.module ? imp.module : "?", (imp.name && *imp.name) ? imp.name : "?",
                     export_kind_name(static_cast<image::ExportKind>(e.kind)), e.nid,
                     static_cast<unsigned>(ctx.lr));
            ctx.gpr[3] = static_cast<uint64_t>(lv2::CELL_ENOSYS);
            return;
        }
        uint32_t sp = static_cast<uint32_t>(ctx.gpr[1]);
        st64(base, sp + 0x28, ctx.gpr[2]);
        uint32_t code = link.value;
        ctx.gpr[2] = ld32(base, e.opd + 4);
        if (env::lle_trace && imp.name && std::strstr(imp.name, "SpursEventFlagSet")) {
            static std::atomic<int> n{0};
            if (n.fetch_add(1) < 20)
                LOG_INFO("lle", "EventFlagSet opd=0x%08x -> code=0x%08x known=%d",
                         e.opd, code, int(lookup(code) != nullptr));
        }
        int wait_seq = -1;
        uint32_t wait_mask_ptr = 0;
        uint64_t wait_mask_in = 0;
        if (env::lle_trace && imp.name && std::strstr(imp.name, "SpursEventFlagWait")) {
            static std::atomic<int> n{0};
            wait_seq = n.fetch_add(1) + 1;
            wait_mask_ptr = static_cast<uint32_t>(ctx.gpr[4]);
            wait_mask_in = wait_mask_ptr ? ld16(base, wait_mask_ptr) : 0;
            LOG_INFO("lle", "wait-in  #%d t=%.6f ef=0x%08x mask_ptr=0x%08x mask_in=0x%llx "
                     "wait_mode=0x%x lr=0x%08x",
                     wait_seq, ppu::timebase() / 79.8e6,
                     static_cast<unsigned>(ctx.gpr[3]), wait_mask_ptr,
                     static_cast<unsigned long long>(wait_mask_in),
                     static_cast<unsigned>(ctx.gpr[5]), static_cast<unsigned>(ctx.lr));
        }
        LOG_TRACE("import", "%s::%s -> LLE 0x%08x", imp.module, imp.name, code);
        call_indirect(ctx, base, code);
        ctx.gpr[2] = ld64(base, sp + 0x28);
        if (slot.log_args) LOG_INFO("import", "%s::%s returned 0x%llx", imp.module, imp.name, static_cast<unsigned long long>(ctx.gpr[3]));
        if (import_thread_match)
            LOG_INFO("impthr", "        -> ret=0x%llx", static_cast<unsigned long long>(ctx.gpr[3]));
        if (wait_seq > 0) {
            LOG_INFO("lle", "wait-out #%d t=%.6f ret=0x%llx mask_out=0x%llx",
                     wait_seq, ppu::timebase() / 79.8e6,
                     static_cast<unsigned long long>(ctx.gpr[3]),
                     static_cast<unsigned long long>(wait_mask_ptr ? ld16(base, wait_mask_ptr) : 0));
        }
    if (env::spurs_trace && imp.name && std::strstr(imp.name, "cellSpurs")) {
        static std::atomic<int> n{0};
        if (n.fetch_add(1) < 20000)
            LOG_INFO("spurs", "%s::%s -> 0x%llx (lr 0x%08x)", imp.module, imp.name,
                     static_cast<unsigned long long>(ctx.gpr[3]),
                     static_cast<unsigned int>(ctx.lr));
    }
        return;
    }
    if (st == kHle) {
        LOG_TRACE("import", "%s::%s -> HLE", imp.module, imp.name);
        /* PS3BASE_TOC_TRACE also watches what a handler does to r2: the TOC
         * register must survive an import the caller believes is transparent,
         * and a handler that leaves a scalar in it corrupts the next global
         * access far from here. */
        const uint32_t toc_before = static_cast<uint32_t>(ctx.gpr[2]);
        slot.hle(ctx, base);
        if (env::toc_trace && static_cast<uint32_t>(ctx.gpr[2]) != toc_before) {
            static std::atomic<int> n{0};
            if (n.fetch_add(1) < 50)
                LOG_WARN("toc", "HLE %s::%s changed r2 0x%08x -> 0x%08x (lr=0x%08x th=0x%x)",
                         imp.module, imp.name ? imp.name : "?", toc_before,
                         static_cast<uint32_t>(ctx.gpr[2]),
                         static_cast<uint32_t>(ctx.lr), ctx.thread_id);
        }
        if (import_thread_match)
            LOG_INFO("impthr", "        -> ret=0x%llx", static_cast<unsigned long long>(ctx.gpr[3]));
        if (slot.log_args) LOG_INFO("import", "%s::%s returned 0x%llx", imp.module, imp.name, static_cast<unsigned long long>(ctx.gpr[3]));
        return;
    }
    /* Decision D-002: never a fake success. Returning CELL_OK here told every caller
     * its object had been created when nothing ran -- a mutex existed, a heap was
     * mapped, a thread started -- and the failure surfaced minutes later, far from
     * the cause. The predecessor project lost days to exactly this through
     * sys_ppu_thread_once (docs/decisions.md:23). An unimplemented import returns an
     * explicit error, and it is named.
     *
     * The error is CELL_ENOSYS 0x80010003, the same code the syscall dispatch below
     * returns for a number it does not implement (:1101-1112), and it is the SDK's
     * own "The feature is not yet implemented" (ErrorCodes.h:106). The literal this
     * line used to write, 0x8001003F, is not in the console's enumeration -- that
     * one ends at CELL_ENOLICENT = 0x8001003E -- and came from the predecessor's
     * "generic CELL failure" sentinel. The naming, the once-per-slot rule and the
     * count live in hle_unresolved.cpp with those citations. */
    ctx.gpr[3] = static_cast<uint64_t>(static_cast<int64_t>(
        hle::unresolved_import(slot.warned, imp.module, *imp.name ? imp.name : "?", imp.nid,
                               static_cast<uint32_t>(ctx.lr), ctx.gpr[3], ctx.gpr[4])));
}

void syscall(Context& ctx, uint8_t* base) {
    uint32_t n = static_cast<uint32_t>(ctx.gpr[11]) & 1023;
    auto& slot = lv2::table()[n];
    /* PS3BASE_SYSCALL_LOG=<n>: log the first n syscalls with their number,
     * name and caller. A title that is looping on a timed wait shows the same
     * handful of numbers forever; which handful is the diagnosis. */
    {
        static const long limit = std::getenv("PS3BASE_SYSCALL_LOG")
                                      ? std::atol(std::getenv("PS3BASE_SYSCALL_LOG"))
                                      : 0;
        static long seen = 0;
        static const double after_s = std::getenv("PS3BASE_SYSCALL_AFTER")
                                          ? std::atof(std::getenv("PS3BASE_SYSCALL_AFTER"))
                                          : 0.0;
        static const double t0 = double(ppu::timebase()) / 80000000.0;
        const bool late = (double(ppu::timebase()) / 80000000.0 - t0) >= after_s;
        static const uint32_t only = std::getenv("PS3BASE_SYSCALL_THREAD")
                                          ? static_cast<uint32_t>(std::strtoul(std::getenv("PS3BASE_SYSCALL_THREAD"), nullptr, 0))
                                          : 0;
        if (!late || (only && ctx.thread_id != only)) { /* filtered out */ }
        else if (limit && seen < limit) {
            seen++;
            const char* spec = lv2::spec_name(n);
            LOG_INFO("sys", "%u %s lr=0x%08x r3=0x%llx r4=0x%llx", n,
                     spec ? spec : "?", static_cast<uint32_t>(ctx.cia),
                     static_cast<unsigned long long>(ctx.gpr[3]),
                     static_cast<unsigned long long>(ctx.gpr[4]));
        }
    }
    if (slot.fn) {
        LOG_TRACE("lv2", "%s(0x%llx, 0x%llx, 0x%llx, 0x%llx)", slot.name, static_cast<unsigned long long>(ctx.gpr[3]), static_cast<unsigned long long>(ctx.gpr[4]),
                  static_cast<unsigned long long>(ctx.gpr[5]), static_cast<unsigned long long>(ctx.gpr[6]));
        uint64_t cp0 = critpath::g_on ? __rdtsc() : 0;
        uint32_t cp_arg = static_cast<uint32_t>(ctx.gpr[3]);
        guest::Thread* t = guest::current();
        if (t) {
            t->in_syscall.store(n + 1, std::memory_order_relaxed);
            /* STALLPROBE (ON par defaut, =0 coupe) : de quoi dire, sur la ligne
             * stall, ou un thread attend et depuis quand. Hors sonde, rien. */
            static const bool stallprobe_on = [] {
                const char* e = std::getenv("PS3BASE_STALLPROBE");
                return !(e && *e && e[0] == '0');
            }();
            if (stallprobe_on) {
                t->stall_lr.store(static_cast<uint32_t>(ctx.cia), std::memory_order_relaxed);
                t->stall_since_ms.store(static_cast<uint64_t>(logging::uptime() * 1000.0), std::memory_order_relaxed);
            }
            t->syscalls.fetch_add(1, std::memory_order_relaxed);
            t->syscall_hist[n]++;
            /* Sampled at syscall entry: every thread passes here and r1 is the
             * live frame pointer, so the lowest value seen is how deep the guest
             * stack actually went. Cheap enough to keep always on. */
            stacks::note_sp(t->id, static_cast<uint32_t>(ctx.gpr[1]));
        }
        if (trace::on(trace::SYSCALL)) {
            uint64_t a0 = ctx.gpr[3], a1 = ctx.gpr[4], a2 = ctx.gpr[5];
            uint32_t lr = static_cast<uint32_t>(ctx.lr);
            uint64_t t0 = trace::now_ns();
            ctx.gpr[3] = static_cast<uint64_t>(slot.fn(ctx, base));
            uint64_t us = (trace::now_ns() - t0) / 1000;
            trace::emit(trace::T_SYSCALL, n, a0, a1, a2, ctx.gpr[3], (uint64_t(lr) << 32) | (us > 0xFFFFFFFFull ? 0xFFFFFFFFull : us));
        } else {
            /* Timed only when the diagnostic overlay asks for it: at level 3 the
             * number answers "which syscall ate the frame". At any lower level
             * the two clock reads are not taken at all. */
            static const uint64_t slow_syscall_us = [] {
                const char* e = std::getenv("PS3BASE_SLOW_SYSCALL_US");
                return e ? uint64_t(std::strtoull(e, nullptr, 0)) : 2000ull;
            }();
            if (gpu::overlay::level() >= 3) {
                const auto s0 = std::chrono::steady_clock::now();
                ctx.gpr[3] = static_cast<uint64_t>(slot.fn(ctx, base));
                const uint64_t us = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now() - s0).count());
                /* 2 ms is an eighth of a frame: below that, "slow" would be a
                 * label rather than a diagnosis. */
                if (us >= slow_syscall_us) gpu::overlay::stats::syscall_slow(n, us);
            } else {
                ctx.gpr[3] = static_cast<uint64_t>(slot.fn(ctx, base));
            }
        }
        if (t) {
            t->in_syscall.store(0, std::memory_order_relaxed);
            t->stall_since_ms.store(0, std::memory_order_relaxed);
        }
        if (cp0) critpath::syscall_done(n, cp0, static_cast<uint32_t>(ctx.lr), cp_arg, static_cast<uint32_t>(ctx.gpr[1]));
        /* How often each syscall answers ESRCH or EPERM. The task asks for "the
         * ESRCH/EPERM count"; the only honest denominator is the dispatcher,
         * because those codes come from many handlers and a per-module count
         * silently omits the rest. Defined and reported by lv2/lwmutex.cpp,
         * where the report that prints it already lives. */
        lv2::syscall_error_note(n, static_cast<int32_t>(ctx.gpr[3]));
        return;
    }
    /* A syscall nobody implemented returns ENOSYS, named, once. It does NOT
     * return 0: CELL_OK from something that did not run tells the caller its
     * state was created when it was not, and the failure then surfaces far
     * from here -- a title that believes a mutex exists, a heap was mapped, a
     * thread was started. The number and its specification name are both
     * logged so the gap is actionable rather than mysterious. */
    if (!lv2::g_warned[n].exchange(1)) {
        const char* spec_name = lv2::spec_name(n);
        LOG_WARN("lv2", "ENOSYS: syscall %u (%s) not implemented, lr=0x%08x r3=0x%llx",
                 n, spec_name ? spec_name : "not in the LV2 table",
                 static_cast<uint32_t>(ctx.cia),
                 static_cast<unsigned long long>(ctx.gpr[3]));
    }
    /* CELL_ENOSYS is 0x80010003 (runtime/include/runtime/kernel.h:14). The
     * literal here was 0x8001003F -- the last member of the error enumeration,
     * not ENOSYS-- so an unimplemented syscall reported a code that exists
     * nowhere in the console's table (audit/resolve-fallback.md). */
    ctx.gpr[3] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(lv2::CELL_ENOSYS)));
}

}

namespace lv2 {
/* The declaration lives in kernel.h under lv2; the implementation belongs with
 * the dispatch table it asks about, under ppu. One forwarder keeps both true. */
bool has_code_at(uint32_t addr) { return ppu::has_code_at(addr); }

/* Same forwarder, same reason: the interval table lives with the dispatch
 * table it indexes. */
uint32_t span_entry_at(uint32_t addr) { return ppu::span_entry_at(addr); }
}  // namespace lv2
