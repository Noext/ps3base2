#include "common.h"

/* cellSync -- the first-generation synchronisation library.
 *
 * ssx imports exactly one export of this module, cellSyncMutexInitialize
 * (NID A9072DEE, docs/conformite/data/console-map.json: modules.cellSync.rows).
 * The module itself is served by LLE from libsre -- 42 exports lifted from the
 * title's own firmware (docs/conformite/scan/lle-path.md:95) -- so this handler
 * is the HLE fallback, never the preferred path: ppu_runtime.cpp's resolve()
 * scans the lifted exports (lines 192-196) before it consults hle::find
 * (lines 195-199). It exists so that the import has a body in our tree that
 * answers what the console answers, and so the coverage number stops counting
 * the module as "nothing of ours".
 *
 * Only Initialize is implemented here, and that is deliberate: no game on this
 * machine imports Lock/TryLock/Unlock, so there is no contract to write them
 * against and a guessed body would be the fake success AGENTS.md forbids. If a
 * title ever imports them, they need the ctrl word below, which is already the
 * format this handler writes.
 *
 * Reference for the signature, the structure and the return codes:
 *   refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSync.cpp:41-58
 *   refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSync.h:10-31, 39-71
 */

namespace hle {

namespace {

/* cellSync.h:12-31, the subset that Initialize can return. */
constexpr int32_t SYNC_FAULT = static_cast<int32_t>(0x8041010Du);  /* CELL_SYNC_ERROR_FAULT */
constexpr int32_t SYNC_ALIGN = static_cast<int32_t>(0x80410110u);  /* CELL_SYNC_ERROR_ALIGN */
constexpr int32_t SYNC_NULL = static_cast<int32_t>(0x80410111u);   /* CELL_SYNC_ERROR_NULL_POINTER */

/* cellSync.h:39-71:
 *
 *   struct CellSyncMutex {
 *       struct Counter { be_t<u16> rel; be_t<u16> acq; ... };
 *       atomic_t<Counter> ctrl;
 *   };
 *   CHECK_SIZE_ALIGN(CellSyncMutex, 4, 4);
 *
 * i.e. one 4-byte word holding two big-endian halves, and the type is 4-byte
 * aligned. Initialize does not touch the halves one by one: RPCS3 stores the
 * whole word as {0, 0} with ctrl.exchange (cellSync.cpp:55), which is a plain
 * 4-byte zero. Writing anything else here would leave rel/acq inconsistent for
 * the lifted Lock/Unlock that actually run under LLE: rel is the released
 * count and acq the acquired one, and Lock waits until rel == the acq it took
 * (cellSync.cpp:74-84).
 */
constexpr uint32_t MUTEX_SIZE = 4;
constexpr uint32_t MUTEX_ALIGN = 4;

}  // namespace

HLE_FUNC(cellSync, cellSyncMutexInitialize) {
    const uint32_t mutex = a32(ctx, 0);

    /* Order is the reference's: null first, then alignment, then the store
     * (cellSync.cpp:45-55). An unaligned address is therefore ALIGN even when
     * it is also unmapped, which is what a title checking its own allocation
     * expects to see. */
    if (!mutex) return ret(ctx, SYNC_NULL);
    if (mutex % MUTEX_ALIGN) return ret(ctx, SYNC_ALIGN);

    /* Deliberate deviation, named: RPCS3 does not check that the pointer is
     * mapped and would simply fault inside the emulator (cellSync.cpp:55). A
     * host fault in our handler would surface far from the call, so an
     * unmapped destination is CELL_SYNC_ERROR_FAULT -- the errno-named code
     * from the module's own enum (cellSync.h:23) -- and the log names it. It is
     * an error, never CELL_OK: nothing was initialised. */
    if (!vm::range_mapped(mutex, MUTEX_SIZE)) {
        LOG_WARN("cellSync", "cellSyncMutexInitialize(0x%08x): not mapped, %u bytes needed",
                 mutex, MUTEX_SIZE);
        return ret(ctx, SYNC_FAULT);
    }

    vm::write32(mutex, 0);  /* ctrl.exchange({0, 0}) */
    LOG_TRACE("cellSync", "cellSyncMutexInitialize(0x%08x) -> CELL_OK", mutex);
    ret(ctx, 0);
}

}  // namespace hle
