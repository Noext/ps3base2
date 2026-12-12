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

#ifdef _WIN32
HANDLE timer() {
    thread_local HANDLE t = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    return t;
}
#endif

}

static void short_sleep_probe(uint64_t us) {
    static const bool on = std::getenv("PS3BASE_USLEEP_SHORT") != nullptr;
    if (!on || us < 100 || us > 1000) return;
    static std::atomic<int> n{0};
    if (n.fetch_add(1, std::memory_order_relaxed) >= 40) return;
    const void* ra = __builtin_return_address(1);
    LOG_INFO("usleepshort", "us=%llu ra=%p %s", (unsigned long long)us, ra, ra ? symbols::of(ra).c_str() : "?");
}

void sleep_us(uint64_t us) {
    short_sleep_probe(us);
    if (us == 0) {
        std::this_thread::yield();
        return;
    }
    /* Chemin court (proto perf/usleep-lowlat): sous le seuil, on tourne sur
     * l'horloge au lieu d'armer le timer. La sémantique reste relative à
     * l'appel; la deadline absolue par thread ci-dessous ne s'applique plus
     * aux appels spins, ce qui est voulu: un poll de 130 us doit réveiller à
     * 130 us, pas être absorbé par une deadline en retard. Au-delà du seuil,
     * le timer reprend. PS3BASE_SLEEP_SPIN_US=0 désactive (A/B). */
    static const uint64_t spin_us = [] {
        const char* e = std::getenv("PS3BASE_SLEEP_SPIN_US");
        return e ? (uint64_t)std::atoll(e) : (uint64_t)200;
    }();
    if (us < 100 || (spin_us > 0 && us <= spin_us)) {
        auto end = std::chrono::steady_clock::now() + std::chrono::microseconds(us);
        int yields = 0;
        while (std::chrono::steady_clock::now() < end) {
            if (++yields < 8) {
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
                __builtin_ia32_pause();
#endif
            } else {
                std::this_thread::yield();
            }
        }
        return;
    }
#ifdef _WIN32
    HANDLE t = timer();
    if (!t) {
        std::this_thread::sleep_for(std::chrono::microseconds(us));
        return;
    }
    /* A per-thread ABSOLUTE deadline, like the POSIX branch below. A high
     * resolution timer wakes a little late; sleeping `us` again on every call
     * adds that lateness every time, so a loop of 30 us sleeps drifts away from
     * the pace the game asked for. Sleeping until a deadline absorbs a late
     * wake-up on the next call instead of accumulating it. The requested
     * duration is never SHORTENED: the deadline can only be reached later than
     * asked, never earlier. */
    static const bool relative = std::getenv("PS3BASE_SLEEP_RELATIVE") != nullptr;
    static thread_local int64_t deadline_ns = 0;
    const int64_t now_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    if (relative) {
        /* A/B switch: the pre-deadline behaviour, a plain relative wait. */
        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>(static_cast<int64_t>(us) * 10);
        SetWaitableTimerEx(t, &due, 0, nullptr, nullptr, nullptr, 0);
        WaitForSingleObject(t, INFINITE);
        return;
    }
    const int64_t us_ns = static_cast<int64_t>(us) * 1000;
    if (deadline_ns == 0 || now_ns - deadline_ns > us_ns + 2000000) deadline_ns = now_ns;
    deadline_ns += us_ns;
    const int64_t wait_ns = deadline_ns - now_ns;
    if (wait_ns <= 0) return;
    /* The timer wants a relative interval in 100 ns units; using the time left
     * to the deadline keeps the absolute semantics. */
    LARGE_INTEGER due;
    due.QuadPart = -static_cast<LONGLONG>(wait_ns / 100);
    SetWaitableTimerEx(t, &due, 0, nullptr, nullptr, nullptr, 0);
    WaitForSingleObject(t, INFINITE);
#else
    /* clock_nanosleep is asked for `us` but returns LATER: the wake-up and this thread
     * being rescheduled add a millisecond or two. For a 60 Hz frame that is 16.7 ms
     * requested and ~19.2 ms observed -- 52 fps instead of 60 -- while the profiler shows
     * main_thread 98% asleep, so it is not doing work.
     *
     * Sleeping `us` again on every call accumulates that overshoot. Keeping a per-thread
     * DEADLINE and sleeping until it absolutely (TIMER_ABSTIME) stops the accumulation
     * without spinning: an overshoot on one frame is absorbed by the next.
     *
     * A spike larger than one period resets the deadline instead of trying to catch up,
     * which would otherwise turn one stall into a burst of back-to-back frames.
     */
    static thread_local int64_t deadline_ns = 0;
    const int64_t now_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    const int64_t us_ns = static_cast<int64_t>(us) * 1000;
    if (deadline_ns == 0 || now_ns - deadline_ns > us_ns + 2000000) deadline_ns = now_ns;
    deadline_ns += us_ns;
    if (deadline_ns <= now_ns) return;
    timespec ts{static_cast<time_t>(deadline_ns / 1000000000),
                static_cast<long>(deadline_ns % 1000000000)};
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr) == EINTR) {
    }
#endif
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
