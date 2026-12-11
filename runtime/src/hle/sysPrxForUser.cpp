#include "common.h"
#include "../lv2/object.h"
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

/* sys_ppu_thread_get_id: the caller's thread id. Measured hot: the main loop calls it 5 434
 * times per second (docs/perf/0091), and until now it resolved to the lifted libsysPrxForUser
 * code because resolve() prefers exports. Returning the id the runtime already tracks is a
 * load; this is the one place where the HLE is strictly cheaper and does the same thing. */
HLE_FUNC(sysPrxForUser, sys_ppu_thread_get_id) {
    const uint32_t out = a32(ctx, 0);
    /* The PS3 signature is int sys_ppu_thread_get_id(u64* id): the guest reads
     * it back with `ld`, so all 8 bytes must be written. The previous 32-bit
     * store left the high half as stack garbage; on Linux that half happened to
     * be zero, on Xbox it was not -- get_priority then received 0x0100000000020400
     * and returned ESRCH, which aborted MultiStream init (flag 0x2235998 = 0)
     * and produced the MULTISTREAM assert / spin at 0x1673fa8. */
    if (!vm::range_mapped(out, 8)) return ret(ctx, lv2::CELL_EFAULT);
    vm::write64(out, static_cast<uint64_t>(lv2::current_thread_id()));
    ret(ctx, 0);
}

}  // namespace hle
