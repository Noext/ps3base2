/* ps3base -- cellUsbd: the USB device layer, with no device attached.
 *
 * Fiche docs/conformite/scan/usbd-impl.md, measured against the firmware
 * (fw/4.91/libusbd.prx, 36 exports) rather than against the reference, because
 * the reference has no body for any of these: its nine transfer/pipe calls are
 * UNIMPLEMENTED_FUNC + return CELL_OK, and RDR never calls them.
 *
 * The console's answer with an EMPTY BUS is deterministic and needs no hardware:
 * libusbd keeps its own device/pipe table, the table is empty, and the lookup
 * fails before any syscall. Measured codes:
 *
 *   OpenPipe                             0x8011000a  DEVICE_NOT_FOUND
 *   SetPrivateData                       0x8011000a  DEVICE_NOT_FOUND
 *   ClosePipe                            0x8011000d  PIPE_NOT_FOUND
 *   ControlTransfer / InterruptTransfer   0x8011000d  PIPE_NOT_FOUND
 *   ScanStaticDescriptor                 0           CELL_OK
 *   UnregisterExtraLdd                   0x80110009  LDD_NOT_FOUND
 *   SetThreadPriority2                   0x80110004 if arg2 <= arg1 OR arg2 >= arg3
 *   RegisterExtraLdd                     0, but AFTER sys_usbd_register_extra_ldd
 *
 * Every one of them EXCEPT ScanStaticDescriptor starts with the init flag:
 * 0x80110001 before Init, and Init twice is 0x80110002. Scan answers 0 with the
 * flag clear too -- its stub returns a 0 register, not a code.
 *
 * Two stay refused, and the reason is specific:
 *   - RegisterExtraLdd answers 0 only after the LDD registration syscall (559),
 *     which this runtime does not implement. Answering 0 would claim an LDD was
 *     registered that nothing holds.
 *   - SetThreadPriority2's success path needs the thread Init created; the
 *     comparison that produces 0x80110004 IS implemented, because it is the
 *     firmware's own branch.
 *
 * The console NEVER returns 0x80010002 (CELL_EINVAL) here: that is the LV2
 * syscall layer's "invalid argument", one level below this module.
 */
#include "common.h"

namespace hle {

namespace {
/* libusbd's error table, as the prx builds it. CELL_USBD_ERROR_DEVICE_NOT_FOUND
 * is 0x8011000a -- NOT 0x80110004, which a fabricated header in refs/ps3recomp
 * claims (scan/usbd-impl.md, "piège d'en-tête"). */
constexpr int32_t E_NOT_INITIALIZED = static_cast<int32_t>(0x80110001);
constexpr int32_t E_ALREADY_INITIALIZED = static_cast<int32_t>(0x80110002);
constexpr int32_t E_INVALID_ARGUMENT = static_cast<int32_t>(0x80110004);
constexpr int32_t E_LDD_NOT_FOUND = static_cast<int32_t>(0x80110009);
constexpr int32_t E_DEVICE_NOT_FOUND = static_cast<int32_t>(0x8011000a);
constexpr int32_t E_PIPE_NOT_FOUND = static_cast<int32_t>(0x8011000d);
constexpr int32_t USBD_ENOSYS = static_cast<int32_t>(0x80010003);

bool g_usbd_init = false;

/* The init gate every entry point has: 0x80110001, and the caller's arguments
 * are not looked at before it. */
inline bool gate(ppu::Context& ctx) {
    if (g_usbd_init) return true;
    ret(ctx, E_NOT_INITIALIZED);
    return false;
}
}  // namespace

HLE_FUNC(cellUsbd, cellUsbdInit) {
    if (g_usbd_init) return ret(ctx, E_ALREADY_INITIALIZED);
    g_usbd_init = true;
    LOG_INFO("cellUsbd", "cellUsbdInit -> CELL_OK; no USB host, so the device table stays empty");
    ret(ctx, 0);
}

HLE_FUNC(cellUsbd, cellUsbdEnd) {
    if (!g_usbd_init) return ret(ctx, E_NOT_INITIALIZED);
    g_usbd_init = false;
    ret(ctx, 0);
}

/* OpenPipe(dev, pipe): no device, so no pipe. The default pipe is the null
 * pointer (sc 538) -- it is a legal argument, and it still finds no device. */
HLE_FUNC(cellUsbd, cellUsbdOpenPipe) {
    if (!gate(ctx)) return;
    LOG_INFO("cellUsbd", "cellUsbdOpenPipe(dev 0x%x): empty bus -> DEVICE_NOT_FOUND", a32(ctx, 0));
    ret(ctx, E_DEVICE_NOT_FOUND);
}

HLE_FUNC(cellUsbd, cellUsbdClosePipe) {
    if (!gate(ctx)) return;
    ret(ctx, E_PIPE_NOT_FOUND);
}

/* The two transfers look the pipe up BEFORE they look at the setup buffer
 * (0x84c8 -> 0x87e8), so an empty bus answers PIPE_NOT_FOUND whatever the
 * caller passed. */
HLE_FUNC(cellUsbd, cellUsbdControlTransfer) {
    if (!gate(ctx)) return;
    ret(ctx, E_PIPE_NOT_FOUND);
}

HLE_FUNC(cellUsbd, cellUsbdInterruptTransfer) {
    if (!gate(ctx)) return;
    ret(ctx, E_PIPE_NOT_FOUND);
}

HLE_FUNC(cellUsbd, cellUsbdSetPrivateData) {
    if (!gate(ctx)) return;
    ret(ctx, E_DEVICE_NOT_FOUND);
}

/* The one CELL_OK of the lot, and the ONE export NOT behind the init gate: the
 * firmware's export stub answers 0 with a zero flag (0x380 -> 0x3a8: `li r10,0`
 * then return) and the internal body does the same at 0x8c90. Gating it, as this
 * file first did, would answer NOT_INITIALIZED where the console answers success
 * (audit/usbd-review.md). */
HLE_FUNC(cellUsbd, cellUsbdScanStaticDescriptor) {
    LOG_INFO("cellUsbd", "cellUsbdScanStaticDescriptor: nothing to scan -> CELL_OK (no init gate)");
    ret(ctx, 0);
}

HLE_FUNC(cellUsbd, cellUsbdUnregisterExtraLdd) {
    if (!gate(ctx)) return;
    ret(ctx, E_LDD_NOT_FOUND);
}

/* SetThreadPriority2(arg1, arg2, arg3): TWO comparisons, both measured in the
 * firmware (0x69ac and 0x69dc): arg2 <= arg1 and arg2 >= arg3 each answer
 * 0x80110004. Missing the second one let a clearly invalid call through.
 *
 * Past the comparisons the function sends on two THREADS that Init would have
 * created (sc 47/48). This runtime creates none, so the answer is a named
 * refusal rather than 0: a 0 here would report a priority change that nothing
 * performed (audit/usbd-review.md). */
HLE_FUNC(cellUsbd, cellUsbdSetThreadPriority2) {
    if (!gate(ctx)) return;
    const int32_t arg1 = s32(ctx, 0), arg2 = s32(ctx, 1), arg3 = s32(ctx, 2);
    if (arg2 <= arg1 || arg2 >= arg3) return ret(ctx, E_INVALID_ARGUMENT);
    LOG_WARN("cellUsbd", "cellUsbdSetThreadPriority2: the target threads do not exist here "
             "-> CELL_ENOSYS");
    ret(ctx, USBD_ENOSYS);
}

/* RegisterExtraLdd answers 0 in the firmware, but only after sc 559
 * (sys_usbd_register_extra_ldd), which does not exist here. A registered LDD is
 * state someone must hold; answering 0 would claim it is held. */
/* RegisterExtraLdd(ldd, ...): the firmware validates its ARGUMENT first
 * (null -> 0x80110004) and only then reaches sc 559. Refusing before the check
 * answered ENOSYS for a call the console rejects with a different code
 * (audit/usbd-refus.md). The success path still needs sc 559, which this runtime
 * does not implement: a table and a lock, ~8 lines, measured feasible. */
HLE_FUNC(cellUsbd, cellUsbdRegisterExtraLdd) {
    if (!gate(ctx)) return;
    if (!a32(ctx, 0)) return ret(ctx, E_INVALID_ARGUMENT);
    LOG_WARN("cellUsbd", "cellUsbdRegisterExtraLdd: sys_usbd_register_extra_ldd is absent -> CELL_ENOSYS");
    ret(ctx, USBD_ENOSYS);
}

}  // namespace hle
