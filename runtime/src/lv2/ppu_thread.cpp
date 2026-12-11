#include <cstdlib>
#include "object.h"
#include <atomic>
#include <climits>
#include "runtime/menu_marker.h"

#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace lv2 {

LV2_SYSCALL(41, _sys_ppu_thread_exit) {
    throw ThreadExit{u64arg(ctx, 0)};
}

LV2_SYSCALL(43, sys_ppu_thread_yield) {
    /* A yield is a preemption, and a preempted child is one the console lets
     * its creator resume from (refs/rpcs3 .../sys_ppu_thread.cpp:610-611: "A
     * preempted thread stays ahead of the caller in the scheduler queue"). */
    guest::open_start_gate(guest::current());
    /* GOWA_YIELD_NOOP=1: diagnostic. sched_yield is 31.9 % of RenderQueue's samples in
     * mode 30 -- 10.8 ms of a 34.3 ms image spent handing the CPU over and taking it
     * back. This measures what that costs; it is not a fix, because a thread that never
     * yields can starve the ones it is handing over to. */
    static const bool yield_noop = std::getenv("GOWA_YIELD_NOOP") != nullptr;
    if (!yield_noop) std::this_thread::yield();
    return CELL_OK;
}

LV2_SYSCALL(44, sys_ppu_thread_join) {
    uint32_t id = u32arg(ctx, 0);
    uint32_t vptr = u32arg(ctx, 1);
    if (id == current_thread_id()) return CELL_EDEADLK;
    auto t = guest::find(id);
    if (!t) return CELL_ESRCH;
    std::unique_lock lk(t->lock);
    if (!t->joinable || t->joined) return CELL_EINVAL;
    t->joined = true;
    if (!t->exited) guest::open_start_gate(guest::current());
    t->cv.wait(lk, [&] { return t->exited; });
    if (vptr) vm::write64(vptr, t->exit_value);
    lk.unlock();
    guest::remove(id);
    return CELL_OK;
}

LV2_SYSCALL(45, sys_ppu_thread_detach) {
    auto t = guest::find(u32arg(ctx, 0));
    if (!t) return CELL_ESRCH;
    std::lock_guard lk(t->lock);
    if (!t->joinable) return CELL_EINVAL;
    if (t->joined) return CELL_EBUSY;
    t->joinable = false;
    return CELL_OK;
}

LV2_SYSCALL(46, sys_ppu_thread_get_join_state) {
    guest::Thread* t = guest::current();
    vm::write32(u32arg(ctx, 0), t && t->joinable ? 1 : 0);
    return CELL_OK;
}

LV2_SYSCALL(47, sys_ppu_thread_set_priority) {
    auto t = guest::find(u32arg(ctx, 0));
    if (!t) return CELL_ESRCH;
    t->prio = s32arg(ctx, 1);
    return CELL_OK;
}

LV2_SYSCALL(48, sys_ppu_thread_get_priority) {
    auto t = guest::find(u32arg(ctx, 0));
    if (!t) return CELL_ESRCH;
    vm::write32(u32arg(ctx, 1), static_cast<uint32_t>(t->prio));
    return CELL_OK;
}

LV2_SYSCALL(49, sys_ppu_thread_get_stack_information) {
    guest::Thread* t = guest::current();
    uint32_t out = u32arg(ctx, 0);
    vm::write32(out, t->stack_addr);
    vm::write32(out + 4, t->stack_size);
    return CELL_OK;
}

LV2_SYSCALL(52, _sys_ppu_thread_create) {
    uint32_t out = u32arg(ctx, 0);
    uint32_t param = u32arg(ctx, 1);
    uint64_t arg = u64arg(ctx, 2);
    uint64_t unk = u64arg(ctx, 3);
    int32_t prio = s32arg(ctx, 4);
    uint32_t stack = u32arg(ctx, 5);
    uint64_t flags = u64arg(ctx, 6);
    uint32_t namep = u32arg(ctx, 7);
    if (!param) return CELL_EFAULT;
    uint32_t entry = vm::read32(param);
    uint32_t tls = vm::read32(param + 4);
    if (!entry) return CELL_EFAULT;
    if (prio < 0 || prio > 3071) return CELL_EINVAL;
    if ((flags & 3) == 3) return CELL_EPERM;
    std::string name = namep ? reinterpret_cast<const char*>(vm::ptr(namep)) : "";
    if (std::getenv("PS3BASE_R29_PROBE") && name.find("settings") != std::string::npos)
        LOG_INFO("r29", "create: param=0x%08x entry=0x%08x arg=0x%llx namep=0x%08x tls=0x%08x",
                 param, entry, (unsigned long long)arg, namep, tls);
    /* PS3BASE_THREAD_ARG_TRACE=1: the first 64 bytes of the structure the thread is handed.
     * Measured need: auto_load reads r29 = [arg + 16] and got 5, where the title expects a
     * pointer -- and the argument address appeared in no log at all, so nothing said whether
     * the port filled it or the title did. This is the same dump that settled sg, cb and ss. */
    if (std::getenv("PS3BASE_THREAD_ARG_TRACE") && arg && arg < 0xC0000000ull &&
        vm::range_mapped(uint32_t(arg), 64)) {
        const uint32_t* w = reinterpret_cast<const uint32_t*>(vm::ptr(uint32_t(arg)));
        LOG_INFO("threadarg", "'%s' arg 0x%llx: %08x %08x %08x %08x %08x %08x %08x %08x", name.c_str(),
                 static_cast<unsigned long long>(arg), w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7]);
        LOG_INFO("threadarg", "'%s' arg 0x%llx: %08x %08x %08x %08x %08x %08x %08x %08x", name.c_str(),
                 static_cast<unsigned long long>(arg), w[8], w[9], w[10], w[11], w[12], w[13], w[14], w[15]);
    }
    auto t = guest::create(name, entry, arg, unk, prio, stack ? stack : 0x4000, tls, (flags & 1) != 0);
    if (!t) return CELL_ENOMEM;
    vm::write64(out, t->id);
    /* The one behavioural marker specific to the main-menu screen, shared with
     * the native reference: the guest creating the friend-list thread. Native
     * creates it when the menu opens. Keyed here so the milestone-3 log line is
     * emitted from a real guest event rather than a screenshot a non-rendering
     * stub can never produce. */
    if (name.find("GetFriendsThreadProc") != std::string::npos)
        g_menu_thread_creations.fetch_add(1);
    if (name.find("thread_options_load") != std::string::npos ||
        name.find("thread_getSavesInfo") != std::string::npos ||
        name.find("thread_readSaveCacheFile") != std::string::npos)
        g_ui_thread_creations.fetch_add(1);
    LOG_INFO("ppu", "_sys_ppu_thread_create '%s' entry 0x%08x arg 0x%llx prio %d stack 0x%x flags 0x%llx -> 0x%x", name.c_str(), entry,
             static_cast<unsigned long long>(arg), prio, stack, static_cast<unsigned long long>(flags), t->id);
    return CELL_OK;
}

LV2_SYSCALL(53, sys_ppu_thread_start) {
    auto t = guest::find(u32arg(ctx, 0));
    if (!t) return CELL_ESRCH;
    /* The creator is the caller, and its priority decides whether this start
     * waits: refs/rpcs3/rpcs3/Emu/Cell/lv2/sys_ppu_thread.cpp:578 makes
     * is_lower_prio = new.is_lower_priority_than(caller), then :608-622 waits
     * for the new thread to start and stop running when it is the higher one.
     * The rule lives in runtime/include/runtime/start_gate.h and is behind the
     * advanced.ppu_start_gate option. */
    guest::Thread* me = guest::current();
    /* Named because it was invisible: the log showed every create and every thread start, but
     * nothing said when start was asked for. A thread that began running before its creator had
     * finished writing the argument structure therefore looked identical to one that began after.
     * That distinction is the whole question for auto_load. */
    LOG_INFO("ppu", "sys_ppu_thread_start 0x%x '%s' (creator 0x%x prio %d)", t->id,
             t->name.c_str(), me ? me->id : 0, me ? me->prio : INT32_MIN);
    guest::start(t, me ? me->prio : INT32_MIN, me ? me->id : 0);
    return CELL_OK;
}

LV2_SYSCALL(56, sys_ppu_thread_rename) {
    auto t = guest::find(u32arg(ctx, 0));
    if (!t) return CELL_ESRCH;
    if (uint32_t p = u32arg(ctx, 1)) t->name = reinterpret_cast<const char*>(vm::ptr(p));
    return CELL_OK;
}

}
