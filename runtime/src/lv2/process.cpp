#include "runtime/guest_range.h"
#include "runtime/hostsleep.h"
#include "runtime/pgwrite.h"
#include "object.h"
#include "runtime/loader.h"
#include "runtime/vfs.h"
#include "runtime/log.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace lv2 {

LV2_SYSCALL(1, sys_process_getpid) {
    return 1;
}

LV2_SYSCALL(14, sys_process_is_spu_lock_line_reservation_address) {
    return CELL_OK;
}

LV2_SYSCALL(22, _sys_process_exit) {
    LOG_INFO("process", "_sys_process_exit(0x%x)", u32arg(ctx, 0));
    throw ProcessExit{s32arg(ctx, 0)};
}

LV2_SYSCALL(25, sys_process_get_sdk_version) {
    uint32_t out = u32arg(ctx, 1);
    if (!out) return CELL_EFAULT;
    vm::write32(out, loader::g_process.sdk_version);
    return CELL_OK;
}

LV2_SYSCALL(30, _sys_process_get_paramsfo) {
    uint32_t buf = u32arg(ctx, 0);
    /* The SFO this answers from is the same one cellGameBootCheck reads: for a
     * PSN title there is no disc, so the disc SFO is empty and the patch SFO is
     * the game's own. Measured on R&C 2: this returned CELL_ENOENT four times at
     * boot while cellGameBootCheck answered CATEGORY 'HG', dir 'NPUA80644' from
     * the patch SFO in the same run. libsysmodule probes it, gets nothing, and
     * the title carries on with an identity it was never given. */
    std::string id = vfs::disc_sfo().str("TITLE_ID");
    if (id.empty()) id = vfs::patch_sfo().str("TITLE_ID");
    if (id.empty()) return CELL_ENOENT;
    pgw::fill(buf, 0, 0x40);
    pgw::write(buf + 1, id.data(), id.size() < 9 ? id.size() : 9);
    return CELL_OK;
}

LV2_SYSCALL(988, sys_dbg_register_ppu_exception_handler) {
    return CELL_OK;
}

LV2_SYSCALL(402, sys_tty_read) {
    return CELL_EIO;
}

LV2_SYSCALL(403, sys_tty_write) {
    uint32_t ch = u32arg(ctx, 0);
    uint32_t buf = u32arg(ctx, 1);
    uint32_t len = u32arg(ctx, 2);
    uint32_t pw = u32arg(ctx, 3);
    std::string s(reinterpret_cast<const char*>(vm::ptr(buf)), len);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    LOG_INFO("tty", "[%u] %s", ch, s.c_str());
    if (pw) vm::write32(pw, len);
    return CELL_OK;
}

LV2_SYSCALL(147, sys_time_get_timebase_frequency) {
    return 80000000;
}

LV2_SYSCALL(146, sys_time_set_current_time) {
    return CELL_ENOSYS;
}

LV2_SYSCALL(149, sys_time_get_system_time) {
    /* This returned a hardcoded 0, which is a fake success: it asserts that the
     * system time is exactly the epoch, a value the console can never report.
     * The runtime already has the correct clock -- lv2::system_time_us(), the
     * same one the start gate's 5000 us budget and cellAudio's timestamps use --
     * so the syscall now returns that instead of inventing a constant.
     *
     * Latent for this title: it never calls the syscall (0 in 85 s), so the
     * frame rate is unchanged. Fixed because a wrong constant is worse than an
     * unimplemented one -- a caller that trusts it gets a time that never moves.
     *
     * ASSUMPTION: the console returns microseconds here, which is the unit the
     * start-gate note attributes to get_system_time (refs/rpcs3 timers.hpp:11). */
    return static_cast<int64_t>(system_time_us());
}

LV2_SYSCALL(145, sys_time_get_current_time) {
#ifdef _WIN32
    FILETIME ft;
    GetSystemTimePreciseAsFileTime(&ft);
    uint64_t t = (uint64_t(ft.dwHighDateTime) << 32 | ft.dwLowDateTime) - 116444736000000000ull;
#else
    timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    uint64_t t = uint64_t(ts.tv_sec) * 10000000ull + uint64_t(ts.tv_nsec) / 100;
#endif
    if (uint32_t s = u32arg(ctx, 0)) vm::write64(s, t / 10000000ull);
    if (uint32_t n = u32arg(ctx, 1)) vm::write64(n, (t % 10000000ull) * 100);
    return CELL_OK;
}

LV2_SYSCALL(144, sys_time_get_timezone) {
#ifdef _WIN32
    TIME_ZONE_INFORMATION tz;
    DWORD r = GetTimeZoneInformation(&tz);
    int32_t bias = -tz.Bias, dst = r == TIME_ZONE_ID_DAYLIGHT ? -tz.DaylightBias : 0;
#else
    std::time_t now = std::time(nullptr);
    std::tm lt{};
    localtime_r(&now, &lt);
    int32_t dst = lt.tm_isdst > 0 ? 60 : 0;
    int32_t bias = static_cast<int32_t>(lt.tm_gmtoff / 60) - dst;
#endif
    if (uint32_t p = u32arg(ctx, 0)) vm::write32(p, static_cast<uint32_t>(bias));
    if (uint32_t p = u32arg(ctx, 1)) vm::write32(p, static_cast<uint32_t>(dst));
    return CELL_OK;
}

namespace {

/* An exact short sleep has to be PROVEN, not assumed. The console honours the
 * request; the host timer quantises it, which is why a 130 us poll used to be
 * handed ~1 ms back. `got - req` is recorded per call and summarised every
 * five seconds, with the call rate and the CPU the spin costs: one log line
 * answers "did it work" and "what did it cost" without a profiler.
 *
 * The sample table is bounded so a long run cannot grow it without limit; the
 * counters beside it stay exact. */
struct UsleepWindow {
    std::mutex mu;
    int64_t start_us = 0;
    std::vector<int32_t> over; /* got - req, us */
    std::vector<int32_t> req;
    uint64_t n = 0;
    uint64_t spin_us = 0;
    static constexpr size_t kMaxSamples = 16384;

    static int64_t median(std::vector<int32_t> v) {
        if (v.empty()) return 0;
        std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
        return v[v.size() / 2];
    }
    static int64_t percentile(std::vector<int32_t> v, double p) {
        if (v.empty()) return 0;
        size_t k = size_t(double(v.size() - 1) * p);
        std::nth_element(v.begin(), v.begin() + k, v.end());
        return v[k];
    }

    void add(uint32_t req_us, int64_t got_us, uint64_t spun_us) {
        const int64_t now = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        std::lock_guard<std::mutex> lock(mu);
        if (start_us == 0) start_us = now;
        n++;
        spin_us += spun_us;
        if (over.size() < kMaxSamples) {
            over.push_back(static_cast<int32_t>(got_us - int64_t(req_us)));
            req.push_back(static_cast<int32_t>(req_us));
        }
        const int64_t window_us = now - start_us;
        if (window_us < 5000000) return;
        const int64_t req_med = median(req);
        const int64_t over_med = median(over);
        const int64_t over_p99 = percentile(over, 0.99);
        LOG_INFO("usleep", "req_us=%lld got_us_med=%lld got_us_p99=%lld over_med_us=%lld over_p99_us=%lld n=%llu calls_s=%.1f spin_us=%llu spin_cpu_pct=%.2f",
                 (long long)req_med, (long long)(req_med + over_med), (long long)(req_med + over_p99),
                 (long long)over_med, (long long)over_p99, (unsigned long long)n,
                 double(n) * 1e6 / double(window_us), (unsigned long long)spin_us,
                 100.0 * double(spin_us) / double(window_us));
        over.clear();
        req.clear();
        n = 0;
        spin_us = 0;
        start_us = now;
    }
};
UsleepWindow g_usleep_window;

}  // namespace

LV2_SYSCALL(141, sys_timer_usleep) {
    uint64_t us = u64arg(ctx, 0);
    /* caller probe: WHO sleeps and for how long. The guest stalls in this
     * syscall (14 720 calls in 17 s on the console) and the return address says
     * which loop it is -- cheaper and safer than reading guest memory blind. */
    {
        static std::atomic<uint64_t> nprobe{0};
        if ((nprobe.fetch_add(1) % 500) == 0) {
            LOG_INFO("lv2", "usleep caller lr 0x%08x us %llu", uint32_t(ctx.lr), (unsigned long long)us);
        }
    }
    static const long min_us = std::getenv("GOWA_USLEEP_MIN") ? std::atol(std::getenv("GOWA_USLEEP_MIN")) : 100;
    static std::atomic<uint64_t> hist[8];
    static const bool stats = std::getenv("GOWA_USLEEP_STATS") != nullptr;
    if (stats) {
        int b = us < 10 ? 0 : us < 30 ? 1 : us < 100 ? 2 : us < 300 ? 3 : us < 1000 ? 4 : us < 5000 ? 5 : 6;
        if (hist[b].fetch_add(1) % 100000 == 99999 || (hist[7].fetch_add(1) & 0x3FFFF) == 0)
            LOG_INFO("lv2", "usleep histogram <10:%llu <30:%llu <100:%llu <300:%llu <1000:%llu <5000:%llu more:%llu", (unsigned long long)hist[0].load(), (unsigned long long)hist[1].load(), (unsigned long long)hist[2].load(),
                     (unsigned long long)hist[3].load(), (unsigned long long)hist[4].load(), (unsigned long long)hist[5].load(), (unsigned long long)hist[6].load());
    }
#if defined(PS3BASE_USLEEP_CALLER) && PS3BASE_USLEEP_CALLER
    {
        /* Which guest sites actually sleep? 177k usleeps with the known poll
         * loop at 0x2dc20c ruled out -- the caller addresses say where they come
         * from, instead of guessing from the one loop I happened to read. */
        static std::atomic<uint32_t> seen[64]; static std::atomic<int> n{0};
        /* Two different questions, two registers:
         *   ctx.cia -- the SYSCALL site. For the common shape this is inside a
         *             shared helper (f_0001a6f4: yield then usleep), so it is the
         *             same address for every caller and says nothing about who
         *             is waiting.
         *   ctx.lr  -- the helper CALLER, i.e. which guest function asked to
         *             sleep. This is the register that answers "who is waiting".
         * Log both: reading only one of them answers half the question and looks
         * like a result. */
        const uint32_t site = static_cast<uint32_t>(ctx.cia);
        const uint32_t lr = static_cast<uint32_t>(ctx.lr);
        (void)site;
        int slot = -1;
        for (int i = 0; i < 64; i++) {
            uint32_t cur = seen[i].load(std::memory_order_relaxed);
            if (cur == lr) { slot = i; break; }
            if (cur == 0 && seen[i].compare_exchange_strong(cur, lr)) { n.fetch_add(1); slot = i; break; }
        }
        static std::atomic<uint64_t> cnt[64];
        static std::atomic<uint64_t> total{0};
        /* Dump EVERY known site, not just the one that happens to cross the threshold first.
         * The single-site log answered "who is waiting" for one caller and left ~560000 of the
         * 1310733 measured sleeps unattributed, which is why nine levers each moved nothing:
         * they each removed one wait while others kept the loop paced. docs/perf/0100. */
        if (std::getenv("GOWA_USLEEP_SITES") && (total.fetch_add(1, std::memory_order_relaxed) % 500000) == 499999) {
            uint64_t attributed = 0;
            int used = 0;
            for (int i = 0; i < 64; i++) {
                const uint64_t k = cnt[i].load(std::memory_order_relaxed);
                if (!k) continue;
                attributed += k;
                used++;
                LOG_INFO("usleepsite", "lr=0x%08x count %llu", seen[i].load(std::memory_order_relaxed), (unsigned long long)k);
            }
            /* The total is printed so the dump can be checked against the histogram. Twelve sites
             * once summed to 140000 against 1310733 measured, and nothing said so: a partial answer
             * that looks complete is the failure mode this session kept hitting. */
            LOG_INFO("usleepsite", "TOTAL attributed %llu across %d site(s); %d slot(s) free",
                     (unsigned long long)attributed, used, 64 - used);
        }
        if (slot >= 0) {
            const uint64_t c = cnt[slot].fetch_add(1) + 1;
            if ((c % 50000) == 0) {
                if (lr == 0x00057268u && ctx.thread_id == 0x1000007u) {
                    /* f_000570d4 is the RenderQueue spin. r30 is the value f_00056eec returned,
                     * which is what keeps the loop going; r31 is the base of the object it works
                     * on. Dumping them here is the measurement that replaces guessing at the flag. */
                    LOG_INFO("usleepstate", "r28=0x%llx r29=0x%llx r30=0x%llx r31=0x%llx r3=0x%llx",
                             (unsigned long long)ctx.gpr[28], (unsigned long long)ctx.gpr[29],
                             (unsigned long long)ctx.gpr[30], (unsigned long long)ctx.gpr[31],
                             (unsigned long long)ctx.gpr[3]);
                }
                /* A diagnostic trace, unguarded before: a run that did not ask for it still
                 * paid the format and the write, every 50 000 calls. Behind its own variable
                 * now, like every other probe in this file. */
                if (std::getenv("GOWA_USLEEP_LOG"))
                LOG_INFO("usleepcall", "th=0x%x site=0x%08x lr=0x%08x us=%llu count %llu", ctx.thread_id, site, lr,
                         (unsigned long long)us, (unsigned long long)c);
            }
        }
    }
#endif
    /* GOWA_USLEEP_CAP=<us>: an upper bound, for testing whether a guest poll loop
     * is what paces the title. The floor below cannot answer that: f_000570d4 asks
     * for 30 us and its own helper ADDS 100 before the syscall, so the request is
     * always 130 -- above the default floor of 100. Lowering the floor therefore
     * changed nothing and told us nothing. */
    /* GOWA_USLEEP_YIELD_UNDER=<us>: under this threshold, do not sleep -- yield. */
    /*
     * Measured: f_000570d4 asks for 130 us and loops, 5434 times per second. At 24 images per
     * second that is 226 sleeps per image, and a clock_nanosleep of 130 us returns in 150 to
     * 200 us real, so 29 ms of every 41.7 ms frame is the overhead of waking up.
     *
     * yield() is not a spin: it RETURNS the CPU to the scheduler, which is what the earlier
     * refuted experiment (cap below the floor) did not do -- that one kept the CPU and starved
     * the RSX thread.
     */
    static const long yield_under = std::getenv("GOWA_USLEEP_YIELD_UNDER") ? std::atol(std::getenv("GOWA_USLEEP_YIELD_UNDER")) : 0;
    if (yield_under > 0 && us < uint64_t(yield_under)) { host::sleep_us(0); return CELL_OK; }
    static const long cap_us = std::getenv("GOWA_USLEEP_CAP") ? std::atol(std::getenv("GOWA_USLEEP_CAP")) : 0;
    /* Floor first, then cap. The other order makes the cap useless: with the
     * default floor of 100, capping 130 to 1 and then raising it back to 100
     * leaves a 100 us sleep, so a "cap" test measures nothing. A cap is meant to
     * be the last word. */
    if (min_us && us < uint64_t(min_us)) us = uint64_t(min_us);
    if (cap_us > 0 && us > uint64_t(cap_us)) us = uint64_t(cap_us);
    /* A cap below the floor turns a sleep into a busy wait, and that is not a
     * neutral change: host::sleep_us() spins rather than yields under 100 us, so
     * the calling thread burns its quantum instead of releasing it. Measured on
     * the GTA frame loop, capping 130 us to 1 took the peak draw load from
     * 9.2-11.0% to 4.0-4.4% across eight runs and cut flips 2.5x -- the game
     * never reached the world, because the main thread stopped yielding and
     * starved the RSX and audio threads. Say so instead of silently returning a
     * busy wait for a knob whose name promises a shorter sleep. */
    if (cap_us > 0 && min_us > 0 && cap_us < min_us) {
        static const bool once = [] {
            LOG_WARN("lv2", "GOWA_USLEEP_CAP=%ld is below the floor of %ld us: sleeps become a BUSY WAIT,",
                     cap_us, min_us);
            LOG_WARN("lv2", "the calling thread will spin instead of yielding. This starves other threads;",
                     "");
            LOG_WARN("lv2", "measured effect on a frame loop: 2.5x fewer frames, the game may not progress.",
                     "");
            return true;
        }();
        (void)once;
    }
    guest::open_start_gate(guest::current());
    /* Requested versus ACTUAL sleep. The guest paces itself with short sleeps in
     * poll loops; the timer used to turn 130 us into ~1 ms, so every call lost
     * up to 0.9 ms and the frame carried it. host::sleep_us now honours a short
     * request by spinning to the deadline; the line below proves it every 5 s. */
    {
        const auto s0 = std::chrono::steady_clock::now();
        const uint64_t spun = host::sleep_us(static_cast<uint64_t>(us / ppu::time_scale()));
        const auto s1 = std::chrono::steady_clock::now();
        const int64_t got = std::chrono::duration_cast<std::chrono::microseconds>(s1 - s0).count();
        g_usleep_window.add(static_cast<uint32_t>(us), got, spun);
    }
    return CELL_OK;
}

LV2_SYSCALL(142, sys_timer_sleep) {
    guest::open_start_gate(guest::current());
    std::this_thread::sleep_for(std::chrono::seconds(u32arg(ctx, 0)));
    return CELL_OK;
}

LV2_SYSCALL(865, sys_ss_random_number_generator) {
    const uint32_t buf = u32arg(ctx, 1);
    const uint64_t size = u64arg(ctx, 2);
    /* Three defects lived here, all unvalidated guest input:
     *
     *   1. `buf + i` was uint32_t arithmetic, so with buf = 0xfffffff0 and two
     *      dozen bytes requested the writes wrapped to 0x00000010 while the
     *      true address was 0x100000010 -- and write8 does not bounds-check.
     *   2. `size` was a u64 with no upper bound: 2^64-1 iterations, each a
     *      guest write, is unbounded work the guest never asked for in good
     *      faith.
     *   3. A null `buf` was accepted.
     *
     * The range is now bounded in 64 bits before the first write. */
    if (!guest::range_fits_nonnull(buf, size)) return CELL_EINVAL;
    for (uint64_t i = 0; i < size; i++)
        pgw::write8(static_cast<uint32_t>(uint64_t(buf) + i), static_cast<uint8_t>(std::rand()));
    return CELL_OK;
}

LV2_SYSCALL(871, sys_ss_access_control_engine) {
    uint64_t pkg = u64arg(ctx, 0);
    if (pkg == 2) {
        vm::write64(u32arg(ctx, 1), 0x1010000001000003ull);
        return CELL_OK;
    }
    return CELL_ENOSYS;
}

LV2_SYSCALL(872, sys_ss_get_open_psid) {
    if (uint32_t p = u32arg(ctx, 0)) {
        vm::write64(p, 0x0123456789ABCDEFull);
        vm::write64(p + 8, 0xFEDCBA9876543210ull);
    }
    return CELL_OK;
}

}
