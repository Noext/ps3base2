#include "runtime/critpath.h"
#include "runtime/pgwrite.h"
#include "runtime/rsx_iomap.h"
#include "runtime/host.h"
#include "runtime/codewatch.h"
#include "runtime/regions.h"
#include "runtime/placement.h"
#include "runtime/hostsleep.h"
#include "event.h"
#include "gpu/presenter.h"
#include "gpu/rsx.h"
#include "gpu/rsx_method.h"
#include "runtime/trace.h"
#include "ppu/ops.h"
#include "runtime/reservation.h"
#include "runtime/hooks.h"
#include "runtime/hostsleep.h"
#include "runtime/thread.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>
#elif !defined(__wasm__) && !defined(__EMSCRIPTEN__)
#include <x86intrin.h>
#else
/* wasm: no x86 intrinsics; cycles.h supplies what is needed. */
#include "runtime/cycles.h"
#endif

namespace crash {
std::string sample_stack(void* native, int depth);
void profile_thread(void* native, const char* name);
}

namespace rdcapture { void maybe_capture(uint64_t flips); }

namespace hle {
void gcm_call_flip_handler(ppu::Context& ctx, uint8_t* base);
/* Queue the handlers the title registered, for delivery on a guest thread. */
void gcm_post_flip();
void gcm_post_vblank();
}  // namespace hle

namespace lv2 {

struct RsxState {
    std::mutex m;
    uint32_t local_size = 0;
    uint32_t device_addr = 0;
    uint32_t ctx_base = 0;
    uint32_t dma_control = 0;
    uint32_t driver_info = 0;
    uint32_t reports = 0;
    uint32_t queue_id = 0;
    uint32_t port_id = 0;
    uint32_t io_table[512] = {};
    std::atomic<bool> running{false};
    uint32_t sema_ctx_406e = 0;
    uint32_t sema_off_406e = 0;
    uint32_t sema_ctx_4097 = 0;
    uint32_t sema_off_4097 = 0;
    uint32_t report_ctx = 0;
    bool call_active = false;
    uint32_t call_return = 0;
    uint64_t flips = 0;
    std::atomic<uint32_t> last_method{0};
    std::atomic<uint32_t> last_arg{0};
    std::atomic<uint32_t> waiting_addr{0};
    std::atomic<uint32_t> waiting_value{0};
    std::atomic<int64_t> pending_flip{-1};
    /* STALLPROBE-SPEC §4: author of the guest store that last advanced the
     * FIFO put, latched once per image by flip_done. Empty until armed. */
    std::atomic<uint32_t> unblocked_tid{0};
    std::atomic<const char*> unblocked_by{nullptr};
};

RsxState g_rsx;

/* STALLPROBE-SPEC kill-switch: PS3BASE_STALLPROBE, ON par defaut ; =0 coupe.
 * Evaluated once, on the first call; while OFF the put line is never armed, so
 * no store is inspected and no clock is taken -- the only residue is this
 * branch. */
static bool stallprobe_on() {
    static const bool on = [] {
        const char* e = std::getenv("PS3BASE_STALLPROBE");
        return !(e && *e && e[0] == '0');
    }();
    return on;
}

uint32_t io_to_ea(uint32_t io) {
    uint32_t page = g_rsx.io_table[(io >> 20) & 511];
    if (!page) return 0;
    return (page << 20) | (io & 0xFFFFF);
}
/* The two primitives cellGcmSys needs to place a guest buffer in the RSX address
 * space. Kept here rather than in the HLE module because io_table is private to
 * this file and the mapping must stay consistent with what the FIFO walker reads.
 */

/* Map ea -> io for size bytes, 1 MB at a time. Mirrors gcmMapEaIoAddress
 * (refs/.../cellGcmSys.cpp:1064): all three arguments are 1 MB aligned, and the
 * only thing that makes it a mapping is the io_table write. */
int32_t gcm_map_ea_io(uint32_t ea, uint32_t io, uint32_t size) {
    if (!size || (ea & 0xFFFFF) || (io & 0xFFFFF) || (size & 0xFFFFF)) return CELL_GCM_ERROR_FAILURE;
    /* A guest buffer this runtime has not mapped is a caller bug, not a request
     * to satisfy: mapping it would make the walker read memory that is not there. */
    if (!vm::range_mapped(ea, size)) {
        LOG_WARN("gcm", "MapEaIoAddress(ea=0x%x, io=0x%x, size=0x%x): ea is not mapped", ea, io, size);
        return CELL_GCM_ERROR_FAILURE;
    }
    for (uint32_t off = 0; off < size; off += 0x100000)
        g_rsx.io_table[((io + off) >> 20) & 511] = (ea + off) >> 20;
    LOG_INFO("gcm", "MapEaIoAddress ea=0x%x io=0x%x size=0x%x", ea, io, size);
    return CELL_OK;
}

/* Is this 1 MB io page already spoken for? */
bool rsx_io_page_taken(uint32_t io) {
    return g_rsx.io_table[(io >> 20) & 511] != 0;
}



namespace {
#if defined(PS3BASE_RSX_METHOD_TRACE) && PS3BASE_RSX_METHOD_TRACE
std::atomic<uint32_t> g_texunit_writes[64];
std::atomic<uint32_t> g_tex_first_reg{0};
std::atomic<int> g_tex_first_count{0};
#endif


constexpr uint32_t CONTEXT_ID = 0x55555555;
/* Now taken from the region table: PS3BASE_MEMORY=compact moves video memory
 * down to close the 1792 MB hole, and every RSX access resolves through this. */
const uint32_t LOCAL_BASE = vm::region_bases().video;


struct DummyPort : Object {};

uint32_t head_addr(uint32_t head) { return g_rsx.driver_info + 0x10B8 + head * 0x40; }

void send_event(uint64_t bits) {
    uint32_t handlers = vm::read32(g_rsx.driver_info + 0x12C0);
    if (!(bits >> 32) && !(handlers & bits)) return;
    auto q = get<EventQueue>(g_rsx.queue_id);
    if (!q) return;
    const Event ev{(uint64_t(1) << 32) | g_rsx.port_id, 0, bits, 0};
    for (int i = 0; i < 100; i++) {
        /* Count a refusal only on the last attempt: the retries below are one
         * event, and counting each EBUSY would report 100 lost events for a
         * delivery that succeeded on the hundredth try. */
        if (push_event(q, ev, i == 99) != CELL_EBUSY) break;
        host::sleep_ms(1);
    }
}




uint32_t get_address(uint32_t offset, uint32_t loc) {
    switch (loc) {
    case 0:
    case 0xFEED0000: return LOCAL_BASE + offset;
    case 1:
    case 0xFEED0001: return io_to_ea(offset);
    case 0x66626660: return g_rsx.reports + 0x1400 + offset;
    case 0xBAD68000: return io_to_ea(0x0E000000 + offset);
    case 0x66606660:
    case 0x66616661: return g_rsx.reports + offset;
    case 0x56616660:
    case 0x56616661: return g_rsx.device_addr + offset;
    default:
        LOG_WARN("rsx", "unknown DMA context 0x%08x (offset 0x%x)", loc, offset);
        return 0;
    }
}

void rsx_write32(uint32_t addr, uint32_t value) {
    uint32_t be = __builtin_bswap32(value);
    rsv::store_locked(addr, &be, 4);
}

/* ---- stallprobe : silence du FIFO, CPU reel et appels par thread ----------
 * Une image dure gap_ms (flip a flip). La ligne `stall:` est emise pour un
 * trou > 50 ms ET pour une image normale sur 30 (sample=1), afin de comparer
 * lente et normale avec les memes champs. cpu=[Nom:ms] est le temps user+kernel
 * consomme par chaque thread PPU PENDANT l'image : GetThreadTimes sur son
 * handle natif, une lecture par thread et par image (jamais par draw). A
 * defaut, QueryThreadCycleTime ramene par la frequence du compteur de
 * performance. calls=[Nom:uN,yN] est le delta de syscall_hist[141] (usleep) et
 * [43] (yield) sur la meme image : u>0/y>0 alors que cpu ~= 0 designe un thread
 * qui attend, pas un thread qui travaille. Le FIFO note l'instant de chaque
 * commande lue ; rsx_silence_ms est le plus long trou entre deux commandes de
 * l'image, donc le temps ou le thread FIFO n'a rien execute.
 * Probe ON par defaut, PS3BASE_STALLPROBE=0 coupe : aucun thread decrit, aucun
 * handle lu, aucune allocation. Budget total kStallMaxLines lignes par run. */
static std::atomic<uint64_t> g_stall_last_cmd_qpc{0};
static std::atomic<uint64_t> g_stall_max_us{0};

struct StallThreadPrev {
    uint32_t id = 0;
    std::string name;
    uint64_t cpu_100ns = 0; /* user+kernel, unites FILETIME */
    uint32_t usleep = 0;    /* syscall_hist[141] */
    uint32_t yield = 0;     /* syscall_hist[43] */
    double last_cpu_ms = 0.0;
    uint32_t last_du = 0, last_dy = 0;
};

static std::vector<StallThreadPrev> g_stall_prev;
static uint32_t g_stall_lines = 0;
static constexpr uint32_t kStallMaxLines = 400; /* stall + echantillons */
static constexpr uint32_t kStallSampleEvery = 30;

/* Temps CPU du thread en unites de 100 ns. */
static bool stall_cpu_100ns(void* native, uint64_t& total) {
#if defined(_WIN32)
    FILETIME creation, exit_time, kernel, user;
    if (native && GetThreadTimes(static_cast<HANDLE>(native), &creation, &exit_time, &kernel, &user)) {
        total = ((uint64_t(kernel.dwHighDateTime) << 32) | kernel.dwLowDateTime) +
                ((uint64_t(user.dwHighDateTime) << 32) | user.dwLowDateTime);
        return true;
    }
    const uint64_t qpf = host::qpf();
    if (native && qpf) {
        total = host::thread_cycles(native) * 10000000ull / qpf;
        return true;
    }
    return false;
#else
    (void)native;
    (void)total;
    return false;
#endif
}

/* Appelee a chaque image (flip), probe ON : lit le CPU et les compteurs de
 * chaque thread une seule fois, et memorise le delta de CETTE image. La ligne
 * n'est formatee que si elle est emise. */
static void stall_tick() {
    if (!stallprobe_on()) return;
    for (auto& tp : guest::snapshot()) {
        StallThreadPrev* prev = nullptr;
        for (auto& p : g_stall_prev) {
            if (p.id == tp->id) {
                prev = &p;
                break;
            }
        }
        if (!prev) {
            g_stall_prev.push_back(StallThreadPrev{});
            prev = &g_stall_prev.back();
            prev->id = tp->id;
        }
        prev->name = tp->name;
        const uint64_t hist_usleep = tp->syscall_hist[141];
        const uint64_t hist_yield = tp->syscall_hist[43];
        uint64_t total = 0;
        const bool have_cpu = stall_cpu_100ns(tp->native, total);
        prev->last_cpu_ms = have_cpu ? double(total - prev->cpu_100ns) / 10000.0 : 0.0;
        prev->last_du = static_cast<uint32_t>(hist_usleep - prev->usleep);
        prev->last_dy = static_cast<uint32_t>(hist_yield - prev->yield);
        if (have_cpu) prev->cpu_100ns = total;
        prev->usleep = static_cast<uint32_t>(hist_usleep);
        prev->yield = static_cast<uint32_t>(hist_yield);
    }
}

static void stall_emit(double gap_ms, double t_s) {
    if (!stallprobe_on()) return;
    const bool slow = gap_ms > 50.0;
    const bool sample = (g_rsx.flips % kStallSampleEvery) == 0;
    if (!slow && !sample) return;
    if (g_stall_lines >= kStallMaxLines) return;
    g_stall_lines++;

    const uint64_t sil_us = g_stall_max_us.exchange(0, std::memory_order_relaxed);
    g_stall_last_cmd_qpc.store(0, std::memory_order_relaxed);

    std::string cpu, calls;
    cpu.reserve(512);
    calls.reserve(512);
    char buf[192];
    const double now_ms = t_s * 1000.0;
    auto live = guest::snapshot();
    for (auto& tp : live) {
        const StallThreadPrev* prev = nullptr;
        for (auto& p : g_stall_prev) {
            if (p.id == tp->id) {
                prev = &p;
                break;
            }
        }
        const double cpu_ms = prev ? prev->last_cpu_ms : 0.0;
        const uint32_t du = prev ? prev->last_du : 0;
        const uint32_t dy = prev ? prev->last_dy : 0;
        if (cpu.size() < 600) {
            std::snprintf(buf, sizeof buf, "%s%s:%.2f", cpu.empty() ? "" : ";", tp->name.c_str(), cpu_ms);
            cpu += buf;
        }
        if (calls.size() < 480) {
            std::snprintf(buf, sizeof buf, "%s%s:u%u,y%u", calls.empty() ? "" : ";", tp->name.c_str(), du, dy);
            calls += buf;
        }
    }
    if (cpu.size() >= 600) cpu += ";...";
    if (calls.size() >= 480) calls += ";...";

    char threads[640];
    size_t off = 0;
    threads[0] = 0;
    for (auto& tp : live) {
        if (off >= sizeof threads - 2) break;
        const uint32_t sc = tp->in_syscall.load(std::memory_order_relaxed);
        const double since = double(tp->stall_since_ms.load(std::memory_order_relaxed));
        int n;
        if (sc) {
            n = std::snprintf(threads + off, sizeof threads - off, "%s%s:blocked sys=%u lr=0x%08x since=%.1f",
                              off ? ";" : "", tp->name.c_str(), sc - 1,
                              tp->stall_lr.load(std::memory_order_relaxed),
                              since > 0.0 ? now_ms - since : -1.0);
        } else {
            n = std::snprintf(threads + off, sizeof threads - off, "%s%s:running pc=0x%08x",
                              off ? ";" : "", tp->name.c_str(),
                              static_cast<uint32_t>(tp->ctx.cia));
        }
        if (n <= 0) break;
        off += static_cast<size_t>(n);
    }
    if (off >= sizeof threads - 2) {
        if (off > sizeof threads - 4) off = sizeof threads - 4;
        std::snprintf(threads + off, sizeof threads - off, "...");
    }

    const char* by = g_rsx.unblocked_by.load(std::memory_order_relaxed);
    LOG_WARN("probe",
             "stall: gap_ms=%.1f t=%.1f sample=%d rsx_silence_ms=%.1f rsx_wait=%s unblocked_by=%s unblocked_tid=%u "
             "cpu=[%s] calls=[%s] threads=[%s]",
             gap_ms, t_s, sample ? 1 : 0, double(sil_us) / 1000.0,
             g_rsx.waiting_addr ? "sema_wait" : "fifo_empty", by ? by : "none",
             g_rsx.unblocked_tid.load(std::memory_order_relaxed), cpu.c_str(), calls.c_str(), threads);
}

void flip_done(uint32_t buffer) {
    uint32_t h = head_addr(1);
    vm::write32(h + 8, vm::read32(h + 8) | 0x80000000u);
    vm::write64(h, ppu::timebase());
    vm::write32(h + 0x10, buffer);
    pgw::fill(g_rsx.reports + 0x10, 0, 16);
    g_rsx.flips++;
    /* STALLPROBE-SPEC §4: name the guest thread whose put unblocked this image.
     * cw::put_name()/put_tid() are the last store to dma_control+0x40, captured
     * by the line watch armed in fifo_thread(); OFF leaves them untouched. */
    if (stallprobe_on()) {
        g_rsx.unblocked_by.store(cw::put_name(), std::memory_order_relaxed);
        g_rsx.unblocked_tid.store(cw::put_tid(), std::memory_order_relaxed);
    }
    rdcapture::maybe_capture(g_rsx.flips);
    if (critpath::g_on) critpath::flip(g_rsx.flips);
    if (trace::on(trace::RSX)) trace::emit(trace::T_FLIP, buffer, g_rsx.flips);
    static auto last = std::chrono::steady_clock::now();
    static double worst = 0.0;
    static uint32_t over50 = 0, over100 = 0;
    auto now = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(now - last).count();
    stall_tick();
    stall_emit(ms, logging::uptime());
    last = now;
    worst = (std::max)(worst, ms);
    over50 += ms > 50.0;
    over100 += ms > 100.0;
    if ((g_rsx.flips % 60) == 1) {
        LOG_INFO("rsx", "flip %llu (buffer %u) worst %.1f ms, >50ms %u, >100ms %u", static_cast<unsigned long long>(g_rsx.flips), buffer, worst, over50, over100);
        worst = 0.0;
        over50 = over100 = 0;
    }
    send_event(1u << 4);
}

int64_t context_attribute(uint32_t package, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6) {
    switch (package) {
    case 0x001:
        vm::write32(g_rsx.dma_control + 0x44, static_cast<uint32_t>(a3));
        vm::write32(g_rsx.dma_control + 0x40, static_cast<uint32_t>(a4));
        return CELL_OK;
    case 0x102: {
#if defined(PS3BASE_FLIP_PROBE) && PS3BASE_FLIP_PROBE
        /* Are the flips OUR counter or the game's activity? Count the vblank
         * packets (package 0x102) that drive gpu::flip. If the two numbers match,
         * the flips are derived from our own packet handling, not from the guest
         * requesting a presentation. */
        {
            static std::atomic<uint64_t> pkts{0};
            const uint64_t n = pkts.fetch_add(1, std::memory_order_relaxed) + 1;
            if ((n % 200) == 0) LOG_INFO("flipprobe", "vblank packets %llu", (unsigned long long)n);
        }
#endif
        uint32_t head = static_cast<uint32_t>(a3);
        uint32_t v = static_cast<uint32_t>(a4);
        uint32_t buffer = (v & 0x80000000u) ? (v & 0xF) : 0;
        if ((v & 0x80000000u) && buffer > 7) buffer = vm::read32(head_addr(head) + 0x14);
        /* PS3BASE_FLIP_COUNT: how many 0x102 packets present, and how many fall
         * back to gpu::flip() (which does NOT present). The guest issues flips at
         * ~60/s by its own timestamps while the window shows 24.9, so the question
         * is whether the difference is lost here or further down. */
        static const bool flip_count = std::getenv("PS3BASE_FLIP_COUNT") != nullptr;
        const bool presented = gpu::rsx::present(buffer);
        /* A console calls the title's flip handler once per presented frame. The address is
         * whatever the title registered through cellGcmSetFlipHandler; until this call existed,
         * the callback was stored and never invoked, so a signal the world waits for was
         * never raised. See docs/perf/0081 and 0082. */
        /* The title registered a flip handler and a real console calls it once per
         * presented frame. Delivered on a guest thread (stack + TOC + TLS), because a
         * fresh Context on this thread has r1 = 0 and killed the title after one frame.
         * Measured before: both handlers registered at t=0.06 and never called, the
         * world never advanced (~0.15 draw per frame, black panel, Wine and console). */
        hle::gcm_post_flip();
        if (!presented) gpu::flip(buffer);
        if (flip_count) {
            static std::atomic<uint64_t> ok{0}, no{0};
            (presented ? ok : no).fetch_add(1, std::memory_order_relaxed);
            const uint64_t n = ok.load() + no.load();
            if ((n % 300) == 0)
                LOG_INFO("flipcount", "packets %llu  presented %llu  fallback %llu",
                         (unsigned long long)n, (unsigned long long)ok.load(),
                         (unsigned long long)no.load());
        }
        if (hooks::fps_unlock_active()) {
            static int64_t next_flip = 0;
            double target = hooks::fps_unlock_target();
            int64_t period = static_cast<int64_t>(1e9 / (target > 1.0 ? target : 59.94) / ppu::time_scale());
            int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
            if (next_flip && now < next_flip) {
                host::sleep_until_ns(next_flip);
                now = next_flip;
            }
            next_flip = (next_flip && now - next_flip < period) ? next_flip + period : now + period;
            flip_done(buffer);
            return CELL_OK;
        }
        g_rsx.pending_flip = buffer;
        while (g_rsx.pending_flip >= 0 && g_rsx.running) host::sleep_ms(0);
        return CELL_OK;
    }
    case 0x103: {
        uint32_t head = static_cast<uint32_t>(a3) & 1;
        uint32_t id = static_cast<uint32_t>(a4);
        uint32_t h = head_addr(head);
        vm::write32(h + 0x14, id);
        vm::write32(h + 8, vm::read32(h + 8) | 0x40000000u | (1u << (id & 7)));
        send_event(1u << (5 + head));
        return CELL_OK;
    }
    case 0x10A: {
        uint32_t head = static_cast<uint32_t>(a3);
        if (head > 7) return -17;
        uint32_t h = head_addr(head);
        vm::write32(h + 8, (vm::read32(h + 8) & static_cast<uint32_t>(a4)) | static_cast<uint32_t>(a5));
        return CELL_OK;
    }
    case 0xFEF:
        if (static_cast<uint32_t>(a4) != vm::read32(g_rsx.driver_info + 0x12CC)) {
            vm::write32(g_rsx.driver_info + 0x12CC, static_cast<uint32_t>(a4));
        }
        send_event(1u << 7);
        return CELL_OK;
    case 0x104:
        gpu::set_display_buffer(static_cast<uint32_t>(a3) & 0xFF, static_cast<uint32_t>(a5), static_cast<uint32_t>(a5 >> 32), static_cast<uint32_t>(a4 >> 32),
                                static_cast<uint32_t>(a4));
        return CELL_OK;
    case 0x100: case 0x101: case 0x105: case 0x106: case 0x108: case 0x10B: case 0x10C: case 0x10D:
    case 0x300: case 0x301: case 0x302: case 0x600: case 0x601: case 0x602: case 0x603:
        LOG_INFO("rsx", "context attribute 0x%x a3 0x%llx a4 0x%llx a5 0x%llx a6 0x%llx", package, static_cast<unsigned long long>(a3), static_cast<unsigned long long>(a4),
                 static_cast<unsigned long long>(a5), static_cast<unsigned long long>(a6));
        return CELL_OK;
    default:
        LOG_WARN("rsx", "unknown context attribute package 0x%x", package);
        return CELL_EINVAL;
    }
}

void semaphore_wait(uint32_t addr, uint32_t value) {
    static const uint64_t tdr_us = std::getenv("GOWA_TDR_US") ? std::strtoull(std::getenv("GOWA_TDR_US"), nullptr, 10) : 1000000;
    g_rsx.waiting_addr = addr;
    g_rsx.waiting_value = value;
    auto start = std::chrono::steady_clock::now();
    for (int spins = 0; g_rsx.running; spins++) {
        if (vm::read32(addr) == value) {
            g_rsx.waiting_addr = 0;
            return;
        }
        if (spins < 64) {
            std::this_thread::yield();
            continue;
        }
        host::sleep_ms(0);
        if (tdr_us && (spins & 255) == 0) {
            auto waited = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
            if (static_cast<uint64_t>(waited) > tdr_us) {
                LOG_ERROR("rsx", "semaphore acquire timed out: 0x%08x == 0x%x (value 0x%x)", addr, value, vm::read32(addr));
                g_rsx.waiting_addr = 0;
                return;
            }
        }
    }
}

std::atomic<uint64_t> g_method_counts[0x4000];
uint64_t g_sema_ticks = 0, g_sema_waits = 0;

void execute(uint32_t reg, uint32_t arg) {
    /* 0.8.205.0: compteurs de diagnostic (histogramme par registre +
     * dernier registre/arg) derriere un drapeau lu une fois. En production
     * UWP ils ne sont jamais poses: execute() ne paie plus 3 atomiques
     * par methode. Pose, comportement identique a avant. */
    static const bool method_stats = std::getenv("PS3BASE_RSX_METHOD_STATS") != nullptr;
    if (method_stats) {
        std::atomic<uint64_t>& mc = g_method_counts[(reg >> 2) & 0x3FFF];
        mc.store(mc.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
        g_rsx.last_method.store(reg, std::memory_order_relaxed);
        g_rsx.last_arg.store(arg, std::memory_order_relaxed);
    }
    if (reg >= 0xE000) LOG_DEBUG("rsx", "driver method 0x%04x arg 0x%08x", reg, arg);
    static const double trace_at = std::getenv("GOWA_RSX_TRACE") ? std::atof(std::getenv("GOWA_RSX_TRACE")) : -1.0;
    static const double trace_end = std::getenv("GOWA_RSX_TRACE_END") ? std::atof(std::getenv("GOWA_RSX_TRACE_END")) : 1e9;
    if (trace_at >= 0.0) {
        double now = logging::uptime();
        if (now >= trace_at && now < trace_end) LOG_INFO("rsxm", "0x%04x 0x%08x", reg, arg);
    }
#if defined(PS3BASE_RSX_METHOD_TRACE) && PS3BASE_RSX_METHOD_TRACE
    if (reg >= 0x1A00 && reg < 0x2000) {
        const uint32_t k = (reg - 0x1A00) / 0x20;
        if (k < 64) g_texunit_writes[k].fetch_add(1, std::memory_order_relaxed);
        /* Record the first few EXACT registers: "1A00-1FFF has writes" does not say
         * which unit or which field, and the stub hooks on field 0 only. */
        if (g_tex_first_count.load(std::memory_order_relaxed) < 12) {
            const int n = g_tex_first_count.fetch_add(1, std::memory_order_relaxed);
            if (n < 12) LOG_INFO("texreg", "first write 0x%04x = 0x%08x (unit %u field 0x%x)",
                                 reg, arg, k, (reg - 0x1A00) % 0x20);
        }
    }
#endif
#if defined(PS3BASE_TEXSTAT) && PS3BASE_TEXSTAT
    /* Does the guest write a TEXTURE-UNIT register (0x1A00 + unit*0x20, field 0)
     * at all? Two instruments agreed on zero for wasm; this counts it in the same
     * place the writable registers are handled, so a native run can be compared
     * with identical instrumentation. */
    {
        static std::atomic<uint32_t> hits{0}, total{0};
        total.fetch_add(1, std::memory_order_relaxed);
        if (reg >= 0x1A00 && reg < 0x1C00 && ((reg - 0x1A00) % 0x20) == 0) {
            const uint32_t n = hits.fetch_add(1, std::memory_order_relaxed) + 1;
            if (n <= 5) LOG_INFO("texstat", "TEXTURE-UNIT write #%u reg 0x%04x arg 0x%08x", n, reg, arg);
        }
        const uint32_t t = total.load(std::memory_order_relaxed);
        if (t && (t % 500000) == 0)
            LOG_INFO("texstat", "methods %u, texture-unit writes %u", t, hits.load());
    }
#endif
#if defined(PS3BASE_TEXREG_FIFO) && PS3BASE_TEXREG_FIFO
    /* Does the FIFO ever carry TEXTURE_OFFSET (0x1A00 + unit*0x20, field 0)?
     * Measured at the FIFO itself, so the stub's own dispatch cannot hide it. */
    {
        static std::atomic<uint32_t> hits{0};
        if (reg >= 0x1A00 && reg < 0x1C00 && ((reg - 0x1A00) & 0x1F) == 0) {
            const uint32_t n = hits.fetch_add(1, std::memory_order_relaxed) + 1;
            if (n <= 6) LOG_INFO("texfifo", "TEXTURE_OFFSET write #%u reg 0x%04x off 0x%08x", n, reg, arg);
        }
    }
#endif
    if (reg < 0xE000) gpu::rsx::method(reg, arg);
    switch (reg) {
    case 0x50: case 0x68: case 0x6C: case 0x1D70: case 0x1D74: case 0x1800:
        gpu::rsx::sync_decodes();
        break;
    default:
        if (reg >= 0xE000) gpu::rsx::sync_decodes();
        break;
    }
    switch (reg) {
    case 0x50: vm::write32(g_rsx.dma_control + 0x48, arg); break;
    case 0x60: g_rsx.sema_ctx_406e = arg; break;
    case 0x64: g_rsx.sema_off_406e = arg; break;
    case 0x68:
        LOG_DEBUG("rsx", "acquire ctx 0x%08x off 0x%x == 0x%x", g_rsx.sema_ctx_406e, g_rsx.sema_off_406e, arg);
        if (uint32_t a = get_address(g_rsx.sema_off_406e, g_rsx.sema_ctx_406e)) {
            if (trace::on(trace::RSX)) trace::emit(trace::T_SEMA, 0x68, a, arg, vm::read32(a));
            if (vm::read32(a) != arg) {
                uint64_t t0 = host::qpc();
                semaphore_wait(a, arg);
                g_sema_ticks += host::qpc() - t0;
                g_sema_waits++;
            }
        }
        break;
    case 0x6C:
        LOG_DEBUG("rsx", "release ctx 0x%08x off 0x%x = 0x%x", g_rsx.sema_ctx_406e, g_rsx.sema_off_406e, arg);
        if (uint32_t a = get_address(g_rsx.sema_off_406e, g_rsx.sema_ctx_406e)) {
            if (a == g_rsx.device_addr + 0x30 && !arg) arg = 1;
            if (trace::on(trace::RSX)) trace::emit(trace::T_SEMA, 0x6C, a, arg);
            rsx_write32(a, arg);
        }
        break;
    case 0x1A4: g_rsx.sema_ctx_4097 = arg; break;
    case 0x1A8: g_rsx.report_ctx = arg; break;
    case 0x1D6C: g_rsx.sema_off_4097 = arg; break;
    case 0x1D70:
        LOG_DEBUG("rsx", "backend release ctx 0x%08x off 0x%x = 0x%x", g_rsx.sema_ctx_4097, g_rsx.sema_off_4097, arg);
        if (uint32_t a = get_address(g_rsx.sema_off_4097, g_rsx.sema_ctx_4097)) {
            if (trace::on(trace::RSX)) trace::emit(trace::T_SEMA, 0x1D70, a, (arg & 0xFF00FF00u) | ((arg & 0xFF) << 16) | ((arg >> 16) & 0xFF));
            rsx_write32(a, (arg & 0xFF00FF00u) | ((arg & 0xFF) << 16) | ((arg >> 16) & 0xFF));
        }
        break;
    case 0x1D74:
        LOG_DEBUG("rsx", "texture release ctx 0x%08x off 0x%x = 0x%x", g_rsx.sema_ctx_4097, g_rsx.sema_off_4097, arg);
        if (uint32_t a = get_address(g_rsx.sema_off_4097, g_rsx.sema_ctx_4097)) {
            if (trace::on(trace::RSX)) trace::emit(trace::T_SEMA, 0x1D74, a, arg);
            rsx_write32(a, arg);
        }
        break;
    case 0x1800: {
        uint32_t offset = arg & 0xFFFFFF;
        uint32_t loc = g_rsx.report_ctx ? g_rsx.report_ctx : 0x66626660;
        if (uint32_t a = get_address(offset, loc)) {
            uint8_t rep[16];
            uint64_t t = __builtin_bswap64(ppu::timebase());
            std::memcpy(rep, &t, 8);
            std::memset(rep + 8, 0, 8);
            if ((arg >> 24) == 1) {
                uint32_t v = __builtin_bswap32(gpu::rsx::zpass_value(a));
                std::memcpy(rep + 8, &v, 4);
            }
            rsv::store_locked(a, rep, 16);
            if (trace::on(trace::RSX)) {
                uint32_t v;
                std::memcpy(&v, rep + 8, 4);
                trace::emit(trace::T_REPORT, arg >> 24, a, __builtin_bswap32(v));
            }
            static const bool report_log = std::getenv("GOWA_REPORT_LOG") != nullptr;
            if (report_log) LOG_INFO("rsx", "report type %u loc 0x%08x off 0x%x -> ea 0x%08x", arg >> 24, loc, offset, a);
        }
        break;
    }
    case 0xE920: context_attribute(0x102, 0, arg, 0, 0); break;
    case 0xE924: context_attribute(0x102, 1, arg, 0, 0); break;
    case 0xEB00: context_attribute(0xFEF, 0, arg, 0, 0); break;
    default:
        if (reg >= 0xE940 && reg < 0xE960) context_attribute(0x103, (reg - 0xE940) / 4, arg, 0, 0);
        break;
    }
}

void* g_fifo_handle = nullptr;

struct LineReader {
    uint32_t line = ~0u;
    alignas(16) uint8_t buf[128];
    uint32_t read(uint32_t ea) {
        uint32_t l = ea & ~127u;
        if (l != line) {
            rsv::snapshot(l, buf);
            line = l;
        }
        uint32_t v;
        std::memcpy(&v, buf + (ea & 127u), 4);
        return __builtin_bswap32(v);
    }
};

void fifo_thread() {
    host::set_thread_name("RSX FIFO");
    placement::apply("fifo");
    /* 0.8.145.0 ENV CONSOLE: placement epingle etait coupe (GOWA_PLACE=off)
     * par crainte d epingler hors du conteneur -- ce qui laisse le thread
     * FIFO a priorite normale, en concurrence avec tout le reste sur les
     * coeurs limites. Priorite haute posee directement (mesure avant/apres
     * ledger/drawprof en jeu). Sans affinite: le masque du conteneur reste
     * libre de placer. */
#if !defined(_WIN32) && !defined(THREAD_PRIORITY_HIGHEST)
    /* THREAD_PRIORITY_HIGHEST is a Windows SDK constant (value 2). host::
     * set_priority turns it into a negative nice on POSIX, so the value is what
     * matters, not the name -- but the name does not exist outside Windows and
     * this line never compiled on Linux. */
#  define THREAD_PRIORITY_HIGHEST 2
#endif
    host::set_priority(THREAD_PRIORITY_HIGHEST);
    g_fifo_handle = host::current_native();
    if (std::getenv("GOWA_PROFILE_FIFO")) crash::profile_thread(g_fifo_handle, "rsx fifo");
    LOG_INFO("rsx", "null RSX FIFO thread started");
    uint32_t ctrl = g_rsx.dma_control;
    /* STALLPROBE-SPEC §4: arm the put word's line so every guest store that
     * advances the FIFO is attributed to the writing thread. Snapshot now: the
     * context allocation happened before this thread was created. */
    if (ctrl && stallprobe_on()) cw::note_put_line(ctrl + 0x40);
    uint32_t idle = 0;
    static const uint64_t idle_us = std::getenv("GOWA_FIFO_IDLE_US") ? std::strtoull(std::getenv("GOWA_FIFO_IDLE_US"), nullptr, 0) : 1000;
    uint64_t idle_since = 0, idle_ticks = 0, sleeps = 0, window_start = host::qpc();
    uint64_t window_tsc = __rdtsc(), exec_tsc = 0, methods = 0;
    uint64_t store_last = 0;
    uint64_t kind_tsc[5] = {}, kind_n[5] = {};
    /* 0.8.163.0 SONDE RESIDU (3): temps FIFO hors execution de paquets
     * (boucle, lectures, classement) et boucles sans paquet. Permet de
     * nommer le residu slowframe ~=36 ms/trame hors draw/fence/present. */
    uint64_t loop_tsc = 0, loop_n = 0, empty_n = 0;
    auto idle_wait = [&](uint32_t spins) {
        if (!idle_since) idle_since = host::qpc();
        if (++idle < spins) {
            std::this_thread::yield();
        } else {
            sleeps++;
            host::sleep_us(idle_us);
        }
    };
    static const auto special = [] {
        std::array<uint8_t, 0x4000> t{};
        std::memcpy(t.data(), gpu::rsx::special_methods(), t.size());
        for (uint32_t r : {0x50u, 0x60u, 0x64u, 0x68u, 0x6Cu, 0x1A4u, 0x1A8u, 0x1D6Cu, 0x1D70u, 0x1D74u, 0x1800u}) t[r >> 2] = 1;
        for (uint32_t r = 0xE000; r < 0x10000; r += 4) t[r >> 2] = 1;
        return t;
    }();
    uint32_t* regs = gpu::rsx::registers();
    static const bool full_dispatch = std::getenv("GOWA_RSX_TRACE") || std::getenv("GOWA_RSX_STATS");
    /* A method the console does not declare is a broken FIFO, not a register.
     *
     * The reference latches the value and asks afterwards (RSXFIFO.cpp:982 then
     * :991); an undeclared number reaches invalid_method, which logs the method,
     * its argument, the packet's start and its count, then recovers
     * (rsx_methods.cpp:19-31). This runtime latched and said nothing, and the
     * latch happened below on a fast path that never even calls
     * gpu::rsx::method(), so there was no place but here to report it.
     *
     * Latching is kept: it is what the console's dispatch does before it decides.
     * PS3BASE_RSX_UNKNOWN=drop also refuses the latch and discards the rest of
     * the packet -- the part of recover_fifo() this architecture can reproduce;
     * runtime/src/gpu/rsx_method.cpp says why it is not the default.
     *
     * Returns true when the caller must stop the packet. */
    auto unknown_method = [](uint32_t reg, uint32_t arg, uint32_t method, uint32_t count, uint32_t get, uint32_t i) {
        if (gpu::rsx::method_known(reg)) return false;
        const gpu::rsx::UnknownMethod u = gpu::rsx::note_unknown_method(reg, arg, method, count);
        if (u.drop && i + 1 < count)
            LOG_WARN("rsx", "desynchronised packet at 0x%08x: dropped %u of %u arguments after 0x%04x", get, count - i - 1, count, reg);
        return u.drop;
    };
    uint32_t loops = 0;
    while (g_rsx.running) {
        uint64_t now = (++loops & 4095) == 0 ? host::qpc() : window_start;
        if (now - window_start >= 5 * host::qpf()) {
            double span = double(now - window_start);
            uint64_t tsc = __rdtsc();
            LOG_INFO("rsx", "fifo 5s: busy %.1f%%, idle %.1f%%, semaphore wait %.1f%% (%.0f/s), %.0f idle sleeps/s, methods %.1f%% (%.0fk/s)", 100.0 * (span - idle_ticks - g_sema_ticks) / span,
                     100.0 * idle_ticks / span, 100.0 * g_sema_ticks / span, g_sema_waits * double(host::qpf()) / span, sleeps * double(host::qpf()) / span,
                     100.0 * double(exec_tsc) / double(tsc - window_tsc), methods * double(host::qpf()) / span / 1000.0);
            static const char* kinds[5] = {"draw", "flip", "clear", "bulk", "other"};
            std::string split;
            for (int k = 0; k < 5; k++) {
                char b[64];
                std::snprintf(b, sizeof b, " %s %.1f%% (%.0fk/s)", kinds[k], 100.0 * double(kind_tsc[k]) / double(tsc - window_tsc), kind_n[k] * double(host::qpf()) / span / 1000.0);
                split += b;
                kind_tsc[k] = kind_n[k] = 0;
            }
            LOG_INFO("rsx", "fifo 5s packets:%s", split.c_str());
            /* 0.8.163.0 SONDE RESIDU: part hors paquets = 100 - methods - idle - sema. */
            {
                const double dtsc = double(tsc - window_tsc);
                LOG_INFO("rsx", "fifo residu 5s: horspaquets %.1f%% boucles %.0fk/s vides %.0fk/s", 100.0 - 100.0 * double(exec_tsc) / dtsc - 100.0 * idle_ticks / span - 100.0 * g_sema_ticks / span, loop_n * double(host::qpf()) / span / 1000.0, empty_n * double(host::qpf()) / span / 1000.0);
                loop_tsc = loop_n = empty_n = 0;
            }
            if (const char* sp = std::getenv("GOWA_STORE_PROBE"); sp && *sp && std::string(sp) != "0") {
                const uint64_t calls = rsv::store_calls();
                LOG_INFO("rsx", "store 5s: %llu calls total, %.0fk/s in this window",
                         static_cast<unsigned long long>(calls), double(calls - store_last) * double(host::qpf()) / span / 1000.0);
                store_last = calls;
            }
            window_start = now;
            window_tsc = tsc;
            idle_ticks = sleeps = g_sema_ticks = g_sema_waits = exec_tsc = methods = 0;
        }
        /* PS3BASE_FIFO_DUMP: what the walker actually sees.
     *
     * "RSX busy 100%, methods 0.0%" has three possible causes and they read
     * identically in the periodic stats: an empty FIFO (get == put, so the loop
     * spins on idle_wait), a FIFO whose contents are not methods, or a get
     * pointing somewhere io_to_ea cannot translate. Printing the two counters
     * and the first words at get tells them apart in one line. */
    static const bool fifo_dump = std::getenv("PS3BASE_FIFO_DUMP") != nullptr;  /* hoiste: lu une fois, pas par iteration */
    if (fifo_dump) {
        static std::atomic<int> dn{0};
        const int k = dn.fetch_add(1, std::memory_order_relaxed);
        if (k < 6) {
            const uint32_t p = vm::read32(ctrl + 0x40);
            const uint32_t g = vm::read32(ctrl + 0x44);
            const uint32_t e = io_to_ea(g);
            LOG_INFO("fifodump", "put=0x%08x get=0x%08x ea=0x%08x mapped=%d first=%08x %08x %08x %08x",
                     p, g, e, int(e != 0),
                     e ? vm::read32(e) : 0, e ? vm::read32(e + 4) : 0,
                     e ? vm::read32(e + 8) : 0, e ? vm::read32(e + 12) : 0);
        }
    }
    uint32_t put = vm::read32(ctrl + 0x40);
        uint32_t get = vm::read32(ctrl + 0x44);
        if (get == put) {
            empty_n++;  /* 0.8.163.0 */
            idle_wait(256);
            continue;
        }
        if (idle_since) {
            idle_ticks += host::qpc() - idle_since;
            idle_since = 0;
        }
        idle = 0;
        const uint64_t seg_t0 = __rdtsc();  /* 0.8.163.0: borne segment hors exec */
        static uint32_t hist_get[64], hist_cmd[64], hist_put[64];
        static uint32_t hist_n = 0;
        uint32_t ea = io_to_ea(get);
        if (!ea) {
            static uint32_t dumped = 0xFFFFFFFF;
            if (dumped != get) {
                dumped = get;
                for (uint32_t i = 0; i < 64; i++) {
                    uint32_t k = (hist_n + i) & 63;
                    LOG_ERROR("rsx", "  hist get 0x%08x cmd 0x%08x put 0x%08x", hist_get[k], hist_cmd[k], hist_put[k]);
                }
                for (uint32_t h = 1; h <= 4; h++) {
                uint32_t lastget = hist_get[(hist_n - h) & 63];
                uint32_t lea = io_to_ea(lastget & ~0x3Fu);
                if (lea) {
                    for (int r = -4; r < 4; r++) {
                        uint32_t a = lea + r * 32;
                        LOG_ERROR("rsx", "  mem io 0x%08x: %08x %08x %08x %08x %08x %08x %08x %08x", (lastget & ~0x3Fu) + r * 32, vm::read32(a), vm::read32(a + 4), vm::read32(a + 8), vm::read32(a + 12),
                                  vm::read32(a + 16), vm::read32(a + 20), vm::read32(a + 24), vm::read32(a + 28));
                    }
                }
                }
            }
            LOG_ERROR("rsx", "FIFO get 0x%08x not IO-mapped (put 0x%08x)", get, put);
            host::sleep_ms(10);
            continue;
        }
        LineReader reader;
        uint32_t cmd = reader.read(ea);
        if (cmd) {
            if (stallprobe_on()) {
                const uint64_t nowq = host::qpc();
                const uint64_t prev = g_stall_last_cmd_qpc.exchange(nowq, std::memory_order_relaxed);
                if (prev && nowq > prev && host::qpf() > 0) {
                    const uint64_t us = (nowq - prev) * 1000000ull / host::qpf();
                    uint64_t cur = g_stall_max_us.load(std::memory_order_relaxed);
                    while (us > cur && !g_stall_max_us.compare_exchange_weak(cur, us)) {}
                }
            }
            hist_get[hist_n & 63] = get;
            hist_cmd[hist_n & 63] = cmd;
            hist_put[hist_n & 63] = put;
            hist_n++;
        }
        static const bool trace = std::getenv("GOWA_RSX_TRACE") != nullptr;
        if (trace) LOG_INFO("rsxc", "get 0x%08x cmd 0x%08x", get, cmd);
        if ((cmd & 0xE0000003) == 0x20000000 || (cmd & 0xE0000003) == 0x00000001) {
            uint32_t target = (cmd & 3) == 1 ? cmd & 0xFFFFFFFC : cmd & 0x1FFFFFFC;
            if (target == get) {
                idle_wait(20000);
                continue;
            }
            static const uint32_t delay_us = std::getenv("GOWA_FIFO_DELAY_US") ? std::atoi(std::getenv("GOWA_FIFO_DELAY_US")) : 0;
            if (delay_us) host::sleep_us(delay_us);
            vm::write32(ctrl + 0x44, target);
            continue;
        }
        if ((cmd & 3) == 2) {
            if (g_rsx.call_active) LOG_WARN("rsx", "nested FIFO call at 0x%08x (return 0x%08x)", get, g_rsx.call_return);
            g_rsx.call_active = true;
            g_rsx.call_return = get + 4;
            vm::write32(ctrl + 0x44, cmd & 0x1FFFFFFC);
            continue;
        }
        if ((cmd & 0xFFFF0003) == 0x00020000) {
            if (!g_rsx.call_active) {
                LOG_ERROR("rsx", "FIFO return without call at 0x%08x", get);
                for (uint32_t i = 0; i < 64; i++) {
                    uint32_t k = (hist_n + i) & 63;
                    LOG_ERROR("rsx", "  hist get 0x%08x cmd 0x%08x put 0x%08x", hist_get[k], hist_cmd[k], hist_put[k]);
                }
                vm::write32(ctrl + 0x44, get + 4);
                continue;
            }
            g_rsx.call_active = false;
            vm::write32(ctrl + 0x44, g_rsx.call_return);
            continue;
        }
        uint32_t count = (cmd >> 18) & 0x7FF;
        uint32_t method = cmd & 0xFFFC;
        bool noninc = (cmd & 0xE0030003) == 0x40000000;
        static const uint32_t log_method = std::getenv("GOWA_FIFO_LOG_METHOD") ? static_cast<uint32_t>(std::strtoul(std::getenv("GOWA_FIFO_LOG_METHOD"), nullptr, 0)) : 0;
        static uint32_t logged_packets = 0;
        if (log_method && method <= log_method && log_method < method + count * 4 && logged_packets < 400 && (method != 0x1EFC || reader.read(ea + 4) < 8)) {
            logged_packets++;
            std::string args;
            for (uint32_t i = 0; i < count && i < 20; i++) {
                char b[12];
                std::snprintf(b, sizeof b, " %08x", reader.read(ea + 4 + i * 4));
                args += b;
            }
            LOG_INFO("rsxpkt", "get 0x%08x cmd 0x%08x method 0x%04x count %u%s:%s", get, cmd, method, count, noninc ? " noninc" : "", args.c_str());
            if (std::getenv("GOWA_FIFO_RECHECK")) {
                host::sleep_us(2000);
                std::string later;
                for (uint32_t i = 0; i < count + 1 && i < 21; i++) {
                    char b[12];
                    std::snprintf(b, sizeof b, " %08x", vm::read32(ea + i * 4));
                    later += b;
                }
                LOG_INFO("rsxpkt", "  2ms later:%s", later.c_str());
            }
        }
        uint64_t x0 = __rdtsc();
        if (!noninc && !trace && (method == 0x0100 || (method >= 0x0B80 && method < 0x0C00) || (method >= 0x1EFC && method < 0x2000))) {
            uint32_t args[2048];
            for (uint32_t i = 0; i < count; i++) args[i] = reader.read(ea + 4 + i * 4);
            for (uint32_t i = 0; i < count;) {
                uint32_t reg = method + i * 4;
                if (uint32_t k = gpu::rsx::method_run(reg, args + i, count - i)) {
                    i += k;
                    continue;
                }
                if (unknown_method(reg, args[i], method, count, get, i)) break;
                execute(reg, args[i]);
                i++;
            }
        } else if (!noninc || method != 0x0100) {
            for (uint32_t i = 0; i < count; i++) {
                /* The method id is 16 bits: the reference masks it the same way
                 * ((command.reg & 0xffff) >> 2, RSXFIFO.cpp:979). Without the
                 * mask a grouped packet whose header claims more arguments than
                 * the register file holds walks regs[0x4000] out of bounds --
                 * and a desynchronised header is exactly a count nobody checked. */
                uint32_t reg = (noninc ? method : method + i * 4) & 0xFFFF;
                uint32_t arg = reader.read(ea + 4 + i * 4);
                if (unknown_method(reg, arg, method, count, get, i)) break;
                if (!full_dispatch && !special[reg >> 2]) {
                    regs[reg >> 2] = arg;
#if defined(PS3BASE_GROUPED_PROBE) && PS3BASE_GROUPED_PROBE
                    /* The ONLY place a grouped packet writes a register, and the
                     * only measurement that can see surface and texture writes:
                     * everything here bypasses method(). Record the first few
                     * surface/texture writes and their order. */
                    if (reg == 0x200 || reg == 0x204) {
                        /* Count EVERY write to the clip, with its value: a single
                         * zero write is a reset; a later non-zero write would be
                         * the real configuration. */
                        static std::atomic<uint32_t> cnt[2], maxv[2];
                        const int i = reg == 0x200 ? 0 : 1;
                        const uint32_t c = cnt[i].fetch_add(1) + 1;
                        if (arg > maxv[i].load()) maxv[i].store(arg);
                        if ((c & 0x3FF) == 0 || c <= 3)
                            LOG_INFO("clipwrite", "reg 0x%03x = 0x%08x (#%u, max so far 0x%08x)",
                                     reg, arg, c, maxv[i].load());
                    }
#endif
                    continue;
                }
                execute(reg, arg);
            }
        }
        uint64_t dx = __rdtsc() - x0;
        loop_tsc += (__rdtsc() - seg_t0) - dx;  /* 0.8.163.0: temps hors execution de cette iteration */
        loop_n++;
        exec_tsc += dx;
        methods += count;
        uint32_t end = noninc ? method + 4 : method + count * 4;
        /* PS3BASE_DRAW_LOG=1: one line per draw packet. A draw is a BEGIN_END
         * (0x1808). Primitive, vertex count, target surface and texture state
         * all live in the register file, so this works without a GPU -- which
         * matters, because the Vulkan renderer cannot start in this environment
         * and the guest buffer therefore never receives the result. */
        {
            static const bool draw_log = std::getenv("PS3BASE_DRAW_LOG") != nullptr;
            if (draw_log && method <= 0x1808 && 0x1808 < end) {
                auto reg = [&](uint32_t r) { return regs[r >> 2]; };
                /* A unit is enabled by bit 31 of its CONTROL0, as RPCS3 reads
                 * it (RSXTexture.cpp: fragment_texture::enabled). 0x1D00 is not
                 * the enable register; using it reported every draw as
                 * untextured, which was an error in this instrument. */
                auto unit_enabled = [&](uint32_t u) { return (reg(0x1A0C + u * 0x20) >> 31) & 1u; };
                uint32_t te = 0;
                for (uint32_t u = 0; u < 4; u++) if (unit_enabled(u)) te |= 1u << u;
                /* The surface registers, at the offsets the method table gives
                 * them (refs/rpcs3/rpcs3/Emu/RSX/gcm_enums.h:560-570):
                 *   0x0200 SURFACE_CLIP_HORIZONTAL  origin_x | width<<16
                 *   0x0204 SURFACE_CLIP_VERTICAL    origin_y | height<<16
                 *   0x0208 SURFACE_FORMAT           colour/depth format, NOT a size
                 *   0x020C SURFACE_PITCH_A          pitch, NOT a height
                 *   0x0220 SURFACE_COLOR_TARGET     0 = surface A
                 *   0x0210 SURFACE_COLOR_AOFFSET    where the colour surface is
                 * The previous line read 0x0200 as an address, 0x0208 as a width
                 * and 0x020C as a height, so it printed "0x0 151650632x5120" --
                 * a format and a pitch dressed as a target. That is what sent
                 * the diagnosis after a corrupt surface that was never corrupt:
                 * an instrument that misnames its own registers is worse than
                 * none, because its numbers look like evidence. */
                const uint32_t clip_h = reg(0x0200);
                const uint32_t clip_v = reg(0x0204);
                const uint32_t surf_fmt = reg(0x0208);
                const uint32_t surf_pitch = reg(0x020C);
                const uint32_t surf_target = reg(0x0220);
                const uint32_t surf_off = reg(0x0210);
                LOG_INFO("draw", "prim 0x%x idx 0x%x/%u vtx 0x%x target %u off 0x%x %ux%u pitch %u fmt 0x%x tex %s",
                         reg(0x1808), reg(0x1674), reg(0x1678) & 0xFFFF, reg(0x1680),
                         surf_target, surf_off,
                         clip_h >> 16, clip_v >> 16, surf_pitch, surf_fmt, te ? "on" : "off");
                /* Which texture is actually bound, per unit. The text runs use a
                 * specific atlas; if the bound address or format is not that
                 * atlas, the striping comes from a wrong binding, not from the
                 * decode. */
                if (te) {
                    for (uint32_t u = 0; u < 4; u++) {
                        if (!((te >> u) & 1u)) continue;
                        const uint32_t b = 0x1A00 + u * 0x20;
                        const uint32_t off = reg(b) & 0x7FFFFFFF;
                        const uint32_t fmt = reg(b + 4);
                        const uint32_t rect = reg(b + 0x18);
                        const uint32_t c1 = reg(b + 0x10);
                        LOG_INFO("drawtex",
                                 "unit %u off 0x%x fmt 0x%02x %ux%u mips %u minfilt 0x%x mag 0x%x",
                                 u, off, (fmt >> 8) & 0xFF,
                                 rect >> 16, rect & 0xFFFF,
                                 ((c1 >> 16) & 0xF) + 1,
                                 (c1 >> 4) & 0x3, c1 & 0x3);
                    }
                }
            }
        }
        int kind = (method <= 0x1808 && 0x1808 < end) ? 0 : (method <= 0xE924 && 0xE920 < end) ? 1 : (method <= 0x1D94 && 0x1D94 < end) ? 2
                 : (!noninc && (method == 0x0100 || (method >= 0x0B80 && method < 0x0C00) || (method >= 0x1EFC && method < 0x2000))) ? 3 : 4;
        kind_tsc[kind] += dx;
        kind_n[kind] += count;
        vm::write32(ctrl + 0x44, get + 4 + count * 4);
    }
}

void vblank_thread() {
    host::set_thread_name("RSX VBlank");
    placement::apply("vblank");
    /* 59.94 Hz is the console's NTSC field rate, and it is what
     * cellVideoOutGetState reports (flag 0x0001). GOWA_VBLANK_HZ exists to
     * TEST the other case: this title is the European build, and several
     * unverified reports say San Andreas runs at 25 fps in PAL 50 Hz. The
     * measurement it enables is whether the game's own pacing follows the
     * field rate. It is a measurement knob, not a behaviour change: unset,
     * the period is the console's 16683333 ns exactly as before. */
    static const uint64_t period_ns = [] {
        const char* e = std::getenv("GOWA_VBLANK_HZ");
        const double hz = e ? std::atof(e) : 0.0;
        if (hz >= 20.0 && hz <= 240.0) return static_cast<uint64_t>(1e9 / hz);
        return static_cast<uint64_t>(16683333);
    }();
    /* --- Sonde de cadence (GOWA_CADENCE_PROBE=1) -------------------------
     * Mesure demandee : la cible de cadence du titre est un global (0xB89288),
     * le drapeau PAL un octet (0xA4E89B) et le mode video un int (0xC24CC8).
     * On les relit une fois par seconde, avec l'horloge du run et le nombre de
     * flips, pour savoir si et quand le titre bascule de 30 a 25 images/s.
     * Desactivee par defaut : sans la variable, rien ne change. */
    const bool cadence_probe = [] {
        const char* e = std::getenv("GOWA_CADENCE_PROBE");
        return e && *e && std::string(e) != "0";
    }();
    const auto probe_t0 = std::chrono::steady_clock::now();
    auto probe_next = probe_t0;
    uint64_t probe_last_flips = 0;
    /* 0.8.172.0 SONDE VBLANK (mesure seule): intervalles reels entre
     * emissions vblank (min/moy/max) + retard au reveil, fenetre 5 s.
     * Ne change ni la cadence (59,94 Hz) ni l attente du flip. */
    auto vb_t0 = std::chrono::steady_clock::now();
    uint64_t vb_n = 0, vb_flips0 = 0;
    double vb_min = 1e9, vb_max = 0.0, vb_sum = 0.0;
    uint64_t vb_late_n = 0; double vb_late_max = 0.0;
    auto vb_win = std::chrono::steady_clock::now();
    uint64_t vb_win_n = 0, vb_win_flips = 0;
    auto next = std::chrono::steady_clock::now();
    while (g_rsx.running) {
        next += std::chrono::nanoseconds(static_cast<int64_t>(period_ns / ppu::time_scale()));
        host::sleep_until_ns(std::chrono::duration_cast<std::chrono::nanoseconds>(next.time_since_epoch()).count());
        {  /* 0.8.172.0 sonde intervalles vblank */
            const auto _now = std::chrono::steady_clock::now();
            const double _dt = std::chrono::duration<double, std::milli>(_now - vb_t0).count();
            if (vb_n) { vb_min = std::min(vb_min, _dt); vb_max = std::max(vb_max, _dt); vb_sum += _dt; }
            vb_t0 = _now; vb_n++;
            const double _late = std::chrono::duration<double, std::milli>(_now - next).count();
            if (_late > 0.1) { vb_late_n++; vb_late_max = std::max(vb_late_max, _late); }
            vb_win_n++;
            if (_now - vb_win >= std::chrono::seconds(5)) {
                const uint64_t _fl = std::atomic_ref<uint64_t>(g_rsx.flips).load(std::memory_order_relaxed);
                const uint64_t _dfl = _fl >= vb_win_flips ? _fl - vb_win_flips : 0;
                if (vb_n > 2) {
                    LOG_INFO("rsx", "vblank sonde 5s: n=%llu flips=%llu vblanks/flip=%.2f intervalle ms min %.2f moy %.2f max %.2f | reveils en retard %llu max %.2f ms",
                             (unsigned long long)vb_win_n, (unsigned long long)_dfl,
                             _dfl ? double(vb_win_n) / double(_dfl) : 0.0,
                             vb_min, vb_sum / double(vb_n - 1), vb_max,
                             (unsigned long long)vb_late_n, vb_late_max);
                }
                vb_win_flips = _fl; vb_win = _now; vb_win_n = 0;
                vb_min = 1e9; vb_max = 0.0; vb_sum = 0.0; vb_n = 0; vb_late_n = 0; vb_late_max = 0.0; vb_t0 = _now;
            }
        }
        if (cadence_probe) {
            auto now = std::chrono::steady_clock::now();
            if (now >= probe_next) {
                probe_next += std::chrono::seconds(1);
                const uint64_t flips = std::atomic_ref<uint64_t>(g_rsx.flips).load(std::memory_order_relaxed);
                const double t = std::chrono::duration<double>(now - probe_t0).count();
                const unsigned flag = vm::range_mapped(0xA4E89B, 4) ? vm::ptr(0xA4E89B)[0] : 0xFFFFFFFFu;
                const unsigned target = vm::range_mapped(0xB89288, 4) ? vm::read32(0xB89288) : 0xFFFFFFFFu;
                const unsigned mode = vm::range_mapped(0xC24CC8, 4) ? vm::read32(0xC24CC8) : 0xFFFFFFFFu;
                LOG_INFO("cadprobe", "t=%.2f target=%u (raw 0x%08x) pal=%u mode=%u flips=%llu dflips=%llu", t, target, target, flag,
                         mode, static_cast<unsigned long long>(flips), static_cast<unsigned long long>(flips - probe_last_flips));
                probe_last_flips = flips;
            }
        }
        uint32_t h = head_addr(1);
        vm::write64(h + 0x30, vm::read64(h + 0x30) + 1);
        uint64_t tb = ppu::timebase();
        vm::write32(h + 0x1C, static_cast<uint32_t>(tb));
        vm::write32(h + 0x3C, static_cast<uint32_t>(tb >> 32));
        int64_t pf = g_rsx.pending_flip.exchange(-1);
        if (pf >= 0) flip_done(static_cast<uint32_t>(pf));
        /* One field has elapsed: the title's vblank handler is what its frame pacing
         * is built on, and nothing called it before. */
        hle::gcm_post_vblank();
        send_event(1u << 1);
    }
}

}

uint32_t rsx_address(uint32_t offset, uint32_t loc) { return get_address(offset, loc); }

uint32_t rsx_io_to_ea(uint32_t io) { return io_to_ea(io); }

uint64_t rsx_flip_count() { return std::atomic_ref<uint64_t>(g_rsx.flips).load(std::memory_order_relaxed); }

/* STALLPROBE-SPEC §4, for the stall line: the guest thread whose store to
 * dma_control+0x40 advanced put for the image that just flipped. "none" is the
 * honest answer when nothing was captured (watch still OFF, or put never
 * written since arming). */
const char* rsx_unblocked_by() {
    const char* n = g_rsx.unblocked_by.load(std::memory_order_relaxed);
    return n ? n : "none";
}

uint32_t rsx_unblocked_tid() { return g_rsx.unblocked_tid.load(std::memory_order_relaxed); }

void rsx_status() {
    if (!g_rsx.dma_control) return;
    if (g_fifo_handle) LOG_INFO("status", "rsx fifo stack: %s", crash::sample_stack(g_fifo_handle, 16).c_str());
    if (std::getenv("GOWA_RSX_STATS")) {
        std::string line;
        char b[32];
        int n = 0;
        for (uint32_t i = 0; i < 0x4000; i++) {
            uint64_t c = g_method_counts[i].load();
            if (!c) continue;
            std::snprintf(b, sizeof b, " %04x:%llu", i * 4, static_cast<unsigned long long>(c));
            line += b;
            if (++n % 16 == 0) {
                LOG_INFO("rsxstat", "%s", line.c_str());
                line.clear();
            }
        }
        if (!line.empty()) LOG_INFO("rsxstat", "%s", line.c_str());
    }
    uint32_t put = vm::read32(g_rsx.dma_control + 0x40), get = vm::read32(g_rsx.dma_control + 0x44);
    LOG_INFO("status", "rsx handlers 0x%08x head1 flags 0x%08x vblanks %llu", vm::read32(g_rsx.driver_info + 0x12C0), vm::read32(head_addr(1) + 8),
             static_cast<unsigned long long>(vm::read64(head_addr(1) + 0x30)));
    LOG_INFO("status", "rsx put 0x%08x get 0x%08x ref 0x%08x flips %llu last method 0x%04x arg 0x%08x wait 0x%08x==0x%08x (now 0x%08x)", put, get,
             vm::read32(g_rsx.dma_control + 0x48), static_cast<unsigned long long>(g_rsx.flips), g_rsx.last_method.load(), g_rsx.last_arg.load(),
             g_rsx.waiting_addr.load(), g_rsx.waiting_value.load(), g_rsx.waiting_addr ? vm::read32(g_rsx.waiting_addr) : 0);
}

LV2_SYSCALL(666, sys_rsx_device_open) { return CELL_OK; }
LV2_SYSCALL(667, sys_rsx_device_close) { return CELL_OK; }

LV2_SYSCALL(675, sys_rsx_device_map) {
    std::lock_guard lk(g_rsx.m);
    if (!g_rsx.device_addr) {
        g_rsx.device_addr = vm::alloc(vm::Region::RsxContext, 0x100000, 0x100000);
        if (!g_rsx.device_addr) return CELL_ENOMEM;
    }
    vm::write64(u32arg(ctx, 0), g_rsx.device_addr);
    return CELL_OK;
}

LV2_SYSCALL(676, sys_rsx_device_unmap) { return CELL_OK; }

LV2_SYSCALL(668, sys_rsx_memory_allocate) {
    uint64_t size = u64arg(ctx, 2);
    if (!size || size % 0x100000 || size > 0x10000000) return -17;
    if (!vm::map(LOCAL_BASE, static_cast<uint32_t>(size))) return CELL_ENOMEM;
    g_rsx.local_size = static_cast<uint32_t>(size);
    vm::write32(u32arg(ctx, 0), 0x5A5A5A5B);
    vm::write64(u32arg(ctx, 1), LOCAL_BASE);
    LOG_INFO("rsx", "local memory 0x%llx bytes at 0x%08x", static_cast<unsigned long long>(size), LOCAL_BASE);
    return CELL_OK;
}

LV2_SYSCALL(669, sys_rsx_memory_free) { return CELL_OK; }

LV2_SYSCALL(670, sys_rsx_context_allocate) {
    if (!g_rsx.local_size) return CELL_EINVAL;
    uint32_t area = vm::alloc(vm::Region::RsxContext, 0x300000, 0x100000);
    if (!area) return CELL_ENOMEM;
    g_rsx.ctx_base = area;
    g_rsx.dma_control = area;
    g_rsx.driver_info = area + 0x100000;
    g_rsx.reports = area + 0x200000;
    uint32_t r = g_rsx.reports;
    static const uint32_t pattern[4] = {0x1337C0D3, 0x1337BABE, 0x1337BEEF, 0x1337F001};
    for (uint32_t i = 0; i < 1024; i++) vm::write32(r + i * 4, pattern[i & 3]);
    for (uint32_t i = 0; i < 64; i++) {
        vm::write64(r + 0x1000 + i * 16, ~0ull);
        vm::write64(r + 0x1000 + i * 16 + 8, 0);
    }
    for (uint32_t i = 0; i < 2048; i++) {
        vm::write64(r + 0x1400 + i * 16, ~0ull);
        vm::write32(r + 0x1400 + i * 16 + 8, 0);
        vm::write32(r + 0x1400 + i * 16 + 12, 0xFFFFFFFF);
    }
    uint32_t d = g_rsx.driver_info;
    pgw::fill(d, 0, 0x12F8);
    vm::write32(d + 0x00, 0x211);
    vm::write32(d + 0x04, 0x5C);
    vm::write32(d + 0x08, g_rsx.local_size);
    vm::write32(d + 0x0C, 1);
    vm::write32(d + 0x10, 500000000);
    vm::write32(d + 0x14, 650000000);
    vm::write32(d + 0x2C, 0x1000);
    vm::write32(d + 0x30, 0);
    vm::write32(d + 0x34, 0x1400);
    vm::write32(d + 0x54, static_cast<uint32_t>(u64arg(ctx, 5)));
    auto q = std::make_shared<EventQueue>();
    q->size = 0x20;
    q->name = "_gcmQ";
    g_rsx.queue_id = add_object(0x8D000000, q);
    register_for_report(g_rsx.queue_id, q);  /* _gcmQ: absent from PS3BASE_QUEUE_COUNTS otherwise */
    g_rsx.port_id = add_object(0x0E000000, std::make_shared<DummyPort>());
    vm::write32(d + 0x12D0, g_rsx.queue_id);
    pgw::fill(area, 0, 0x100);
    if (g_rsx.device_addr) vm::write32(g_rsx.device_addr + 0x30, 1);
    vm::write32(u32arg(ctx, 0), CONTEXT_ID);
    vm::write64(u32arg(ctx, 1), g_rsx.dma_control);
    vm::write64(u32arg(ctx, 2), g_rsx.driver_info);
    vm::write64(u32arg(ctx, 3), g_rsx.reports);
    if (!g_rsx.running.exchange(true)) {
#if defined(__wasm__) || defined(__EMSCRIPTEN__)
        /* The FIFO thread is skipped: it wants a 32 MB pthread stack (the vertex
         * decompiler builds multi-megabyte strings) and pthread_attr_setstacksize
         * aborts in the browser.
         *
         * The VBLANK thread must still run. It is what increments g_rsx.flips, and
         * the guest polls that counter through sys_timer_usleep in a loop:
         *   L_1307a00: sys_timer_usleep(30); if (target != [obj+8]) goto L_1307a00
         * With no vblank thread the counter never moves and the title waits
         * forever -- measured: 193k syscalls, 99% of them sys_timer_usleep, 24
         * modules started and then no progress.
         *
         * vblank_thread needs no GPU: it increments a counter and sleeps. Starting
         * it restores the clock the guest is waiting on. */
        std::thread(vblank_thread).detach();
        /* The FIFO thread is what the guest actually waits on: it advances the
         * RSX-context field the title polls. It was skipped because it asks for a
         * 32 MB stack, which aborts in the browser.
         *
         * A plain std::thread gets the default stack (Emscripten's
         * -sSTACK_SIZE, 5 MB unless raised) and that is enough for the decompiler
         * as long as its GLSL buffer is bounded -- which it is by
         * kGlslCap below. So start it without the pthread_attr dance. */
        std::thread(fifo_thread).detach();
        LOG_WARN("rsx", "fifo and vblank threads started with default stacks");
#elif defined(_WIN32)
        /* No pthread in the UWP DLL. CreateThread takes the stack size, which
         * the FIFO thread needs: the decompiler builds multi-megabyte GLSL
         * strings and the CRT default would overflow. */
        std::thread t([] {
            HANDLE h = CreateThread(nullptr, 32u * 1024 * 1024,
                                    [](LPVOID) -> DWORD { fifo_thread(); return 0; },
                                    nullptr, 0, nullptr);
            if (h) CloseHandle(h);
        });
        t.detach();
        std::thread(vblank_thread).detach();
#else
        /* A dedicated stack for the FIFO thread: the vertex decompiler builds
         * multi-megabyte GLSL strings, and the default 8 MiB was not enough --
         * the overflow corrupted an ostream and surfaced as a crash inside
         * operator<<, several frames from the real cause. */
        std::thread t([] {
            pthread_attr_t attr;
            pthread_attr_init(&attr);
            pthread_attr_setstacksize(&attr, 32 * 1024 * 1024);
            pthread_t th;
            pthread_create(&th, &attr, [] (void*) -> void* { fifo_thread(); return nullptr; }, nullptr);
            pthread_attr_destroy(&attr);
            pthread_join(th, nullptr);
        });
        t.detach();
        std::thread(vblank_thread).detach();
#endif
    }
    LOG_INFO("rsx", "context at 0x%08x (driver 0x%08x reports 0x%08x queue 0x%x)", area, g_rsx.driver_info, g_rsx.reports, g_rsx.queue_id);
    return CELL_OK;
}

LV2_SYSCALL(671, sys_rsx_context_free) {
    if (u32arg(ctx, 0) != CONTEXT_ID) return CELL_EINVAL;
    return CELL_OK;
}

LV2_SYSCALL(672, sys_rsx_context_iomap) {
    if (u32arg(ctx, 0) != CONTEXT_ID) return CELL_EINVAL;
    uint32_t io = u32arg(ctx, 1), ea = u32arg(ctx, 2), size = u32arg(ctx, 3);
    if ((io | ea | size) & 0xFFFFF || !size) return CELL_EINVAL;
    for (uint32_t off = 0; off < size; off += 0x100000) g_rsx.io_table[((io + off) >> 20) & 511] = (ea + off) >> 20;
    LOG_INFO("rsx", "iomap io 0x%08x -> ea 0x%08x size 0x%x", io, ea, size);
    return CELL_OK;
}

LV2_SYSCALL(673, sys_rsx_context_iounmap) {
    uint32_t io = u32arg(ctx, 1), size = u32arg(ctx, 2);
    for (uint32_t off = 0; off < size; off += 0x100000) g_rsx.io_table[((io + off) >> 20) & 511] = 0;
    return CELL_OK;
}

LV2_SYSCALL(674, sys_rsx_context_attribute) {
    /* Tried: call the title's flip handler here when pkg == 0x102. Measured: it never fires,
     * because the guest publishes flips through the FIFO ring buffer, not through this syscall
     * (5101 frames in 199 s with no handler call, docs/perf/0085). Removed rather than left as
     * code that looks like it does something. */
    if (u32arg(ctx, 0) != CONTEXT_ID || !g_rsx.driver_info) return CELL_EINVAL;
    return context_attribute(u32arg(ctx, 1), u64arg(ctx, 2), u64arg(ctx, 3), u64arg(ctx, 4), u64arg(ctx, 5));
}


LV2_SYSCALL(677, sys_rsx_attribute) { return CELL_OK; }

}
