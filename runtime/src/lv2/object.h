#pragma once

#include "ppu/ops.h"
#include "runtime/kernel.h"
#include "runtime/log.h"
#include "runtime/memory.h"
#include "runtime/thread.h"

#include <chrono>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace lv2 {

struct Object {
    virtual ~Object() = default;
    std::string name;
};

/* Defined in memory.cpp, where the container type lives. sys_mmapper asks this
 * before charging an allocation to a caller-named container. */
bool container_exists(uint32_t cid);

uint32_t add_object(uint32_t base, std::shared_ptr<Object> obj);
std::shared_ptr<Object> get_object(uint32_t id);
bool remove_object(uint32_t id);

/* Look up an object by its `name` field. The registry lives in object.cpp, so
 * this is a plain function, not a template: a template in the header could not
 * see the map. Returns false when nothing matches. Only types that set `name`
 * (Prx, and the semaphores and event queues that carry one) can match. The id is
 * the registry key, because Object itself does not store its own id. */
bool get_object_by_name(const std::string& name, uint32_t& id_out, std::shared_ptr<Object>& obj_out);

template <class T>
std::shared_ptr<T> get(uint32_t id) {
    return std::dynamic_pointer_cast<T>(get_object(id));
}

inline uint32_t u32arg(ppu::Context& c, int n) { return static_cast<uint32_t>(c.gpr[3 + n]); }
inline uint64_t u64arg(ppu::Context& c, int n) { return c.gpr[3 + n]; }
inline int32_t s32arg(ppu::Context& c, int n) { return static_cast<int32_t>(c.gpr[3 + n]); }

inline uint32_t current_thread_id() {
    guest::Thread* t = guest::current();
    return t ? t->id : 0;
}

inline std::string name8(uint32_t addr) {
    if (!addr) return {};
    char b[9] = {};
    std::memcpy(b, vm::ptr(addr), 8);
    return b;
}

inline std::string name_u64(uint64_t v) {
    char b[9] = {};
    for (int i = 0; i < 8; i++) b[i] = static_cast<char>(v >> (56 - 8 * i));
    return b;
}

template <class Pred>
bool wait_for(std::unique_lock<std::mutex>& lk, std::condition_variable& cv, uint64_t timeout_us, Pred pred) {
    /* The start gate (runtime/include/runtime/start_gate.h) opens at the first
     * point where the calling thread stops running: a creator that started it
     * is waiting for exactly this. A predicate that is already true never
     * blocks, so it does not open the gate -- "acquired without waiting" is not
     * the same event as "blocked", and the difference is what the console's
     * creator-side rule keys on (refs/rpcs3 .../sys_ppu_thread.cpp:608-622). */
    if (pred()) return true;
    guest::open_start_gate(guest::current());
    /* NOT std::condition_variable::wait. Measured on the console: under this
     * MinGW the wait does not release the mutex while it waits, so
     * sys_event_flag_wait held the flag's own mutex and the thread that had to
     * call sys_event_flag_set blocked on it -- main_thread 'blocked in 85' and
     * TrophyUnlockThread 'blocked in 87' at the same instant, forever, from
     * 9.7 s. Polling with the lock released cannot deadlock, and 1 ms is well
     * inside what a guest syscall tolerates. */
    const auto deadline = std::chrono::steady_clock::now() +
        std::chrono::microseconds(static_cast<uint64_t>(timeout_us / ppu::time_scale()) + 1);
    for (;;) {
        if (pred()) return true;
        if (timeout_us && std::chrono::steady_clock::now() >= deadline) return pred();
        lk.unlock();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        lk.lock();
    }
}

uint64_t system_time_us();

}