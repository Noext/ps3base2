#pragma once

#include "object.h"

#include <cstdint>
#include <deque>

namespace lv2 {

struct Event {
    uint64_t source;
    uint64_t data1;
    uint64_t data2;
    uint64_t data3;
};

struct EventQueue : Object {
    std::mutex m;
    std::condition_variable cv;
    std::deque<Event> events;
    uint32_t size = 127;
    int32_t type = 1;
    uint64_t key = 0;
    bool destroyed = false;
    uint32_t waiters = 0;
    /* N5b: how many events were pushed into this queue and how many were taken
     * out of it by a receive. A push without a matching receive leaves the queue
     * full and the sender's later sends return CELL_EBUSY; a receive count below
     * the push count is the difference between "the producer sent" and "the
     * consumer woke". Read only by the PS3BASE_QUEUE_COUNTS report. `refused`
     * counts the pushes CELL_EBUSY turned away because the queue was full --
     * the difference between "the producer tried" and "the event was dropped". */
    uint64_t delivered = 0;
    uint64_t received = 0;
    uint64_t refused = 0;
    uint64_t stolen = 0;
    uint64_t drained = 0;
    uint64_t discarded = 0;
};

/* What sys_event_queue_tryreceive must refuse, pulled out of the handler so a
 * test can drive the REAL code.
 *
 * Three defects lived in these guards:
 *
 *   1. A negative `size` fell through the loop and returned CELL_OK having
 *      received nothing -- a fake success.
 *   2. `arr + n * 32` was computed in uint32_t, so a large n wrapped back into
 *      mapped space while the real address was past 4 GiB.
 *   3. Neither `arr` nor `number` was validated.
 *
 * Returns 0 when the call may proceed, or the SCE error to return. `number` is
 * always written, so it is never optional; `arr` is only needed when at least
 * one event could be copied. */
inline int32_t event_tryreceive_check(int32_t size, uint32_t arr, uint32_t number) {
    if (size < 0) return static_cast<int32_t>(0x80010002);      /* CELL_EINVAL */
    if (!number) return static_cast<int32_t>(0x80010002);
    if (size > 0) {
        if (!arr) return static_cast<int32_t>(0x8001000A);      /* CELL_EFAULT */
        if (uint64_t(arr) + uint64_t(size) * 32ull > 0x100000000ull)
            return static_cast<int32_t>(0x8001000A);
    }
    return 0;
}

int64_t push_event(const std::shared_ptr<EventQueue>& q, const Event& e, bool count_refused = true);
std::shared_ptr<EventQueue> queue_by_key(uint64_t key);

/* Create an event queue under a global key, as sys_event_queue_create does
 * (refs/rpcs3/rpcs3/Emu/Cell/lv2/sys_event.cpp). Returns 0 when the key is
 * already taken -- the caller's CELL_EEXIST -- and the new queue's guest id
 * otherwise. HLE modules that create their own notify queue need this, because
 * sys_event_queue_create is a guest-facing entry point and they are not guests.
 * cellVoice is its first user (refs/.../Modules/cellVoice.cpp:99). */
uint32_t create_queue_by_key(uint64_t key, uint32_t size, const char* name);

/* Deliver one event to the queue registered under key. False when no queue has
 * that key, which is lv2_event_queue::find returning null in RPCS3
 * (refs/.../Modules/cellVoice.cpp:252, :693, :754). */
bool send_event_by_key(uint64_t key, uint64_t source, uint64_t data1, uint64_t data2, uint64_t data3);

/* N5b: PS3BASE_QUEUE_COUNTS dumps, per queue, how many events were pushed into
 * it, how many a receive took out, and how many pushes were refused with
 * CELL_EBUSY because the queue was full (runtime/src/lv2/event.cpp). A push count
 * above the receive count is the difference between "the producer sent an event"
 * and "the consumer woke and took it", which is the question a notification
 * queue exists to answer. Called from the process-exit path, because a title
 * that ends by stopping never reaches main()'s summary. */
void queue_counts_report(const char* where);

/* Add a queue to the PS3BASE_QUEUE_COUNTS registry. The two creation paths in
 * event.cpp call it; sys_rsx_context_allocate (rsx.cpp) creates _gcmQ outside
 * event.cpp, so it must call this too or the RSX queue never appears in the
 * report. Weak reference: destroy removes the object, the entry goes stale. */
void register_for_report(uint32_t id, const std::shared_ptr<EventQueue>& q);

}