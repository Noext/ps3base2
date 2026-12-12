#include "runtime/placement.h"
#include "runtime/pgwrite.h"
#include "runtime/host.h"
#include "runtime/jobsys.h"
#include "../jobsys/edge_consumer.h"
#include "spu/aot.h"
#include "spu/dma_list.h"
#include "hle.h"
#include "edge/edge_gpu.h"
#include "edge/edge_adapters.h"
#include "edge/edge_ovl.h"
#include "thread.h"
#include "natsched.h"
#include "../lv2/event.h"
#include "../lv2/sync.h"
#include "ppu/ops.h"
#include "runtime/log.h"
#include "runtime/trace.h"
#include "runtime/codewatch.h"
#include "runtime/memory.h"
#include "runtime/reservation.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include <algorithm>
#include <thread>
#include <mutex>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <chrono>
#include <filesystem>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#include <malloc.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include "runtime/compat.h"

namespace crash {
void profile_thread(void* native, const char* name);
std::string sample_stack(void* native, int depth);
}

namespace spu {

int g_edge_direct = [] {
    const char* e = std::getenv("GOWA_EDGE_DIRECT");
    return e ? std::atoi(e) : 0;
}();

namespace {
std::atomic<uint64_t> g_ev_reads{0}, g_ev_waits{0}, g_ev_wait_us{0}, g_getllar{0}, g_putllc_ok{0}, g_putllc_fail{0}, g_getllar_same{0};

enum : uint32_t {
    EV_LR = 0x400, EV_S1 = 0x200, EV_S2 = 0x100, EV_TM = 0x20, EV_MB = 0x10, EV_SN = 0x2,
};

constexpr uint64_t SPU_USER_EVENT_KEY = 0xFFFFFFFF53505501ull;
constexpr uint64_t SPU_GROUP_RUN_KEY = 0xFFFFFFFF53505500ull;

uint64_t timebase_now() { return ppu::timebase(); }

}

SpuThread::SpuThread() {
    ls = static_cast<uint8_t*>(_aligned_malloc(LS_SIZE + 16, 128));
    std::memset(ls, 0, LS_SIZE + 16);
    ctx.ls = ls;
    ctx.line_epoch = line_epoch.get();
    ctx.epoch = &ls_epoch;
    ctx.all_epoch = &ls_all_epoch;
    size_t blocks = 0;
    compiled_blocks(blocks);
    region_valid.assign(blocks ? blocks : 1, 0);
    ctx.block_valid = region_valid.data();
}

SpuThread::~SpuThread() {
    rsv::park_free(park_slot);
    _aligned_free(ls);
}

template <class Pred>
bool SpuThread::block(std::unique_lock<std::mutex>& lk, Pred pred) {
#if defined(PS3BASE_SPU_WAIT_PROBE) && PS3BASE_SPU_WAIT_PROBE
    {
        /* Entry count, independent of the predicate: if this never grows, the host
         * thread is not running the SPU at all, and no gate can explain that. */
        static std::atomic<uint64_t> enters{0};
        static std::atomic<int> rep{0};
        const uint64_t e = enters.fetch_add(1, std::memory_order_relaxed) + 1;
        if ((e % 1000) == 0 && rep.fetch_add(1) < 10)
            LOG_INFO("blockenter", "slot %d enter #%llu pc 0x%05x insns %llu", slot,
                     (unsigned long long)e,
                     ctx.pc, static_cast<unsigned long long>(insns.load(std::memory_order_relaxed)));
    }
#endif
    if (pred()) return true;
    const uint64_t cp0 = critpath::g_on ? __rdtsc() : 0;
    while (!pred()) {
        if (stop_flag.load(std::memory_order_relaxed)) {
            ctx.halted = true;
            return false;
        }
        /* Which channel event each SPU is parked on. The whole machine is waiting:
         * five SPUs at pc=0x011ac with events 0x0, and four PPUs parked on SPURS
         * queues. Naming the wait is the step that tells a deadlock from a
         * workload that was never submitted.
         * getenv is inert under wasm, so the switch is a compile-time constant. */
#if defined(PS3BASE_SPU_WAIT_PROBE) && PS3BASE_SPU_WAIT_PROBE
        {
            static std::atomic<int> n{0};
            const int k = n.fetch_add(1, std::memory_order_relaxed);
            if (k < 30)
                LOG_INFO("spuwait", "slot %d '%s' pc 0x%05x mask 0x%x events 0x%x raddr 0x%08x insns %llu",
                         slot, name.c_str(), ctx.pc, event_mask, events, raddr,
                         static_cast<unsigned long long>(insns.load(std::memory_order_relaxed)));
        }
#endif
#if defined(PS3BASE_SPU_WAIT_PROBE) && PS3BASE_SPU_WAIT_PROBE
        /* Distinguish "one entry that waits forever" from "many wakeups that each
         * re-test a false predicate". The second would park the host thread without
         * executing any SPU instruction, which is what a frozen insns count means. */
        {
            static std::atomic<uint64_t> wakes{0};
            static std::atomic<int> rep{0};
            const uint64_t w = wakes.fetch_add(1, std::memory_order_relaxed) + 1;
            if ((w & 0xFFF) == 0 && rep.fetch_add(1) < 12)
                LOG_INFO("wakeup", "slot %d wake #%llu pc 0x%05x events 0x%x insns %llu",
                         slot, (unsigned long long)w, ctx.pc, events,
                         static_cast<unsigned long long>(insns.load(std::memory_order_relaxed)));
        }
#endif
        waiting.store(3, std::memory_order_relaxed);
        cv.wait_for(lk, std::chrono::microseconds(100));
        waiting.store(0, std::memory_order_relaxed);
    }
    if (cp0) critpath::spu_waited(cp, cp0, critpath::SW_BLOCK);
    return true;
}

uint32_t SpuThread::dec_now() {
    /* SPU_RdDec: the low word of read_dec(), SPUThread.cpp:5398. */
    return dec_read(dec_value, timebase_now(), dec_start, dec_frozen);
}

void SpuThread::set_events(uint32_t bits) {
    event_set(events, event_mask, event_count, bits);
}

bool SpuThread::interrupt_pending() {
    if (!ctx.interrupts_enabled) return false;
    uint32_t mask = std::atomic_ref<uint32_t>(event_mask).load(std::memory_order_relaxed);
    if (std::atomic_ref<bool>(event_count).load(std::memory_order_acquire) || ((mask & EV_LR) && raddr)) return true;
    if (!(mask & EV_TM) || dec_frozen) return false;
    /* The same 32-bit underflow rule the event itself uses; 'elapsed > value'
     * is a different timer and would wake the SPU on the wrong tick. */
    return dec_underflowed(dec_value, timebase_now(), dec_start, false);
}

void SpuThread::check_interrupt() {
#if defined(PS3BASE_SPU_WAIT_PROBE) && PS3BASE_SPU_WAIT_PROBE
    {
        /* The native run parks its SPUs with events 0x20 (EV_TM, the decrementer
         * timer) and the wasm run with 0x0. That bit is set by collect_events()
         * when elapsed > dec_value, so either check_interrupt is not called or the
         * timer never satisfies. Print the gate values that decide it. */
        /* Sample ACROSS the run, not the first 20 calls: the first-20 window is all
         * inside the first second and says nothing about the parked state. */
        static std::atomic<int> n{0};
        const int k = n.fetch_add(1, std::memory_order_relaxed);
        if ((k % 200000) == 0 && k < 4000000)
            LOG_INFO("spuint", "slot %d ie=%d mask 0x%x events 0x%x count %d dec_frozen %d "
                     "dec_value %llu elapsed %llu raddr 0x%08x",
                     slot, ctx.interrupts_enabled ? 1 : 0, event_mask, events,
                     event_count ? 1 : 0, dec_frozen ? 1 : 0,
                     static_cast<unsigned long long>(dec_value),
                     static_cast<unsigned long long>(timebase_now() - dec_start), raddr);
    }
#endif
    if (!ctx.interrupts_enabled) return;
    uint32_t mask = std::atomic_ref<uint32_t>(event_mask).load(std::memory_order_relaxed);
    if (!std::atomic_ref<bool>(event_count).load(std::memory_order_acquire) && !((mask & EV_LR) && raddr)) {
        if (!(mask & EV_TM) || dec_frozen) return;
        if (!dec_underflowed(dec_value, timebase_now(), dec_start, false)) return;
    }
    std::lock_guard lk(m);
    collect_events(mask);
    if (!event_count) return;
    ctx.interrupts_enabled = false;
    irq_taken = true;
    ctx.srr0 = ctx.pc;
    uint32_t w;
    std::memcpy(&w, ls, 4);
    w = __builtin_bswap32(w);
    ctx.pc = (w & 0xFD80007Fu) == 0x30000000u ? ((w >> 5) & 0x3FFFCu) : 0;
}

static const std::vector<std::pair<uint32_t, uint32_t>> g_dma_watch = [] {
    std::vector<std::pair<uint32_t, uint32_t>> v;
    if (const char* e = std::getenv("GOWA_SPU_DMA")) {
        std::string list = e;
        size_t pos = 0;
        while (pos < list.size()) {
            size_t end = list.find(',', pos);
            if (end == std::string::npos) end = list.size();
            std::string item = list.substr(pos, end - pos);
            size_t dash = item.find('-');
            uint32_t lo = static_cast<uint32_t>(std::strtoul(item.c_str(), nullptr, 16));
            uint32_t hi = dash != std::string::npos ? static_cast<uint32_t>(std::strtoul(item.c_str() + dash + 1, nullptr, 16)) : lo + 1;
            v.push_back({lo, hi});
            pos = end + 1;
        }
    }
    return v;
}();

static bool dma_watched(uint32_t ea, uint32_t size) {
    for (auto& [lo, hi] : g_dma_watch) {
        if (ea < hi && ea + size > lo) return true;
    }
    return false;
}

void SpuThread::log_watched_dma(const char* what, uint32_t cmd, uint32_t ea, uint32_t lsa, uint32_t size, const uint8_t* data) {
    std::string hex;
    char b[4];
    uint32_t n = size < 64 ? size : 64;
    for (uint32_t i = 0; i < n; i++) {
        std::snprintf(b, sizeof b, "%02x", data ? data[i] : vm::ptr(ea)[i]);
        hex += b;
        if ((i & 3) == 3) hex += ' ';
    }
    uint32_t code[4];
    for (int i = 0; i < 4; i++) code[i] = __builtin_bswap32(*reinterpret_cast<const uint32_t*>(ls + 0x4100 + i * 4));
    LOG_INFO("spudma", "thread 0x%x pc 0x%05x %s cmd 0x%02x ea 0x%08x lsa 0x%05x size 0x%x %s code4100 %08x%08x%08x%08x", id, ctx.pc, what, cmd, ea, lsa, size, hex.c_str(), code[0], code[1], code[2], code[3]);
}

static const bool job_stats = std::getenv("GOWA_SPU_JOBS") != nullptr;


/* Is the awaited reservation line ever invalidated by a writer? The SPU parks on
 * EV_LR at raddr (the SPURS taskset line); if nothing ever writes that line, the
 * event never fires and the SPU waits forever regardless of ie or the decrementer. */
#include <atomic>
namespace {
std::atomic<uint64_t> g_lost_checks{0}, g_lost_hits{0};
}

void rsv_lost_stats(uint64_t* checks, uint64_t* hits) {
    if (checks) *checks = g_lost_checks.load(std::memory_order_relaxed);
    if (hits) *hits = g_lost_hits.load(std::memory_order_relaxed);
}

void SpuThread::collect_events(uint32_t mask_hint) {
    if (!dec_frozen && (mask_hint & EV_TM)) {
        /* The TD/TM event, exactly as RPCS3 arms it (SPUThread.cpp:5425-5431):
         * the event is the UNDERFLOW OF THE 32-BIT COUNTER, i.e. the high word
         * of the 64-bit difference, and the start timestamp is then advanced by
         * the whole period that elapsed -- not re-based to 'now'.
         *
         * The old code compared 'elapsed > dec_value' and re-based, which for the
         * guest's dec_value = 0 fired on every single event read and re-armed the
         * counter to zero on every call. Both are the wrong question: see
         * spu::dec_underflowed / spu::dec_rearm for the arithmetic and the
         * RPCS3 line numbers. The mask test is RPCS3's too (get_events only
         * looks at TM when the caller asked about TM); without it every thread
         * with TM unmasked would still arm the timer, which is work nobody reads. */
        const uint64_t now = timebase_now();
        if (dec_underflowed(dec_value, now, dec_start, false)) {
            set_events(EV_TM);
            dec_start = dec_rearm(dec_start, dec_value, now);
        }
    }
    /* RPCS3 tests only mask_hint here (SPUThread.cpp:5415) and clears raddr even
     * when the guest does not mask LR, because a lost reservation is a fact
     * regardless of whether anyone is waiting on it. This runtime additionally
     * requires the guest to have masked LR, which is a divergence recorded in
     * RESULTS-N3b.md rather than corrected here: the LR path also probes
     * rsv::lost(), and changing when that probe runs is a reservation change,
     * not a channel one. */
    if ((mask_hint & EV_LR) && (event_mask & EV_LR) && raddr && !(events & EV_LR)) {
        const bool lost = rsv::lost(raddr, rtime, rdata);
        g_lost_checks.fetch_add(1, std::memory_order_relaxed);
        if (lost) {
            g_lost_hits.fetch_add(1, std::memory_order_relaxed);
            set_events(EV_LR);
            raddr = 0;
        }
    }
    if (events & event_mask) event_count = true;
}

void SpuThread::push_snr(uint32_t number, uint32_t value) {
    std::lock_guard lk(m);
    bool orm = (snr_config >> number) & 1;
    bool was = snr_count[number];
    snr[number] = orm && was ? (snr[number] | value) : value;
    snr_count[number] = true;
    if (!was || !orm) set_events(number == 0 ? EV_S1 : EV_S2);
    cv.notify_all(); wake_rsv_waiter();
}

void SpuThread::push_in_mbox(uint32_t value) {
    std::lock_guard lk(m);
    const bool was_empty = in_mbox.empty();
    if (in_mbox.size() >= 4) in_mbox.back() = value;
    else in_mbox.push_back(value);
    /* SPU_EVENT_MB, RPCS3 SPUThread.cpp:2094: the inbound-mailbox event fires
     * when the mailbox goes from empty to non-empty. Without it a guest parked
     * on ch0 with MB masked never learns a message arrived, and the SPURS
     * handler's wait for the system-service reply is a permanent sleep. */
    if (was_empty) set_events(EV_MB);
    cv.notify_all(); wake_rsv_waiter();
}

uint32_t SpuThread::pop_out_mbox() {
    std::lock_guard lk(m);
    out_mbox_full = false;
    cv.notify_all(); wake_rsv_waiter();
    return out_mbox;
}

uint32_t SpuThread::channel_count_impl(uint32_t ch) {
    switch (ch) {
    case 21: return mfc_queued_count();
    case 23: return 1;
    case 24: return tag.stat_count;
    case 25: return stall_stat_count;
    case 27: return atomic_stat_count;
    case 9:
        /* RPCS3's get_ch_count has no case for ch 9 either: it logs
         * "Unknown/illegal channel in RCHCNT (ch=MFC_WrMSSyncReq)" and returns
         * 0 (SPUThread.cpp:5555-5556). The 0 is right; the silence was not. A
         * guest polling RCHCNT(9) is the first half of a MSSYNC it will follow
         * with the WRCH that this runtime refuses. */
        note_channel_fault(CHANNEL_FAULT_RCHCNT_UNKNOWN, ch, 0, 0xFF, ctx.pc);
        return 0;
    default: break;
    }
    std::lock_guard lk(m);
    switch (ch) {
    case 0: collect_events(); return event_count ? 1 : 0;
    case 3: return snr_count[0];
    case 4: return snr_count[1];
    case 21: return mfc_queued_count();
    case 23: return 1;
    case 24: return tag.stat_count;
    case 25: return stall_stat_count;
    case 27: return atomic_stat_count;
    case 28: return out_mbox_full ? 0 : 1;
    case 29: return static_cast<uint32_t>(in_mbox.size());
    case 30: return out_intr_full ? 0 : 1;
    case 9: return 0;   /* unreachable: answered before the lock above */
    default: return 1;
    }
}

uint32_t SpuThread::read_channel(uint32_t ch) {
    const uint32_t v = read_channel_impl(ch);
    ch_note(ch, v, ctx.pc, 0);
    return v;
}

void SpuThread::write_channel(uint32_t ch, uint32_t value) {
    ch_note(ch, value, ctx.pc, 1);
    write_channel_impl(ch, value);
}

uint32_t SpuThread::channel_count(uint32_t ch) {
    const uint32_t n = channel_count_impl(ch);
    ch_note(ch, n, ctx.pc, 2);
    return n;
}

/* N3b: every channel access of every SPU thread, with the value it carried.
 *
 * The refusal dump recorded ch16-19 only, which answers "what arguments built
 * the refused transfer". It cannot answer "did the mixer ever see its block
 * event", because that is ch0 (event status), ch1 (event mask), ch2 (ack) and
 * ch7/ch8 (the decrementer) -- the channels a mixer waits on. So the ring and
 * the per-channel table below carry all of them.
 *
 * Cheap when off: g_ch_trace is read once per access from a cached bool, and
 * the per-channel counters are plain fields owned by this thread (an SPU thread
 * runs its own channel accesses; another thread only writes the mailboxes,
 * never this ring). */
static const bool g_ch_trace = std::getenv("PS3BASE_SPU_CH_TRACE") != nullptr;
static const bool g_ch_table = std::getenv("PS3BASE_SPU_CH_TABLE") != nullptr;

/* Record one distinct value of one channel. The set is what turns "ch22 was
 * written 1.4M times" into "ch22 carried 0x80000000 and 0x0000ffff and nothing
 * else", which is a statement that can be checked against the guest. The set
 * itself is ch_hist_add in spu/channel_state.h, where the unit test drives it. */
void SpuThread::ch_note(uint32_t ch, uint32_t value, uint32_t pc, int kind) {
    if (!g_ch_trace && !g_ch_table) return;
    if (ch < 128) {
        ChStat& s = ch_stat[ch];
        ChDir& h = ch_hist[ch];
        if (kind == 1) {
            if (!s.wr++) s.wr_first = value;
            s.wr_last = value;
            ch_hist_add(h.wr, value);
        } else if (kind == 2) {
            if (!s.cnt++) s.cnt_last = value;
            s.cnt_last = value;
            ch_hist_add(h.cnt, value);
        } else {
            if (!s.rd++) s.rd_first = value;
            s.rd_last = value;
            ch_hist_add(h.rd, value);
        }
    }
    if (!g_ch_trace) return;
    ChRec& r = ch_ring[ch_ring_i++ & 255u];
    r.pc = pc; r.ch = ch; r.value = value; r.wr = static_cast<uint8_t>(kind);
}

/* The table: one line per channel the guest touched, with counts and the first
 * and last value. This is the artifact that turns a trace into an answer: a
 * mixer that never receives its block event shows ch1 (mask) never naming the
 * event, or ch0 read returning 0 forever while ch7 is never written. */
void SpuThread::dump_channel_table(const char* why) {
    if (!g_ch_table && !g_ch_trace) return;
    /* Channel names, verbatim from rpcs3/Emu/Cell/SPUThread.h:40-62 (SPU
     * channels) and :66-81 (MFC channels). Written as a switch because clang
     * rejects out-of-order designated initialisers in C++. */
    auto names = [](uint32_t ch) -> const char* {
        switch (ch) {
        case 0: return "RdEventStat";
        case 1: return "WrEventMask";
        case 2: return "WrEventAck";
        case 3: return "RdSigNotify1";
        case 4: return "RdSigNotify2";
        case 7: return "WrDec";
        case 8: return "RdDec";
        case 9: return "WrMSSyncReq";
        case 11: return "RdEventMask";
        case 12: return "RdTagMask";
        case 13: return "RdMachStat";
        case 14: return "WrSRR0";
        case 15: return "RdSRR0";
        case 16: return "LSA";
        case 17: return "EAH";
        case 18: return "EAL";
        case 19: return "Size";
        case 20: return "TagID";
        case 21: return "MFC_Cmd";
        case 22: return "WrTagMask";
        case 23: return "WrTagUpdate";
        case 24: return "RdTagStat";
        case 25: return "RdListStallStat";
        case 26: return "WrListStallAck";
        case 27: return "RdAtomicStat";
        case 28: return "WrOutMbox";
        case 29: return "RdInMbox";
        case 30: return "WrOutIntrMbox";
        case 69: return "Set_Bkmk_Tag";
        case 70: return "PM_Start_Ev";
        case 71: return "PM_Stop_Ev";
        default: return "?";
        }
    };
    LOG_ERROR("spu", "channel table for thread 0x%x '%s' (%s): pc 0x%05x ie %d mask 0x%x events 0x%x count %d dec_frozen %d dec 0x%08x",
              id, name.c_str(), why, ctx.pc, ctx.interrupts_enabled ? 1 : 0, event_mask, events,
              event_count ? 1 : 0, dec_frozen ? 1 : 0, dec_now());
    /* The tag state machine, read out of the same object ch12/ch22/ch23/ch24 go
     * through. A channel table says what the guest READ; this says what the
     * machine HELD when it answered, which is the only way to tell a stale
     * channel from a correct one. */
    LOG_ERROR("spu", "  tag state: mask 0x%08x fence 0x%08x update %u stat 0x%08x stat_count %d completed 0x%08x",
              tag.tag_mask, tag.fence, tag.update, tag.stat, tag.stat_count ? 1 : 0, tag.completed());
    for (uint32_t ch = 0; ch < 128; ch++) {
        const ChStat& s = ch_stat[ch];
        if (!s.rd && !s.wr) continue;
        LOG_ERROR("spu", "  ch%-2u %-16s rd %-8llu first 0x%08x last 0x%08x   wr %-8llu first 0x%08x last 0x%08x   cnt %-8llu last 0x%08x",
                  ch, names(ch), (unsigned long long)s.rd, s.rd_first, s.rd_last,
                  (unsigned long long)s.wr, s.wr_first, s.wr_last,
                  (unsigned long long)s.cnt, s.cnt_last);
        /* The distinct-value set: a channel whose first and last values are both
         * legal can still have carried a wrong one in between, and only the set
         * shows that. */
        const ChDir& h = ch_hist[ch];
        auto fmt = [](const ChHist& v) {
            std::string s;
            for (uint8_t i = 0; i < v.n; i++) {
                char b[40];
                std::snprintf(b, sizeof b, " 0x%08x x%u", v.v[i].value, v.v[i].n);
                s += b;
            }
            if (v.other) s += " (+" + std::to_string(v.other) + " other)";
            return s;
        };
        LOG_ERROR("spu", "        values rd:{%s } wr:{%s } cnt:{%s }",
                  fmt(h.rd).c_str(), fmt(h.wr).c_str(), fmt(h.cnt).c_str());
    }
    if (g_ch_trace && ch_ring_i) {
        const uint32_t n = ch_ring_i < 256 ? ch_ring_i : 256;
        LOG_ERROR("spu", "  ch_ring: %u access(es), most recent first", n);
        for (uint32_t k = 0; k < n; k++) {
            const ChRec& r = ch_ring[(ch_ring_i - 1 - k) & 255u];
            LOG_ERROR("spu", "    -%u: %s ch%-2u (%s) value 0x%08x at pc 0x%05x",
                      k + 1, r.wr == 1 ? "wrch" : r.wr == 2 ? "rchcnt" : "rdch",
                      r.ch, names(r.ch), r.value, r.pc);
        }
    }
    /* Refusals are part of the state this dump exists to show: a guest that
     * wrote a channel nobody implements left a count here even if the log line
     * scrolled away, and the first operand says which command/tag it was. */
    if (channel_faults.total()) {
        LOG_ERROR("spu", "  channel refusals: %llu total",
                  static_cast<unsigned long long>(channel_faults.total()));
        for (uint32_t k = 0; k < CHANNEL_FAULT_KIND_COUNT; k++) {
            if (!channel_faults.count[k]) continue;
            const ChannelFaultInfo& f = channel_faults.first[k];
            char line[256];
            channel_fault_line(line, sizeof line, f, channel_faults.count[k]);
            LOG_ERROR("spu", "    %s [ch %u value 0x%08x tag %u]", line, f.ch, f.value, f.tag);
        }
    }
}

uint32_t SpuThread::read_channel_impl(uint32_t ch) {
    switch (ch) {
    case 8: return dec_now();
    case 12: return tag.tag_mask;
    case 13: return ctx.interrupts_enabled ? 1 : 0;
    case 15: return ctx.srr0;
    case 24:
        if (tag.stat_count) return tag.take_stat();
        break;
    case 27:
        if (atomic_stat_count) {
            atomic_stat_count = false;
            return atomic_stat;
        }
        break;
    default: break;
    }
    std::unique_lock lk(m);
    switch (ch) {
    case 0: {
        /* get_events(mask1, false, true) -- mask_hint is the GUEST'S mask here,
         * SPUThread.cpp:5721. */
        collect_events(event_mask);
        if (job_stats) {
            g_ev_reads.fetch_add(1, std::memory_order_relaxed);
            if (!event_count) g_ev_waits.fetch_add(1, std::memory_order_relaxed);
        }
        auto wait_start = job_stats && !event_count ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
        const uint64_t cp0 = critpath::g_on && !event_count ? __rdtsc() : 0;
        while (!event_count) {
            if (stop_flag.load(std::memory_order_relaxed)) {
                ctx.halted = true;
                return 0;
            }
#if defined(PS3BASE_SPU_WAIT_PROBE) && PS3BASE_SPU_WAIT_PROBE
            {
                /* This is the wait that actually parks the SPURS kernels: a channel
                 * read (EV_LR) at raddr. block() is never reached, which is why the
                 * first probe printed nothing. */
                static std::atomic<int> n{0};
                const int k = n.fetch_add(1, std::memory_order_relaxed);
                if (k < 40)
                    LOG_INFO("spuwait", "slot %d '%s' pc 0x%05x event_mask 0x%x events 0x%x raddr 0x%08x insns %llu",
                             slot, name.c_str(), ctx.pc, event_mask, events, raddr,
                             static_cast<unsigned long long>(insns.load(std::memory_order_relaxed)));
            }
#endif
            if ((event_mask & EV_LR) && raddr) {
                uint32_t line = raddr;
                uint64_t rt = rtime;
                uint8_t snap[128];
                std::memcpy(snap, rdata, 128);
                if (!job_mode && ctx.pc < 0x4000) {
                    lk.unlock();
                    waiting.store(1, std::memory_order_relaxed);
                    bool ran = jsedge::spu_idle(slot) || (ctx.pc < 0xa00 && jobsys::spu_idle_donate(slot));
                    waiting.store(0, std::memory_order_relaxed);
                    lk.lock();
                    if (ran) {
                        collect_events(event_mask);
                        continue;
                    }
                }
                if (park_slot >= 0 && rsv::park_enabled()) {
                    uint32_t w0 = rsv::park_word(park_slot);
                    /* The park timeout is the 32-bit underflow of the counter,
                     * the same rule the event itself uses. The old code used
                     * 'dec_value - elapsed', which with the guest's dec_value = 0
                     * was negative on every call and parked with a 0 us timeout
                     * -- a busy spin, not a park. */
                    int64_t limit = -1;
                    if ((event_mask & EV_TM) && !dec_frozen) {
                        const uint64_t now = timebase_now();
                        if (dec_underflowed(dec_value, now, dec_start, false)) {
                            limit = 0;
                        } else {
                            const uint64_t remaining = uint64_t(dec_value) - (now - dec_start);
                            limit = static_cast<int64_t>(remaining / 80);
                        }
                    }
                    lk.unlock();
                    waiting.store(1, std::memory_order_relaxed);
                    rsv::wait_parked(line, rt, snap, park_slot, w0, limit, stop_flag);
                    waiting.store(0, std::memory_order_relaxed);
                    lk.lock();
                } else if (aux) {
                    lk.unlock();
                    waiting.store(1, std::memory_order_relaxed);
                    natsched::aux_wait(*this, line, rt, snap, 2000);
                    waiting.store(0, std::memory_order_relaxed);
                    lk.lock();
                } else {
                    lk.unlock();
                    waiting.store(1, std::memory_order_relaxed);
                    rsv::wait_lost(line, rt, snap, 1000);
                    waiting.store(0, std::memory_order_relaxed);
                    lk.lock();
                }
            } else {
                waiting.store(2, std::memory_order_relaxed);
                cv.wait_for(lk, std::chrono::microseconds(100));
                waiting.store(0, std::memory_order_relaxed);
            }
            collect_events(event_mask);
        }
        if (cp0) critpath::spu_waited(cp, cp0, critpath::SW_LR);
        if (job_stats && wait_start.time_since_epoch().count()) g_ev_wait_us.fetch_add(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - wait_start).count(), std::memory_order_relaxed);
        return event_take(events, event_mask, event_count);
    }
    case 3:
    case 4: {
        int n = ch - 3;
        if (!block(lk, [&] { return snr_count[n]; })) return 0;
        snr_count[n] = false;
        uint32_t v = snr[n];
        snr[n] = 0;
        return v;
    }
    case 8: return dec_now();
    case 11: return event_mask;
    case 12: return tag.tag_mask;
    case 13: return ctx.interrupts_enabled ? 1 : 0;
    case 15: return ctx.srr0;
    case 24:
        if (!block(lk, [&] { return tag.stat_count; })) return 0;
        return tag.take_stat();
    case 25: {
        if (!block(lk, [&] { return stall_stat_count; })) return 0;
        stall_stat_count = false;
        uint32_t v = stall_stat;
        stall_stat = 0;
        return v;
    }
    case 27:
        if (!block(lk, [&] { return atomic_stat_count; })) return 0;
        atomic_stat_count = false;
        return atomic_stat;
    case 29: {
        if (!block(lk, [&] { return !in_mbox.empty(); })) return 0;
        uint32_t v = in_mbox.front();
        in_mbox.pop_front();
        return v;
    }
    default:
        LOG_ERROR("spu", "thread 0x%x read of unknown channel %u at 0x%05x", id, ch, ctx.pc);
        return 0;
    }
}

void SpuThread::write_channel_impl(uint32_t ch, uint32_t value) {
    /* PS3BASE_SPU_PC_TRAP=<pc>: log the registers at one instruction. The
     * question "where did this zero come from" is answered by the argument
     * registers, which exist only at the instruction that builds them. */
    {
        static const uint32_t trap_pc = []() -> uint32_t {
            const char* e = std::getenv("PS3BASE_SPU_PC_TRAP");
            return e ? static_cast<uint32_t>(std::strtoul(e, nullptr, 16)) : 0xFFFFFFFFu;
        }();
        if (ctx.pc == trap_pc) {
            /* A ring, not a prefix: the entry that matters is the last one
             * before the fault, which a first-N print never reaches. */
            TrapRec& t = trap_ring[trap_ring_i % 16];
            t.pc = ctx.pc; t.ch = ch; t.value = value;
            t.r3 = ctx.gpr[3].u32[3]; t.r4 = ctx.gpr[4].u32[3]; t.r0 = ctx.gpr[0].u32[3];
            trap_ring_i++;
            static std::atomic<int> n{0};
            if (n.fetch_add(1) < 12) {
                LOG_ERROR("spu", "thread 0x%x TRAP pc 0x%05x ch%u <- 0x%08x", id, ctx.pc, ch, value);
                for (int r = 0; r < 32; r++) {
                    LOG_ERROR("spu", "    r%-2d = 0x%08x%08x", r,
                              static_cast<unsigned>(ctx.gpr[r].u32[0]), static_cast<unsigned>(ctx.gpr[r].u32[3]));
                }
            }
        }
    }
    switch (ch) {
    case 14: ctx.srr0 = value & 0x3FFFC; return;
    case 16: mfc_lsa = value; mfc_hist_note(ch, value, ctx.pc); return;
    case 17: mfc_hist_note(ch, value, ctx.pc); return;
    case 18: mfc_eal = value; mfc_hist_note(ch, value, ctx.pc); return;
    case 19: mfc_size = value > 0xFFFF ? 0xFFFF : value; mfc_hist_note(ch, value, ctx.pc); return;
    case 20: mfc_tag = value & 0x1F; return;
    case 21: process_mfc(value & 0xFF); return;
    case 22: tag.write_mask(value); return;
    case 23:
        /* MFC_WrTagUpdate, SPUThread.cpp:6446: above MFC_TAG_UPDATE_ALL the
         * reference leaves through the unknown-channel throw (:6630) with the
         * update neither armed nor marked, so returning false here is the same
         * state -- and the refusal is recorded instead of vanishing. */
        if (!tag.write_update(value))
            note_channel_fault(CHANNEL_FAULT_TAG_UPDATE_RANGE, ch, value, mfc_tag, ctx.pc);
        return;
    case 9:
        /* MFC_WrMSSyncReq (SPUThread.h:64) is declared and handled nowhere in
         * spu_thread::set_ch_value, so WRCH 9 takes the throw at
         * SPUThread.cpp:6630. The value is the tag mask the guest wanted
         * synchronised; the MSS event is not one this runtime raises. */
        note_channel_fault(CHANNEL_FAULT_WRCH_MSSYNC, ch, value, 0xFF, ctx.pc);
        return;
    default: break;
    }
    std::unique_lock lk(m);
    switch (ch) {
    case 1:
        /* get_events(value | ch_events.mask), SPUThread.cpp:6551: the NEW mask
         * and the old one, so an event already pending under either is seen. */
        collect_events(value | event_mask);
        if (const uint32_t bad = event_unimplemented(value)) {
            static std::atomic<int> shown{0};
            if (shown.fetch_add(1) < 8)
                LOG_ERROR("spu", "thread 0x%x WrEventMask 0x%x names events this runtime cannot deliver: 0x%x", id, value, bad);
        }
        event_write_mask(events, event_mask, event_count, value);
        lk.unlock();
        check_interrupt();
        return;
    case 2:
        /* get_events(value | ch_events.mask), SPUThread.cpp:6584. */
        collect_events(value | event_mask);
        /* Freeze BEFORE the ack drops the bit: RPCS3 captures read_dec() at the
         * moment of the ack (SPUThread.cpp:6592). */
        if (event_ack_freezes_decrementer(value, event_mask) && !dec_frozen) {
            dec_value = dec_now();
            dec_frozen = true;
        }
        event_ack(events, event_mask, event_count, value);
        lk.unlock();
        check_interrupt();
        return;
    case 7:
        /* get_events(SPU_EVENT_TM), SPUThread.cpp:6542: WrDec polls the timer
         * even if the guest has not masked it, "don't discard possibly occurred
         * old event". */
        collect_events(EV_TM);
        dec_start = timebase_now();
        dec_value = value;
        dec_frozen = false;
        return;
    case 14: ctx.srr0 = value & 0x3FFFC; return;
    case 16: mfc_lsa = value; return;
    case 17: return;
    case 18: mfc_eal = value; return;
    case 19: mfc_size = value > 0xFFFF ? 0xFFFF : value; return;
    case 20: mfc_tag = value & 0x1F; return;
    case 21:
        mfc_hist_note(ch, value, ctx.pc);
        lk.unlock();
        process_mfc(value & 0xFF);
        return;
    case 22: tag.write_mask(value); return;
    case 23:
        /* Same rule as the unlocked fast path above. */
        if (!tag.write_update(value))
            note_channel_fault(CHANNEL_FAULT_TAG_UPDATE_RANGE, ch, value, mfc_tag, ctx.pc);
        return;
    case 26: {
        /* MFC_WrListStallAck, SPUThread.cpp:5463: clear the tag's stall status
         * and resume the walk from the stored cursor. The command keeps its
         * mfc_queue entry across the resume -- only the stall bit goes away. */
        const uint32_t tagid = value & 0x1F;
        uint32_t cmd = 0;
        spu::ListCursor cursor;
        static const bool ltr = std::getenv("PS3BASE_SPU_LIST_TRACE") != nullptr;
        const bool had = lists.take(tagid, cmd, cursor);
        if (ltr) LOG_INFO("spulist", "ACK tag %u stalled=%d list 0x%05x remaining 0x%x", tagid, had ? 1 : 0, cursor.list, cursor.remaining);
        if (!had) return;
        lk.unlock();
        /* PS3BASE_SPU_LIST_ELEMS: read-only. Print what the resumed walk will
         * decode first, from the cursor as stored. This is the line that
         * separates "the guest wrote a bad element" from "the walker resumed
         * at the wrong place": the element bytes here are the walker's, at
         * ack time, after the guest had its chance to fill them. */
        if (std::getenv("PS3BASE_SPU_LIST_ELEMS") && had) {
            char buf[640];
            int n = std::snprintf(buf, sizeof buf, "RESUME thread 0x%x '%s' tag %u cmd 0x%02x lsa 0x%05x list 0x%05x rem 0x%x ackpc 0x%05x :",
                                  id, name.c_str(), tagid, cmd, cursor.lsa, cursor.list, cursor.remaining, ctx.pc);
            uint32_t at = cursor.list & 0x3FFF8u, rem = cursor.remaining;
            for (int k = 0; k < 4 && rem >= 8; k++, at += 8, rem -= 8) {
                uint32_t w0 = 0, w1 = 0;
                std::memcpy(&w0, ls + at, 4);
                std::memcpy(&w1, ls + at + 4, 4);
                if (n < (int)sizeof buf - 44)
                    n += std::snprintf(buf + n, sizeof buf - n, " [%08x]=%08x/%08x", at, __builtin_bswap32(w0), __builtin_bswap32(w1));
            }
            LOG_INFO("spulistelems", "%s", buf);
        }
        const bool done = run_list(tagid, cmd, cursor.lsa, cursor.list, cursor.remaining);
        if (done) {
            std::lock_guard lk2(m);
            lists.complete(tagid);
            tag.fence &= ~(1u << tagid);
            tag.command_completed();
            cv.notify_all(); wake_rsv_waiter();
        }
        return;
    }
    case 28:
        if (!block(lk, [&] { return !out_mbox_full; })) return;
        out_mbox = value;
        out_mbox_full = true;
        return;
    case 30: {
        uint32_t code = value >> 24;
        uint32_t data0 = value & 0xFFFFFF;
        if (!out_mbox_full) {
            LOG_ERROR("spu", "thread 0x%x WrOutIntrMbox 0x%08x with empty out mbox", id, value);
            return;
        }
        uint32_t data1 = out_mbox;
        out_mbox_full = false;
        lk.unlock();
        {
            static const bool on = std::getenv("PS3BASE_SPU_MBOX") != nullptr;
            if (on) {
                static std::atomic<uint64_t> n{0};
                if (n.fetch_add(1) < 500)
                    LOG_INFO("spumbox", "thread=0x%x code=%u data0=0x%x data1=0x%x pc=0x%05x",
                             id, code, data0, data1, ctx.pc);
            }
        }
        if (code < 128) {
            uint32_t port = code & 63;
            bool reply = code < 64;
            if (reply) {
                std::lock_guard l2(m);
                if (!in_mbox.empty()) {
                    in_mbox.assign(1, static_cast<uint32_t>(lv2::CELL_EBUSY));
                    cv.notify_all(); wake_rsv_waiter();
                    return;
                }
            }
            int64_t r = lv2::CELL_ENOTCONN;
            const uint32_t bound_q = spup[port];
            const bool have_obj = bound_q && lv2::get<lv2::EventQueue>(bound_q) != nullptr;
            if (uint32_t q = spup[port]) {
                if (auto queue = lv2::get<lv2::EventQueue>(q)) {
                    r = lv2::push_event(queue, {SPU_USER_EVENT_KEY, id, (uint64_t(port) << 32) | data0, data1});
                }
            }
            if (std::getenv("PS3BASE_SPU_MBOX")) {
                static std::atomic<uint64_t> m{0};
                if (m.fetch_add(1) < 200)
                    LOG_INFO("spuroute", "thread=0x%x code=%u port=%u bound_q=0x%x queue_found=%d "
                             "data0=0x%x data1=0x%x -> 0x%llx",
                             id, code, port, bound_q, int(have_obj), data0, data1,
                             static_cast<unsigned long long>(r));
            }
            LOG_DEBUG("spu", "thread 0x%x %s port %u data0 0x%x data1 0x%x queue 0x%x -> 0x%llx", id, reply ? "send_event" : "throw_event", port, data0, data1,
                      spup[port], static_cast<unsigned long long>(r));
            if (reply) push_in_mbox(static_cast<uint32_t>(r));
            else if (r) LOG_WARN("spu", "thread 0x%x throw_event port %u failed 0x%llx", id, port, static_cast<unsigned long long>(r));
        } else if (code == 128 || code == 192) {
            int64_t r = lv2::event_flag_set_bits_traced(data1, 1ull << (data0 & 63),
                                                       ctx.pc, "spu-wroutintrmbox");
            LOG_DEBUG("spu", "thread 0x%x event_flag_set 0x%x bit %u -> 0x%llx", id, data1, data0 & 63, static_cast<unsigned long long>(r));
            if (code == 128) push_in_mbox(static_cast<uint32_t>(r));
        } else {
            /* SPUThread.cpp:6397: the reference throws "SPU_WrOutIntrMbox:
             * unknown data". The out mailbox was already consumed above, which
             * is the same state the throw leaves behind; what must not happen is
             * the guest waiting on an inbox reply that will never come without
             * anyone knowing why. */
            note_channel_fault(CHANNEL_FAULT_OUTINTR_UNKNOWN, ch, value, 0xFF, ctx.pc);
        }
        return;
    }
    case 9:
        /* Unreachable from here: ch 9 is handled on the unlocked path above.
         * Kept out of the ignored list on purpose -- it is a refusal, not a
         * no-op (SPUThread.h:64, SPUThread.cpp:6630). */
        note_channel_fault(CHANNEL_FAULT_WRCH_MSSYNC, ch, value, 0xFF, ctx.pc);
        return;
    case 69:
    case 70:
    case 71:
        /* SPU_Set_Bkmk_Tag, SPU_PM_Start_Ev, SPU_PM_Stop_Ev: the reference
         * returns true without touching any state (SPUThread.cpp:6622-6624). */
        return;
    default:
        note_channel_fault(CHANNEL_FAULT_WRCH_UNKNOWN, ch, value, 0xFF, ctx.pc);
        return;
    }
}

uint8_t* SpuThread::translate(uint32_t ea, uint32_t size, bool write, bool& handled, uint32_t lsa) {
    handled = false;
    if (ea >= 0xF0000000 && group) {
        uint32_t slot_n = (ea - 0xF0000000) / 0x100000;
        uint32_t off = (ea - 0xF0000000) % 0x100000;
        SpuThread* t = group->by_slot(slot_n);
        if (t) {
            if (off + size <= LS_SIZE) return t->ls + off;
            if (write && size == 4 && (off == 0x5400C || off == 0x5C00C)) {
                uint32_t v;
                std::memcpy(&v, ls + (lsa & 0x3FFFF), 4);
                t->push_snr(off == 0x5400C ? 0 : 1, __builtin_bswap32(v));
                handled = true;
                return nullptr;
            }
        }
        /* A DMA to a window this thread group does not own: the SPU read a
         * descriptor nobody ever wrote. The pc and the lsa are what say WHICH
         * instruction and WHERE; without them the message is a dead end, because
         * the caller learns that the address is impossible but not which of its
         * kernels produced it. */
        LOG_ERROR("spu", "thread 0x%x '%s' DMA to unsupported SPU window 0x%08x size 0x%x "
                  "(pc 0x%05x lsa 0x%05x write %d)",
                  id, name.c_str(), ea, size, ctx.pc, lsa, int(write));
        /* GOWA_SPU_DUMP_LS=<dir>: the first refused DMA of each thread writes its
         * whole local store, plus a text file with the registers and the words
         * around the pc. The answer to "why this address" is in what the local
         * store holds, not in the path that called translate(). One dump per
         * thread: a faulting kernel repeats the same transfer thousands of times. */
        if (const char* dump = std::getenv("GOWA_SPU_DUMP_LS")) {
            static std::mutex dump_m;
            static std::unordered_set<uint32_t> dumped;
            std::lock_guard lk(dump_m);
            if (dumped.insert(id).second) {
                std::error_code ec;
                std::filesystem::create_directories(dump, ec);
                std::string base = std::string(dump) + "/ls_" + std::to_string(id);
                if (FILE* f = std::fopen((base + ".bin").c_str(), "wb")) {
                    std::fwrite(ls, 1, LS_SIZE, f);
                    std::fclose(f);
                }
                /* GOWA_SPU_DUMP_MEM=<ea>[,<ea>...]: guest memory around each
                 * address, 0x400 bytes, at the same moment as the local store.
                 * A kernel that computes a wild address read a descriptor first;
                 * the descriptor is what has to be looked at, and the local store
                 * alone cannot show where it came from. */
                if (const char* memspec = std::getenv("GOWA_SPU_DUMP_MEM")) {
                    std::string spec = memspec;
                    size_t pos = 0;
                    while (pos < spec.size()) {
                        size_t comma = spec.find(',', pos);
                        if (comma == std::string::npos) comma = spec.size();
                        uint32_t ea = static_cast<uint32_t>(std::strtoul(spec.substr(pos, comma - pos).c_str(), nullptr, 16));
                        pos = comma + 1;
                        char name[64];
                        std::snprintf(name, sizeof name, "%s/mem_%08x.bin", dump, ea);
                        if (FILE* m = std::fopen(name, "wb")) {
                            if (vm::is_mapped(ea) && vm::is_mapped(ea + 0x3FF)) {
                                std::fwrite(vm::ptr(ea), 1, 0x400, m);
                            }
                            std::fclose(m);
                        }
                    }
                }
                if (FILE* f = std::fopen((base + ".txt").c_str(), "w")) {
                    std::fprintf(f, "thread 0x%x '%s'\npc 0x%05x lsa 0x%05x ea 0x%08x size 0x%x write %d\n",
                                 id, name.c_str(), ctx.pc, lsa, ea, size, int(write));
                    for (int r = 0; r < 128; r++)
                        std::fprintf(f, "r%-3d %08x %08x %08x %08x\n", r,
                                     ctx.gpr[r].u32[0], ctx.gpr[r].u32[1],
                                     ctx.gpr[r].u32[2], ctx.gpr[r].u32[3]);
                    for (int k = -8; k < 8; k++) {
                        uint32_t a = (ctx.pc + k * 4) & 0x3FFFF, w;
                        std::memcpy(&w, ls + a, 4);
                        std::fprintf(f, "%05x: %08x\n", a, __builtin_bswap32(w));
                    }
                    std::fclose(f);
                }
            }
        }
        handled = true;
        return nullptr;
    }
    return vm::ptr(ea);
}


namespace {
struct RaceCfg {
    uint32_t lo = 0, len = 0;
    double at = 0.0;
    RaceCfg() {
        if (const char* e = std::getenv("GOWA_SPU_RACE")) {
            lo = static_cast<uint32_t>(std::strtoul(e, nullptr, 16));
            const char* plus = std::strchr(e, '+');
            len = plus ? static_cast<uint32_t>(std::strtoul(plus + 1, nullptr, 16)) : 0x1000;
        }
        if (const char* a = std::getenv("GOWA_SPU_RACE_AT")) at = std::atof(a);
    }
};
const RaceCfg& race_cfg() {
    static RaceCfg c;
    return c;
}
std::mutex g_race_lock;
std::map<std::pair<uint32_t, uint32_t>, std::vector<uint8_t>> g_race_snap;
std::atomic<int> g_race_logged{0};
}

void race_on_get(uint32_t id, uint32_t ea, uint32_t size, uint32_t pc) {
    const RaceCfg& c = race_cfg();
    if (!c.lo || ea >= c.lo + c.len || ea + size <= c.lo || logging::uptime() < c.at) return;
    std::vector<uint8_t> v(size);
    std::memcpy(v.data(), vm::ptr(ea), size);
    std::lock_guard lk(g_race_lock);
    g_race_snap[{id, ea}] = std::move(v);
}

void race_on_put(uint32_t id, uint32_t ea, uint32_t size, const uint8_t* src, uint32_t pc) {
    const RaceCfg& c = race_cfg();
    if (!c.lo || ea >= c.lo + c.len || ea + size <= c.lo) return;
    std::lock_guard lk(g_race_lock);
    auto it = g_race_snap.find({id, ea});
    if (it == g_race_snap.end() || it->second.size() != size) return;
    const uint8_t* cur = vm::ptr(ea);
    int lost = 0;
    uint32_t first = 0, fold = 0, fcur = 0;
    for (uint32_t i = 0; i + 4 <= size; i += 4) {
        if (std::memcmp(cur + i, it->second.data() + i, 4) != 0 && std::memcmp(src + i, it->second.data() + i, 4) == 0) {
            if (!lost) {
                first = ea + i;
                std::memcpy(&fold, it->second.data() + i, 4);
                std::memcpy(&fcur, cur + i, 4);
            }
            lost++;
        }
    }
    if (lost && g_race_logged.fetch_add(1) < 60) {
        LOG_INFO("spurace", "thread 0x%x pc 0x%05x PUT ea 0x%08x size 0x%x discards %d foreign word updates, first 0x%08x: snapshot 0x%08x current 0x%08x", id, pc, ea, size, lost, first,
                 __builtin_bswap32(fold), __builtin_bswap32(fcur));
    }
    g_race_snap.erase(it);
}

bool put_merge_enabled() {
    static const bool on = [] {
        const char* e = std::getenv("GOWA_SPU_PUT_MERGE");
        return !e || std::atoi(e) != 0;
    }();
    return on;
}

namespace {
struct JobStat {
    uint64_t entries = 0;
    uint64_t insns = 0;
    uint32_t wid = 0;
    uint32_t pc = 0;
};
std::mutex g_job_lock;
std::map<uint32_t, JobStat> g_jobs;
std::atomic<uint64_t> g_interp_insns{0};
std::atomic<uint64_t> g_aot_insns{0};
std::atomic<uint64_t> g_region_insns{0};
std::atomic<uint64_t> g_block_calls{0};
std::atomic<uint64_t> g_cyc_cycles{0};
std::atomic<uint64_t> g_gen_cycles{0};
struct BlockCyc {
    uint64_t cycles = 0;
    uint64_t insns = 0;
    uint64_t calls = 0;
};
std::map<const void*, BlockCyc> g_block_cyc;
std::atomic<uint64_t> g_cyc_insns{0};
std::map<uint32_t, uint64_t> g_interp_pcs;
}

void note_job(uint32_t id, uint32_t wid, uint32_t src, uint32_t pc, int mode, uint32_t prev_src, uint64_t prev_insns) {
    static std::once_flag once;
    std::call_once(once, [] {
        std::thread([] {
            for (;;) {
                std::this_thread::sleep_for(std::chrono::seconds(10));
                std::vector<std::pair<uint32_t, JobStat>> v;
                {
                    std::lock_guard lk(g_job_lock);
                    v.assign(g_jobs.begin(), g_jobs.end());
                    for (auto& [k, j] : g_jobs) j.insns = 0;
                }
                std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second.insns > b.second.insns; });
                uint64_t total = 0;
                for (auto& e : v) total += e.second.insns;
                std::string line;
                for (size_t i = 0; i < v.size() && i < 16; i++) {
                    char b[80];
                    std::snprintf(b, sizeof b, " [code %08x wid %u %.1f%%]", v[i].first, v[i].second.wid, total ? 100.0 * v[i].second.insns / total : 0.0);
                    line += b;
                }
                LOG_INFO("spujob", "top:%s", line.c_str());
                uint64_t ii = g_interp_insns.exchange(0), ai = g_aot_insns.exchange(0);
                std::vector<std::pair<uint32_t, uint64_t>> pcs;
                {
                    std::lock_guard lk(g_job_lock);
                    pcs.assign(g_interp_pcs.begin(), g_interp_pcs.end());
                    g_interp_pcs.clear();
                }
                std::sort(pcs.begin(), pcs.end(), [](auto& a, auto& b) { return a.second > b.second; });
                std::string hot;
                for (size_t i = 0; i < pcs.size() && i < 12; i++) {
                    char b[48];
                    std::snprintf(b, sizeof b, " %05x:%llu", pcs[i].first, static_cast<unsigned long long>(pcs[i].second));
                    hot += b;
                }
                uint64_t ri = g_region_insns.exchange(0), bc = g_block_calls.exchange(0);
                uint64_t cc = g_cyc_cycles.exchange(0), ci = g_cyc_insns.exchange(0), gc = g_gen_cycles.exchange(0);
                LOG_INFO("spujob", "region share %.1f%%, %.1f insns per dispatch, %.1f cycles per insn, %.1f in generated code", ai ? 100.0 * ri / ai : 0.0, bc ? double(ai) / bc : 0.0, ci ? double(cc) / ci : 0.0, ai ? double(gc) / ai : 0.0);
                LOG_INFO("spujob", "event reads %llu (blocked %llu, %llu us), getllar %llu (unchanged %llu), putllc ok %llu fail %llu", static_cast<unsigned long long>(g_ev_reads.exchange(0)),
                         static_cast<unsigned long long>(g_ev_waits.exchange(0)), static_cast<unsigned long long>(g_ev_wait_us.exchange(0)), static_cast<unsigned long long>(g_getllar.exchange(0)),
                         static_cast<unsigned long long>(g_getllar_same.exchange(0)), static_cast<unsigned long long>(g_putllc_ok.exchange(0)), static_cast<unsigned long long>(g_putllc_fail.exchange(0)));
                std::vector<std::pair<const void*, BlockCyc>> bv;
                {
                    std::lock_guard lk(g_job_lock);
                    bv.assign(g_block_cyc.begin(), g_block_cyc.end());
                    g_block_cyc.clear();
                }
                std::sort(bv.begin(), bv.end(), [](auto& a, auto& b) { return a.second.cycles > b.second.cycles; });
                uint64_t btot = 0;
                for (auto& e : bv) btot += e.second.cycles;
                for (size_t i = 0; i < bv.size() && i < 40; i++) {
                    const CompiledBlock* cb = static_cast<const CompiledBlock*>(bv[i].first);
                    LOG_INFO("spujob", "  block lsa %05x words %u: %.1f%% of cycles, %.1f cycles per insn, %.1f insns per call", cb->lsa, cb->words, btot ? 100.0 * bv[i].second.cycles / btot : 0.0,
                             bv[i].second.insns ? double(bv[i].second.cycles) / bv[i].second.insns : 0.0, bv[i].second.calls ? double(bv[i].second.insns) / bv[i].second.calls : 0.0);
                }
                LOG_INFO("spujob", "interpreted %.2f%% of %llu insns, hot interpreted block starts:%s", (ii + ai) ? 100.0 * ii / double(ii + ai) : 0.0, static_cast<unsigned long long>(ii + ai), hot.c_str());
            }
        }).detach();
    });
    {
        std::lock_guard lk(g_job_lock);
        g_jobs[prev_src].insns += prev_insns;
        JobStat& j = g_jobs[src];
        j.entries++;
        j.wid = wid;
        j.pc = pc;
    }
    if (mode >= 2) LOG_INFO("spujob", "thread 0x%x enters code %08x wid %u pc 0x%05x", id, src, wid, pc);
}

void SpuThread::clear_snap(uint32_t k) {
    DmaSnap& d = dma_snaps[k];
    if (!d.size) return;
    for (uint32_t l = d.lsa >> 7, last = (d.lsa + d.size - 1) >> 7; l <= last && l < snap_line.size(); l++) snap_line[l] &= ~(uint64_t(1) << k);
    d.size = 0;
}

/* PS3BASE_DMA_PUT_LOG: which 64 KiB pages the SPUs push to memory, and how
 * often. Printed from the frame tick, so the window lines up with the RSX
 * statistics it is compared against. */
namespace {
std::atomic<uint64_t> g_put_pages[0x10000];
std::atomic<uint64_t> g_put_total{0};
}

void dma_put_note(uint32_t ea, uint32_t size) {
    static const bool on = std::getenv("PS3BASE_DMA_PUT_LOG") != nullptr;
    if (!on) return;
    g_put_pages[(ea >> 16) & 0xFFFF].fetch_add(1, std::memory_order_relaxed);
    g_put_total.fetch_add(1, std::memory_order_relaxed);
}

void dma_put_dump() {
    static const bool on = std::getenv("PS3BASE_DMA_PUT_LOG") != nullptr;
    if (!on) return;
    char buf[512];
    size_t o = 0;
    o += static_cast<size_t>(std::snprintf(buf + o, sizeof buf - o, "PUT %llu pages:",
                                           static_cast<unsigned long long>(g_put_total.exchange(0))));
    for (uint32_t k = 0; k < 8; k++) {
        uint32_t best = 0;
        uint64_t bestc = 0;
        for (uint32_t p = 0; p < 0x10000; p++) {
            const uint64_t c = g_put_pages[p].load(std::memory_order_relaxed);
            if (c > bestc) { bestc = c; best = p; }
        }
        if (!bestc || o + 24 >= sizeof buf) break;
        o += static_cast<size_t>(std::snprintf(buf + o, sizeof buf - o, " %05x0000 x%llu",
                                               best, static_cast<unsigned long long>(bestc)));
        g_put_pages[best].store(0, std::memory_order_relaxed);
    }
    LOG_INFO("spuput", "%s", buf);
}

void SpuThread::forget_ls(uint32_t lsa, uint32_t size) {
    if (!size) return;
    uint64_t cand = 0;
    for (uint32_t l = lsa >> 7, last = (lsa + size - 1) >> 7; l <= last && l < snap_line.size(); l++) cand |= snap_line[l];
    while (cand) {
        uint32_t k = static_cast<uint32_t>(__builtin_ctzll(cand));
        cand &= cand - 1;
        DmaSnap& d = dma_snaps[k];
        if (d.size && d.lsa < lsa + size && lsa < d.lsa + d.size) clear_snap(k);
    }
}

void SpuThread::remember_get(uint32_t ea, uint32_t size, uint32_t lsa) {
    forget_ls(lsa, size);
    if (size < 16) return;
    DmaSnap* slot_ptr = nullptr;
    for (DmaSnap& d : dma_snaps) {
        if (!d.size) {
            slot_ptr = &d;
            break;
        }
    }
    if (!slot_ptr) {
        uint32_t table = vm::is_mapped(0x9B2298) ? vm::read32(0x9B2298) : 0;
        uint32_t victim = dma_snap_next;
        for (uint32_t n = 0; table && n < dma_snaps.size(); n++) {
            uint32_t k = (dma_snap_next + n) % dma_snaps.size();
            const DmaSnap& d = dma_snaps[k];
            if (d.ea >= table + 0xA280 || d.ea + d.size <= table) {
                victim = k;
                break;
            }
        }
        clear_snap(victim);
        slot_ptr = &dma_snaps[victim];
        dma_snap_next = (victim + 1) % dma_snaps.size();
    }
    slot_ptr->ea = ea;
    slot_ptr->size = size;
    slot_ptr->lsa = lsa;
    slot_ptr->data.assign(ls + lsa, ls + lsa + size);
    uint64_t bit = uint64_t(1) << (slot_ptr - dma_snaps.data());
    for (uint32_t l = lsa >> 7, last = (lsa + size - 1) >> 7; l <= last && l < snap_line.size(); l++) snap_line[l] |= bit;
}

bool SpuThread::merge_put(uint32_t ea, uint32_t size, uint32_t lsa) {
    merge_hit = false;
    uint64_t cand = (lsa >> 7) < snap_line.size() ? snap_line[lsa >> 7] : 0;
    while (cand) {
        DmaSnap& d = dma_snaps[__builtin_ctzll(cand)];
        cand &= cand - 1;
        if (!d.size || ea < d.ea || ea + size > d.ea + d.size || d.lsa + (ea - d.ea) != lsa) continue;
        uint8_t* base = d.data.data() + (ea - d.ea);
        const uint8_t* src = ls + lsa;
        merge_hit = true;
        if (std::memcmp(vm::ptr(ea), base, size) == 0) {
            std::memcpy(base, src, size);
            return false;
        }
        uint32_t table = vm::is_mapped(0x9B2298) ? vm::read32(0x9B2298) : 0;
        if (table && ea >= table && ea + size <= table + 0xA280 && ((ea - table) & 15) == 0 && (size & 15) == 0) {
            for (uint32_t i = 0; i < size; i += 16) {
                if (std::memcmp(vm::ptr(ea + i), base + i, 16) != 0) continue;
                if (std::memcmp(src + i, base + i, 16) == 0) continue;
                rsv::merge_bits(ea + i, src + i, base + i, 16);
            }
            std::memcpy(base, src, size);
            return true;
        }
        uint32_t i = 0;
        while (i < size) {
            uint32_t n = (std::min)(4u, size - i);
            if (std::memcmp(src + i, base + i, n) == 0) {
                i += n;
                continue;
            }
            uint32_t start = i;
            while (i < size) {
                uint32_t k = (std::min)(4u, size - i);
                if (std::memcmp(src + i, base + i, k) == 0) break;
                i += k;
            }
            uint32_t done = start;
            while (done < i) {
                uint32_t a = ea + done;
                uint32_t chunk = (std::min)(i - done, 128 - (a & 127));
                rsv::merge_bits(a, src + done, base + done, chunk);
                done += chunk;
            }
        }
        std::memcpy(base, src, size);
        return true;
    }
    return false;
}

namespace {

bool dma_plain() {
    static const bool plain = g_dma_watch.empty() && !std::getenv("GOWA_SPU_RACE") && !std::getenv("GOWA_SPU_PUT_FIND") && !std::getenv("GOWA_SPU_PUT_CLEARS");
    return plain;
}

uint32_t ls_word(const uint8_t* ls, uint32_t a) {
    uint32_t v;
    std::memcpy(&v, ls + a, 4);
    return __builtin_bswap32(v);
}

bool edge_loaded(const uint8_t* ls) {
    static const uint32_t guid[4] = {0x43642a02u, 0x42370282u, 0x420c0702u, 0x43499982u};
    for (int i = 0; i < 4; i++)
        if (ls_word(ls, 0x4000 + 4 * i) != guid[i]) return false;
    return ls_word(ls, 0x4020) == 0xc0dec0deu;
}

bool in_ring(const uint8_t* ls, uint32_t ea, uint32_t size) {
    uint64_t end = uint64_t(ea) + size;
    uint32_t a0 = ls_word(ls, 0x10c00), a1 = ls_word(ls, 0x10c08);
    if (a0 >= 0x10000 && a1 > a0 && a1 - a0 <= 0x400000 && ea >= a0 && end <= a1) return true;
    uint32_t b0 = ls_word(ls, 0x10c20), bn = ls_word(ls, 0x10c24);
    return b0 >= 0x10000 && bn && bn <= 0x400000 && ea >= b0 && end <= uint64_t(b0) + bn;
}

bool edge_list(const uint8_t* ls) {
    uint32_t wid = ls_word(ls, 0x1dc);
    return wid >= 19 && wid <= 21;
}

}

std::atomic<uint64_t> g_edge_merge_hits{0};

bool SpuThread::dma_direct(uint32_t cmd, uint32_t lsa, uint32_t ea, uint32_t size) {
    if (!dma_plain() || ea >= 0xF0000000u || ea < 0x10000 || size > 0x4000 || cmd == 0x89) return false;
    if (!vm::is_mapped(ea) || !vm::is_mapped(ea + size - 1)) return false;
    lsa &= 0x3FFFF;
    if (lsa + size > LS_SIZE) return false;
    if (trace::on(trace::DMA)) return false;
    bool put = (cmd & 0xF0) == 0x20 || (cmd & 0xF0) == 0x30 || (cmd & 0xF0) == 0xA0;
    const bool merge = put_merge_enabled();
    if (put) {
        bool merged = merge && merge_put(ea, size, lsa);
        if (merge && merge_hit && edge_loaded(ls) && g_edge_merge_hits.fetch_add(1, std::memory_order_relaxed) < 8) {
            LOG_INFO("spudma", "thread 0x%x Edge job PUT hit a GET snapshot: ea 0x%08x size 0x%x lsa 0x%05x merged %d wid %u", id, ea, size, lsa, merged ? 1 : 0, ls_word(ls, 0x1dc));
        }
        if (merged) return true;
        uint32_t table = vm::is_mapped(0x9B2298) ? vm::read32(0x9B2298) : 0;
        if (merge && !merge_hit) {
            static std::atomic<int> unprotected{0};
            if (table && ea < table + 0xA280 && ea + size > table && unprotected.fetch_add(1) < 200) {
                LOG_WARN("spudma", "thread 0x%x pc 0x%05x unprotected PUT to texture request table ea 0x%08x size 0x%x lsa 0x%05x", id, ctx.pc, ea, size, lsa);
            }
        }
        if (g_edge_direct >= 2 && !merge_hit && edge_loaded(ls) && in_ring(ls, ea, size) && !(table && ea < table + 0xA280 && ea + size > table)) {
            cw::block_store(ea, size, ls + lsa, "spu:direct put");
            cw::check_store(ea, size, ls + lsa, "spu:direct");
            cw::note_hit(ea, size, "spu:direct", size >= 4 ? vm::read32(ea) : 0);
            pgw::write(ea, ls + lsa, size);
            edge_direct_puts++;
            return true;
        }
        /* PS3BASE_DMA_PUT_LOG: a histogram of SPU->memory targets, by 64 KiB
         * page, printed every 5 s. "The film never reaches its texture" needs
         * the addresses on both sides before any conclusion: the texture bases
         * are RSX local (0xc0...), and this says whether the SPUs write there at
         * all. Read-only, one atomic add per PUT. */
        dma_put_note(ea, size);
        rsv::store_range(ea, ls + lsa, size);
        return true;
    }
    if (vm::is_immutable(ea, size)) return false;
    uint32_t dirty_lo = 0xFFFFFFFFu, dirty_hi = 0;
    if (rsv::copy_range_prefetch(ea, ls + lsa, size, dirty_lo, dirty_hi)) mark_ls(lsa + dirty_lo, dirty_hi - dirty_lo);
    bool snap = merge && size >= 16;
    if (snap && g_edge_direct >= 3 && edge_loaded(ls) && edge_list(ls)) {
        uint32_t table = vm::is_mapped(0x9B2298) ? vm::read32(0x9B2298) : 0;
        if (!(table && ea < table + 0xA280 && ea + size > table)) {
            snap = false;
            edge_nosnap_gets++;
        }
    }
    if (snap) remember_get(ea, size, lsa);
    else forget_ls(lsa, size);
    for (uint32_t l = lsa >> 7, last = (lsa + size - 1) >> 7; l <= last; l++) line_src[l] = ea;
    return true;
}

/* PS3BASE_DMA_RANGE=lo-hi (hex): log SPU DMAs whose effective address falls in
 * the range. A title that rasterises on the SPU writes textures this way, and
 * the CPU write-watch never sees it. */
static bool dma_in_range(uint32_t ea, uint32_t size)
{
    static const bool on = std::getenv("PS3BASE_DMA_RANGE") != nullptr;
    if (!on || !size) return false;
    static const auto range = [] {
        uint32_t lo = 0, hi = 0xFFFFFFFFu;
        if (const char* e = std::getenv("PS3BASE_DMA_RANGE")) {
            std::sscanf(e, "%x-%x", &lo, &hi);
        }
        return std::pair<uint32_t, uint32_t>{lo, hi};
    }();
    return ea + size > range.first && ea < range.second;
}

/* A refused DMA is an MFC error, not a no-op and not a zero-fill.
 *
 * What the hardware does, and what RPCS3 does (do_dma_transfer takes the
 * effective-address pointer unconditionally; an unmapped one faults in the host
 * and the access-violation handler turns it into an SPU exception -- see
 * Utilities/Thread.cpp:2192, "SPUThread: Send sys_spu exception event"), is:
 * the transfer does not happen, the local store is untouched, and the thread
 * learns about it through its exception path.
 *
 * The log line names the program, the SPU pc, the command, LSA, EA, size and,
 * when the transfer came from a list, the list element. The guest sees the same
 * event the console would send: an SPU thread-group exception event on the
 * queue sys_spu_thread_group_connect_event registered for it.
 *
 * This runtime performs DMA inline on the SPU's own host thread, so the console's
 * "raise the exception and stay stopped until the handler runs" cannot be a
 * longjmp out of the transfer. Instead the fault is latched on the thread, the
 * thread is parked the way a stopped SPU parks (halted), and the group's
 * exception event is delivered so the guest's handler runs on the PPU and can
 * restart, terminate or ignore the group, exactly as it would on hardware. */
void SpuThread::note_dma_refusal(uint32_t cmd, uint32_t lsa, uint32_t ea, uint32_t size, bool put,
                                 DmaRefusal refusal, uint32_t list_element, uint32_t list_pos) {
    dma_fault_count++;
    /* 32 lines is enough to name every distinct fault in a session and few
     * enough that a guest retrying a broken pointer cannot flood the log. */
    const bool should_log = dma_fault_logged < 32;
    if (should_log) dma_fault_logged++;
    char elem[64] = "";
    if (list_element != 0xFFFFFFFFu) {
        std::snprintf(elem, sizeof elem, " list element %u at 0x%05x", list_element, list_pos & 0x3FFFF);
    }
    if (should_log) {
        LOG_ERROR("spu", "thread 0x%x '%s' DMA %s REFUSED cmd 0x%02x%s ea 0x%08x size 0x%x lsa 0x%05x pc 0x%05x%s",
                  id, name.c_str(), put ? "PUT" : "GET", cmd, refusal == DmaRefusal::Range ? " (range)" : " (unmapped)",
                  ea, size, lsa, ctx.pc, elem);
    }
    /* N1: and everything that led here. Gated on the same 32-fault budget so a
     * guest retrying a broken pointer cannot flood the log. */
    if (should_log && std::getenv("PS3BASE_SPU_REFUSAL_DUMP")) dump_refusal_context();
    /* Nothing was written: the local store still holds exactly what it held
     * before the command. That is the whole point -- the destination of a
     * refused GET is not the MFC's to scribble on. */

    /* The guest's exception handler is registered with
     * sys_spu_thread_group_connect_event(group, queue, SYS_SPU_THREAD_GROUP_EVENT_EXCEPTION),
     * which this runtime stores in Group::exception_queue. The SPURS handler
     * reads source/data1/data2/data3 straight out of that queue
     * (rpcs3/Emu/Cell/Modules/cellSpurs.cpp:837, comparing source against
     * SYS_SPU_THREAD_EVENT_EXCEPTION_KEY in sys_event.h:55). */
    if (group) {
        uint32_t qid = 0;
        {
            std::lock_guard lk(group->m);
            qid = group->exception_queue;
        }
        if (qid) {
            if (auto queue = lv2::get<lv2::EventQueue>(qid)) {
                const int64_t rc = lv2::push_event(queue, {SPU_EXCEPTION_KEY, spu_exception_data1(id),
                                                          spu_exception_data2(ctx.pc, dma_exception_cause(refusal)),
                                                          spu_exception_data3(ea)});
                if (should_log) {
                    LOG_ERROR("spu", "thread 0x%x '%s' raised SPU exception 0x%llx on queue 0x%x -> 0x%llx",
                              id, name.c_str(), static_cast<unsigned long long>(SPU_EXCEPTION_KEY), qid,
                              static_cast<long long>(rc));
                }
                /* Hardware stops the SPU on an exception; it does not run on.
                 * Letting it continue is measurably wrong: the thread reaches
                 * its next command, faults a second time, and the guest -- which
                 * already handled one exception -- aborts the workload. Measured
                 * without this: two REFUSED lines at pc 0x06428 and 0x06510, then
                 * "The SPURS is aborted." and _sys_process_exit(0x8001000c).
                 * With it: one exception, which is what the console sends. */
                ctx.halted = true;
                return;
            }
        }
        /* No handler connected. RPCS3 reaches the same state and says so:
         * send_exception_event returns CELL_ENOTCONN when ep_exception is unset
         * (rpcs3/Emu/Cell/lv2/sys_spu.h:345). The fault stays latched and
         * visible in the log rather than silently swallowed. */
        if (should_log) {
            LOG_ERROR("spu", "thread 0x%x '%s' DMA fault with no exception handler connected", id, name.c_str());
        }
    }
}

/* A channel operation the reference raises on. Recording and logging is the
 * default; PS3BASE_SPU_STRICT_CHANNELS=1 makes it fatal the way the reference's
 * throw is, which is what a conformance run wants and what a title under
 * investigation must not get by accident.
 *
 * Why not fatal by default: the reference's throw kills the SPU thread and the
 * guest never resumes, so defaulting to it would turn a guest that writes ch 9
 * once into a dead run -- the same trade the event-mask refusal already makes
 * (event_unimplemented, spu/channel_state.h). The counter is what keeps that
 * from being silence: three refusals of one motif are in the state even when
 * only the first eight lines reached the log. */
static const bool g_strict_channels = std::getenv("PS3BASE_SPU_STRICT_CHANNELS") != nullptr;

void SpuThread::note_channel_fault(ChannelFault kind, uint32_t ch, uint32_t value, uint32_t tag, uint32_t pc) {
    const ChannelFaultInfo f{kind, ch, value, tag, pc};
    const bool fresh = channel_faults.record(f);
    const uint64_t n = channel_faults.count[static_cast<uint32_t>(kind)];
    if (fresh) {
        char line[256];
        channel_fault_line(line, sizeof line, f, n);
        LOG_ERROR("spu", "thread 0x%x '%s' %s", id, name.c_str(), line);
    }
    if (g_strict_channels && channel_fault_fatal(kind)) {
        /* The reference does not return from these: set_ch_value throws at
         * SPUThread.cpp:6630, process_mfc_cmd at :5135. Stopping at the
         * instruction is the same outcome as op_illegal's halt. RCHCNT is
         * excluded: get_ch_count logs and returns 0, it does not throw. */
        LOG_ERROR("spu", "thread 0x%x '%s' stopping at the refusal (PS3BASE_SPU_STRICT_CHANNELS)",
                  id, name.c_str());
        halt(pc, value);
        ctx.halted = true;
    }
}

namespace {
/* Measurement only (SSX round 60): after the copy, bounded side-by-side
 * check of the bytes an SPU GET/GETLLAR just landed in LS against guest
 * memory at the same instant, for the work queue the SPUs poll. Reports
 * the two queue words the PPU bumps (+0x234 flag, +0x238 counter) in both
 * copies. Copies nothing, changes nothing. */
inline void queue_read_check(uint32_t id, uint32_t pc, uint32_t ea, const uint8_t* ls_dst) {
    static const bool on = std::getenv("PS3BASE_QUEUE_READ_CHECK") != nullptr;
    if (!on) return;
    static std::atomic<int> logged{0};
    if (logged.fetch_add(1) >= 24) return;
    const uint8_t* mem = vm::ptr(ea);
    bool same = std::memcmp(ls_dst, mem, 128) == 0;
    auto w32 = [](const uint8_t* b) { return __builtin_bswap32(*reinterpret_cast<const uint32_t*>(b)); };
    /* The words the PPU bumps sit at base+0x234/+0x238 (base 0x41dfe600),
     * i.e. offsets 0x34/0x38 inside line 0x41dfe800; for the other polled
     * lines report the same in-line offsets so the comparison is uniform. */
    LOG_INFO("qread", "spu=0x%x pc=0x%05x ea=0x%08x same=%d ls34=%08x mem34=%08x ls38=%08x mem38=%08x",
             id, pc, ea, int(same), w32(ls_dst + 0x34), w32(mem + 0x34),
             w32(ls_dst + 0x38), w32(mem + 0x38));
}
inline bool queue_line(uint32_t ea) {
    const uint32_t line = ea & ~127u;
    return line == 0x41dfe600u || line == 0x41dfe680u || line == 0x41dfe800u || line == 0x41dfe880u;
}
}  // namespace


void SpuThread::dma(uint32_t cmd, uint32_t lsa, uint32_t ea, uint32_t size, uint32_t list_element, uint32_t list_pos) {
    if (!size) return;
    if (dma_in_range(ea, size)) {
        static std::atomic<uint32_t> seen{0};
        if (seen.fetch_add(1) < 4000) {
            LOG_INFO("dmaw", "thread 0x%x '%s' cmd 0x%02x ea 0x%08x lsa 0x%05x size 0x%x pc 0x%05x",
                     id, name.c_str(), cmd, ea, lsa, size, ctx.pc);
        }
    }
    lsa &= 0x3FFFF;
    const bool put = dma_is_put(cmd);
    /* A refused transfer writes NOTHING, and it must be refused before anything
     * else in this function can touch the destination. It used to zero-fill the
     * local-store destination of a refused GET; those 128 zeros landed in a
     * buffer the SPURS kernel was executing through, the zero word decodes as a
     * `stop 0` instruction, and the guest aborted its own workload with
     * CELL_SPURS_TASK_ERROR_FATAL.
     *
     * Deciding here means no bytes are written, no local-store epoch is bumped
     * and no translation happens. What the guest sees is the MFC error. */
    {
        const DmaRefusal refusal = dma_check_range(ea, size);
        const bool unmapped = ea < DMA_MMIO_BASE && (ea < 0x10000 || !vm::is_mapped(ea) || !vm::is_mapped(ea + size - 1));
        if (refusal != DmaRefusal::None || unmapped) {
            note_dma_refusal(cmd, lsa, ea, size, put, refusal, list_element, list_pos);
            return;
        }
    }
    if (g_edge_direct && dma_direct(cmd, lsa, ea, size)) return;
    if (size > 0x4000) {
        LOG_ERROR("spu", "thread 0x%x DMA size 0x%x too large", id, size);
        return;
    }
    if (put && edge::gpu::g_active && edge::gpu::on_put(ls, lsa, ea, size)) return;
    if (dma_watched(ea, size)) log_watched_dma(put ? "PUT" : "GET", cmd, ea, lsa, size, put ? ls + lsa : nullptr);
    /* N1: remember the block the guest loads, so a later refusal can print it.
     * The object that carries the audio-port fields is 0x90 bytes at 0x0177cc00;
     * the SPU copies it to LS 0x36200, and it is the hot field of that block that
     * ends up in the effective address. */
    if (!put && ea == 0x0177cc00u && size == 0x90u) { block_ls = lsa; block_size = size; }
    if (trace::on(trace::DMA)) trace::emit(trace::T_DMA, slot | (uint32_t(put) << 8) | (cmd << 16), ea, lsa, size, ctx.pc, id);
    bool handled;
    uint8_t* p = translate(ea, size, put, handled, lsa);
    if (handled || !p) return;
    if (cmd == 0x89) {
        std::memset(p, 0, size);
        return;
    }
    if (put) {
        static const uint32_t put_find = std::getenv("GOWA_SPU_PUT_FIND") ? static_cast<uint32_t>(std::strtoul(std::getenv("GOWA_SPU_PUT_FIND"), nullptr, 16)) : 0;
        static std::atomic<int> put_found{0};
        static const double put_find_at = std::getenv("GOWA_SPU_PUT_FIND_AT") ? std::atof(std::getenv("GOWA_SPU_PUT_FIND_AT")) : 0.0;
        if (put_find && put_found.load(std::memory_order_relaxed) < 12 && logging::uptime() >= put_find_at) {
            uint32_t be = __builtin_bswap32(put_find);
            for (uint32_t i = 0; i + 4 <= size; i += 4) {
                if (std::memcmp(ls + lsa + i, &be, 4) == 0) {
                    int n = put_found.fetch_add(1);
                    LOG_INFO("spudma", "thread 0x%x '%s' pc 0x%05x PUT ea 0x%08x lsa 0x%05x size 0x%x contains 0x%08x at +0x%x", id, name.c_str(), ctx.pc, ea, lsa, size, put_find, i);
                    char fn[64];
                    std::snprintf(fn, sizeof fn, "spu_put_%d_%08x.ls", n, ea);
                    if (FILE* f = std::fopen(fn, "wb")) {
                        std::fwrite(ls, 1, LS_SIZE, f);
                        std::fclose(f);
                    }
                    break;
                }
            }
        }
        static const uint32_t clr_lo = std::getenv("GOWA_SPU_PUT_CLEARS") ? static_cast<uint32_t>(std::strtoul(std::getenv("GOWA_SPU_PUT_CLEARS"), nullptr, 16)) : 0;
        static const uint32_t clr_len = std::getenv("GOWA_SPU_PUT_CLEARS_LEN") ? static_cast<uint32_t>(std::strtoul(std::getenv("GOWA_SPU_PUT_CLEARS_LEN"), nullptr, 16)) : 0x10000;
        static const uint32_t clr_mask = std::getenv("GOWA_SPU_PUT_CLEARS_MASK") ? static_cast<uint32_t>(std::strtoul(std::getenv("GOWA_SPU_PUT_CLEARS_MASK"), nullptr, 16)) : 0x8000;
        static const uint32_t clr_stride = std::getenv("GOWA_SPU_PUT_CLEARS_STRIDE") ? static_cast<uint32_t>(std::strtoul(std::getenv("GOWA_SPU_PUT_CLEARS_STRIDE"), nullptr, 16)) : 16;
        static const double clr_at = std::getenv("GOWA_SPU_PUT_CLEARS_AT") ? std::atof(std::getenv("GOWA_SPU_PUT_CLEARS_AT")) : 0.0;
        if (clr_lo && ea < clr_lo + clr_len && ea + size > clr_lo && logging::uptime() >= clr_at) {
            static std::atomic<int> clr_logged{0};
            for (uint32_t i = 0; i + 4 <= size; i += 4) {
                uint32_t a = ea + i;
                if (a < clr_lo || a >= clr_lo + clr_len || (a - clr_lo) % clr_stride) continue;
                uint32_t oldv = vm::read32(a), newv;
                std::memcpy(&newv, ls + lsa + i, 4);
                newv = __builtin_bswap32(newv);
                if ((oldv & clr_mask) && !(newv & clr_mask) && clr_logged.fetch_add(1) < 40) {
                    LOG_INFO("spudma", "thread 0x%x pc 0x%05x PUT clears mask 0x%x at 0x%08x: 0x%08x -> 0x%08x", id, ctx.pc, clr_mask, a, oldv, newv);
                }
            }
        }
        race_on_put(id, ea, size, ls + lsa, ctx.pc);
        if (ea < 0xF0000000u && put_merge_enabled() && merge_put(ea, size, lsa)) return;
        if (ea < 0xF0000000u && put_merge_enabled() && !merge_hit) {
            uint32_t table = vm::is_mapped(0x9B2298) ? vm::read32(0x9B2298) : 0;
            static std::atomic<int> unprotected{0};
            if (table && ea < table + 0xA280 && ea + size > table && unprotected.fetch_add(1) < 200) {
                LOG_WARN("spudma", "thread 0x%x pc 0x%05x unprotected PUT to texture request table ea 0x%08x size 0x%x lsa 0x%05x", id, ctx.pc, ea, size, lsa);
            }
        }
        uint32_t guest = ea;
        if (ea < 0xF0000000u) {
            dma_put_note(guest, size);
            rsv::store_range(guest, ls + lsa, size);
        } else {
            std::memcpy(p, ls + lsa, size);
            if (group) {
                if (SpuThread* t = group->by_slot((ea - 0xF0000000u) / 0x100000)) t->mark_ls((ea - 0xF0000000u) % 0x100000, size);
            }
        }
    } else if (ea < 0xF0000000u) {
        race_on_get(id, ea, size, ctx.pc);
        if (vm::is_immutable(ea, size)) {
            if (std::memcmp(ls + lsa, vm::ptr(ea), size) != 0) {
                std::memcpy(ls + lsa, vm::ptr(ea), size);
                mark_ls(lsa, size);
                forget_ls(lsa, size);
            }
            for (uint32_t l = lsa >> 7; l <= ((lsa + size - 1) >> 7) && l < 0x40000 / 128; l++) line_src[l] = ea;
            return;
        }
        bool snap = put_merge_enabled() && size >= 16;
        uint32_t dirty_lo = 0xFFFFFFFFu, dirty_hi = 0;
        if (rsv::copy_range_if_changed(ea, ls + lsa, size, dirty_lo, dirty_hi)) mark_ls(lsa + dirty_lo, dirty_hi - dirty_lo);
        if (size == 128 && queue_line(ea) && logging::uptime() > 25.0) queue_read_check(id, ctx.pc, ea, ls + lsa);
        if (snap) remember_get(ea, size, lsa);
        else forget_ls(lsa, size);
        for (uint32_t l = lsa >> 7; l <= ((lsa + size - 1) >> 7) && l < 0x40000 / 128; l++) line_src[l] = ea;
    } else {
        std::memcpy(ls + lsa, p, size);
        mark_ls(lsa, size);
    }
}


/* Ring of the most recent MFC parameter-channel writes.
 *
 * When a transfer is refused, the decisive question is what the guest wrote to
 * channels 16-19 just before it: the LSA, the effective address, the size, the
 * list bound. The refusal log names a PC, and that PC is usually the instruction
 * AFTER the wrch that did the damage, so the history is what identifies the
 * argument. Cheap to record; dumped on refusal.
 */
void SpuThread::branch_note(uint32_t pc, uint32_t a, uint32_t b, bool taken) {
    BranchRec& r = branch_ring[branch_ring_i++ & 63u];
    r.pc = pc; r.a = a; r.b = b; r.taken = taken ? 1 : 0;
}

/*
 * N1: everything that led to a refused DMA, printed at the refusal.
 *
 * The refusal site named the PC and the arguments, and that was not enough: the
 * PC is where the transfer was issued, not where the decision to use a zero
 * effective address was made. Three things are dumped here because each answers
 * a different question:
 *
 *   mfc_hist    the last 64 writes to the MFC parameter channels: what the guest
 *               put in ch16/ch18/ch19, which is exactly what the transfer used.
 *   branch_ring the last 64 conditional branches with the values compared: which
 *               branch chose this path, and what decided it.
 *   block       the guest block that was loaded into local storage, so the field
 *               the zero came from can be read as the SPU saw it.
 */
void SpuThread::dump_refusal_context() {
    /* N3b: the full channel picture first. The MFC history below answers "what
     * built this transfer"; this table answers "what was this thread doing with
     * its event status and decrementer", which is the question when a mixer
     * emits silence rather than a bad address. */
    dump_channel_table("refusal");
    if (mfc_hist_i) {
        const uint32_t n = mfc_hist_i < 64 ? mfc_hist_i : 64;
        LOG_ERROR("spu", "  mfc_hist: %u write(s), most recent first", n);
        for (uint32_t k = 0; k < n; k++) {
            const MfcHist& h = mfc_hist[(mfc_hist_i - 1 - k) & 63u];
            LOG_ERROR("spu", "    -%u: ch%u <- 0x%08x at pc 0x%05x", k + 1, h.ch, h.value, h.pc);
        }
    }
    if (branch_ring_i) {
        const uint32_t n = branch_ring_i < 64 ? branch_ring_i : 64;
        LOG_ERROR("spu", "  branch_ring: %u taken record(s), most recent first", n);
        for (uint32_t k = 0; k < n; k++) {
            const BranchRec& r = branch_ring[(branch_ring_i - 1 - k) & 63u];
            LOG_ERROR("spu", "    -%u: pc 0x%05x cmp 0x%08x vs 0x%08x -> %s",
                      k + 1, r.pc, r.a, r.b, r.taken ? "TAKEN" : "not taken");
        }
    }
    if (block_ls && block_size) {
        LOG_ERROR("spu", "  block: ls 0x%05x, 0x%x byte(s)", block_ls, block_size);
        for (uint32_t k = 0; k < block_size; k += 16) {
            const uint8_t* w = ls + ((block_ls + k) & 0x3FFFFu);
            LOG_ERROR("spu", "    +0x%03x: %02x%02x%02x%02x %02x%02x%02x%02x %02x%02x%02x%02x %02x%02x%02x%02x",
                      k, w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7],
                      w[8], w[9], w[10], w[11], w[12], w[13], w[14], w[15]);
        }
    }
}

void SpuThread::mfc_hist_note(uint32_t ch, uint32_t value, uint32_t pc) {
    /* Only the MFC parameter channels and the tag-command channels carry the
     * arguments of a transfer. Recording every channel would fill the ring with
     * ch0 defaults and hide the four writes that actually built the refused
     * command: measured, 60 of 64 slots were empty ch0 before this filter. */
    if (ch < 16 && ch != 0x24 && ch != 0x25 && ch != 0x27 && ch != 0x28) return;
    MfcHist& h = mfc_hist[mfc_hist_i++ & 63u];
    h.ch = ch;
    h.value = value;
    h.pc = pc;
}
bool SpuThread::run_list(uint32_t tag, uint32_t cmd, uint32_t lsa, uint32_t list, uint32_t size) {
    uint32_t base_cmd = cmd & ~0xFu;
    uint32_t cur = lsa & 0x3FFF0;
    list &= 0x3FFF8;
    uint32_t elem_index = 0;
    while (size >= 8) {
        uint8_t* e = ls + list;
        bool stall = (e[0] & 0x80) != 0;
        uint32_t tsize = ((uint32_t(e[2]) << 8) | e[3]) & 0x7FFF;
        uint32_t ea;
        std::memcpy(&ea, e + 4, 4);
        ea = __builtin_bswap32(ea);
        dma(base_cmd, cur | (ea & 0xF), ea, tsize, elem_index, list);
        cur = (cur + ((tsize + 15) & ~15u)) & 0x3FFF0;
        list = (list + 8) & 0x3FFF8;
        size -= 8;
        elem_index++;
        if (stall && size >= 8) {
            /* The command is NOT complete: RPCS3 leaves it in mfc_queue with the
             * stall bit set (SPUThread.cpp:3460-3478), which is what makes
             * get_mfc_completed() clear that tag until MFC_WrListStallAck
             * resumes the walk from this cursor (SPUThread.cpp:5463). Reporting
             * the tag as completed here tells the guest its transfer landed
             * while half the elements are still pending.
             *
             * The queue entry is the command's for its whole life: a list that
             * stalls three times occupies ONE slot, not three. */
            std::lock_guard lk(m);
            /* The resume state is the cursor itself: where the next element
             * lives and how much of the list is left. Re-read at ack time. */
            spu::ListCursor resume;
            resume.lsa = cur;
            /* 'list' has already advanced past the notified element, and RPCS3
             * resumes exactly there (item_ptr++ before the stall test,
             * args.eal = item_ptr - ls at SPUThread.cpp:3475). Adding
             * (elem_index + 1) * 8 skipped every element between the next one
             * and that offset: on R&C 2's GhettoSpurs kernel the walk resumed
             * two elements past a 2-element list, inside a 16-byte block the
             * kernel maintains at LS 0x1550, and interpreted its second half
             * as a DMA element (ea 0xffffff15, size 7) at every ack. */
            resume.list = list;
            resume.remaining = size;   /* bytes of list still to consume */
            lists.stall(tag, cmd, resume);
            this->tag.fence |= 1u << tag;
            set_events(EV_SN);
            stall_stat |= spu::list_stall_bit(tag);
            stall_stat_count = true;
            cv.notify_all(); wake_rsv_waiter();
            return false;
        }
    }
    return true;
}

void SpuThread::process_mfc(uint32_t cmd) {
    uint32_t lsa = mfc_lsa, ea = mfc_eal, size = mfc_size, tag = mfc_tag;
    if ((cmd == 0xD0 || cmd == 0xB4 || cmd == 0xB0 || cmd == 0xB8) && (ea < 0x10000 || !vm::is_mapped(ea & ~127u))) {
        static std::atomic<int> reported{0};
        if (reported.fetch_add(1) < 6) {
            LOG_ERROR("spu", "thread 0x%x '%s' atomic cmd 0x%x on unmapped ea 0x%08x at pc 0x%05x lsa 0x%05x r0 0x%05x r1 0x%05x", id, name.c_str(), cmd, ea, ctx.pc, lsa,
                      ctx.gpr[0].u32[3], ctx.gpr[1].u32[3]);
            char fn[64];
            std::snprintf(fn, sizeof fn, "spu_fault_%08x.ls", id);
            if (FILE* f = std::fopen(fn, "wb")) {
                std::fwrite(ls, 1, LS_SIZE, f);
                std::fclose(f);
            }
        }
        std::lock_guard lk(m);
        atomic_stat = cmd == 0xD0 ? 4 : 1;
        atomic_stat_count = true;
        return;
    }
    switch (cmd) {
    case 0x20: case 0x21: case 0x22: case 0x30: case 0x31: case 0x32:
    case 0x40: case 0x41: case 0x42: case 0x89:
        dma(cmd, lsa, ea, size);
        if (cmd < 0x40) critpath::spu_stored(cp, slot, ea, size);
        else critpath::spu_label_get(cp, ea);
        break;
    case 0xA0: case 0xA1: case 0xA2:
        dma(0x20, lsa, ea, 4);
        critpath::spu_stored(cp, slot, ea, 4);
        break;
    case 0x24: case 0x25: case 0x26: case 0x34: case 0x35: case 0x36:
    case 0x44: case 0x45: case 0x46:

        /* PS3BASE_SPU_LIST_ELEMS: read-only diagnostic. Print the command as
         * the walker will see it: lsa/ea/size from the MFC registers, then the
         * first elements laid out in local storage right now. A list built
         * element by element across stalls (the SPURS frame allocator) has its
         * later elements written between the stall and the ack, so a launch
         * shot alone cannot tell what a resume reads -- hence the resume log
         * in the WrListStallAck handler below. No behaviour change. */
        if (std::getenv("PS3BASE_SPU_LIST_ELEMS")) {
            char buf[640];
            int n = std::snprintf(buf, sizeof buf, "LAUNCH thread 0x%x '%s' tag %u cmd 0x%02x lsa 0x%05x ea 0x%05x size 0x%04x pc 0x%05x :",
                                  id, name.c_str(), tag, cmd, lsa, ea, size, ctx.pc);
            uint32_t at = ea & 0x3FFF8u, rem = size;
            for (int k = 0; k < 4 && rem >= 8; k++, at += 8, rem -= 8) {
                uint32_t w0 = 0, w1 = 0;
                std::memcpy(&w0, ls + at, 4);
                std::memcpy(&w1, ls + at + 4, 4);
                if (n < (int)sizeof buf - 44)
                    n += std::snprintf(buf + n, sizeof buf - n, " [%08x]=%08x/%08x", at, __builtin_bswap32(w0), __builtin_bswap32(w1));
            }
            LOG_INFO("spulistelems", "%s", buf);
        }
        run_list(tag, cmd, lsa, ea, size);
        break;
    case 0xD0: {
        uint32_t line = ea & ~127u;
        {
            static const bool on = std::getenv("PS3BASE_ATOMIC_LINE") != nullptr;
            if (on && line == 0x30028500u) {
                const uint32_t* w = reinterpret_cast<const uint32_t*>(vm::ptr(0x30028570));
                LOG_INFO("atomicline", "GETLLAR thread=0x%x pc=0x%05x line=0x%x cur70=0x%08x",
                         id, ctx.pc, line, __builtin_bswap32(*w));
            }
        }
        bool lost_lr = raddr && raddr != line && rsv::lost(raddr, rtime, rdata);
        uint8_t snap[128];
        uint64_t ver = rsv::snapshot(line, snap);
        if (job_stats) {
            g_getllar.fetch_add(1, std::memory_order_relaxed);
            if (raddr == line && std::memcmp(snap, rdata, 128) == 0) g_getllar_same.fetch_add(1, std::memory_order_relaxed);
        }
        if (raddr == line && ver != rtime && std::memcmp(snap, rdata, 128) == 0) lost_lr = true;
        if (lost_lr) {
            std::lock_guard lk(m);
            set_events(EV_LR);
        }
        raddr = line;
        rtime = ver;
        std::memcpy(rdata, snap, 128);
        { static const uint32_t wl = []{ const char* e=std::getenv("PS3BASE_PUTLLC_LINE"); return e?static_cast<uint32_t>(std::strtoul(e,nullptr,16))&~127u:0xFFFFFFFFu; }(); if (line==wl) LOG_INFO("atomline", "GETLLAR thread 0x%x pc 0x%05x line 0x%08x ver=%llu lost=%d", id, ctx.pc, line, static_cast<unsigned long long>(ver), lost_lr?1:0); }
        std::memcpy(ls + (lsa & 0x3FF80), snap, 128);
        if (queue_line(line) && logging::uptime() > 25.0) queue_read_check(id, ctx.pc, line, ls + (lsa & 0x3FF80));
        if (dma_watched(line, 128)) log_watched_dma("GETLLAR", 0xD0, line, lsa & 0x3FF80, 128, snap);
        forget_ls(lsa & 0x3FF80, 128);
        mark_ls(lsa & 0x3FF80, 128);
        atomic_stat = 4;
        atomic_stat_count = true;
        return;
    }
    case 0xB4: {
        uint32_t line = ea & ~127u;
        /* PS3BASE_PUTLLC_DUMP=1: for the first successful commits on
         * PS3BASE_PUTLLC_LINE, capture snapshot/payload/guest-after so a
         * successful SPU write can be compared byte-for-byte with what the
         * PPU later reads from the same guest line. */
        static const bool dump_on = std::getenv("PS3BASE_PUTLLC_DUMP") != nullptr;
        static const uint32_t dump_line = [] {
            const char* e = std::getenv("PS3BASE_PUTLLC_LINE");
            return e ? static_cast<uint32_t>(std::strtoul(e, nullptr, 16)) & ~127u : 0xFFFFFFFFu;
        }();
        static std::atomic<int> dump_n{0};
        const bool dump_this = dump_on && line == dump_line && raddr == line;
        uint8_t before[128]{};
        if (dump_this) std::memcpy(before, vm::ptr(line), 128);
        bool ok = raddr == line && rsv::commit_if(line, rtime, rdata, ls + (lsa & 0x3FF80), 0, 128);
        if (dump_this && ok) {
            const int dn = dump_n.fetch_add(1, std::memory_order_relaxed);
            if (dn < 12) {
                const uint8_t* payload = ls + (lsa & 0x3FF80);
                const uint8_t* after = vm::ptr(line);
                auto hexrange = [](const uint8_t* p, uint32_t lo, uint32_t hi, char* out, size_t cap) {
                    size_t o = 0;
                    for (uint32_t i = lo; i < hi && o + 3 < cap; i++) o += static_cast<size_t>(std::snprintf(out + o, cap - o, "%02x", p[i]));
                    if (o < cap) out[o] = 0;
                };
                char b70[40]{}, p70[40]{}, a70[40]{};
                hexrange(before, 0x70, 0x80, b70, sizeof(b70));
                hexrange(payload, 0x70, 0x80, p70, sizeof(p70));
                hexrange(after, 0x70, 0x80, a70, sizeof(a70));
                int first = -1, last = -1, taildiff = 0;
                for (int i = 0; i < 128; i++) if (payload[i] != before[i]) { if (first < 0) first = i; last = i; }
                for (int i = 0x70; i < 128; i++) if (payload[i] != before[i]) taildiff++;
                LOG_INFO("putllcdump",
                         "#%d th=0x%x pc=0x%05x line=0x%08x changed=[%d,%d] tail70diff=%d before70=%s payload70=%s after70=%s payload_eq_after=%d snap_eq_before=%d",
                         dn, id, ctx.pc, line, first, last, taildiff, b70, p70, a70,
                         std::memcmp(payload, after, 128) == 0 ? 1 : 0,
                         std::memcmp(rdata, before, 128) == 0 ? 1 : 0);
            }
        }
        if (ok && trace::on(trace::ATOMIC)) trace::emit(trace::T_ATOMIC, slot | (0xB4u << 16), line, lsa & 0x3FF80, 128, ctx.pc, id);
        if (!ok) {
            std::lock_guard lk(m);
            set_events(EV_LR);
        }
        if (job_stats) (ok ? g_putllc_ok : g_putllc_fail).fetch_add(1, std::memory_order_relaxed);
#if defined(PS3BASE_SPU_WAIT_PROBE) && PS3BASE_SPU_WAIT_PROBE
        {
            /* A putllc that fails parks the SPU on EV_LR until a reservation
             * matches again. Whether the guest retries is the whole question, so
             * count ok/fail instead of guessing. */
            static std::atomic<uint64_t> ok_n{0}, fail_n{0};
            const uint64_t o = ok ? ok_n.fetch_add(1) + 1 : ok_n.load();
            const uint64_t f = ok ? fail_n.load() : fail_n.fetch_add(1) + 1;
            if ((o + f) <= 4 || (f % 2000) == 0)
                LOG_INFO("spuput", "putllc slot %d line 0x%08x ok=%llu fail=%llu (last %s, raddr 0x%08x rtime %llu)",
                         slot, line, o, f, ok ? "ok" : "FAIL",
                         raddr, static_cast<unsigned long long>(rtime));
        }
#endif
        /* PS3BASE_PUTLLC_LINE=<hex>: env-gated per-line journal (no global cap)
         * for one 128-byte line: who (thread/pc), result, whether the data
         * differed from the reservation snapshot, and version drift. Splits
         * "never attempted" from "attempted and lost to a version bump on
         * unchanged data" -- the latter is what RPCS3 tolerates via its
         * cmp_rdata path when spu_accurate_reservations is off. */
        {
            static const uint32_t want_line = [] {
                const char* e = std::getenv("PS3BASE_PUTLLC_LINE");
                return e ? static_cast<uint32_t>(std::strtoul(e, nullptr, 16)) & ~127u : 0xFFFFFFFFu;
            }();
            if (line == want_line) {
                const bool same = std::memcmp(ls + (lsa & 0x3FF80), rdata, 128) == 0;
                const uint64_t cur = rsv::version(line).load();
                LOG_INFO("atomline", "%s thread 0x%x pc 0x%05x line 0x%08x same_data=%d rtime=%llu ver=%llu raddr=0x%08x",
                         ok ? "OK" : "FAIL", id, ctx.pc, line, same ? 1 : 0,
                         static_cast<unsigned long long>(rtime), static_cast<unsigned long long>(cur),
                         raddr);
            }
        }
        if (!ok && std::getenv("GOWA_PUTLLC_TRACE")) {
            static std::atomic<int> n{0};
            if (n.fetch_add(1) < 40)
                LOG_INFO("putllc", "FAIL line=0x%08x raddr=0x%08x rtime=%llu ver=%llu",
                         line, raddr, static_cast<unsigned long long>(rtime),
                         static_cast<unsigned long long>(rsv::version(line).load()));
        }
        if (ok) critpath::spu_stored(cp, slot, line, 128);
        raddr = 0;
        atomic_stat = ok ? 0 : 1;
        atomic_stat_count = true;
        return;
    }
    case 0xB0:
    case 0xB8: {
        uint32_t line = ea & ~127u;
        { static const uint32_t wl = []{ const char* e=std::getenv("PS3BASE_PUTLLC_LINE"); return e?static_cast<uint32_t>(std::strtoul(e,nullptr,16))&~127u:0xFFFFFFFFu; }(); if (line==wl) LOG_INFO("atomline", "%s thread 0x%x pc 0x%05x line 0x%08x", cmd==0xB0?"PUTLLUC":"PUTQLLUC", id, ctx.pc, line); }
        rsv::store_unconditional(line, ls + (lsa & 0x3FF80));
        critpath::spu_stored(cp, slot, line, 128);
        if (trace::on(trace::ATOMIC)) trace::emit(trace::T_ATOMIC, slot | (cmd << 16), line, lsa & 0x3FF80, 128, ctx.pc, id);
        if (cmd == 0xB0) {
            atomic_stat = 2;
            atomic_stat_count = true;
        }
        return;
    }
    case 0xC0: case 0xC8: case 0xCC: case 0x80: case 0x81:
        std::atomic_thread_fence(std::memory_order_seq_cst);
        break;
    default:
        /* SPUThread.cpp:5135: no case in process_mfc_cmd is
         * fmt::throw_exception("Unknown command (cmd=..., lsa=..., ea=...,
         * tag=..., size=...)"). Nothing is queued and no completion is posted,
         * so the tag must stay unfenced -- and the refusal must be counted,
         * because the guest is otherwise waiting for a tag status that the
         * reference would never have produced either. */
        note_channel_fault(CHANNEL_FAULT_MFC_UNKNOWN, 21, cmd, tag, ctx.pc);
        break;
    }
}

static thread_local uint32_t g_last_stop_code = 0xFFFFFFFFu;

bool SpuThread::stop_and_signal(uint32_t code) {
    /* Which thread stopped, with which code, at which guest pc. Logged here,
     * on the executing thread, with no shared state and no member added to
     * SpuThread: the layout of that struct is an ABI shared by several
     * translation units, and a field inserted in the middle corrupted it. */
    static const bool stop_trace = std::getenv("PS3BASE_SPU_STOP_TRACE") != nullptr;
    if (stop_trace) LOG_INFO("spustop", "thread 0x%x code 0x%x pc 0x%05x", id, code, ctx.pc);
    g_last_stop_code = code;
    switch (code) {
    case 0x001: {
        const uint64_t cp0 = critpath::g_on ? __rdtsc() : 0;
        host::sleep_ms(1);
        if (cp0) critpath::spu_waited(cp, cp0, critpath::SW_BLOCK);
        return true;
    }
    case 0x000: {
        /* `stop` with code 0 is the ordinary "stop and signal" a SPURS worker
         * uses to end: the signal word is the outbound mailbox. It used to fall
         * to the default branch, log "unknown stop code" and kill the thread
         * without the exit accounting the group and its join expect -- the
         * kernel died mid-dispatch and the whole SPURS chain stalled. */
        exit_status = pop_out_mbox();
        return false;
    }
    case 0x100:
        return true;
    case 0x101: {
        uint32_t status = pop_out_mbox();
        LOG_INFO("spu", "thread 0x%x group_exit(%u)", id, status);
        if (group) {
            std::lock_guard lk(group->m);
            if (!group->join_state) {
                group->join_state = 1;
                group->exit_status = status;
            }
        }
        if (group) group->stop_all();
        return false;
    }
    case 0x102: {
        exit_status = pop_out_mbox();
        exited_by_thread_exit = true;
        return false;
    }
    case 0x110:
    case 0x111: {
        uint32_t spuq_num;
        {
            std::lock_guard lk(m);
            spuq_num = out_mbox;
            out_mbox_full = false;
            if (!in_mbox.empty()) {
                in_mbox.assign(1, static_cast<uint32_t>(lv2::CELL_EBUSY));
                cv.notify_all(); wake_rsv_waiter();
                return true;
            }
        }
        uint32_t qid = 0;
        for (auto& [num, q] : spuq) {
            if (q && num == spuq_num) qid = q;
        }
        auto queue = qid ? lv2::get<lv2::EventQueue>(qid) : nullptr;
        if (!queue) {
            push_in_mbox(static_cast<uint32_t>(lv2::CELL_EINVAL));
            return true;
        }
        std::unique_lock ql(queue->m);
        while (queue->events.empty() && !queue->destroyed) {
            if (code == 0x111) {
                ql.unlock();
                push_in_mbox(static_cast<uint32_t>(lv2::CELL_EBUSY));
                return true;
            }
            if (stop_flag.load()) {
                ctx.halted = true;
                return false;
            }
            queue->cv.wait_for(ql, std::chrono::microseconds(500));
        }
        if (queue->destroyed) {
            ql.unlock();
            push_in_mbox(static_cast<uint32_t>(lv2::CELL_ECANCELED));
            return true;
        }
        lv2::Event e = queue->events.front();
        queue->events.pop_front();
        ql.unlock();
        std::lock_guard lk(m);
        in_mbox.assign({0u, static_cast<uint32_t>(e.data1), static_cast<uint32_t>(e.data2), static_cast<uint32_t>(e.data3)});
        cv.notify_all(); wake_rsv_waiter();
        return true;
    }
    default:
        LOG_ERROR("spu", "thread 0x%x unknown stop code 0x%x at 0x%05x", id, code, ctx.pc - 4);
        return false;
    }
}

void SpuThread::halt(uint32_t pc, uint32_t word) {
    LOG_ERROR("spu", "thread 0x%x '%s' halted at 0x%05x (0x%08x)", id, name.c_str(), pc, word);
}

void SpuThread::deploy() {
    for (auto& s : segments) {
        uint32_t type = s[0], lsa = s[1], size = s[2], val = s[3];
        if (type == 1) std::memcpy(ls + lsa, vm::ptr(val), size);
        else if (type == 2) {
            uint32_t be = __builtin_bswap32(val);
            for (uint32_t i = 0; i + 4 <= size; i += 4) std::memcpy(ls + lsa + i, &be, 4);
        }
    }
    mark_all_ls();
}

void SpuThread::start() {
    deploy();
    ctx = Context{};
    ctx.ls = ls;
    ctx.line_epoch = line_epoch.get();
    ctx.epoch = &ls_epoch;
    ctx.all_epoch = &ls_all_epoch;
    ctx.block_valid = region_valid.data();
    ctx.gpr[1].u32[3] = 0x3FFF0;
    for (int i = 0; i < 4; i++) ctx.gpr[3 + i].u64[1] = args[i];
    ctx.pc = image_entry & 0x3FFFC;
    ctx.interrupts_enabled = image_entry & 1;
    tag = TagState{};
    stall_stat = atomic_stat = 0;
    lists.reset();
    stall_stat_count = atomic_stat_count = false;
    out_mbox_full = out_intr_full = false;
    events = event_mask = 0;
    event_count = false;
    dec_value = (option & 2) ? ~static_cast<uint32_t>(timebase_now()) : 0;
    dec_start = timebase_now();
    dec_frozen = false;
    raddr = 0;
    exited_by_thread_exit = false;
    stop_flag = false;
    running = true;
    std::thread([this] { run(); }).detach();
}

namespace {

struct ChannelEvent {
    int kind;
    uint32_t ch;
    uint32_t value;
    uint32_t pc;
    uint32_t srr0;
    bool ie;
    bool halted;
    bool result;
    std::shared_ptr<std::vector<uint8_t>> ls_after;
};

struct RecordHost : Host {
    SpuThread& t;
    std::vector<ChannelEvent> events;
    explicit RecordHost(SpuThread& thread) : t(thread) {}
    void note(int kind, uint32_t ch, uint32_t value, bool result) {
        events.push_back({kind, ch, value, t.ctx.pc, t.ctx.srr0, t.ctx.interrupts_enabled, t.ctx.halted, result, nullptr});
        if (kind == 1 && (ch == 21 || ch == 26)) events.back().ls_after = std::make_shared<std::vector<uint8_t>>(t.ls, t.ls + LS_SIZE);
    }
    uint32_t read_channel(uint32_t ch) override {
        uint32_t v = t.read_channel(ch);
        note(0, ch, v, true);
        return v;
    }
    void write_channel(uint32_t ch, uint32_t value) override {
        t.write_channel(ch, value);
        note(1, ch, value, true);
    }
    uint32_t channel_count(uint32_t ch) override {
        uint32_t v = t.channel_count(ch);
        note(2, ch, v, true);
        return v;
    }
    bool stop_and_signal(uint32_t code) override {
        bool r = t.stop_and_signal(code);
        note(3, code, 0, r);
        return r;
    }
    void halt(uint32_t pc, uint32_t word) override {
        t.halt(pc, word);
        note(4, pc, word, true);
    }
};

struct ReplayHost : Host {
    Context& c;
    const std::vector<ChannelEvent>& events;
    size_t pos = 0;
    std::string error;
    ReplayHost(Context& ctx, const std::vector<ChannelEvent>& ev) : c(ctx), events(ev) {}
    const ChannelEvent* next(int kind, uint32_t ch, uint32_t value, bool check_value) {
        if (pos >= events.size()) {
            if (error.empty()) error = "extra channel op kind " + std::to_string(kind) + " ch " + std::to_string(ch);
            return nullptr;
        }
        const ChannelEvent& e = events[pos++];
        if (e.kind != kind || e.ch != ch || (check_value && e.value != value)) {
            if (error.empty()) {
                char b[160];
                std::snprintf(b, sizeof b, "channel op %zu: aot kind %d ch %u val 0x%x, int kind %d ch %u val 0x%x", pos - 1, kind, ch, value, e.kind, e.ch, e.value);
                error = b;
            }
        }
        c.pc = e.pc;
        c.srr0 = e.srr0;
        c.interrupts_enabled = e.ie;
        c.halted = e.halted;
        if (e.ls_after) std::memcpy(c.ls, e.ls_after->data(), LS_SIZE);
        return &e;
    }
    uint32_t read_channel(uint32_t ch) override {
        const ChannelEvent* e = next(0, ch, 0, false);
        return e ? e->value : 0;
    }
    void write_channel(uint32_t ch, uint32_t value) override { next(1, ch, value, true); }
    uint32_t channel_count(uint32_t ch) override {
        const ChannelEvent* e = next(2, ch, 0, false);
        return e ? e->value : 0;
    }
    bool stop_and_signal(uint32_t code) override {
        const ChannelEvent* e = next(3, code, 0, false);
        return e ? e->result : false;
    }
    void halt(uint32_t pc, uint32_t word) override { next(4, pc, word, true); }
};

struct CaptureHost : Host {
    SpuThread& t;
    std::vector<uint8_t> out;
    uint32_t events = 0;
    explicit CaptureHost(SpuThread& thread) : t(thread) {}
    template <class T>
    void put(const T& v) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
        out.insert(out.end(), p, p + sizeof v);
    }
    void begin() {}
    void note_irq(uint32_t at) {
        begin();
        note(5, 0, at, true);
    }
    void note(int32_t kind, uint32_t ch, uint32_t value, bool result) {
        events++;
        put(kind);
        put(ch);
        put(value);
        put(t.ctx.pc);
        put(t.ctx.srr0);
        uint8_t flags[4] = {uint8_t(t.ctx.interrupts_enabled), uint8_t(t.ctx.halted), uint8_t(result), 0};
        put(flags);
        size_t count_at = out.size();
        put(uint32_t(0));
        std::vector<uint32_t> written;
        while (t.cap_lock.test_and_set(std::memory_order_acquire)) {
        }
        written.swap(t.cap_lines);
        t.cap_lock.clear(std::memory_order_release);
        std::sort(written.begin(), written.end());
        written.erase(std::unique(written.begin(), written.end()), written.end());
        uint32_t lines = 0;
        for (uint32_t l : written) {
            put(l << 7);
            out.insert(out.end(), t.ls + (l << 7), t.ls + (l << 7) + 128);
            lines++;
        }
        std::memcpy(out.data() + count_at, &lines, 4);
    }
    uint32_t read_channel(uint32_t ch) override {
        begin();
        uint32_t v = t.read_channel(ch);
        note(0, ch, v, true);
        return v;
    }
    void write_channel(uint32_t ch, uint32_t value) override {
        begin();
        t.write_channel(ch, value);
        note(1, ch, value, true);
    }
    uint32_t channel_count(uint32_t ch) override {
        begin();
        uint32_t v = t.channel_count(ch);
        note(2, ch, v, true);
        return v;
    }
    bool stop_and_signal(uint32_t code) override {
        begin();
        bool r = t.stop_and_signal(code);
        note(3, code, 0, r);
        return r;
    }
    void halt(uint32_t pc, uint32_t word) override {
        begin();
        t.halt(pc, word);
        note(4, pc, word, true);
    }
};

std::atomic<uint32_t> g_cap_gen{0};
std::mutex g_cap_dir_lock;
std::string g_cap_dir;

void write_capture(SpuThread& t, const Context& start, const std::vector<uint8_t>& ls0, CaptureHost& cap, uint32_t insns, const std::string& dir) {
    { std::error_code mkdir_ec; std::filesystem::create_directory(dir, mkdir_ec); }
    std::string path = dir + "/cap_" + std::to_string(t.slot) + ".bin";
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    uint32_t hdr[4] = {0x43555053u, 1u, t.slot, insns};
    std::fwrite(hdr, 4, 4, f);
    uint32_t st[3] = {start.pc, start.srr0, uint32_t(start.interrupts_enabled)};
    std::fwrite(st, 4, 3, f);
    std::fwrite(start.gpr, 16, 128, f);
    std::fwrite(ls0.data(), 1, LS_SIZE, f);
    std::fwrite(&cap.events, 4, 1, f);
    std::fwrite(cap.out.data(), 1, cap.out.size(), f);
    uint32_t fin[3] = {t.ctx.pc, t.ctx.srr0, uint32_t(t.ctx.interrupts_enabled)};
    std::fwrite(fin, 4, 3, f);
    std::fwrite(t.ctx.gpr, 16, 128, f);
    std::fwrite(t.ls, 1, LS_SIZE, f);
    std::fclose(f);
    LOG_INFO("spucap", "thread %u captured %u insns, %u channel events, %zu bytes to %s", t.slot, insns, cap.events, cap.out.size(), dir.c_str());
}

}

void SpuThread::run() {
    host::set_thread_name("SPU " + std::to_string(slot) + " " + name);
    if (std::getenv("GOWA_SPU_LOW_PRIO")) host::set_priority(-1);
    if (const char* aff = std::getenv("GOWA_SPU_AFFINITY")) {
        int stride = std::atoi(aff);
        if (stride > 0) host::set_affinity({static_cast<int>((slot * stride) % 12)});
    }
    placement::apply("spu" + std::to_string(slot));
    /* WebAssembly has no FCSR: rounding is fixed and there are no FP exception
     * flags, so the flush-to-zero setup has no counterpart (runtime/cycles.h). */
#if !defined(__wasm__) && !defined(__EMSCRIPTEN__)
    _mm_setcsr((_mm_getcsr() & ~0x6000u) | 0x6000u | 0x8040u);
#endif
    LOG_INFO("spu", "thread 0x%x '%s' start pc 0x%05x args 0x%llx 0x%llx", id, name.c_str(), ctx.pc,
             static_cast<unsigned long long>(args[0]), static_cast<unsigned long long>(args[1]));
    if (!native) {
        native = host::current_native();
    }
    hle::install_builtin();
    register_thread(this);
    if (const char* e = std::getenv("GOWA_PROFILE_SPU")) {
        if (std::string(e) == "all" || static_cast<uint32_t>(std::atoi(e)) == slot) {
            void* h = host::current_native();
            static std::string labels[8];
            std::string& label = labels[slot & 7];
            label = "spu " + std::to_string(slot);
            crash::profile_thread(h, label.c_str());
        }
    }
    exec();
    LOG_INFO("spu", "thread 0x%x '%s' stopped at 0x%05x code 0x%x", id, name.c_str(), ctx.pc, g_last_stop_code);
    {
        std::lock_guard lk(m);
        running = false;
        in_mbox.clear();
    }
    if (group && !aux) group->thread_stopped(*this);
}

void SpuThread::exec() {
    uint32_t n = 0;
    static const std::vector<uint32_t> bps = [] {
        std::vector<uint32_t> v;
        if (const char* e = std::getenv("GOWA_SPU_BP")) {
            std::string s = e;
            size_t pos = 0;
            while (pos < s.size()) {
                size_t end = s.find(',', pos);
                if (end == std::string::npos) end = s.size();
                v.push_back(static_cast<uint32_t>(std::strtoul(s.substr(pos, end - pos).c_str(), nullptr, 16)));
                pos = end + 1;
            }
        }
        return v;
    }();
    const bool aot_on = aot::active();
    /* Shadow mode: before trusting a compiled block, run the interpreter on a
     * copy of the whole SPU state and compare EVERYTHING -- the 128 registers,
     * the whole 256 KB local store, and the channel/MFC traffic the block
     * emitted. GOWA_SPU_SHADOW=1 is the alias the campaign asks for;
     * GOWA_SPU_AOT_VERIFY is the older name and still works. */
    const bool verify = std::getenv("GOWA_SPU_AOT_VERIFY") != nullptr || std::getenv("GOWA_SPU_SHADOW") != nullptr;
    static const bool shadow_strict = std::getenv("GOWA_SPU_SHADOW") != nullptr;

    bool halted_in_verify = false;
    const bool pure_only = std::getenv("GOWA_SPU_AOT_PURE_ONLY") != nullptr;
    std::vector<uint8_t> verify_ls(verify ? LS_SIZE : 0);
    std::unordered_map<const CompiledBlock*, int> verify_count;
    /* In shadow mode the cap exists only to keep the run finite: every block is
     * checked a bounded number of times rather than the sampled 30 the plain
     * verify mode used, because "zero divergence over a whole generation" means
     * nothing if most executions were never compared. */
    static const uint32_t verify_cap = shadow_strict ? 4000 : 30;
    auto verify_block = [&](const CompiledBlock* b) -> bool {
        int& cnt = verify_count[b];
        if (cnt >= static_cast<int>(verify_cap)) return false;
        cnt++;
        Context copy = ctx;
        std::memcpy(verify_ls.data(), ls, LS_SIZE);
        copy.ls = verify_ls.data();
        uint32_t start = ctx.pc;
        RecordHost recorder(*this);
        bool int_ok = true;
        for (uint32_t k = 0; k < b->words; k++) {
            int_ok = step(ctx, recorder);
            if (!int_ok) break;
            if (k + 1 < b->words && ctx.pc != ((start + 4 * (k + 1)) & PC_MASK)) break;
        }
        ReplayHost replay(copy, recorder.events);
        bool aot_ok = b->fn(copy, replay);
        if (replay.error.empty() && replay.pos != recorder.events.size()) replay.error = "aot consumed " + std::to_string(replay.pos) + " of " + std::to_string(recorder.events.size()) + " channel ops";
        bool bad = !replay.error.empty() || aot_ok != int_ok || copy.pc != ctx.pc || copy.srr0 != ctx.srr0 || copy.interrupts_enabled != ctx.interrupts_enabled ||
                   std::memcmp(copy.gpr, ctx.gpr, sizeof ctx.gpr) != 0 || std::memcmp(verify_ls.data(), ls, LS_SIZE) != 0;
        aot::note_shadow_check(bad);
        if (bad) {
            std::string diff;
            for (int r = 0; r < 128; r++) {
                if (std::memcmp(&copy.gpr[r], &ctx.gpr[r], 16) == 0) continue;
                char t[96];
                std::snprintf(t, sizeof t, " r%d aot=%08x%08x%08x%08x int=%08x%08x%08x%08x", r, copy.gpr[r].u32[3], copy.gpr[r].u32[2], copy.gpr[r].u32[1], copy.gpr[r].u32[0], ctx.gpr[r].u32[3], ctx.gpr[r].u32[2],
                              ctx.gpr[r].u32[1], ctx.gpr[r].u32[0]);
                diff += t;
            }
            LOG_ERROR("spuaot", "MISMATCH block lsa 0x%05x words %u pure %d: ok %d/%d pc aot 0x%05x int 0x%05x ie %d/%d ls %s %s%s", start, b->words, b->pure ? 1 : 0, aot_ok, int_ok, copy.pc, ctx.pc,
                      copy.interrupts_enabled, ctx.interrupts_enabled, std::memcmp(verify_ls.data(), ls, LS_SIZE) ? "differs" : "same", replay.error.c_str(), diff.c_str());
        }
        if (!int_ok) halted_in_verify = true;
        if (bad && shadow_strict) {
            /* The campaign's rule: the first divergence stops the run. Continuing
             * would mix good and bad blocks and make the evidence unusable. */
            uint64_t h = 1469598103934665603ull ^ start;
            for (uint32_t k = 0; k < b->words; k++) {
                uint32_t w = 0;
                std::memcpy(&w, ls + ((start + k * 4) & PC_MASK), 4);
                h = (h ^ __builtin_bswap32(w)) * 1099511628211ull;
            }
            LOG_ERROR("spushadow", "SHADOW DIVERGENCE at instruction 0x%05x (block lsa %05x words %u hash %016llx) -- stopping",
                      start, start, b->words, static_cast<unsigned long long>(h));
            std::fprintf(stderr, "GOWA_SPU_SHADOW: divergence in block lsa %05x hash %016llx\n", start,
                         static_cast<unsigned long long>(h));
            std::fflush(stderr);
            std::_Exit(71);
        }
        return true;
    };
    using Slot = ExecSlot;
    using HleSlot = ExecHleSlot;
    if (aot_on && exec_blocks.size() != LS_SIZE / 4) exec_blocks.assign(LS_SIZE / 4, Slot{});
    std::vector<Slot>& block_cache = exec_blocks;
    static const bool hle_cache_on = [] {
        const char* e = std::getenv("GOWA_SPU_HLE_CACHE");
        return !e || e[0] != '0';
    }();
    if (hle_cache_on && exec_hle.size() != LS_SIZE / 4) exec_hle.assign(LS_SIZE / 4, HleSlot{});
    std::vector<HleSlot>& hle_cache = exec_hle;
    auto hle_find = [&](uint32_t pc) -> const hle::Function* {
        if (!hle_cache_on) return hle::lookup(ls, pc);
        HleSlot& hs = hle_cache[pc >> 2];
        uint32_t w = hle::max_sig_words(pc);
        if (hs.valid && ls_fresh(pc, w, hs.valid)) return hs.f;
        uint32_t e = ls_epoch.load(std::memory_order_acquire);
        const hle::Function* f = hle::lookup(ls, pc);
        hs.f = f;
        hs.valid = w < 255 ? e : 0;
        return f;
    };
    static const bool no_fresh = std::getenv("GOWA_SPU_NO_FRESH") != nullptr;
    const bool use_regions = !verify && !std::getenv("GOWA_SPU_NO_REGIONS");
    uint32_t irq_countdown = 256;
    uint64_t cyc_mark = 0;
    Host* host = exec_host ? exec_host : this;
    static const double cap_at = std::getenv("GOWA_SPU_CAPTURE_AT") ? std::atof(std::getenv("GOWA_SPU_CAPTURE_AT")) : 0.0;
    static const uint32_t cap_insns = std::getenv("GOWA_SPU_CAPTURE_INSNS") ? static_cast<uint32_t>(std::strtoul(std::getenv("GOWA_SPU_CAPTURE_INSNS"), nullptr, 0)) : 20000000u;
    std::unique_ptr<CaptureHost> cap;
    Context cap_start;
    std::vector<uint8_t> cap_ls;
    uint32_t cap_n = 0;
    bool cap_done = false;
    uint32_t cap_gen_seen = g_cap_gen.load();
    std::string cap_dir;
    uint64_t loc_aot = 0, loc_calls = 0, loc_region = 0;
    static const uint64_t slow_cycles = std::getenv("GOWA_SPU_SLOW") ? std::strtoull(std::getenv("GOWA_SPU_SLOW"), nullptr, 0) : 0;
    std::unordered_map<const void*, BlockCyc> local_cyc;
    uint32_t local_cyc_n = 0;
    uint32_t cyc_insn_mark = 0;
    const bool rec = aot::recording();
    bool block_start = true;
    uint32_t block_len = 0;
    static const int job_log = std::getenv("GOWA_SPU_JOBS") ? std::atoi(std::getenv("GOWA_SPU_JOBS")) : 0;
    const bool cp_on = critpath::g_on && !job_mode;
    if (cp_on) critpath::spu_init_sig();
    const uint32_t* cp_src = line_src.get();
    const bool edge_stats = edge::ovl::stats_on();
    bool interp_edge = false;
    uint64_t interp_edge_n = 0;
    for (;;) {
        if (interp_edge_n >= 4096) {
            edge::ovl::count(edge::ovl::kInterpInsns, interp_edge_n);
            interp_edge_n = 0;
        }
        if (block_start) {
            block_start = false;
            block_len = 0;
            if (aux && ctx.pc == 0xa00 && !natsched::pm_entry_allowed(*this)) {
                uint32_t exit_pc;
                std::memcpy(&exit_pc, ls + 0x1e0, 4);
                ctx.pc = __builtin_bswap32(exit_pc) & PC_MASK;
            }
            if (cp_on) critpath::spu_block(cp, slot, ls, cp_src, ctx.pc);
            if (job_mode && ctx.pc < 0x4000) {
                if (ctx.pc == job_stop) {
                    exec_insns += n;
                    n = 0;
                    if (!job_next(*this)) break;
                    host = exec_host ? exec_host : this;
                    block_start = true;
                    continue;
                }
                if (job_trap && job_trap(*this)) {
                    block_start = true;
                    continue;
                }
            }
            if (job_log) {
                uint32_t src = line_src[ctx.pc >> 7];
                if (src != cur_src) {
                    uint32_t prev = cur_src;
                    uint64_t delta = uint32_t(n - uint32_t(src_insn_mark));
                    src_insn_mark = n;
                    cur_src = src;
                    uint32_t wid;
                    std::memcpy(&wid, ls + 0x1dc, 4);
                    note_job(id, __builtin_bswap32(wid), src, ctx.pc, job_log, prev, delta);
                }
            }
            if (!cap && (hle::any_at(ctx.pc) || hle::dyn_at(ctx.pc))) {
                const hle::Function* f = hle::any_at(ctx.pc) ? hle_find(ctx.pc) : nullptr;
                if (!f && hle::dyn_at(ctx.pc)) f = hle::lookup_dyn(ls, ctx.pc);
                if (f && !f->host_handler) {
                    if (f->handler(ctx)) {
                        ctx.pc = ctx.gpr[0].u32[3] & PC_MASK;
                        block_start = true;
                        continue;
                    }
                    if (cp_on) cp.declined++;
                    f = hle::lookup_next(ls, ctx.pc, f);
                    if (f && !f->host_handler) f = nullptr;
                }
                if (f) {
                    {
                        ctx.executed = 0;
                        uint32_t pc_before = ctx.pc;
                        if (f->host_handler(ctx, *host)) {
                            uint32_t ran = ctx.executed;
                            n += ran;
                            if (ctx.halted) break;
                            if (uint32_t crossed = (n >> 10) - ((n - ran) >> 10)) {
                                insns.fetch_add(uint64_t(crossed) << 10, std::memory_order_relaxed);
                                if (stop_flag.load(std::memory_order_relaxed)) break;
                            }
                            if (ctx.irq_check || ctx.interrupts_enabled) {
                                ctx.irq_check = false;
                                uint32_t before_irq = ctx.pc;
                                check_interrupt();
                                if (cap && ctx.pc != before_irq) cap->note_irq(n - cap_n);
                            }
                            block_start = true;
                            continue;
                        }
                        ctx.pc = pc_before;
                        if (cp_on) cp.declined++;
                    }
                }
            }
            if (aot_on) {
                Slot& slot = block_cache[ctx.pc >> 2];
                const CompiledBlock* b = slot.b;
                if (!b || no_fresh || !ls_fresh(ctx.pc, slot.words, slot.valid)) {
                    uint32_t e = ls_epoch.load(std::memory_order_acquire);
                    if (!b || std::memcmp(ls + ctx.pc, b->code, b->words * 4) != 0) {
                        b = aot::find(ls, ctx.pc);
                        slot.b = b;
                        slot.fn = b ? b->fn : nullptr;
                        slot.region = b && use_regions ? b->region : nullptr;
                        slot.words = b ? b->words : 0;
                    }
                    slot.valid = b ? e : 0;
                }
                if (b && verify && verify_block(b)) {
                    n += b->words;
                    block_start = true;
                    if (halted_in_verify) break;
                    continue;
                }
                if (b && pure_only && !b->pure) b = nullptr;
                if (b) {
                    bool ok;
                    uint32_t ran = slot.words;
                    uint64_t t0 = job_log >= 3 ? __rdtsc() : 0;
                    if (slot.region) {
                        ctx.executed = 0;
                        ok = slot.region(ctx, *host);
                        if (ctx.executed) {
                            ran = ctx.executed;
                            if (job_log) loc_region += ran;
                        }
                        else ok = slot.fn(ctx, *host);
                    } else {
                        ok = slot.fn(ctx, *host);
                    }
                    n += ran;
                    if (cp_on) cp.emu += ran;
                    if (job_log) {
                        loc_aot += ran;
                        loc_calls++;
                        if (job_log >= 3) {
                            uint64_t dt = __rdtsc() - t0;
                            g_gen_cycles.fetch_add(dt, std::memory_order_relaxed);
                            local_cyc[b].cycles += dt;
                            local_cyc[b].insns += ran;
                            local_cyc[b].calls++;
                            if (++local_cyc_n >= 20000) {
                                std::lock_guard lk(g_job_lock);
                                for (auto& [k, v] : local_cyc) {
                                    BlockCyc& g = g_block_cyc[k];
                                    g.cycles += v.cycles;
                                    g.insns += v.insns;
                                    g.calls += v.calls;
                                }
                                local_cyc.clear();
                                local_cyc_n = 0;
                            }
                        }
                    }
                    if (!ok) break;
                    block_start = true;
                    uint32_t pc_before_irq = ctx.pc;
                    if (ctx.irq_check) {
                        ctx.irq_check = false;
                        check_interrupt();
                    } else if (ctx.interrupts_enabled) {
                        if (irq_countdown <= ran) {
                            irq_countdown = 256;
                            check_interrupt();
                        } else {
                            irq_countdown -= ran;
                        }
                    }
                    if (cap && ctx.pc != pc_before_irq) cap->note_irq(n - cap_n);
                    if ((n & ~1023u) != ((n - ran) & ~1023u)) {
                        insns.fetch_add(1024, std::memory_order_relaxed);
                        if (slow_cycles) {
                            uint64_t until = __rdtsc() + slow_cycles;
                            while (__rdtsc() < until) _mm_pause();
                        }
                        if (job_log && (n & ~0xFFFFu) != ((n - ran) & ~0xFFFFu)) {
                            uint64_t cyc = 0;
                            cyc = host::thread_cycles();
                            if (cyc_mark) {
                                g_cyc_cycles.fetch_add(cyc - cyc_mark, std::memory_order_relaxed);
                                g_cyc_insns.fetch_add(uint32_t(n - cyc_insn_mark), std::memory_order_relaxed);
                            }
                            g_aot_insns.fetch_add(loc_aot, std::memory_order_relaxed);
                            g_block_calls.fetch_add(loc_calls, std::memory_order_relaxed);
                            g_region_insns.fetch_add(loc_region, std::memory_order_relaxed);
                            loc_aot = loc_calls = loc_region = 0;
                            cyc_mark = cyc;
                            cyc_insn_mark = n;
                        }
                        pc_samples[pc_sample_pos.fetch_add(1, std::memory_order_relaxed) & 255] = ctx.pc;
                        if (stop_flag.load(std::memory_order_relaxed)) break;
                        bool cap_start_now = false;
                        if (!cap && !job_mode) {
                            uint32_t g = g_cap_gen.load(std::memory_order_relaxed);
                            if (g != cap_gen_seen) {
                                cap_gen_seen = g;
                                std::lock_guard lk(g_cap_dir_lock);
                                cap_dir = g_cap_dir;
                                cap_start_now = true;
                            } else if (cap_at > 0.0 && !cap_done && logging::uptime() >= cap_at) {
                                cap_dir = "spucap";
                                cap_done = true;
                                cap_start_now = true;
                            }
                        }
                        if (cap_start_now || cap) {
                            if (!cap) {
                                cap = std::make_unique<CaptureHost>(*this);
                                cap_lines.clear();
                                cap_on.store(true);
                                cap_start = ctx;
                                cap_ls.assign(ls, ls + LS_SIZE);
                                cap_n = n;
                                host = cap.get();
                            } else if (cap && n - cap_n >= cap_insns) {
                                cap_on.store(false);
                                write_capture(*this, cap_start, cap_ls, *cap, n - cap_n, cap_dir);
                                cap.reset();
                                host = this;
                            }
                        }
                    }
                    continue;
                }
            }
            if (rec) aot::record(ls, ctx.pc);
            /* Loud safety net: announce every distinct block that reaches the
             * interpreter, once per hash, so a block that was never compiled
             * cannot slip past unremarked. GOWA_SPU_STRICT=1 turns that into a
             * hard failure, which is how "100% compiled" is proved rather than
             * asserted. */
            aot::note_interpreted(ls, ctx.pc);
            interp_edge = edge_stats && edge::image_loaded(ls);
            if (interp_edge) edge::ovl::note_interp(ctx.pc);
            if (job_log) {
                std::lock_guard lk(g_job_lock);
                g_interp_pcs[ctx.pc]++;
            }
        }
        uint32_t word;
        std::memcpy(&word, ls + ctx.pc, 4);
        word = __builtin_bswap32(word);
        if (job_log) g_interp_insns.fetch_add(1, std::memory_order_relaxed);
        if (cp_on) cp.emu++;
        if (interp_edge) ++interp_edge_n;
        if (!step(ctx, *host)) break;
        if (aot::is_terminator(word) || ++block_len >= aot::MAX_BLOCK_WORDS) block_start = true;
        if (!bps.empty()) {
            for (uint32_t bp : bps) {
                if (ctx.pc == bp) {
                    uint32_t wid;
                    std::memcpy(&wid, ls + 0x1dc, 4);
                    LOG_INFO("spubp", "thread 0x%x pc 0x%05x wid %u r3 %08x r4 %08x r5 %08x lr(r0) %05x", id, ctx.pc, __builtin_bswap32(wid), ctx.gpr[3].u32[3], ctx.gpr[4].u32[3],
                             ctx.gpr[5].u32[3], ctx.gpr[0].u32[3]);
                    break;
                }
            }
        }
        if (ctx.irq_check) {
            ctx.irq_check = false;
            check_interrupt();
        } else if (ctx.interrupts_enabled && (n & 63) == 0) {
            check_interrupt();
        }
        if ((++n & 1023) == 0) {
            insns.fetch_add(1024, std::memory_order_relaxed);
            pc_samples[pc_sample_pos.fetch_add(1, std::memory_order_relaxed) & 255] = ctx.pc;
            if (stop_flag.load(std::memory_order_relaxed)) break;
        }
    }
    if (rec) aot::flush();
    exec_insns += n;
}

namespace {
std::mutex g_reg_lock;
std::vector<SpuThread*> g_reg;
}

void occupancy_sampler(double period_s, int periods, std::string out_path) {
    FILE* out = out_path.empty() ? nullptr : std::fopen(out_path.c_str(), "w");
    auto emit = [&](const char* tag, const std::string& text) {
        LOG_INFO("spuocc", "%s:%s", tag, text.c_str());
        if (out) std::fprintf(out, "%s:%s\n", tag, text.c_str());
    };
    std::map<std::pair<uint32_t, uint32_t>, uint64_t> by_job;
    std::map<uint32_t, uint64_t> kpcs;
    uint64_t conc[8] = {};
    uint64_t samples = 0;
    auto last = std::chrono::steady_clock::now();
    std::map<SpuThread*, std::pair<uint64_t, uint64_t>> prev_cpu;
    uint64_t prev_tsc = __rdtsc();
    {
        std::lock_guard lk(g_reg_lock);
        for (SpuThread* t : g_reg) {
            uint64_t cyc = 0;
            if (t->native) cyc = host::thread_cycles(t->native);
            prev_cpu[t] = {cyc, t->insns.load()};
        }
    }
    for (;;) {
        std::this_thread::sleep_for(std::chrono::microseconds(500));
        int busy = 0;
        {
            std::lock_guard lk(g_reg_lock);
            for (SpuThread* t : g_reg) {
                if (!t->running) continue;
                uint32_t pc = std::atomic_ref<uint32_t>(t->ctx.pc).load(std::memory_order_relaxed);
                uint32_t wid;
                std::memcpy(&wid, t->ls + 0x1dc, 4);
                wid = __builtin_bswap32(wid);
                uint32_t src = t->line_src[(pc & 0x3FFFF) >> 7];
                bool job = pc >= 0x4000;
                if (job) busy++;
                uint32_t w = t->waiting.load(std::memory_order_relaxed);
                if (w) by_job[{0xFFFFFFF0u + w, 0}]++;
                else by_job[{job ? wid : 0xFFFFFFFFu, job ? src : 0}]++;
                if (!w && !job) kpcs[pc & ~0xFu]++;
            }
        }
        conc[(std::min)(busy, 7)]++;
        samples++;
        auto now = std::chrono::steady_clock::now();
        if (now - last < std::chrono::duration<double>(period_s)) continue;
        double secs = std::chrono::duration<double>(now - last).count();
        last = now;
        std::vector<std::pair<std::pair<uint32_t, uint32_t>, uint64_t>> v(by_job.begin(), by_job.end());
        std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second > b.second; });
        std::string line;
        for (size_t i = 0; i < v.size() && i < 40; i++) {
            char b[64];
            if (v[i].first.first == 0xFFFFFFFFu) std::snprintf(b, sizeof b, " [kernel %.2f]", double(v[i].second) / samples);
            else if (v[i].first.first > 0xFFFFFFF0u) std::snprintf(b, sizeof b, " [hostwait%u %.2f]", v[i].first.first - 0xFFFFFFF0u, double(v[i].second) / samples);
            else std::snprintf(b, sizeof b, " [wid %u %08x %.2f]", v[i].first.first, v[i].first.second, double(v[i].second) / samples);
            line += b;
        }
        emit("avg SPUs per job", line);
        {
            std::vector<std::pair<uint32_t, uint64_t>> kv(kpcs.begin(), kpcs.end());
            std::sort(kv.begin(), kv.end(), [](auto& a, auto& b) { return a.second > b.second; });
            std::string k;
            for (size_t i = 0; i < kv.size() && i < 16; i++) {
                char b[48];
                std::snprintf(b, sizeof b, " %05x:%.3f", kv[i].first, double(kv[i].second) / samples);
                k += b;
            }
            emit("kernel spin pcs", k);
            emit("lr waits", rsv::wait_stats_take());
            kpcs.clear();
        }
        std::string c;
        for (int i = 0; i < 8; i++) {
            char b[32];
            std::snprintf(b, sizeof b, " %d:%.0f%%", i, 100.0 * conc[i] / samples);
            c += b;
        }
        emit("SPUs running job code", c);
        {
            uint64_t tsc = __rdtsc();
            std::string u;
            std::lock_guard lk(g_reg_lock);
            for (SpuThread* t : g_reg) {
                uint64_t cyc = 0;
                if (t->native) cyc = host::thread_cycles(t->native);
                uint64_t ins = t->insns.load();
                auto& pv = prev_cpu[t];
                char b[96];
                if (pv.first && cyc >= pv.first && ins >= pv.second) std::snprintf(b, sizeof b, " [%u cpu %.0f%% %.0fM insn/s]", t->slot, 100.0 * double(cyc - pv.first) / double(tsc - prev_tsc), double(ins - pv.second) / secs / 1e6);
                else b[0] = 0;
                u += b;
                pv = {cyc, ins};
            }
            prev_tsc = tsc;
            if (!u.empty()) emit("thread cpu", u);
        }
        by_job.clear();
        std::memset(conc, 0, sizeof conc);
        samples = 0;
        if (periods > 0 && --periods == 0) break;
    }
    if (out) std::fclose(out);
}

void request_capture(const std::string& dir) {
    {
        std::lock_guard lk(g_cap_dir_lock);
        g_cap_dir = dir;
    }
    g_cap_gen.fetch_add(1);
}

void lowfps_tick(uint64_t flips) {
    struct Cfg {
        double fps = 0, secs = 6, cooldown = 90, occ_secs = 5;
        int max = 4;
        std::string dir = "spucap_lowfps";
    };
    static const Cfg cfg = [] {
        Cfg c;
        if (const char* e = std::getenv("GOWA_SPU_CAPTURE_LOWFPS")) std::sscanf(e, "%lf:%lf:%lf:%d", &c.fps, &c.secs, &c.cooldown, &c.max);
        if (const char* d = std::getenv("GOWA_SPU_CAPTURE_DIR")) c.dir = d;
        return c;
    }();
    if (cfg.fps <= 0) return;
    static double last_t = -1, low_since = -1, last_trigger = -1e9;
    static uint64_t last_flips = 0;
    static int taken = 0;
    double now = logging::uptime();
    if (last_t < 0) {
        last_t = now;
        last_flips = flips;
        return;
    }
    double dt = now - last_t;
    if (dt < 0.9) return;
    double fps = double(flips - last_flips) / dt;
    last_t = now;
    last_flips = flips;
    if (fps < 2.0 || fps >= cfg.fps) {
        low_since = -1;
        return;
    }
    if (low_since < 0) low_since = now - dt;
    if (now - low_since < cfg.secs || now - last_trigger < cfg.cooldown || taken >= cfg.max) return;
    last_trigger = now;
    low_since = -1;
    taken++;
    { std::error_code mkdir_ec; std::filesystem::create_directory(cfg.dir, mkdir_ec); }
    char name[96];
    std::snprintf(name, sizeof name, "/low%d_t%.0f_fps%.1f", taken, now, fps);
    std::string dir = cfg.dir + name;
    { std::error_code mkdir_ec; std::filesystem::create_directory(dir, mkdir_ec); }
    LOG_INFO("spucap", "low fps %.1f for %.0f s: capturing SPU state and occupancy to %s", fps, cfg.secs, dir.c_str());
    request_capture(dir);
    std::thread(occupancy_sampler, cfg.occ_secs, 1, dir + "/occ.txt").detach();
}

void register_thread(SpuThread* t) {
    std::lock_guard lk(g_reg_lock);
    if (std::find(g_reg.begin(), g_reg.end(), t) == g_reg.end()) g_reg.push_back(t);
    static std::once_flag once;
    if (std::getenv("GOWA_SPU_OCC")) std::call_once(once, [] { std::thread(occupancy_sampler, 10.0, 0, std::string()).detach(); });
}

std::string brief() {
    std::string out;
    std::lock_guard lk(g_reg_lock);
    for (SpuThread* t : g_reg) {
        char b[96];
        uint32_t wid;
        std::memcpy(&wid, t->ls + 0x1dc, 4);
        std::snprintf(b, sizeof b, " [%x pc %05x wid %u ra %08x]", t->id >> 24, t->ctx.pc, __builtin_bswap32(wid), t->raddr);
        out += b;
    }
    return out;
}

void stack_dump() {
    std::lock_guard lk(g_reg_lock);
    for (SpuThread* t : g_reg) {
        if (t->native) LOG_INFO("hitch", "spu %u '%s' pc 0x%05x:%s", t->slot, t->name.c_str(), t->ctx.pc, crash::sample_stack(t->native, 10).c_str());
    }
}

void status_dump() {
    if (const char* e = std::getenv("GOWA_DUMP")) {
        std::string list = e;
        size_t pos = 0;
        while (pos < list.size()) {
            size_t end = list.find(',', pos);
            if (end == std::string::npos) end = list.size();
            uint32_t a = static_cast<uint32_t>(std::strtoul(list.substr(pos, end - pos).c_str(), nullptr, 16));
            for (uint32_t off = 0; off < 0x100; off += 32) {
                std::string hex;
                char b[12];
                for (uint32_t i = 0; i < 32; i += 4) {
                    std::snprintf(b, sizeof b, "%08x ", vm::read32(a + off + i));
                    hex += b;
                }
                LOG_INFO("status", "mem %08x: %s", a + off, hex.c_str());
            }
            pos = end + 1;
        }
    }
    std::lock_guard lk(g_reg_lock);
    for (SpuThread* t : g_reg) {
        LOG_INFO("status", "spu 0x%x '%s' pc 0x%05x ie %d srr0 0x%05x insns %llu mask 0x%x events 0x%x raddr 0x%08x running %d", t->id, t->name.c_str(), t->ctx.pc, t->ctx.interrupts_enabled ? 1 : 0, t->ctx.srr0,
                 static_cast<unsigned long long>(t->insns.load()), t->event_mask, t->events, t->raddr, t->running ? 1 : 0);
        t->dump_channel_table("status");
        std::map<uint32_t, int> hist;
        for (uint32_t pc : t->pc_samples) hist[pc & ~0x3Fu]++;
        std::vector<std::pair<int, uint32_t>> top;
        for (auto& [pc, n] : hist) top.push_back({n, pc});
        std::sort(top.rbegin(), top.rend());
        std::string line;
        for (size_t i = 0; i < top.size() && i < 6; i++) line += " " + std::to_string(top[i].first) + "@" + std::to_string(top[i].second);
        LOG_INFO("status", "   hot pcs (count@addr dec):%s", line.c_str());
        char fn[64];
        std::snprintf(fn, sizeof fn, "spu_%08x.ls", t->id);
        if (FILE* f = std::fopen(fn, "wb")) {
            std::fwrite(t->ls, 1, LS_SIZE, f);
            std::fclose(f);
        }
    }
}

SpuThread* Group::by_slot(uint32_t slot) {
    for (auto& t : threads) {
        if (t && t->slot == slot) return t.get();
    }
    return nullptr;
}

void Group::thread_stopped(SpuThread& t) {
    std::lock_guard lk(m);
    if (running) running--;
    if (!running) {
        state = 1;
        if (!join_state) {
            join_state = 2;
            exit_status = 0;
        }
        cv.notify_all();
        LOG_INFO("spu", "group 0x%x '%s' stopped (cause %u status %u)", id, name.c_str(), join_state, exit_status);
    }
}

void Group::stop_all() {
    for (auto& t : aux) {
        t->stop_flag = true;
        t->cv.notify_all();
        rsv::park_kick(t->park_slot);
    }
    for (auto& t : threads) {
        if (!t) continue;
        t->stop_flag = true;
        t->cv.notify_all();
        rsv::park_kick(t->park_slot);
    }
}

}
