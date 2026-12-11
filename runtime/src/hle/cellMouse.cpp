/* ps3base -- sys_io cellMouse HLE (SSX NPUB30892).
 *
 * Faithful to refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMouse.cpp for the four
 * entry points the title calls during boot, with NO mouse connected (the
 * RPCS3 host-handler state with no device):
 *   cellMouseInit(max_connect) :86 -- already init -> ALREADY_INITIALIZED
 *     (0x80121203); max_connect==0 or >127 -> INVALID_PARAMETER (0x80121202);
 *     else record min(max_connect,7), mark initialized, CELL_OK.
 *   cellMouseGetInfo(info) :162 -- uninitialized -> UNINITIALIZED
 *     (0x80121204); null info -> INVALID_PARAMETER; else memset the whole
 *     CellMouseInfo to 0, write max_connect (as recorded by Init),
 *     now_connect=0, info=0, vendor/product/status all zero, CELL_OK.
 *   cellMouseClearBuf(port) :109 and cellMouseGetDataList(port,data) :293 --
 *     uninitialized -> UNINITIALIZED; invalid port/null data ->
 *     INVALID_PARAMETER; no device at that port -> NO_DEVICE (0x80121207)
 *     returned as not_an_error (positive value, structure untouched in
 *     DataList case: RPCS3 memsets only on the connected path).
 * The generic stub returned r3=0 for all four without touching the guest
 * structures, so the title read uninitialized memory where RPCS3/console
 * hand it a valid all-zero "no mouse" answer.
 */
#include "common.h"

#include <cstring>

namespace hle {
namespace {

constexpr int64_t kErrInvalidParam = static_cast<int64_t>(0x80121202u);
constexpr int64_t kErrAlreadyInit = static_cast<int64_t>(0x80121203u);
constexpr int64_t kErrUninitialized = static_cast<int64_t>(0x80121204u);
constexpr int64_t kNoDevice = static_cast<int64_t>(0x80121207u); /* not_an_error */
constexpr uint32_t kMaxMice = 127;
/* CellMouseInfo size: 3*u32 + 127*u16*2 + 127*u8 = 12 + 254 + 254 + 127 = 647,
 * padded by the SDK struct to its natural alignment; RPCS3 memsets
 * info.size() (the vm::ptr size of CellMouseInfo). The guest only reads the
 * fields above; zero the full span the title allocated is unknown here, so
 * zero exactly the struct fields (647 bytes is not 4-aligned: fields are
 * written individually below instead of a blind memset). */

bool g_mouse_init = false;
uint32_t g_mouse_max_connect = 0;

void put32(uint32_t ea, uint32_t v) { if (ea) vm::write32(ea, v); }

}  // namespace

/* cellMouseInit(max_connect). */
HLE_FUNC(sys_io, cellMouseInit) {
    const uint32_t max_connect = a32(ctx, 0);
    if (g_mouse_init) { ret(ctx, kErrAlreadyInit); return; }
    if (max_connect == 0 || max_connect > kMaxMice) {
        ret(ctx, kErrInvalidParam);
        return;
    }
    g_mouse_max_connect = max_connect < 7u ? max_connect : 7u; /* RPCS3 Init(min(..,7)) */
    g_mouse_init = true;
    LOG_INFO("cellMouse", "Init max_connect=%u -> OK (no device)", max_connect);
    ret(ctx, 0);
}

/* cellMouseGetInfo(info). CellMouseInfo: max_connect@0, now_connect@4,
 * info@8 (be32), vendor_id[127]@12 (be16), product_id@12+254, status@520. */
HLE_FUNC(sys_io, cellMouseGetInfo) {
    const uint32_t info = a32(ctx, 0);
    if (!g_mouse_init) { ret(ctx, kErrUninitialized); return; }
    if (!info) { ret(ctx, kErrInvalidParam); return; }
    /* memset(info,0,sizeof) then field writes; with no device every field
     * the title reads is zero except max_connect. Zero the field span
     * (12 + 254 + 254 + 127 = 647 bytes) so no stale bytes survive. */
    for (uint32_t i = 0; i < 647u; i++) {
        if (!vm::range_mapped(info + i, 1)) break;
        vm::ptr(info + i)[0] = 0;
    }
    put32(info + 0, g_mouse_max_connect);
    put32(info + 4, 0); /* now_connect */
    put32(info + 8, 0); /* info */
    ret(ctx, 0);
}

/* cellMouseClearBuf(port_no). */
HLE_FUNC(sys_io, cellMouseClearBuf) {
    const uint32_t port = a32(ctx, 0);
    if (!g_mouse_init) { ret(ctx, kErrUninitialized); return; }
    if (port >= kMaxMice) { ret(ctx, kErrInvalidParam); return; }
    /* No mouse is ever connected here: port has no device. */
    ret(ctx, kNoDevice);
    (void)port;
}

/* cellMouseGetDataList(port_no, data). With no device RPCS3 returns
 * NO_DEVICE (not_an_error) BEFORE the memset, leaving the guest buffer
 * untouched -- matching that exactly matters: zeroing it here would be a
 * different answer than the console/RPCS3 give. */
HLE_FUNC(sys_io, cellMouseGetDataList) {
    const uint32_t port = a32(ctx, 0);
    const uint32_t data = a32(ctx, 1);
    if (!g_mouse_init) { ret(ctx, kErrUninitialized); return; }
    if (port >= kMaxMice || !data) { ret(ctx, kErrInvalidParam); return; }
    ret(ctx, kNoDevice);
}

}  // namespace hle
