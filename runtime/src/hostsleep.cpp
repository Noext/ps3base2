#include <atomic>
#include "runtime/hostsleep.h"
#include "runtime/symbols.h"
#include "runtime/log.h"

#include <chrono>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <cerrno>
#include <time.h>
#endif

namespace host {

namespace {

/* BAKED, no environment: nothing is transmitted to an Xbox run (docs/perf/DEFAULTS.md).
 *
 * The console honours a short sleep. A host timer does not: SetWaitableTimerEx
 * and clock_nanosleep are quantised to the scheduler tick, so a guest asking
 * 130 us is handed ~1 ms back. Measured on the GTA frame: syscall 141 accounts
 * for 2.18 ms of a 38.99 ms frame, most of it one 130 us poll, and every call
 * loses up to 0.9 ms to the granularity.
 *
 * Under kSpinAlwaysUnderUs the whole request is a calibrated spin, so the guest
 * gets what it asked for. Above it, the timer does the bulk and only the last
 * kSpinTailUs are spun: the tail is where a timer's overshoot lives.
 */
constexpr uint64_t kSpinAlwaysUnderUs = 2000;
constexpr uint64_t kSpinTailUs = 500;
/* A runaway guard, not a policy: no spin may last longer than this. If the
 * deadline arithmetic or the clock ever disagrees, the wait ends here instead
 * of hanging the guest thread. */
constexpr uint64_t kSpinCapUs = 2000;

inline void cpu_pause() {
#if defined(_WIN32)
    YieldProcessor();
#elif defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#else
    /* No pause instruction on this target: an empty compiler barrier still
     * prevents the loop from being folded away. */
    std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
}

/* Monotonic microseconds. QPC on Windows is the clock the guest's deadline is
 * held against; on POSIX this is CLOCK_MONOTONIC, the one clock_nanosleep uses. */
int64_t now_us() {
#ifdef _WIN32
    static const int64_t freq = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f.QuadPart > 0 ? static_cast<int64_t>(f.QuadPart) : 10000000;
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    const int64_t q = static_cast<int64_t>(c.QuadPart);
    /* Split the division so neither product can overflow: q itself reaches
     * 1e7 per second, and (q % freq) is bounded by freq. */
    return (q / freq) * 1000000 + ((q % freq) * 1000000) / freq;
#else
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return int64_t(ts.tv_sec) * 1000000 + int64_t(ts.tv_nsec) / 1000;
#endif
}

/* How many PAUSE instructions cost one microsecond, calibrated once. It sizes
 * the iteration ceiling so the spin can never run away by more than kSpinCapUs
 * even if the clock were wrong. */
uint64_t pauses_per_us() {
    static const uint64_t per_us = [] {
        const int64_t t0 = now_us();
        uint64_t n = 0;
        while (now_us() - t0 < 200) {
            for (int i = 0; i < 64; ++i) cpu_pause();
            n += 64;
        }
        const int64_t dt = now_us() - t0;
        return dt > 0 ? n / static_cast<uint64_t>(dt) : 1;
    }();
    return per_us ? per_us : 1;
}

/* Spin until the absolute deadline (microseconds, same clock as now_us).
 * Returns the microseconds actually spent spinning.
 *
 * The clock is read once per 64 pauses: reading it every iteration costs more
 * than the wait for the short sleeps this exists for. */
uint64_t spin_until_us(int64_t deadline_us) {
    const uint64_t max_iters = pauses_per_us() * kSpinCapUs;
    const int64_t t0 = now_us();
    uint64_t iters = 0;
    while (now_us() < deadline_us) {
        for (int i = 0; i < 64; ++i) cpu_pause();
        iters += 64;
        if (iters >= max_iters) break;
    }
    const int64_t spent = now_us() - t0;
    return spent > 0 ? static_cast<uint64_t>(spent) : 0;
}

#ifdef _WIN32
HANDLE timer() {
    thread_local HANDLE t = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    return t;
}
void sleep_slice_us(uint64_t us) {
    HANDLE t = timer();
    if (!t) {
        std::this_thread::sleep_for(std::chrono::microseconds(us));
        return;
    }
    LARGE_INTEGER due;
    due.QuadPart = -static_cast<LONGLONG>(static_cast<int64_t>(us) * 10);
    SetWaitableTimerEx(t, &due, 0, nullptr, nullptr, nullptr, 0);
    WaitForSingleObject(t, INFINITE);
}
#else
void sleep_slice_us(uint64_t us) {
    timespec ts{static_cast<time_t>(us / 1000000), static_cast<long>((us % 1000000) * 1000)};
    while (clock_nanosleep(CLOCK_MONOTONIC, 0, &ts, nullptr) == EINTR) {
    }
}
#endif

}  // namespace

static void short_sleep_probe(uint64_t us) {
    static const bool on = std::getenv("PS3BASE_USLEEP_SHORT") != nullptr;
    if (!on || us < 100 || us > 1000) return;
    static std::atomic<int> n{0};
    if (n.fetch_add(1, std::memory_order_relaxed) >= 40) return;
    const void* ra = __builtin_return_address(1);
    LOG_INFO("usleepshort", "us=%llu ra=%p %s", (unsigned long long)us, ra, ra ? symbols::of(ra).c_str() : "?");
}

/* Returns the microseconds spent in the active spin, not the wait: the HLE logs
 * it so a run can show how much of a core exact short sleeps cost. */
uint64_t sleep_us(uint64_t us) {
    short_sleep_probe(us);
    if (us == 0) {
        std::this_thread::yield();
        return 0;
    }
    const int64_t start_us = now_us();

    /* Short request: no timer is involved, because the timer is what turns
     * 130 us into 1 ms. The whole wait is a spin against the same clock the
     * deadline uses. */
    if (us < kSpinAlwaysUnderUs) return spin_until_us(start_us + static_cast<int64_t>(us));

    /* Long request: keep the per-thread deadline that absorbs a late wake-up
     * (sleeping `us` again on every call accumulates the overshoot and drifts
     * away from the pace the game asked for), then spin the tail. A spike
     * larger than the period resets the deadline instead of turning one stall
     * into a burst of back-to-back frames. */
    static thread_local int64_t deadline_us = 0;
    const int64_t us_i = static_cast<int64_t>(us);
    if (deadline_us == 0 || start_us - deadline_us > us_i + 2000) deadline_us = start_us;
    deadline_us += us_i;

    uint64_t spun = 0;
    for (;;) {
        const int64_t left = deadline_us - now_us();
        if (left <= 0) break;
        if (static_cast<uint64_t>(left) <= kSpinTailUs) {
            spun += spin_until_us(deadline_us);
            break;
        }
        sleep_slice_us(static_cast<uint64_t>(left) - kSpinTailUs);
    }
    return spun;
}

void sleep_until_ns(int64_t steady_ns) {
    /* Absolute by construction: going through sleep_us would add this wait to the
     * per-thread deadline and shift every later frame. */
    const int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    if (steady_ns <= now) return;
#ifdef _WIN32
    sleep_us(static_cast<uint64_t>((steady_ns - now + 999) / 1000));
#else
    timespec ts{static_cast<time_t>(steady_ns / 1000000000),
                static_cast<long>(steady_ns % 1000000000)};
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr) == EINTR) {
    }
#endif
}

}
