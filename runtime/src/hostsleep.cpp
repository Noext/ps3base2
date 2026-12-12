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

/* timeres (perf/timeres, famille b): Win32 timer resolution.
 *
 * Measured state at 76ae9448: sleep_until_ns already waits on a
 * CREATE_WAITABLE_TIMER_HIGH_RESOLUTION timer (above), and host::init_timers()
 * already calls timeBeginPeriod(1) once from main() (host.cpp:306, main.cpp:271;
 * winmm is linked, CMakeLists.txt:84/345). What was NOT guaranteed: that the
 * 1 ms period is still in force when the vblank/audio threads actually sleep
 * (another library in the process can call timeEndPeriod, and a high-res
 * waitable timer without a process 1 ms period still wakes on the system tick),
 * and nothing measured the wake error, so "the deadline is held" was an
 * assumption from FLIP-WAIT-EVIDENCE (dispersion +-3 ms/image).
 *
 * This pass: re-assert timeBeginPeriod(1) once, lazily, on the first timed
 * sleep, resolved dynamically from the already-linked winmm (no new DLL in
 * the import table), and log the TIMERR result. The tick logic and the
 * rendering path are untouched. Kill-switch PS3BASE_TIMER_RES=0: no
 * timeBeginPeriod, no probe, historical path byte for byte. */
bool timeres_enabled() {
    static const bool on = [] {
        const char* e = std::getenv("PS3BASE_TIMER_RES");
        return !(e && e[0] == '0');
    }();
    return on;
}

void timeres_ensure() {
    static bool done = false;
    if (done) return;
    done = true;
    if (!timeres_enabled()) {
        LOG_INFO("timeres", "timeres: disabled (PS3BASE_TIMER_RES=0), historical path");
        return;
    }
    typedef unsigned int (WINAPI* timeBeginPeriodFn)(unsigned int);
    typedef unsigned int (WINAPI* timeGetDevCapsFn)(void*, unsigned int);
    HMODULE winmm = GetModuleHandleW(L"winmm.dll");
    if (!winmm) winmm = LoadLibraryW(L"winmm.dll");
    timeBeginPeriodFn begin = winmm ? reinterpret_cast<timeBeginPeriodFn>(GetProcAddress(winmm, "timeBeginPeriod")) : nullptr;
    timeGetDevCapsFn caps = winmm ? reinterpret_cast<timeGetDevCapsFn>(GetProcAddress(winmm, "timeGetDevCaps")) : nullptr;
    unsigned int min_period_ms = 0;
    if (caps) {
        /* TIMECAPS is (wPeriodMin, wPeriodMax, reserved...) -- read the first
         * word through a plain buffer; no header guess, no layout copied. */
        unsigned int buf[8] = {};
        if (caps(buf, static_cast<unsigned int>(sizeof(buf))) == 0) min_period_ms = buf[0];
    }
    const unsigned int rc = begin ? begin(1) : 0xFFFFFFFFu;
    LOG_INFO("timeres", "timeres: timeBeginPeriod(1) rc=%u winmm=%p minPeriodMs=%u highresTimer=%d",
             rc, reinterpret_cast<void*>(winmm), min_period_ms, timer() != nullptr ? 1 : 0);
}

/* Wake-error probe: err_us = (actual wake steady_ns) - (requested steady_ns),
 * clamped at 0. Windows through sleep_until_ns (vblank 16.68 ms, audio
 * 5.33 ms, fps-unlock flip) all feed the same 60-tick window; period_us in
 * the log line separates the cadences. Insertion-sorted, 60 entries. */
struct WakeProbe {
    int64_t err[60];
    int64_t per[60];
    int n = 0;
    void add(int64_t err_us, int64_t period_us) {
        if (n >= 60) return;
        int i = n++;
        while (i > 0 && err[i - 1] > err_us) { err[i] = err[i - 1]; per[i] = per[i - 1]; --i; }
        err[i] = err_us; per[i] = period_us;
    }
    void flush() {
        if (n == 0) return;
        const int64_t p50 = err[(n - 1) / 2];
        const int64_t p95 = err[static_cast<int>((n - 1) * 0.95)];
        const int64_t mx = err[n - 1];
        int64_t per_med = per[n / 2];
        LOG_INFO("timeres", "timeres: wake_err_us p50=%lld p95=%lld max=%lld n=%d period_us=%lld",
                 static_cast<long long>(p50), static_cast<long long>(p95),
                 static_cast<long long>(mx), n, static_cast<long long>(per_med));
        n = 0;
    }
};

WakeProbe& wake_probe() {
    static thread_local WakeProbe p;
    return p;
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
#ifdef _WIN32
    timeres_ensure();
#endif
    short_sleep_probe(us);
    if (us == 0) {
        std::this_thread::yield();
        return;
    }
    if (us < 100) {
        auto end = std::chrono::steady_clock::now() + std::chrono::microseconds(us);
        while (std::chrono::steady_clock::now() < end) std::this_thread::yield();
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
    timeres_ensure();
    sleep_us(static_cast<uint64_t>((steady_ns - now + 999) / 1000));
    if (timeres_enabled()) {
        /* Direct proof the deadline is held: how late the wake actually was
         * against the requested steady_ns, over a 60-tick window. */
        const int64_t woke = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        int64_t err_us = (woke - steady_ns) / 1000;
        if (err_us < 0) err_us = 0;
        WakeProbe& p = wake_probe();
        p.add(err_us, (steady_ns - now) / 1000);
        if (p.n >= 60) p.flush();
    }
#else
    timespec ts{static_cast<time_t>(steady_ns / 1000000000),
                static_cast<long>(steady_ns % 1000000000)};
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr) == EINTR) {
    }
#endif
}

}
