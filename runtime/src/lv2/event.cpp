#include "event.h"
#include "waitstats.h"
#include "runtime/guest_range.h"

#include "runtime/log.h"

#include <cstdlib>
#include <map>

namespace lv2 {

namespace {

struct EventPort : Object {
    std::mutex m;
    int32_t type = 1;
    uint64_t port_name = 0;
    uint32_t queue = 0;
};

std::mutex g_keys_lock;
std::map<uint64_t, uint32_t> g_keys;

/* N5b: every queue ever created, by guest id, so the exit report can state
 * delivered-vs-received per queue instead of leaving "did the consumer wake" to
 * be inferred. Weak, because destroy removes the object. */
std::mutex g_report_lock;
std::map<uint32_t, std::weak_ptr<EventQueue>> g_report;

/* SSX round 66 measurement: is this the Job Manager queue (guest id
 * 0x8d014300)? Pointer identity against the registry. */
bool is_jobmgr_queue(const EventQueue* q) {
    std::lock_guard lk(g_report_lock);
    auto it = g_report.find(0x8d014300u);
    if (it == g_report.end()) return false;
    auto locked = it->second.lock();
    return locked && locked.get() == q;
}

}

void register_for_report(uint32_t id, const std::shared_ptr<EventQueue>& q) {
    std::lock_guard lk(g_report_lock);
    g_report[id] = q;
}

int64_t push_event(const std::shared_ptr<EventQueue>& q, const Event& e, bool count_refused) {
    std::lock_guard lk(q->m);
    if (q->destroyed) return CELL_ESRCH;
    if (q->events.size() >= q->size) { if (count_refused) q->refused++; return CELL_EBUSY; }
    q->events.push_back(e);
    q->delivered++;
    q->cv.notify_all();
    /* Measurement only (SSX round 66): env-gated bounded count of sends to
     * the Job Manager queue (guest id 0x8d014300, resolved by pointer
     * identity against the registry), sender (event source) in the log.
     * Delivery itself is unchanged. */
    if (std::getenv("PS3BASE_Q14300_SEND_TRACE") && is_jobmgr_queue(q.get())) {
        static std::atomic<int> logged{0};
        /* SSX round 67: after 80 s, log every 200th send so a late-window
         * re-emission (if any) is visible without flooding the journal. */
        const long n = logged.fetch_add(1);
        if (n < 60 || (logging::uptime() > 80.0 && (n % 200) == 0)) {
            LOG_INFO("qsend", "send key=0x%llx source=0x%llx d1=0x%llx d2=0x%llx d3=0x%llx delivered=%llu",
                     (unsigned long long)q->key, (unsigned long long)e.source, (unsigned long long)e.data1,
                     (unsigned long long)e.data2, (unsigned long long)e.data3,
                     (unsigned long long)q->delivered);
        }
    }
    return CELL_OK;
}

std::shared_ptr<EventQueue> queue_by_key(uint64_t key) {
    std::lock_guard lk(g_keys_lock);
    auto it = g_keys.find(key);
    return it == g_keys.end() ? nullptr : get<EventQueue>(it->second);
}

void queue_counts_report(const char* where) {
    if (!std::getenv("PS3BASE_QUEUE_COUNTS")) return;
    std::lock_guard lk(g_report_lock);
    LOG_INFO("queuecount", "per-queue delivered/received/refused at %s: %zu queue(s)", where, g_report.size());
    for (auto& [id, weak] : g_report) {
        auto q = weak.lock();
        if (!q) {
            LOG_INFO("queuecount", "  q=0x%x destroyed", id);
            continue;
        }
        std::lock_guard ql(q->m);
        LOG_INFO("queuecount", "  q=0x%x key=0x%llx name='%s' size=%u delivered=%llu received=%llu refused=%llu stolen=%llu drained=%llu discarded=%llu waiters=%u pending=%zu",
                 id, static_cast<unsigned long long>(q->key), q->name.c_str(), q->size,
                 static_cast<unsigned long long>(q->delivered),
                 static_cast<unsigned long long>(q->received),
                 static_cast<unsigned long long>(q->refused),
                 static_cast<unsigned long long>(q->stolen),
                 static_cast<unsigned long long>(q->drained),
                 static_cast<unsigned long long>(q->discarded),
                 q->waiters, q->events.size());
    }
}

uint32_t create_queue_by_key(uint64_t key, uint32_t size, const char* name) {
    auto q = std::make_shared<EventQueue>();
    q->size = size ? size : 0x40;
    q->key = key;
    if (name) q->name = name;
    const uint32_t id = add_object(0x8D000000, q);
    {
        std::lock_guard lk(g_keys_lock);
        if (g_keys.count(key)) {
            remove_object(id);
            return 0;
        }
        g_keys[key] = id;
    }
    register_for_report(id, q);
    LOG_DEBUG("event", "queue '%s' key 0x%llx size %u -> 0x%x (HLE)", q->name.c_str(),
              static_cast<unsigned long long>(key), q->size, id);
    return id;
}

bool send_event_by_key(uint64_t key, uint64_t source, uint64_t data1, uint64_t data2, uint64_t data3) {
    auto q = queue_by_key(key);
    if (!q) return false;
    push_event(q, {source, data1, data2, data3});
    return true;
}

LV2_SYSCALL(128, sys_event_queue_create) {
    uint32_t out = u32arg(ctx, 0);
    uint32_t attr = u32arg(ctx, 1);
    uint64_t key = u64arg(ctx, 2);
    int32_t size = s32arg(ctx, 3);
    if (size <= 0 || size > 127) return CELL_EINVAL;
    auto q = std::make_shared<EventQueue>();
    q->size = static_cast<uint32_t>(size);
    q->key = key;
    if (attr) {
        q->type = static_cast<int32_t>(vm::read32(attr + 4));
        q->name = name8(attr + 8);
    }
    uint32_t id = add_object(0x8D000000, q);
    if (key) {
        std::lock_guard lk(g_keys_lock);
        if (g_keys.count(key)) {
            remove_object(id);
            return CELL_EEXIST;
        }
        g_keys[key] = id;
    }
    vm::write32(out, id);
    register_for_report(id, q);
    LOG_DEBUG("event", "sys_event_queue_create '%s' key 0x%llx size %d -> 0x%x", q->name.c_str(), static_cast<unsigned long long>(key), size, id);
    return CELL_OK;
}

LV2_SYSCALL(129, sys_event_queue_destroy) {
    uint32_t id = u32arg(ctx, 0);
    int32_t mode = s32arg(ctx, 1);
    auto q = get<EventQueue>(id);
    if (!q) return CELL_ESRCH;
    {
        std::lock_guard lk(q->m);
        if (q->waiters && mode != 1) return CELL_EBUSY;
        if (!q->events.empty()) q->discarded += q->events.size();
        q->destroyed = true;
        q->cv.notify_all();
    }
    if (q->key) {
        std::lock_guard lk(g_keys_lock);
        g_keys.erase(q->key);
    }
    remove_object(id);
    return CELL_OK;
}

LV2_SYSCALL(130, sys_event_queue_receive) {
    waits::Timer _w(waits::EVENT_RECEIVE);
    auto q = get<EventQueue>(u32arg(ctx, 0));
    if (!q) return CELL_ESRCH;
    if (q->type != 1) return CELL_EINVAL;
    std::unique_lock lk(q->m);
    q->waiters++;
    const bool had = !q->events.empty();
    const uint32_t qid = u32arg(ctx, 0);
    const uint32_t call_lr = static_cast<uint32_t>(ctx.lr);
    if (std::getenv("PS3BASE_QUEUE_TRACE")) {
        const guest::Thread* t = guest::current();
        static std::atomic<uint64_t> n{0};
        if (n.fetch_add(1) < 200)
            LOG_INFO("queuerecv", "thread=%s(0x%x) q=0x%x pending=%d timeout=0x%llx",
                     t ? t->name.c_str() : "?", t ? t->id : 0, qid,
                     int(q->events.size()), static_cast<unsigned long long>(u64arg(ctx, 2)));
    }
    bool ok = wait_for(lk, q->cv, u64arg(ctx, 2), [&] { return !q->events.empty() || q->destroyed; });
    q->waiters--;
    if (q->destroyed) return CELL_ECANCELED;
    if (!ok) return CELL_ETIMEDOUT;
    Event e = q->events.front();
    q->events.pop_front();
    q->received++;
    if (std::getenv("PS3BASE_QUEUE_TRACE") && qid == 0x8d009600u) {
        const guest::Thread* t = guest::current();
        LOG_INFO("spursrecv", "thread=%s(0x%x) lr=0x%08x source=0x%llx data1=0x%llx data2=0x%llx data3=0x%llx",
                 t ? t->name.c_str() : "?", t ? t->id : 0, call_lr,
                 static_cast<unsigned long long>(e.source),
                 static_cast<unsigned long long>(e.data1),
                 static_cast<unsigned long long>(e.data2),
                 static_cast<unsigned long long>(e.data3));
    }
    ctx.gpr[4] = e.source;
    ctx.gpr[5] = e.data1;
    ctx.gpr[6] = e.data2;
    ctx.gpr[7] = e.data3;
    return CELL_OK;
}

LV2_SYSCALL(131, sys_event_queue_tryreceive) {
    auto q = get<EventQueue>(u32arg(ctx, 0));
    if (!q) return CELL_ESRCH;
    const uint32_t arr = u32arg(ctx, 1);
    const int32_t size = s32arg(ctx, 2);
    const uint32_t number = u32arg(ctx, 3);
    /* Three defects lived here, all of them the guest-index class this runtime
     * has been bitten by before:
     *
     *   1. A negative size fell through the loop and returned CELL_OK having
     *      received nothing -- a fake success, forbidden by the repo rules.
     *   2. `arr + n * 32` was computed in uint32_t. With arr = 0xffffffe0 and a
     *      large n it wraps back into mapped space while the real address is
     *      past 4 GiB, and vm::write64 does not bounds-check.
     *   3. Neither `arr` nor `number` was validated at all.
     *
     * Both ends are now computed in 64 bits and bounded before any access. */
    if (const int32_t rc = event_tryreceive_check(size, arr, number)) return rc;
    std::lock_guard lk(q->m);
    if (q->waiters && !q->events.empty()) q->stolen++;
    int32_t n = 0;
    while (n < size && !q->events.empty()) {
        const Event& e = q->events.front();
        const uint32_t at = static_cast<uint32_t>(uint64_t(arr) + uint64_t(n) * 32ull);
        vm::write64(at, e.source);
        vm::write64(at + 8, e.data1);
        vm::write64(at + 16, e.data2);
        vm::write64(at + 24, e.data3);
        q->events.pop_front();
        q->received++;
        n++;
    }
    vm::write32(number, static_cast<uint32_t>(n));
    return CELL_OK;
}

LV2_SYSCALL(133, sys_event_queue_drain) {
    auto q = get<EventQueue>(u32arg(ctx, 0));
    if (!q) return CELL_ESRCH;
    std::lock_guard lk(q->m);
    if (!q->events.empty()) q->drained += q->events.size();
    q->events.clear();
    return CELL_OK;
}

LV2_SYSCALL(134, sys_event_port_create) {
    uint32_t out = u32arg(ctx, 0);
    auto p = std::make_shared<EventPort>();
    p->type = s32arg(ctx, 1);
    p->port_name = u64arg(ctx, 2);
    vm::write32(out, add_object(0x0E000000, p));
    return CELL_OK;
}

LV2_SYSCALL(135, sys_event_port_destroy) {
    auto p = get<EventPort>(u32arg(ctx, 0));
    if (!p) return CELL_ESRCH;
    if (p->queue) return CELL_EISCONN;
    remove_object(u32arg(ctx, 0));
    return CELL_OK;
}

LV2_SYSCALL(136, sys_event_port_connect_local) {
    auto p = get<EventPort>(u32arg(ctx, 0));
    if (!p) return CELL_ESRCH;
    if (!get<EventQueue>(u32arg(ctx, 1))) return CELL_ESRCH;
    std::lock_guard lk(p->m);
    if (p->queue) return CELL_EISCONN;
    p->queue = u32arg(ctx, 1);
    return CELL_OK;
}

LV2_SYSCALL(140, sys_event_port_connect_ipc) {
    auto p = get<EventPort>(u32arg(ctx, 0));
    if (!p) return CELL_ESRCH;
    auto q = queue_by_key(u64arg(ctx, 1));
    if (!q) return CELL_ESRCH;
    std::lock_guard lk(p->m);
    if (p->queue) return CELL_EISCONN;
    std::lock_guard kl(g_keys_lock);
    p->queue = g_keys[u64arg(ctx, 1)];
    return CELL_OK;
}

LV2_SYSCALL(137, sys_event_port_disconnect) {
    auto p = get<EventPort>(u32arg(ctx, 0));
    if (!p) return CELL_ESRCH;
    std::lock_guard lk(p->m);
    if (!p->queue) return CELL_ENOTCONN;
    p->queue = 0;
    return CELL_OK;
}

LV2_SYSCALL(138, sys_event_port_send) {
    uint32_t id = u32arg(ctx, 0);
    auto p = get<EventPort>(id);
    if (!p) return CELL_ESRCH;
    uint32_t qid;
    {
        std::lock_guard lk(p->m);
        qid = p->queue;
    }
    if (!qid) return CELL_ENOTCONN;
    auto q = get<EventQueue>(qid);
    if (!q) return CELL_ENOTCONN;
    uint64_t source = p->port_name ? p->port_name : (uint64_t(1) << 32) | id;
    return push_event(q, {source, u64arg(ctx, 1), u64arg(ctx, 2), u64arg(ctx, 3)});
}

}
