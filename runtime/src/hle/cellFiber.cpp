/* cellFiber: PPU fibres, implemented in HLE on real host fibres.
 *
 * WHY THIS IS NOT LLE ANY MORE, with the measurement that forced it:
 *
 * libfiber.sprx is lifted and loads LLE. Every cellFiber import ran LLE and the
 * title reached its own save-prompt screen, and then at 39.5 s it faulted:
 *
 *   crash: signal 11 ... fault 0x...010 (guest 0x10) thread main_thread
 *   crash:   cellFiber import nesting depth on this thread: 2
 *   crash:   guest lr 0x0 r1 0xd0032d30
 *
 * Instrumenting every cellFiber import and keeping the last 512 events in a ring
 * (runtime/src/fibertrace.cpp) named the sequence, verbatim from the log:
 *
 *   t=39.514803 ENTER  cellFiberPpuCreateFiber  r1=0xd0025140 r3=0x165d580 lr=0x0053334c
 *   t=39.514902 LEAVE  cellFiberPpuCreateFiber  r1=0xd0025140 r3=0x0
 *   t=39.514903 ENTER  cellFiberPpuRunFibers    r1=0xd00252e0 r3=0x165d580 lr=0x00533498
 *   t=39.514955 ENTER  cellFiberPpuYield        r1=0xd0032d60 r3=0x1000000720bcbe0
 *   ... SIGSEGV at t=39.537142 with r1=0xd0032d30
 *
 * RunFibers has no LEAVE, nesting depth is 2 (RunFibers + the Yield inside it),
 * and r1 moved off the thread's stack (0xd004f440 on all 24 439 preceding
 * yields) onto 0xd0032d60. CreateFiber received eaStack=0xd0025490 and
 * sizeStack=0xdc70, so the fibre stack spans 0xd0025490..0xd0033100: BOTH r1
 * values are inside it, 0x3d0 and 0x3a0 below its top.
 *
 * So a fibre switch genuinely precedes the crash, and the crash executes on the
 * fibre's own guest stack. The faulting instruction is libfiber's own back-chain
 * epilogue -- ld64(base, gpr[9] + 16) with gpr[9] = 0, where gpr[9] was loaded by
 * ld64(base, gpr[1] + 0), i.e. the OUTERMOST frame of the fibre has no back
 * chain. That frame is laid down by libfiber's context initialiser, which is the
 * code being replaced here: an HLE fibre calls the entry with a back chain that
 * points at itself, so the epilogue is well defined.
 *
 * ABI: field order, sizes, error codes and return-value behaviour are taken from
 * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellFiber.{h,cpp} and
 * refs/jdc-ps3recomp/libs/spurs/cellFiber.{h,c} -- not from memory.
 */
#include "runtime/fiber_stack.h"
#include "common.h"
#include "runtime/host.h"
#include "runtime/log.h"
#include "runtime/memory.h"
#include "runtime/thread.h"

#include <setjmp.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <ucontext.h>
#endif

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <memory>
#include <vector>

namespace hle {

namespace {

/* refs/rpcs3/.../cellFiber.h:6-19. The SPURS base is NOT used here: cellFiber
 * has its own 0x807600xx base. */
constexpr int32_t FIBER_ERROR(int32_t n) { return static_cast<int32_t>(0x80760000u | static_cast<uint32_t>(n)); }
constexpr int32_t CELL_FIBER_ERROR_AGAIN = FIBER_ERROR(0x01);
constexpr int32_t CELL_FIBER_ERROR_INVAL = FIBER_ERROR(0x02);
constexpr int32_t CELL_FIBER_ERROR_NOMEM = FIBER_ERROR(0x04);
constexpr int32_t CELL_FIBER_ERROR_DEADLK = FIBER_ERROR(0x08);
constexpr int32_t CELL_FIBER_ERROR_PERM = FIBER_ERROR(0x09);
constexpr int32_t CELL_FIBER_ERROR_BUSY = FIBER_ERROR(0x0A);
constexpr int32_t CELL_FIBER_ERROR_ABORT = FIBER_ERROR(0x0C);
constexpr int32_t CELL_FIBER_ERROR_STAT = FIBER_ERROR(0x0F);
constexpr int32_t CELL_FIBER_ERROR_ALIGN = FIBER_ERROR(0x10);
constexpr int32_t CELL_FIBER_ERROR_NULL_POINTER = FIBER_ERROR(0x11);
constexpr int32_t CELL_FIBER_ERROR_NOSYSINIT = FIBER_ERROR(0x20);

/* refs/rpcs3/.../cellFiber.h:31-116, the guest-visible sizes. They are the REAL
 * guest layouts because the title allocates these objects itself. */
constexpr uint32_t SCHEDULER_SIZE = 512;
constexpr uint32_t SCHEDULER_ALIGN = 128;
constexpr uint32_t SCHEDULER_ATTR_SIZE = 256;
constexpr uint32_t FIBER_SIZE = 896;
constexpr uint32_t FIBER_ATTR_SIZE = 256;
constexpr uint32_t CONTEXT_SIZE = 640;
constexpr uint32_t CONTEXT_ALIGN = 16;
constexpr uint32_t CONTEXT_ATTR_SIZE = 128;

/* refs/rpcs3/.../cellFiber.cpp:36-40 -- the scheduler attribute's own fields.
 * Everything else in the 256 bytes stays zero. */
constexpr uint32_t SCHED_ATTR_FLAGS = 0x10;
constexpr uint32_t SCHED_ATTR_INTERVAL = 0x14;

enum class State : uint32_t { Free = 0, Ready, Running, Suspended, Terminated };

/* The host stack every fibre runs on.
 *
 * It is a fixed 256 KB because the guest fibre entry runs lifted C++ whose frames
 * live on this stack, and 256 KB is what the previous per-fibre malloc used. The
 * difference is that the memory is now REUSED: a terminating fibre returns its
 * stack to the thread's reserve and the next CreateFiber takes it back.
 *
 * MEASURED why this matters: the previous version malloc'd 256 KB per fibre and
 * freed it only on the getcontext failure path. Three 900 s runs created 5522,
 * 4983 and 5739 fibres, i.e. 1.35 / 1.22 / 1.40 GiB of host stacks that were
 * never freed. */
constexpr size_t FIBER_HOST_STACK = 256 * 1024;

struct Fiber {
    State state = State::Free;
    uint32_t entry = 0;      /* guest function pointer (a code address, not an OPD) */
    uint64_t arg = 0;
    uint32_t stack_lo = 0;   /* the guest stack the TITLE supplied in CreateFiber */
    uint32_t stack_size = 0;
    uint32_t guest_fiber = 0;/* the guest CellFiberPpu object */
    uint32_t priority = 0;
    uint32_t exit_status = 0;/* what the entry returned; JoinFiber reports it */
    char name[32] = {};

    /* The host side. The context is per fibre (it holds the saved registers and
     * the stack pointer of a suspended fibre); the STACK is borrowed from the
     * thread's reserve for the fibre's lifetime and given back when it
     * terminates. */
#ifdef _WIN32
    /* A Win32 fibre: its own stack and its own saved registers, switched with
     * SwitchToFiber. MEASURED NEED: the POSIX path starts a fibre with
     * makecontext, which does not exist here; doing it by hand -- setjmp onto a
     * malloc'd stack -- would leave the TEB's stack bounds and the exception
     * chain describing the old stack, and Windows assumes both.
     * FIBER_FLAG_FLOAT_SWITCH is passed at creation so MXCSR and the x87 control
     * word travel with the fibre: the guest sets rounding modes. */
    void* win_fiber = nullptr;
    void* host_stack = nullptr;   /* unused on Windows: the fibre owns its stack */
#else
    ucontext_t host_ctx{};        /* used ONCE, to enter the fibre on its stack */
    void* host_stack = nullptr;   /* borrowed from ThreadState::stack_pool */
#endif
    ppu::Context guest_ctx{};     /* the guest registers while this fibre is not running */

    /* Every switch AFTER the first goes through this, not through swapcontext.
     *
     * MEASURED why: swapcontext saves and restores the signal mask, which is two
     * sigprocmask syscalls per switch. At the measured 9 098 fibre switches/s
     * that is ~18 000 syscalls/s spent on a mask that never changes -- the
     * runtime does not alter the signal mask across a fibre switch. _setjmp and
     * _longjmp are the same register save/restore WITHOUT the mask, so the
     * syscall disappears.
     *
     * makecontext is still used to ENTER a fibre the first time, because that is
     * what puts the stack pointer on the new stack; it costs once per fibre, not
     * once per switch. */
#ifndef _WIN32
    jmp_buf host_jmp{};
    bool started = false;         /* has the trampoline saved host_jmp yet? */
#endif
};

/* A thread's fibre state.
 *
 * It is held by shared_ptr and never moves. MEASURED why: the previous version
 * kept a std::vector<std::pair<uint32_t, ThreadState>> and handed out
 * &g_threads.back().second; a second guest thread creating fibres reallocates
 * that vector and every ThreadState* already in flight becomes a dangling
 * pointer. RDR only ever creates fibres on one guest thread, so it did not fire
 * here -- but it is a use-after-realloc waiting for any title that does. */
struct ThreadState {
    bool initialized = false;
    bool in_fiber = false;
    int current = -1;
    std::vector<Fiber> fibers;   /* index == guest CellFiberPpu handle, stable */
#ifdef _WIN32
    /* The thread's own fibre, created by ConvertThreadToFiberEx on the first
     * switch: SwitchToFiber needs a fibre to come back to. */
    void* win_scheduler = nullptr;
#else
    ucontext_t scheduler_ctx{};
    jmp_buf scheduler_jmp{};      /* where a yielding fibre returns to */
#endif
    ppu::Context* live_ctx = nullptr;  /* the thread's ctx, so we can save and restore */
    uint32_t scheduler_ea = 0;
    /* Host stacks handed back by terminated fibres, reused by the next
     * CreateFiber. Bounded: a title that creates a burst of fibres keeps at most
     * as many stacks as its high-water mark of live fibres. */
    std::vector<void*> stack_pool;
};

/* One set of fibres per guest thread. A fibre belongs to the thread that created
 * it -- the console's fibres are per-PPU-thread cooperatively scheduled, and a
 * process-wide table would let one thread resume another's fibre. */
std::mutex g_lock;
/* shared_ptr, so a ThreadState never moves: see the comment on ThreadState. */
std::vector<std::pair<uint32_t, std::shared_ptr<ThreadState>>> g_threads;

ThreadState* state_for(uint32_t tid) {
    for (auto& [id, st] : g_threads)
        if (id == tid) return st.get();
    g_threads.emplace_back(tid, std::make_shared<ThreadState>());
    return g_threads.back().second.get();
}

ThreadState* state_for_self() {
    guest::Thread* t = guest::current();
    if (!t) return nullptr;
    std::lock_guard lk(g_lock);
    return state_for(t->id);
}

constexpr uint32_t kFiberStackReserve = 0x1000;  /* the self-referential back chain */

void fiber_trampoline();

/* makecontext takes a void(*)(void); the real entry is the same function. */
void fiber_to_trampoline() { fiber_trampoline(); }

/* Point the guest's r1 at the top of the fibre's own stack with a back chain
 * that is a real, readable address. This is the whole fix: libfiber's lifted
 * epilogue does ld64(base, gpr[9] + 16) where gpr[9] came from the outermost
 * frame's back-chain word, and a zero there is the fault at guest 0x10. A fibre
 * has no caller, so the chain points at itself and the read stays in its stack. */
void prepare_guest_stack(Fiber& f, ppu::Context& c) {
    /* The arithmetic lives in runtime/fiber_stack.h with a test: the reserved area must
     * lie inside the title's buffer. The handler already refuses anything under 0x1000,
     * but that check and this arithmetic were in different places with nothing tying them. */
    const uint32_t sp = fiberstack::sp_of(f.stack_lo, f.stack_size);
    if (!fiberstack::sp_fits(f.stack_lo, f.stack_size)) {
        LOG_WARN("cellFiber", "fibre stack 0x%08x+0x%x cannot hold the reserved area", f.stack_lo, f.stack_size);
        return;
    }
    /* CreateFiber range-checked this same buffer (cellFiber.cpp:465), but the
     * write below happens at RESUME time and nothing re-checks that the title
     * has not unmapped its own stack since. Eight bytes into an unmapped address
     * is exactly the fault this function exists to avoid, so the refusal is the
     * one used above: log, and leave the context alone rather than switch. */
    if (!vm::range_mapped(sp, 8)) {
        LOG_WARN("cellFiber", "fibre stack 0x%08x+0x%x is no longer mapped", f.stack_lo, f.stack_size);
        return;
    }
    c.gpr[1] = sp;
    vm::write64(sp, sp);   /* back chain: a valid pointer, not 0 */
    c.lr = 0;
}

void resume_guest(Fiber& f) {
    /* The guest registers live in the thread's own ppu::Context, and every
     * lifted frame holds a reference to that one object. So a switch saves and
     * restores that object; the host context is what preserves the C++ frames. */
    ThreadState* st = state_for_self();
    if (st && st->live_ctx) *st->live_ctx = f.guest_ctx;
}

void suspend_guest(Fiber& f) {
    ThreadState* st = state_for_self();
    if (st && st->live_ctx) f.guest_ctx = *st->live_ctx;
}

/* Switch from the scheduler into a fibre, and back.
 *
 * First entry into a fibre uses swapcontext once, because makecontext set up its
 * stack and only swapcontext can start it there. Every later entry uses
 * _longjmp into the fibre's saved host_jmp, and every yield uses _longjmp back
 * into the scheduler's. Neither touches the signal mask, so neither is a
 * syscall.
 *
 * The contract: switch_to_fiber returns when the fibre yields or terminates,
 * with the scheduler's registers restored. */
void switch_to_fiber(ThreadState* st, Fiber& f) {
#ifdef _WIN32
    /* FIBER_FLAG_FLOAT_SWITCH on both sides: the scheduler's own fibre is made
     * here, on first use, with the same flag, so a rounding mode the guest set
     * before the switch is still there after it.
     *
     * A terminated fibre is deleted HERE and not in the trampoline: a fibre
     * cannot delete itself, and the switch back is exactly the point where it is
     * no longer running. Deleting it returns its 256 KB instead of keeping it
     * alive for the life of the process. */
    if (!st->win_scheduler) st->win_scheduler = ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH);
    SwitchToFiber(f.win_fiber);
    if (f.state == State::Terminated && f.win_fiber) {
        DeleteFiber(f.win_fiber);
        f.win_fiber = nullptr;
    }
#else
    /* st->scheduler_jmp must be valid BEFORE the fibre can yield, on the first
     * entry as well as later ones. MEASURED: the first version only set it on the
     * non-first path, so the very first Yield did _longjmp into an uninitialised
     * jmp_buf and the process died at the first CreateFiber (exit -11 at 118.8 s,
     * right after "HLE CreateFiber #0"). */
    if (_setjmp(st->scheduler_jmp) == 0) {
        if (!f.started) {
            /* First run: enter on the fibre's own stack. makecontext set it up,
             * and only swapcontext can start it there. The fibre's first yield
             * leaves through _longjmp(scheduler_jmp), so this call does not
             * return on that path -- the scheduler resumes at the _setjmp above. */
            swapcontext(&st->scheduler_ctx, &f.host_ctx);
        } else {
            _longjmp(f.host_jmp, 1);
        }
    }
#endif
    /* Reached when a fibre yielded or terminated and resumed us. */
}

/* Called from inside a fibre to give control back to the scheduler.
 *
 * NOT [[noreturn]]: it RETURNS when the scheduler resumes this fibre. Marking it
 * noreturn made the compiler warn "should not return" and would have let it
 * optimise away the code after the call -- the yield would have looked like the
 * end of the fibre. */
void yield_to_scheduler(ThreadState* st, Fiber& f) {
#ifdef _WIN32
    (void)f;
    SwitchToFiber(st->win_scheduler);
    /* SwitchToFiber came back here: the scheduler resumed this fibre. */
#else
    if (_setjmp(f.host_jmp) == 0) {
        _longjmp(st->scheduler_jmp, 1);
    }
    /* _longjmp came back here: the scheduler resumed this fibre. */
#endif
}

void fiber_trampoline() {
    ThreadState* st = state_for_self();
    if (!st || st->current < 0) return;
    Fiber& f = st->fibers[static_cast<size_t>(st->current)];
    f.state = State::Running;
#ifndef _WIN32
    /* From here on this fibre can be suspended and resumed: the save point is
     * taken before the guest entry runs, so a yield resumes INSIDE the guest
     * call chain with the C++ frames on this stack intact. On Windows the save
     * point IS the fibre: SwitchToFiber restores this stack, so no setjmp is
     * needed and there is no "first entry" case to tell apart. */
    if (_setjmp(f.host_jmp) != 0) {
        /* resumed after a yield: fall through into the guest code below */
    }
    f.started = true;
#endif
    if (st->live_ctx) {
        prepare_guest_stack(f, *st->live_ctx);
        st->live_ctx->gpr[3] = f.arg;
        /* The entry is an OPD, NOT a code address. Measured: the title passes
         * entry=0x01385418, whose two words are 0x00b5294c 0x0139ebb0 -- code and
         * TOC -- and calling it as code aborted with
         *   ppu: unknown indirect target 0x01385418 -- (no lifted code)
         * Both call_opd and the OPD layout are the established ones here. */
        guest::call_opd(*st->live_ctx, vm::g_base, f.entry);
        f.exit_status = static_cast<uint32_t>(st->live_ctx->gpr[3]);
    }
    f.state = State::Terminated;
    st->in_fiber = false;
    st->current = -1;
#ifndef _WIN32
    /* The fibre is done with its host stack. Give it back to the thread's
     * reserve so the next CreateFiber reuses it instead of allocating 256 KB.
     * This is the fix for the leak: the old code never freed it at all. */
    if (f.host_stack) {
        st->stack_pool.push_back(f.host_stack);
        f.host_stack = nullptr;
    }
    /* Return to the scheduler with the syscall-free switch. The fibre is
     * Terminated, so nothing will resume this host_jmp again. */
    _longjmp(st->scheduler_jmp, 1);
#else
    /* The fibre owns its stack, and a fibre cannot delete itself: the scheduler
     * deletes it on the way back (see switch_to_fiber). */
    SwitchToFiber(st->win_scheduler);
#endif
    std::abort();   /* not reached */
}

bool hle_enabled() {
    /* Default ON: the LLE path was measured to fault on the fibre's own frame at
     * 39.5 s (see the header). GOWA_FIBER_HLE=0 restores LLE libfiber, which is
     * what an A/B needs. */
    static const bool on = [] {
        const char* e = std::getenv("GOWA_FIBER_HLE");
        return !(e && *e && std::string(e) == "0");
    }();
    return on;
}

/* The guest address of a CellFiberPpu handle is the INDEX of the fibre: the
 * title never dereferences the CellFiberPpu object itself (it is 896 opaque
 * bytes, refs/rpcs3/.../cellFiber.h:53-58), so the handle is our own token. */
bool valid_handle(const ThreadState& st, uint32_t h) { return h < st.fibers.size(); }

}  // namespace

/* ------------------------------------------------------------------------- */

HLE_FUNC(cellFiber, _cellFiberPpuInitialize) {
    ThreadState* st = state_for_self();
    if (!st) return ret(ctx, CELL_FIBER_ERROR_NOSYSINIT);
    st->initialized = true;
    st->live_ctx = &ctx;
    LOG_INFO("cellFiber", "HLE _cellFiberPpuInitialize -> CELL_OK");
    ret(ctx, 0);
}

HLE_FUNC(cellFiber, _cellFiberPpuSchedulerAttributeInitialize) {
    const uint32_t attr = a32(ctx, 0);
    if (!attr) return ret(ctx, CELL_FIBER_ERROR_NULL_POINTER);
    /* The ALIGNMENT is the ATTRIBUTE's own (alignas(8), refs/rpcs3/.../cellFiber.h:33),
     * not the scheduler's 128. Checking 128 here rejected the title's real call:
     * it passes attr=0xd004f950, which is 8-aligned and not 128-aligned, and the
     * title reacted to 0x80760010 with "[FATAL] ... failed" and process_exit(1). */
    if (attr & 7) return ret(ctx, CELL_FIBER_ERROR_ALIGN);
    if (!vm::range_mapped(attr, SCHEDULER_ATTR_SIZE)) return ret(ctx, CELL_FIBER_ERROR_PERM);
    for (uint32_t o = 0; o < SCHEDULER_ATTR_SIZE; o += 8) vm::write64(attr + o, 0);
    /* refs/rpcs3/.../cellFiber.cpp:52-58: flags false, interval 0. */
    ret(ctx, 0);
}

HLE_FUNC(cellFiber, _cellFiberPpuAttributeInitialize) {
    const uint32_t attr = a32(ctx, 0);
    if (!attr) return ret(ctx, CELL_FIBER_ERROR_NULL_POINTER);
    if (attr & 7) return ret(ctx, CELL_FIBER_ERROR_ALIGN);
    if (!vm::range_mapped(attr, FIBER_ATTR_SIZE)) return ret(ctx, CELL_FIBER_ERROR_PERM);
    for (uint32_t o = 0; o < FIBER_ATTR_SIZE; o += 8) vm::write64(attr + o, 0);
    ret(ctx, 0);
}

HLE_FUNC(cellFiber, _cellFiberPpuContextAttributeInitialize) {
    const uint32_t attr = a32(ctx, 0);
    if (!attr) return ret(ctx, CELL_FIBER_ERROR_NULL_POINTER);
    if (attr & 7) return ret(ctx, CELL_FIBER_ERROR_ALIGN);
    if (!vm::range_mapped(attr, CONTEXT_ATTR_SIZE)) return ret(ctx, CELL_FIBER_ERROR_PERM);
    for (uint32_t o = 0; o < CONTEXT_ATTR_SIZE; o += 8) vm::write64(attr + o, 0);
    ret(ctx, 0);
}

HLE_FUNC(cellFiber, cellFiberPpuInitializeScheduler) {
    const uint32_t scheduler = a32(ctx, 0);
    if (!scheduler) return ret(ctx, CELL_FIBER_ERROR_NULL_POINTER);
    if (scheduler & (SCHEDULER_ALIGN - 1)) return ret(ctx, CELL_FIBER_ERROR_ALIGN);
    if (!vm::range_mapped(scheduler, SCHEDULER_SIZE)) return ret(ctx, CELL_FIBER_ERROR_PERM);
    ThreadState* st = state_for_self();
    if (!st) return ret(ctx, CELL_FIBER_ERROR_NOSYSINIT);
    st->scheduler_ea = scheduler;
    st->live_ctx = &ctx;
    LOG_INFO("cellFiber", "HLE InitializeScheduler(0x%08x) -> CELL_OK", scheduler);
    ret(ctx, 0);
}

HLE_FUNC(cellFiber, cellFiberPpuFinalizeScheduler) {
    const uint32_t scheduler = a32(ctx, 0);
    if (!scheduler) return ret(ctx, CELL_FIBER_ERROR_NULL_POINTER);
    if (scheduler & (SCHEDULER_ALIGN - 1)) return ret(ctx, CELL_FIBER_ERROR_ALIGN);
    ret(ctx, 0);
}

/* cellFiberPpuCreateFiber(scheduler, fiber, entry, arg, priority, eaStack,
 * sizeStack, attr) -- refs/rpcs3/.../cellFiber.cpp:156. The argument order was
 * checked against the measured call, not assumed:
 *
 *   cellFiberPpuCreateFiber(0x165d580, 0xd0033100, 0x1385418, 0x73041300, 0x0,
 *                           0xd0025490, 0xdc70, 0xd00251b0)
 *   scheduler    fiber        entry      arg        prio eaStack    size  attr
 */
HLE_FUNC(cellFiber, cellFiberPpuCreateFiber) {
    const uint32_t scheduler = a32(ctx, 0);
    const uint32_t fiber_ea = a32(ctx, 1);
    const uint32_t entry = a32(ctx, 2);
    const uint64_t arg = a64(ctx, 3);
    const uint32_t priority = a32(ctx, 4);
    const uint32_t ea_stack = a32(ctx, 5);
    const uint32_t size_stack = a32(ctx, 6);
    if (!scheduler || !fiber_ea || !entry || !ea_stack) return ret(ctx, CELL_FIBER_ERROR_NULL_POINTER);
    if ((scheduler & (SCHEDULER_ALIGN - 1)) || (fiber_ea & (SCHEDULER_ALIGN - 1))) return ret(ctx, CELL_FIBER_ERROR_ALIGN);
    if (priority > 3) return ret(ctx, CELL_FIBER_ERROR_INVAL);
    if (!vm::range_mapped(ea_stack, size_stack)) {
        LOG_WARN("cellFiber", "CreateFiber: guest stack 0x%08x+0x%x is not mapped", ea_stack, size_stack);
        return ret(ctx, CELL_FIBER_ERROR_PERM);
    }
    if (size_stack < 0x1000) return ret(ctx, CELL_FIBER_ERROR_NOMEM);

    ThreadState* st = state_for_self();
    if (!st) return ret(ctx, CELL_FIBER_ERROR_NOSYSINIT);
    std::lock_guard lk(g_lock);

    uint32_t handle = 0;
    while (handle < st->fibers.size() && st->fibers[handle].state != State::Free) handle++;
    if (handle == st->fibers.size()) st->fibers.emplace_back();
    Fiber& f = st->fibers[handle];
    f = Fiber{};
    f.state = State::Ready;
    f.entry = entry;
    f.arg = arg;
    f.stack_lo = ea_stack;
    f.stack_size = size_stack;
    f.guest_fiber = fiber_ea;
    f.priority = priority;

#ifdef _WIN32
    /* CreateFiberEx allocates and commits the stack itself, so the thread's pool
     * of host stacks is not used on Windows: a terminated fibre is deleted by
     * the scheduler, outside the fibre, which returns the same memory to the
     * heap.
     *
     * The trampoline takes no arguments: it reads st->current, which RunFibers
     * sets immediately before switching. Passing the index would need it split
     * into an integer-sized pointer and is one more place to get wrong. */
    f.win_fiber = CreateFiberEx(0, FIBER_HOST_STACK, FIBER_FLAG_FLOAT_SWITCH,
                                reinterpret_cast<LPFIBER_START_ROUTINE>(&fiber_trampoline), nullptr);
    if (!f.win_fiber) return ret(ctx, CELL_FIBER_ERROR_NOMEM);
#else
    /* Take a stack from the thread's reserve, or allocate one on first use. The
     * pool is what makes this reuse rather than leak: a terminated fibre gives
     * its stack back (release_fiber_stack), and the next CreateFiber takes it. */
    if (!st->stack_pool.empty()) {
        f.host_stack = st->stack_pool.back();
        st->stack_pool.pop_back();
    } else {
        f.host_stack = std::malloc(FIBER_HOST_STACK);
    }
    if (!f.host_stack) return ret(ctx, CELL_FIBER_ERROR_NOMEM);
    if (getcontext(&f.host_ctx) != 0) {
        st->stack_pool.push_back(f.host_stack);
        f.host_stack = nullptr;
        return ret(ctx, CELL_FIBER_ERROR_NOMEM);
    }
    f.host_ctx.uc_stack.ss_sp = f.host_stack;
    f.host_ctx.uc_stack.ss_size = FIBER_HOST_STACK;
    f.host_ctx.uc_link = nullptr;
    /* The trampoline takes no arguments: it reads st->current, which RunFibers
     * sets immediately before switching. Passing the index through makecontext
     * would need it split into ints and is one more place to get wrong. */
    makecontext(&f.host_ctx, fiber_to_trampoline, 0);
#endif

    if (!vm::range_mapped(fiber_ea, 4)) return ret(ctx, -1);
    vm::write32(fiber_ea, handle);
    LOG_INFO("cellFiber", "HLE CreateFiber #%u entry=0x%08x arg=0x%llx stack=0x%08x+0x%x prio=%u -> CELL_OK",
             handle, entry, static_cast<unsigned long long>(arg), ea_stack, size_stack, priority);
    ret(ctx, 0);
}

HLE_FUNC(cellFiber, cellFiberPpuDeleteFiber) {
    LOG_WARN("cellFiber", "DeleteFiber is not implemented");
    ret(ctx, CELL_FIBER_ERROR_INVAL);
}

/* Run one round-robin pass of the scheduler: run every Ready or Suspended
 * fibre until it yields or terminates. Returns the number of switches.
 *
 * This is the body RunFibers and JoinFiber share. The real library's JoinFiber
 * does exactly this while it waits (see below), so the two must not drift. */
static uint32_t run_runnable_fibers(ThreadState* st, ppu::Context& ctx, bool& stopped_at_guard) {
    uint32_t ran = 0;
    stopped_at_guard = false;
    for (;;) {
        int pick = -1;
        {
            std::lock_guard lk(g_lock);
            for (size_t i = 0; i < st->fibers.size(); i++) {
                if (st->fibers[i].state == State::Ready || st->fibers[i].state == State::Suspended) {
                    pick = static_cast<int>(i);
                    break;
                }
            }
        }
        if (pick < 0) break;
        Fiber& f = st->fibers[static_cast<size_t>(pick)];
        f.state = State::Running;
        st->current = pick;
        st->in_fiber = true;
        /* The SCHEDULER's registers must survive the switch. MEASURED: without
         * this save/restore the title carried on after RunFibers with
         * r1=0xd0033070, i.e. still on the FIBRE's stack, and faulted at guest
         * 0x400 in its own code. */
        const ppu::Context scheduler_ctx = ctx;
        f.guest_ctx = ctx;
        /* switch_to_fiber: swapcontext on the FIRST entry (it has to start the
         * fibre on its own stack), _longjmp on every later one. The difference is
         * the two sigprocmask syscalls swapcontext makes, and at 9 098 switches/s
         * that is ~18 000 syscalls/s for a mask that never changes. */
        switch_to_fiber(st, f);
        ctx = scheduler_ctx;
        st->current = -1;
        st->in_fiber = false;
        if (f.state != State::Terminated) f.state = State::Suspended;
        ran++;
        if (ran > 100000) {
            stopped_at_guard = true;
            break;
        }
    }
    return ran;
}

/* cellFiberPpuJoinFiber(fiber, status) -- the real library's behaviour, read
 * from the LIFTED code, not from memory.
 *
 * The export's stub is 0x3600e940, an .opd whose first word is the code address
 * 0x36003574 (out-rdr/ppu/libfiber_000.cpp, f_36003574_body). That body is not a
 * validate-and-return: it polls the fibre's state word at +772 in a loop
 * (L_36003704), and only when that word says terminated does it read the exit
 * status from +792 and store it to the caller's *status:
 *
 *     L_36003704:
 *         lwz   r0, 772(r30)        ; the fibre's state
 *         cmpwi r0, 0
 *         beq   L_36003a34          ; terminated -> fall out of the loop
 *         ...
 *         b     L_36003704          ; otherwise run and poll again
 *     L_36003854:
 *         lwz   r0, 792(r30)        ; the real exit status
 *         stw   r0, 0(r31)          ; *status = it
 *         stw   r9, 0(r30)          ; clear the fibre's state
 *
 * So the console BLOCKS here, running the other fibres while it waits. Our
 * previous version returned CELL_OK immediately with f.exit_status even when the
 * fibre had never run -- the log said so 20 times in three 900 s runs
 * ("JoinFiber #N: still in state 3 (not yet terminated)"), and the title then
 * proceeded as if the work were done.
 *
 * The wait is bounded by the same guard RunFibers uses, so a fibre that never
 * terminates cannot hang the process; when the guard trips we say so and return
 * the status we have, which is the honest answer at that point. */
HLE_FUNC(cellFiber, cellFiberPpuJoinFiber) {
    const uint32_t fiber_ea = a32(ctx, 0);
    const uint32_t status_ea = a32(ctx, 1);
    if (!fiber_ea || !status_ea) return ret(ctx, CELL_FIBER_ERROR_NULL_POINTER);
    if (fiber_ea & (SCHEDULER_ALIGN - 1)) return ret(ctx, CELL_FIBER_ERROR_ALIGN);
    ThreadState* st = state_for_self();
    if (st) {
        uint32_t handle = 0;
        {
            std::lock_guard lk(g_lock);
            handle = vm::range_mapped(fiber_ea, 4) ? vm::read32(fiber_ea) : 0;
            if (!valid_handle(*st, handle) || st->fibers[handle].state == State::Free) handle = 0xFFFFFFFFu;
        }
        if (handle != 0xFFFFFFFFu) {
            /* Wait the way the real code waits: run the other fibres, re-check. */
            uint32_t passes = 0;
            bool guard = false;
            for (;;) {
                {
                    std::lock_guard lk(g_lock);
                    if (st->fibers[handle].state == State::Terminated) break;
                }
                st->live_ctx = &ctx;
                run_runnable_fibers(st, ctx, guard);
                passes++;
                if (guard) {
                    LOG_WARN("cellFiber",
                             "JoinFiber #%u: the fibre did not terminate after %u passes; "
                             "returning the status it has", handle, passes);
                    break;
                }
                bool any_runnable = false;
                {
                    std::lock_guard lk(g_lock);
                    for (const Fiber& f : st->fibers) {
                        if (f.state == State::Ready || f.state == State::Suspended) { any_runnable = true; break; }
                    }
                }
                /* Nothing left that could ever terminate it: stop rather than spin. */
                if (!any_runnable) break;
            }
            uint32_t status = 0;
            {
                std::lock_guard lk(g_lock);
                status = st->fibers[handle].exit_status;
            }
            if (vm::range_mapped(status_ea, 4)) vm::write32(status_ea, status);
            LOG_INFO("cellFiber", "HLE JoinFiber #%u -> status 0x%x after %u pass(es), CELL_OK",
                     handle, status, passes);
            return ret(ctx, 0);
        }
    }
    /* No write before the refusal: a caller that ignores the code would read a
     * status of 0 and take it for success (audit/fiber-tests.md E5). */
    LOG_WARN("cellFiber", "JoinFiber on an unknown handle (fiber=0x%08x)", fiber_ea);
    ret(ctx, CELL_FIBER_ERROR_INVAL);
}

/* cellFiberPpuYield: inside a fibre, give the CPU back to the scheduler.
 *
 * The two refusals are DIFFERENT and the real library distinguishes them. Read
 * from the lifted code (stub 0x3600e930 -> code 0x360033dc,
 * out-rdr/ppu/libfiber_000.cpp f_360033dc_body):
 *
 *     lwz  r11, -32712(r2)      ; the per-thread fibre context
 *     lwz  r9,  0(r11)          ; its current fibre, -1 when there is none
 *     cmpwi r9, -1
 *     addi r0, r10, 32
 *     beq  ...                  ; -> returns 0x80760020 NOSYSINIT
 *     ...
 *     li   r3, 0x80760009       ; PERM, when the derived pointer is zero
 *
 * So "no scheduler on this thread" is NOSYSINIT (0x80760020) and "scheduler, but
 * this thread is not in a fibre" is PERM (0x80760009). Our previous version
 * returned PERM for both, which is a false report of state: the title cannot
 * tell a torn-down scheduler from a plain yield outside a fibre.
 *
 * The PERM arm is not a guess about the title's expectations -- it is what LLE
 * libfiber returned on all 24 439 calls the title made before any fibre
 * existed, so the title already handles it. */
HLE_FUNC(cellFiber, cellFiberPpuYield) {
    ThreadState* st = state_for_self();
    if (!st || !st->initialized) return ret(ctx, CELL_FIBER_ERROR_NOSYSINIT);
    if (st->current < 0) return ret(ctx, CELL_FIBER_ERROR_PERM);
    Fiber& f = st->fibers[static_cast<size_t>(st->current)];
    f.state = State::Suspended;
    suspend_guest(f);
    const int prev = st->current;
    st->current = -1;
    st->in_fiber = false;
    /* The fibre's registers are saved in f.guest_ctx; the scheduler resumes on
     * its own. Restore our own registers on the way back in, exactly as
     * RunFibers does, so the scheduler's r1 is its own. */
    const ppu::Context fibre_ctx = ctx;
    yield_to_scheduler(st, f);
    ctx = fibre_ctx;
    st->current = prev;
    st->in_fiber = true;
    f.state = State::Running;
    ret(ctx, 0);
}

/* cellFiberPpuRunFibers(scheduler): run every Ready fibre to completion or to a
 * yield, round-robin, and return when none is runnable. */
HLE_FUNC(cellFiber, cellFiberPpuRunFibers) {
    const uint32_t scheduler = a32(ctx, 0);
    if (!scheduler) return ret(ctx, CELL_FIBER_ERROR_NULL_POINTER);
    if (scheduler & (SCHEDULER_ALIGN - 1)) return ret(ctx, CELL_FIBER_ERROR_ALIGN);
    ThreadState* st = state_for_self();
    if (!st) return ret(ctx, CELL_FIBER_ERROR_NOSYSINIT);
    st->initialized = true;
    st->live_ctx = &ctx;

    bool guard = false;
    const uint32_t ran = run_runnable_fibers(st, ctx, guard);
    if (guard) {
        LOG_WARN("cellFiber", "RunFibers: 100000 switches without finishing; stopping");
    }
    LOG_INFO("cellFiber", "HLE RunFibers(0x%08x) ran %u fibre switch(es) -> CELL_OK", scheduler, ran);
    ret(ctx, 0);
}

/* The remaining exports answer the console's refusals rather than a fake success
 * (AGENTS.md, "Never a fake success"): they are named in the log and return the
 * error the state implies. */
HLE_FUNC(cellFiber, cellFiberPpuExit) {
    ThreadState* st = state_for_self();
    if (!st || st->current < 0) return ret(ctx, CELL_FIBER_ERROR_PERM);
    Fiber& f = st->fibers[static_cast<size_t>(st->current)];
    f.state = State::Terminated;
    st->current = -1;
    st->in_fiber = false;
#ifdef _WIN32
    /* The scheduler deletes the fibre on the way back (switch_to_fiber); its
     * stack is the fibre's own, so there is nothing to pool here. */
    (void)f;
    SwitchToFiber(st->win_scheduler);
#else
    /* Exit is the last thing this fibre does; give its stack back first. */
    if (f.host_stack) {
        st->stack_pool.push_back(f.host_stack);
        f.host_stack = nullptr;
    }
    _longjmp(st->scheduler_jmp, 1);
#endif
    ret(ctx, 0);
}

HLE_FUNC(cellFiber, cellFiberPpuSelf) {
    ret(ctx, 0);   /* "zero for simple PPU thread" -- refs/rpcs3/.../cellFiber.cpp:221 */
}

HLE_FUNC(cellFiber, cellFiberPpuGetScheduler) {
    ThreadState* st = state_for_self();
    const uint32_t fiber_ea = a32(ctx, 0);
    const uint32_t out = a32(ctx, 1);
    if (!fiber_ea || !out) return ret(ctx, CELL_FIBER_ERROR_NULL_POINTER);
    /* CellFiberPpu is alignas(128): an unaligned handle is ALIGN, and nothing is
     * written (cellFiber.cpp:272-275). */
    if (fiber_ea & 0x7f) return ret(ctx, CELL_FIBER_ERROR_ALIGN);
    if (!vm::range_mapped(out, 4)) return ret(ctx, CELL_FIBER_ERROR_PERM);
    vm::write32(out, st ? st->scheduler_ea : 0);
    ret(ctx, 0);
}

HLE_FUNC(cellFiber, cellFiberPpuSetPriority) {
    const uint32_t priority = a32(ctx, 0);
    if (priority > 3) return ret(ctx, CELL_FIBER_ERROR_INVAL);
    ret(ctx, 0);
}

/* These four used to be a bare `ret(ctx, 0)`, which is the fake success
 * AGENTS.md forbids: CELL_OK from something that did not run tells the caller its
 * state was created when it was not. RDR does not call any of them in the three
 * measured 900 s runs, so an explicit refusal costs nothing and is honest. */
HLE_FUNC(cellFiber, cellFiberPpuCheckStackLimit) {
    LOG_WARN("cellFiber", "CheckStackLimit is not implemented");
    ret(ctx, CELL_FIBER_ERROR_INVAL);
}

/* cellFiberPpuSendSignal(fiber, numWorker) -- cellFiber.cpp:227-243. Null is
 * NULL_POINTER, an unaligned CellFiberPpu is ALIGN (its alignas is 128), and
 * otherwise CELL_OK. It was refused with INVAL, which is a code this call does
 * not produce: it told the caller its argument was malformed. */
HLE_FUNC(cellFiber, cellFiberPpuSendSignal) {
    const uint32_t fiber_ea = a32(ctx, 0);
    if (!fiber_ea) return ret(ctx, CELL_FIBER_ERROR_NULL_POINTER);
    if (fiber_ea & 0x7f) return ret(ctx, CELL_FIBER_ERROR_ALIGN);
    ret(ctx, 0);
}

/* cellFiberPpuWaitSignal() -- :244-249: CELL_OK. This is the ONE refusal of the
 * block that libspurs_jq (embedded by rc2 and gta) imports, so a title branching
 * on CELL_FIBER_ERROR_* was taking its error path (audit/fiber-tests.md E2). */
HLE_FUNC(cellFiber, cellFiberPpuWaitSignal) {
    LOG_INFO("cellFiber", "WaitSignal -> CELL_OK (no signal to wait for)");
    ret(ctx, 0);
}

/* cellFiberPpuWaitFlag(flag, value) -- :251-261: NULL_POINTER on a null flag,
 * CELL_OK otherwise. The flag is read by the console's scheduler; ours has
 * nothing to block on, and CELL_OK is what the reference answers. */
HLE_FUNC(cellFiber, cellFiberPpuWaitFlag) {
    const uint32_t flag = a32(ctx, 0);
    if (!flag) return ret(ctx, CELL_FIBER_ERROR_NULL_POINTER);
    ret(ctx, 0);
}

/* The context-scheduler surface. These are the entries the title never called in
 * the measured run (the census in RESULTS-P3.md lists exactly four imports), so
 * rather than a guess they refuse explicitly. */
HLE_FUNC(cellFiber, cellFiberPpuContextInitialize) {
    LOG_WARN("cellFiber", "ContextInitialize is not implemented");
    ret(ctx, CELL_FIBER_ERROR_INVAL);
}
HLE_FUNC(cellFiber, cellFiberPpuContextFinalize) {
    LOG_WARN("cellFiber", "ContextFinalize is not implemented");
    ret(ctx, CELL_FIBER_ERROR_INVAL);
}
HLE_FUNC(cellFiber, cellFiberPpuContextRun) {
    LOG_WARN("cellFiber", "ContextRun is not implemented");
    ret(ctx, CELL_FIBER_ERROR_INVAL);
}
HLE_FUNC(cellFiber, cellFiberPpuContextSwitch) {
    LOG_WARN("cellFiber", "ContextSwitch is not implemented");
    ret(ctx, CELL_FIBER_ERROR_INVAL);
}
/* cellFiberPpuContextSelf() -- :387-392 returns vm::null, and the export's
 * return type is a POINTER: answering an error code made the caller dereference
 * 0xFFFFFFFF80760002 (audit/fiber-tests.md E4). cellFiberPpuSelf already does
 * this correctly. */
HLE_FUNC(cellFiber, cellFiberPpuContextSelf) {
    ret(ctx, 0);
}
HLE_FUNC(cellFiber, cellFiberPpuContextReturnToThread) {
    LOG_WARN("cellFiber", "ContextReturnToThread is not implemented");
    ret(ctx, CELL_FIBER_ERROR_INVAL);
}
HLE_FUNC(cellFiber, cellFiberPpuContextCheckStackLimit) {
    LOG_WARN("cellFiber", "ContextCheckStackLimit is not implemented");
    ret(ctx, CELL_FIBER_ERROR_INVAL);
}
HLE_FUNC(cellFiber, cellFiberPpuContextRunScheduler) {
    LOG_WARN("cellFiber", "ContextRunScheduler is not implemented");
    ret(ctx, CELL_FIBER_ERROR_INVAL);
}
HLE_FUNC(cellFiber, cellFiberPpuContextEnterScheduler) {
    LOG_WARN("cellFiber", "ContextEnterScheduler is not implemented");
    ret(ctx, CELL_FIBER_ERROR_INVAL);
}

static ModuleOverride g_fiber_override("libfiber.sprx", hle_enabled);

}  // namespace hle

/* --- the 19 exports this runtime does not implement ----------------------
 * Fiche docs/conformite/scan/fiber-exports.json. They used to fall through to
 * the unresolved branch, which answers r3 = 0 (CELL_OK) with the caller's
 * structure untouched and a single log for the whole process -- a success for
 * something that never ran. CELL_ENOSYS (0x80010003) is the honest answer, not
 * a member of the fiber error space: inventing one would be the E4 mistake the
 * cellSpurs audit already recorded. ONE export is NOT refused:
 * _cellFiberPpuUtilWorkerControlAttributeInitialize writes the 384-byte
 * defaults -- and it now has a body: the earlier version of this comment said the
 * body "already exists three times" while the export actually fell through to
 * the unresolved branch, which is the fake success this block was written to
 * remove (audit/fiber-tests.md E1). cellFiberPpuHasRunnableFiber IS refused
 * here: it is computable on our
 * own table (State::Ready/Suspended), and implementing it is the next step --
 * not a correction of this block (audit/fiber-refusals.md). */
namespace {
constexpr int32_t FIBER_ENOSYS = static_cast<int32_t>(0x80010003);
}

#define FIBER_REFUSAL(export)                                                  \
    static void fiber_refuse_##export(ppu::Context& c, uint8_t*) {             \
        LOG_WARN("cellFiber", #export ": not implemented -> CELL_ENOSYS");     \
        hle::ret(c, FIBER_ENOSYS);                                                  \
    }                                                                          \
    static hle::Reg fiber_reg_##export("cellFiber", #export, fiber_refuse_##export)

/* _cellFiberPpuUtilWorkerControlAttributeInitialize(attr, sdkVersion) --
 * cellFiber.cpp:500-520. The block below used to say this body "already exists
 * three times"; it existed zero times, so the export fell through to the
 * unresolved branch and answered CELL_OK with the 384-byte attribute untouched
 * (audit/fiber-tests.md E1). CellFiberPpuUtilWorkerControlAttribute is 384 bytes
 * with alignas(8) (cellFiber.h:109-116), and every field it defaults is zero. */
HLE_FUNC(cellFiber, _cellFiberPpuUtilWorkerControlAttributeInitialize) {
    const uint32_t attr = hle::a32(ctx, 0);
    if (!attr) return hle::ret(ctx, hle::CELL_FIBER_ERROR_NULL_POINTER);
    if (attr & 0x7) return hle::ret(ctx, hle::CELL_FIBER_ERROR_ALIGN);
    if (!vm::range_mapped(attr, 384)) return hle::ret(ctx, hle::CELL_FIBER_ERROR_PERM);
    pgw::fill(attr, 0, 384);
    hle::ret(ctx, 0);
}

FIBER_REFUSAL(cellFiberPpuUtilWorkerControlRunFibers);
FIBER_REFUSAL(cellFiberPpuUtilWorkerControlInitialize);
FIBER_REFUSAL(cellFiberPpuUtilWorkerControlSetPollingMode);
FIBER_REFUSAL(cellFiberPpuUtilWorkerControlJoinFiber);
FIBER_REFUSAL(cellFiberPpuUtilWorkerControlDisconnectEventQueue);
FIBER_REFUSAL(cellFiberPpuUtilWorkerControlSendSignal);
FIBER_REFUSAL(cellFiberPpuUtilWorkerControlConnectEventQueueToSpurs);
FIBER_REFUSAL(cellFiberPpuUtilWorkerControlFinalize);
FIBER_REFUSAL(cellFiberPpuUtilWorkerControlWakeup);
FIBER_REFUSAL(cellFiberPpuUtilWorkerControlCreateFiber);
FIBER_REFUSAL(cellFiberPpuUtilWorkerControlShutdown);
FIBER_REFUSAL(cellFiberPpuUtilWorkerControlCheckFlags);
FIBER_REFUSAL(cellFiberPpuUtilWorkerControlInitializeWithAttribute);
FIBER_REFUSAL(cellFiberPpuSchedulerTraceInitialize);
FIBER_REFUSAL(cellFiberPpuSchedulerTraceStart);
FIBER_REFUSAL(cellFiberPpuSchedulerTraceStop);
FIBER_REFUSAL(cellFiberPpuSchedulerTraceFinalize);
FIBER_REFUSAL(cellFiberPpuHasRunnableFiber);
FIBER_REFUSAL(cellFiberPpuCheckFlags);
