/* ps3base -- cellMouse: the five exports ssx imports.
 *
 * Fiche docs/conformite/scan/mouse-impl.md. ssx imports five of them --
 * Init, End, GetInfo, ClearBuf, GetDataList -- and the audit measured the calls:
 * Init/GetInfo/ClearBuf at 3.15 s, GetDataList at 23.32 s. Before this file all
 * five fell through to the unresolved branch, which answers r3 = 0 once and
 * says nothing: a title was told its mouse layer was up and then read an
 * untouched structure.
 *
 * The answer chosen is the console's, option (A) of the fiche: a PS3 with no
 * mouse answers Init with CELL_OK, GetInfo with 648 zeroed bytes (max_connect
 * capped at 7, now_connect 0, every status DISCONNECTED), and the three buffer
 * calls with CELL_MOUSE_ERROR_NO_DEVICE (0x80121207) BEFORE touching the
 * caller's buffer. RPCS3's default handler pretends port 0 is connected
 * (system_config.h:290); that is an emulator convenience, not the console, and
 * a title that stops on a non-zero answer needs the real one.
 *
 * CellMouseInfo is 648 bytes: max_connect 0x000, now_connect 0x004,
 * info 0x008, vendor 0x00C (u16[127]), product 0x10A, status 0x208, padding to
 * 0x288. CellMouseDataList is 52 bytes: list_num 0x000, list_num_max 0x004,
 * then 6-byte CellMouseData entries at 0x008 -- stride 6, not 8.
 */
#include "common.h"

namespace hle {

namespace {
constexpr int32_t MOUSE_ERROR_NO_DEVICE = static_cast<int32_t>(0x80121207);
constexpr uint32_t MOUSE_INFO_SIZE = 648;
constexpr uint32_t MOUSE_MAX_PORT_NUM = 7;

/* The ports the console reports: none.
 * Fiche (A): everything zeroed, status DISCONNECTED for every port. */
void write_empty_info(uint32_t info) {
    pgw::fill(info, 0, MOUSE_INFO_SIZE);
    vm::write32(info + 0x000, MOUSE_MAX_PORT_NUM);   /* max_connect, capped at 7 */
    vm::write32(info + 0x004, 0);                    /* now_connect */
}
}  // namespace

HLE_FUNC(sys_io, cellMouseInit) {
    const uint32_t max = a32(ctx, 0);
    LOG_INFO("cellMouse", "cellMouseInit(max_connect=%u): no host mouse -> CELL_OK", max);
    ret(ctx, 0);
}

HLE_FUNC(sys_io, cellMouseEnd) {
    LOG_INFO("cellMouse", "cellMouseEnd: nothing was open -> CELL_OK");
    ret(ctx, 0);
}

/* cellMouseGetInfo(CellMouseInfo* info): 648 bytes, all zero, no device. */
HLE_FUNC(sys_io, cellMouseGetInfo) {
    const uint32_t info = a32(ctx, 0);
    if (!info || !vm::range_mapped(info, MOUSE_INFO_SIZE)) return ret(ctx, MOUSE_ERROR_NO_DEVICE);
    write_empty_info(info);
    LOG_INFO("cellMouse", "cellMouseGetInfo -> 648 bytes, now_connect 0");
    ret(ctx, 0);
}

/* The three buffer calls answer NO_DEVICE BEFORE any memset: a caller that
 * seeded its buffer keeps every byte of it (fiche, vigilance 2). */
HLE_FUNC(sys_io, cellMouseClearBuf) {
    LOG_INFO("cellMouse", "cellMouseClearBuf(port %u): no device -> NO_DEVICE", a32(ctx, 0));
    ret(ctx, MOUSE_ERROR_NO_DEVICE);
}

HLE_FUNC(sys_io, cellMouseGetDataList) {
    LOG_INFO("cellMouse", "cellMouseGetDataList(port %u): no device -> NO_DEVICE", a32(ctx, 0));
    ret(ctx, MOUSE_ERROR_NO_DEVICE);
}

}  // namespace hle
