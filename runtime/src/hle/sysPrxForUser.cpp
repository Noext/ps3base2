#include "common.h"
#include "lwmutex_hle.h"

/* sysPrxForUser: the userspace half of the synchronisation primitives.
 *
 * These are NOT the _sys_lwmutex_* syscalls. They take a pointer to a
 * cell_lwmutex structure in guest memory. The table, the ownership rules and
 * the destroy/reap protocol live in lwmutex_hle.h, so tests/lwmutex_hle.cpp
 * drives the identical code rather than a copy of it.
 *
 * The reference documents the trap this title falls into: a mutex that was
 * statically initialised in .data (attribute set, sleep_queue still 0) has never
 * been through the create import. Locking one must serialise the first use
 * rather than fail, which "entry_for" does -- registering on first use.
 */

#include "runtime/thread.h"
#include "runtime/kernel.h"
#include "runtime/loader.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace hle {
namespace lwmutex {

uint32_t me() {
    guest::Thread* t = guest::current();
    return t ? t->id : 0;
}

}  // namespace lwmutex

/* Every import records its caller so PS3BASE_LWMUX_TRACE can name the guest
 * site; the lr is the only thing that ties an operation to its code path. */
HLE_FUNC(sysPrxForUser, sys_lwmutex_lock) {
    hle::lwmutex::caller_lr() = static_cast<uint32_t>(ctx.lr);
    ret(ctx, hle::lwmutex::lock(a32(ctx, 0)));
}

HLE_FUNC(sysPrxForUser, sys_lwmutex_unlock) {
    hle::lwmutex::caller_lr() = static_cast<uint32_t>(ctx.lr);
    ret(ctx, hle::lwmutex::unlock(a32(ctx, 0)));
}

HLE_FUNC(sysPrxForUser, sys_lwmutex_destroy) {
    hle::lwmutex::caller_lr() = static_cast<uint32_t>(ctx.lr);
    ret(ctx, hle::lwmutex::destroy(a32(ctx, 0)));
}

HLE_FUNC(sysPrxForUser, sys_lwmutex_create) {
    ret(ctx, hle::lwmutex::create(a32(ctx, 0), a32(ctx, 1)));
}

HLE_FUNC(sysPrxForUser, sys_lwmutex_trylock) {
    ret(ctx, hle::lwmutex::trylock(a32(ctx, 0)));
}

/* --- Per-thread TLS (sys_ppu_thread_create / sys_initialize_tls) ---------
 * Faithful to RPCS3 sysPrxForUser (sys_ppu_thread_.cpp:17-95,137-150,193):
 * the userspace wrapper allocates one TLS block per thread
 * (ppu_alloc_tls: slot in a 0x40000 area, system area zeroed, the process
 * TLS image copied at +0x30, the .tbss tail zeroed) and passes
 * block+0x7030 in param.tls to syscall 52, which alone sets gpr[13].
 * sys_initialize_tls does the same allocation for the main thread at boot
 * (RPCS3's loader calls it before the entry point, PPUModule.cpp:2902-2907,
 * with the ELF TLS segment addressed/sized from PT_TLS). Exit frees.
 * Written from that behaviour, in this runtime's own structure. */
namespace tlszone {
struct State {
    uint32_t addr = 0;          // TLS image address (s_tls_addr)
    uint32_t file = 0;          // image size
    uint32_t zero = 0;          // memsz - filesz
    uint32_t size = 0;          // memsz + 0x30
    uint32_t area = 0;          // slot area base (alloc + 0x30)
    uint32_t max = 0;           // slots in the area
    std::unique_ptr<std::atomic<bool>[]> map;
    bool ready = false;
};
inline State& st() { static State s; return s; }
inline std::mutex& lk() { static std::mutex m; return m; }

inline uint32_t alloc_block() {
    State& s = st();
    uint32_t addr = 0;
    if (s.ready) {
        for (uint32_t i = 0; i < s.max; i++) {
            if (!s.map[i].load(std::memory_order_relaxed) &&
                !s.map[i].exchange(true, std::memory_order_acq_rel)) {
                addr = s.area + i * s.size;
                break;
            }
        }
    }
    if (!addr && s.size) addr = vm::alloc(vm::Region::Main, s.size, 0x1000);
    if (!addr) return 0;
    std::memset(vm::ptr(addr), 0, 0x30);
    if (s.file && s.addr && vm::range_mapped(s.addr, s.file))
        std::memcpy(vm::ptr(addr + 0x30), vm::ptr(s.addr), s.file);
    if (s.zero) std::memset(vm::ptr(addr + 0x30 + s.file), 0, s.zero);
    return addr;
}

inline void free_block(uint32_t addr) {
    State& s = st();
    if (!addr || !s.ready) return;
    const uint32_t i = (addr - s.area) / s.size;
    if (addr < s.area || i >= s.max || (addr - s.area) % s.size) {
        vm::dealloc(addr);
        return;
    }
    if (!s.map[i].exchange(false, std::memory_order_acq_rel)) {
        LOG_WARN("tls", "ppu_free_tls(0x%08x): deallocation failed", addr);
        return;
    }
}
}  // namespace tlszone

/* Exposed for the boot path (main.cpp): the loader-side allocation RPCS3
 * performs through sys_initialize_tls before the entry point. */
uint32_t tls_initialize_main(uint32_t tls_seg_addr, uint32_t tls_seg_size, uint32_t tls_mem_size) {
    auto& s = tlszone::st();
    std::lock_guard g(tlszone::lk());
    if (s.ready) return 0;
    s.addr = tls_seg_addr;
    s.file = tls_seg_size;
    s.zero = tls_mem_size - tls_seg_size;
    s.size = tls_mem_size + 0x30;
    if (!s.size) return 0;
    uint32_t area = vm::alloc(vm::Region::Main, 0x40000, 0x1000);
    if (!area) return 0;
    s.area = area + 0x30;
    s.max = (0x40000 - 0x30) / s.size;
    s.map = std::make_unique<std::atomic<bool>[]>(s.max ? s.max : 1);
    for (uint32_t i = 0; i < s.max; i++) s.map[i].store(false, std::memory_order_relaxed);
    s.ready = true;
    uint32_t blk = tlszone::alloc_block();
    if (!blk) return 0;
    LOG_INFO("tls", "TLS initialized (addr=0x%08x, size=0x%x, max=%u) main block 0x%08x -> r13 0x%08x",
             s.area - 0x30, s.size, s.max, blk, blk + 0x7030);
    return blk + 0x7030;
}

/* sys_ppu_thread_create(thread_id*, entry, arg, prio, stacksize, flags,
 * threadname): allocate TLS, call syscall 52 with param{entry, tls+0x7030},
 * then syscall 53 to start (unless SYS_PPU_THREAD_CREATE_INTERRUPT=1). */
HLE_FUNC(sysPrxForUser, sys_ppu_thread_create) {
    const uint32_t thread_id = a32(ctx, 0);
    const uint32_t entry = a32(ctx, 1);
    const uint64_t arg = a64(ctx, 2);
    const int32_t prio = s32(ctx, 3);
    const uint32_t stacksize = a32(ctx, 4);
    const uint64_t flags = a64(ctx, 5);
    const uint32_t threadname = a32(ctx, 6);
    const uint32_t tls_addr = tlszone::alloc_block();
    if (!tls_addr) { ret(ctx, CELL_ENOMEM); return; }
    /* Build param{entry, tls} on the guest stack. */
    const uint32_t sp = static_cast<uint32_t>(ctx.gpr[1]) - 16;
    vm::write32(sp, entry);
    vm::write32(sp + 4, tls_addr + 0x7030);
    /* Syscall 52 (_sys_ppu_thread_create) and 53 (start), through the same
     * dispatcher the guest reaches with `sc`: save/restore the argument
     * registers this wrapper owns, exactly as a guest call would. */
    const uint64_t save[8] = {ctx.gpr[3], ctx.gpr[4], ctx.gpr[5], ctx.gpr[6],
                              ctx.gpr[7], ctx.gpr[8], ctx.gpr[9], ctx.gpr[10]};
    const uint64_t lr_save = ctx.lr;
    ctx.gpr[3] = thread_id; ctx.gpr[4] = sp; ctx.gpr[5] = arg; ctx.gpr[6] = 0;
    ctx.gpr[7] = static_cast<uint64_t>(prio); ctx.gpr[8] = stacksize;
    ctx.gpr[9] = flags; ctx.gpr[10] = threadname; ctx.gpr[11] = 52;
    ppu::syscall(ctx, base);
    const int64_t rc52 = static_cast<int64_t>(ctx.gpr[3]);
    if (rc52 != CELL_OK) {
        tlszone::free_block(tls_addr);
        ctx.lr = lr_save;
        for (int i = 0; i < 8; i++) ctx.gpr[3 + i] = save[i];
        ret(ctx, rc52);
        return;
    }
    const uint64_t new_id = vm::read64(thread_id);
    if (!(flags & 1)) {
        ctx.gpr[3] = new_id; ctx.gpr[11] = 53;
        ppu::syscall(ctx, base);
        const int64_t rc53 = static_cast<int64_t>(ctx.gpr[3]);
        ctx.lr = lr_save;
        for (int i = 0; i < 8; i++) ctx.gpr[3 + i] = save[i];
        ret(ctx, rc53);
        return;
    }
    ctx.lr = lr_save;
    for (int i = 0; i < 8; i++) ctx.gpr[3 + i] = save[i];
    ret(ctx, CELL_OK);
}

/* sys_initialize_tls(main_thread_id, tls_seg_addr, tls_seg_size, tls_mem_size):
 * RPCS3's loader calls this before the entry point; a title's crt0 may also
 * call it when gpr[13] is still 0. Allocates the main block and sets r13. */
HLE_FUNC(sysPrxForUser, sys_initialize_tls) {
    if (static_cast<uint32_t>(ctx.gpr[13])) { ret(ctx, 0); return; }
    const uint32_t r13 = tls_initialize_main(a32(ctx, 1), a32(ctx, 2), a32(ctx, 3));
    if (r13) ctx.gpr[13] = r13;
    ret(ctx, 0);
}

/* sys_ppu_thread_exit(val): free this thread's TLS block, then syscall 41. */
HLE_FUNC(sysPrxForUser, sys_ppu_thread_exit) {
    const uint64_t val = a64(ctx, 0);
    const uint32_t r13 = static_cast<uint32_t>(ctx.gpr[13]);
    if (r13) tlszone::free_block(r13 - 0x7030);
    ctx.gpr[3] = val; ctx.gpr[11] = 41;
    ppu::syscall(ctx, base);  // throws ThreadExit; never returns here
}

}  // namespace hle
