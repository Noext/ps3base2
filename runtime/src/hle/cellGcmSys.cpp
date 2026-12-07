#include "common.h"

#include "runtime/rsx_iomap.h"
#include "runtime/memory.h"
#include "runtime/thread.h"

/* cellGcmSys: the RSX command interface.
 *
 * The title calls these during boot and treats a zero return as a valid pointer
 * or size, so an unimplemented stub that returns 0 sends it jumping through NULL.
 * Measured: the boot died at 'unknown indirect target 0x00000000' right after
 * 'unimplemented cellGcmSys::cellGcmGetTiledPitchSize', so these return real
 * values rather than zeros.
 *
 * Reference: refs/rpcs3/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp:60 (the pitch
 * table) and :389 (the lookup, which returns 0 only past the end of the table).
 */

namespace hle {

namespace {

/* The title registers two callbacks at t=0.060, from f_00017d88:
     cellGcmSetVBlankHandler(0x750EE8)
     cellGcmSetFlipHandler(0x750EF0)
 * Neither import existed, so both returned 0 (CELL_OK) silently: the title believed it had
 * registered them and waited for events that no one would send. They are stored here and
 * invoked from the RSX thread at the corresponding moment.
 * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp (set_flip_handler / set_vblank_handler). */
std::atomic<uint32_t> g_flip_handler{0};
std::atomic<uint32_t> g_vblank_handler{0};
std::atomic<uint64_t> g_flip_calls{0};
std::atomic<uint64_t> g_vblank_calls{0};
/* refs/rpcs3/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp:60-71, verbatim. */
constexpr uint32_t kTiledPitches[] = {
    0x00000000, 0x00000200, 0x00000300, 0x00000400, 0x00000500, 0x00000600,
    0x00000700, 0x00000800, 0x00000A00, 0x00000C00, 0x00000D00, 0x00000E00,
    0x00001000, 0x00001400, 0x00001800, 0x00001A00, 0x00001C00, 0x00002000,
    0x00002800, 0x00003000, 0x00003400, 0x00003800, 0x00004000, 0x00005000,
    0x00006000, 0x00006800, 0x00007000, 0x00008000, 0x0000A000, 0x0000C000,
    0x0000D000, 0x0000E000, 0x00010000,
};
constexpr size_t kTiledPitchCount = sizeof(kTiledPitches) / sizeof(kTiledPitches[0]);

}  // namespace

HLE_FUNC(cellGcmSys, cellGcmGetTiledPitchSize) {
    const uint32_t size = a32(ctx, 0);
    /* The smallest pitch strictly greater than the request, as the reference does. */
    for (size_t i = 0; i + 1 < kTiledPitchCount; i++) {
        if (kTiledPitches[i] < size && size <= kTiledPitches[i + 1]) {
            return ret(ctx, static_cast<int32_t>(kTiledPitches[i + 1]));
        }
    }
    ret(ctx, 0);
}

HLE_FUNC(cellGcmSys, cellGcmInitDefaultFifoMode) {
    /* Enables the default FIFO mode. Nothing to emulate without a GPU: the title
     * only checks the error code. */
    ret(ctx, 0);
}

HLE_FUNC(cellGcmSys, cellGcmSetDebugOutputLevel) {
    ret(ctx, 0);
}

HLE_FUNC(cellGcmSys, cellGcmGetConfiguration) {
    /* CellGcmConfig, 7 u32 fields at the pointer the guest supplies. The values
     * are the ones the reported video mode implies: 1920x1080, 4 bytes per pixel,
     * the standard local and main memory windows. */
    const uint32_t p = a32(ctx, 0);
    if (!p || !vm::range_mapped(p, 28)) return ret(ctx, static_cast<int32_t>(0x80010002));
    vm::write32(p + 0, 0xC0000000u);   /* localAddress */
    /* RPCS3 reports a 249 MB local window (cellGcmSys.cpp:425-430:
     * local_size = 0xf900000, local_addr = 0xc0000000). Announcing 2 MB was a
     * guess, and a title that sizes its surface pool against this value would
     * see a window too small to hold one. */
    vm::write32(p + 4, 0x0F900000u);   /* localSize, as RPCS3 reports it */
    vm::write32(p + 8, 0x00000000u);   /* mainAddress */
    vm::write32(p + 12, 0x00000000u);  /* mainSize */
    vm::write32(p + 16, 0x00000000u);  /* ioAddress */
    vm::write32(p + 20, 0x00000000u);  /* ioSize */
    vm::write32(p + 24, 0x00000100u);  /* memoryFrequency */
    ret(ctx, 0);
}

HLE_FUNC(cellGcmSys, _cellGcmInitBody) {
    /* The real body takes a context pointer and builds the command FIFO. Without a
     * GPU it only has to report success: the title proceeds to load its shaders
     * and then fails on the first draw, which is a later problem than the boot. */
    ret(ctx, 0);
}

/* cellGcmMapEaIoAddress / cellGcmMapMainMemory.
 *
 * refs/.../cellGcmSys.cpp:1064 and :1132. Both end in sys_rsx_context_iomap,
 * which is what fills the runtime's io_table. Without them a title can only map
 * the areas it reserves itself, and any FIFO jump into its own command buffer
 * lands outside the table:
 *
 *     FIFO get 0x1202a180 not IO-mapped (put 0x000013a0)
 *
 * That is exactly what Red Dead Redemption hit: it reserved the heap
 * (io 0 -> ea 0x80000000) and then asked for its own RSX memory, got nothing,
 * and the walker spent the run reading an address it could not translate.
 *
 * The rules are RPCS3's, unchanged: 1 MB granularity on all three arguments, the
 * guest's io offset must be one it chose, and the call is refused rather than
 * approximated when it does not fit.
 */
HLE_FUNC(cellGcmSys, cellGcmMapEaIoAddress) {
    const uint32_t ea = a32(ctx, 0);
    const uint32_t io = a32(ctx, 1);
    const uint32_t size = a32(ctx, 2);
    LOG_INFO("gcm", "cellGcmMapEaIoAddress(ea=0x%x, io=0x%x, size=0x%x)", ea, io, size);
    return ret(ctx, gcm_map_ea_io(ea, io, size));
}

HLE_FUNC(cellGcmSys, cellGcmMapEaIoAddressWithFlags) {
    const uint32_t ea = a32(ctx, 0);
    const uint32_t io = a32(ctx, 1);
    const uint32_t size = a32(ctx, 2);
    const uint32_t flags = a32(ctx, 3);
    LOG_INFO("gcm", "cellGcmMapEaIoAddressWithFlags(ea=0x%x, io=0x%x, size=0x%x, flags=0x%x)",
             ea, io, size, flags);
    /* CELL_GCM_IOMAP_FLAG_STRICT_ORDERING is the only defined flag. Ordering on
     * the host is already serialised by the FIFO thread, so the flag changes
     * nothing here -- but an unknown value is refused, not ignored. */
    if (flags != 0x1) return ret(ctx, CELL_GCM_ERROR_FAILURE);
    return ret(ctx, gcm_map_ea_io(ea, io, size));
}

HLE_FUNC(cellGcmSys, cellGcmMapMainMemory) {
    const uint32_t ea = a32(ctx, 0);
    const uint32_t size = a32(ctx, 1);
    const uint32_t offset_ea = a32(ctx, 2);
    if (!size || (ea & 0xFFFFF) || (size & 0xFFFFF)) return ret(ctx, CELL_GCM_ERROR_FAILURE);
    if (!offset_ea || !vm::range_mapped(offset_ea, 4)) return ret(ctx, CELL_GCM_ERROR_FAILURE);
    /* offset_ea is written 4 bytes below. cellGcmGetConfiguration range_maps its output
     * pointer; this one checked only non-null, so an unmapped offset_ea was a fault. */
    /* RPCS3 walks the offset table for the first free run of size>>20 pages and
     * maps there (:1142-1160). The runtime's equivalent is the io table itself,
     * so the search is the same shape: start at io 0, skip a page that is taken. */
    for (uint32_t io = 0; io + size <= 0x10000000u; io += 0x100000) {
        if (!rsx_io_page_taken(io)) {
            const int32_t e = gcm_map_ea_io(ea, io, size);
            if (e == 0) {
                vm::write32(offset_ea, io);
                LOG_INFO("gcm", "cellGcmMapMainMemory(ea=0x%x, size=0x%x) -> io 0x%x", ea, size, io);
                return ret(ctx, 0);
            }
            return ret(ctx, e);
        }
    }
    return ret(ctx, CELL_GCM_ERROR_FAILURE);
}

/* cellGcmSetFlipHandler(handler): the title passes an OPD address, and the console calls it
 * once per presented frame. Stored, and invoked from the RSX thread. */
HLE_FUNC(cellGcmSys, cellGcmSetFlipHandler) {
    const uint32_t handler = a32(ctx, 0);
    g_flip_handler.store(handler, std::memory_order_release);
    LOG_INFO("gcm", "cellGcmSetFlipHandler(0x%08x)", handler);
    ret(ctx, 0);
}

/* cellGcmSetVBlankHandler(handler): same shape, called once per vertical blank. */
HLE_FUNC(cellGcmSys, cellGcmSetVBlankHandler) {
    const uint32_t handler = a32(ctx, 0);
    g_vblank_handler.store(handler, std::memory_order_release);
    LOG_INFO("gcm", "cellGcmSetVBlankHandler(0x%08x)", handler);
    ret(ctx, 0);
}

/* Called from the RSX thread once per presented frame: a console invokes the handler the title
 * registered. The address is an OPD; call_opd resolves it. Nothing happens until the title has
 * registered one, so the first frames cost a null check. */
void gcm_call_flip_handler() {
    const uint32_t opd = g_flip_handler.load(std::memory_order_acquire);
    if (!opd) return;
    static std::atomic<uint64_t> calls{0};
    const uint64_t n = calls.fetch_add(1, std::memory_order_relaxed);
    uint8_t* base = vm::g_base;
    if (!base) return;
    ppu::Context ctx{};
    ctx.thread_id = 0;
    guest::call_opd(ctx, base, opd);
    if (n < 3) LOG_INFO("gcm", "flip handler 0x%08x called (#%llu)", opd,
                     (unsigned long long)(n + 1));
}

}  // namespace hle
