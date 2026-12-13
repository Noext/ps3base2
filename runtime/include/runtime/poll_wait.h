#pragma once

#include <chrono>
#include <mutex>
#include <thread>

namespace runtime {

/* Wait for pred() on a mutex-protected condition, RELEASING the mutex while it
 * sleeps.
 *
 * This exists because std::condition_variable::wait does not work in this
 * build: measured twice on the console (a log writer parked in wait kept the
 * logger's mutex, so the next write froze; an event flag wait kept the flag's
 * mutex, so the thread that had to set it froze). The native stack at the
 * freeze was pthread_cond_wait. Rather than guess which of the sixteen call
 * sites is safe, every one of them polls: the predicate is always evaluated
 * with the lock held, the lock is dropped before sleeping, and the sleep is
 * bounded, so a lost notify costs a millisecond instead of the frame.
 *
 * A default deadline of max() means "wait indefinitely". 1 ms is the floor the
 * console actually honours (timeBeginPeriod(1) is in effect). */
template <class Pred>
bool wait_poll(std::unique_lock<std::mutex>& lk, Pred pred,
               std::chrono::steady_clock::time_point deadline =
                   std::chrono::steady_clock::time_point::max()) {
    for (;;) {
        if (pred()) return true;
        if (std::chrono::steady_clock::now() >= deadline) return pred();
        lk.unlock();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        lk.lock();
    }
}

}  // namespace runtime
