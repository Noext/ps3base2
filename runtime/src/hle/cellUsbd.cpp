/* ps3base -- cellUsbd: the USB device layer.
 *
 * Fiche docs/conformite/scan/storage.json and audit/resolve-fallback.md. The
 * reference implementation has NO body for these: `Init` and `End` warn and
 * return CELL_OK, and the nine transfer/pipe calls are UNIMPLEMENTED_FUNC, which
 * answers CELL_OK as well. Before this file every one of them fell through to
 * the unresolved-import branch, which answers r3 = 0 without a word after the
 * first call: a title opening a pipe got a success and a handle it could not
 * use, then failed far away.
 *
 * The split here follows the two rules of the depot:
 *   - Init/End answer what the console answers (CELL_OK), because a title that
 *     checks them must not be told the USB layer is missing -- there is simply
 *     no device, and the log says so;
 *   - anything that would have to move bytes returns CELL_ENOSYS and names
 *     itself, because inventing a success for a transfer is the fake success
 *     AGENTS.md forbids.
 *
 * Module name is cellUsbd, as the imports name it.
 */
#include "common.h"

namespace hle {

namespace {
constexpr int32_t USBD_ENOSYS = static_cast<int32_t>(0x80010003);
}

HLE_FUNC(cellUsbd, cellUsbdInit) {
    LOG_WARN("cellUsbd", "cellUsbdInit: no USB host in this runtime -> CELL_OK, no device");
    ret(ctx, 0);
}

HLE_FUNC(cellUsbd, cellUsbdEnd) {
    LOG_WARN("cellUsbd", "cellUsbdEnd: nothing was attached -> CELL_OK");
    ret(ctx, 0);
}

#define USBD_REFUSAL(export)                                                   \
    static void usbd_refuse_##export(ppu::Context& c, uint8_t*) {              \
        LOG_WARN("cellUsbd", #export ": not implemented -> CELL_ENOSYS");      \
        ret(c, USBD_ENOSYS);                                                   \
    }                                                                          \
    static hle::Reg usbd_reg_##export("cellUsbd", #export, usbd_refuse_##export)

/* The nine calls that would move bytes or hand out a device handle. */
USBD_REFUSAL(cellUsbdOpenPipe);
USBD_REFUSAL(cellUsbdClosePipe);
USBD_REFUSAL(cellUsbdControlTransfer);
USBD_REFUSAL(cellUsbdInterruptTransfer);
USBD_REFUSAL(cellUsbdSetPrivateData);
USBD_REFUSAL(cellUsbdScanStaticDescriptor);
USBD_REFUSAL(cellUsbdRegisterExtraLdd);
USBD_REFUSAL(cellUsbdUnregisterExtraLdd);
USBD_REFUSAL(cellUsbdSetThreadPriority2);

}  // namespace hle
