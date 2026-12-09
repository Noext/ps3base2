#pragma once
/* Where does the game WAIT? Measured context: on the console the gap between two
 * game images is 3 to 9 s and `draw` accounts for most of it, yet every per-draw
 * cost inside the mirror is measured and small, and compiling the game at -O2
 * changed nothing. A frame that takes seconds with little work is a frame that
 * BLOCKS. This names each blocking primitive, with its call count, average and
 * WORST wait -- a wait that only ever ends on a timeout shows up in `worst`. */
#include <atomic>
#include <chrono>
#include "runtime/log.h"

namespace lv2 {
namespace waits {

enum Kind {
    EVENT_RECEIVE = 0,
    COND_WAIT,
    SEM_WAIT,
    LWMUTEX_LOCK,
    USLEEP,
    RSX_LABEL,
    KINDS
};

inline const char* kind_name(int k) {
    switch (k) {
    case EVENT_RECEIVE: return "sys_event_queue_receive";
    case COND_WAIT: return "sys_cond_wait";
    case SEM_WAIT: return "sys_sem_wait";
    case LWMUTEX_LOCK: return "sys_lwmutex_lock";
    case USLEEP: return "sys_timer_usleep";
    case RSX_LABEL: return "rsx label wait";
    default: return "?";
    }
}

struct Acc {
    std::atomic<uint64_t> n{0}, us{0}, worst_us{0};
};

inline Acc* table() {
    static Acc t[KINDS];
    return t;
}

inline void dump() {
    Acc* t = table();
    for (int k = 0; k < KINDS; ++k) {
        const uint64_t n = t[k].n.load(std::memory_order_relaxed);
        if (!n) continue;
        LOG_INFO("waits", "%s: %llu waits, avg %llu us, worst %llu us", kind_name(k),
                 (unsigned long long)n, (unsigned long long)(t[k].us.load() / n),
                 (unsigned long long)t[k].worst_us.load());
    }
}

struct Timer {
    Kind kind;
    std::chrono::steady_clock::time_point t0;
    explicit Timer(Kind k) : kind(k), t0(std::chrono::steady_clock::now()) {}
    ~Timer() {
        const uint64_t d = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - t0).count());
        Acc& a = table()[kind];
        a.n.fetch_add(1, std::memory_order_relaxed);
        a.us.fetch_add(d, std::memory_order_relaxed);
        uint64_t w = a.worst_us.load(std::memory_order_relaxed);
        while (d > w && !a.worst_us.compare_exchange_weak(w, d)) {}
        static std::atomic<uint64_t> calls{0};
        if ((calls.fetch_add(1, std::memory_order_relaxed) % 4000) == 0) dump();
    }
};

} // namespace waits
} // namespace lv2
