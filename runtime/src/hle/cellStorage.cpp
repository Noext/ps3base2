/* ps3base -- cellStorage: the PS1/PS2 save import/export trio.
 *
 * Fiche docs/conformite/scan/storage.json, decision docs/conformite/audit/storage-decision.md.
 *
 * The console behaviour is documented only as a stub by the reference
 * implementation: validate nothing, answer CELL_OK immediately, and deliver ONE
 * funcFinish(CELL_OK, userdata) later through the sysutil queue -- never during
 * the call. The file copy itself (IMPORT.BIN/EXPORT.BIN, and the support-choice
 * utility the console shows) is documented nowhere, so it is not invented here.
 *
 * The previous state was worse than the stub: the import resolved nowhere, and
 * the unresolved branch answers r3 = 0 (a success code) while arming no
 * callback at all. A title got a success and then waited forever. Answering
 * CELL_OK + the callback is the reference behaviour; the log says out loud that
 * nothing was copied, so the next port does not have to guess.
 *
 * One deliberate deviation, named here: a null or unmapped funcFinish is
 * CELL_STORAGEDATA_ERROR_PARAM (0x8002be03) and arms nothing. The reference
 * implementation does not check and dereferences it at dispatch; a host fault
 * inside our handler would surface far from the call.
 *
 * The module is cellSysutil -- that is where the exports live (REG_FUNC in the
 * reference's cellStorage.cpp targets cellSysutil), and registering under
 * "cellStorage" would make hle::find never match the import.
 */
#include "common.h"
#include "runtime/sysutil_events.h"

namespace hle {

namespace {

constexpr int32_t ERR_PARAM = static_cast<int32_t>(0x8002be03);

/* CellStorageDataFinishCallback = void(s32 result, void* userdata). The
 * pointer the title registers is an .opd descriptor, which is why the mapped
 * check covers 8 bytes (descriptor code + toc). */
void arm_finish(uint32_t func_finish, uint32_t userdata, const char* what) {
    if (!func_finish || !vm::range_mapped(func_finish, 8)) {
        LOG_WARN("cellStorage", "%s: funcFinish 0x%08x is not callable", what, func_finish);
        return;
    }
    sysutil_post([func_finish, userdata](ppu::Context& c) {
        /* result in the first visible argument (r4), userdata in the second */
        call_guest(c, func_finish, 0, userdata);
    });
}

}  // namespace

/* cellStorageDataImportMove(version, srcMediaFile, dstHddDir, param, funcFinish,
 *                            container, userdata)
 * Arguments, from the header: 0 version, 1 srcMediaFile, 2 dstHddDir, 3 param,
 * 4 funcFinish, 5 container, 6 userdata. None of the first four is read: the
 * reference implementation only logs them, and doing more would be inventing
 * a copy protocol. */
HLE_FUNC(cellSysutil, cellStorageDataImportMove) {
    const uint32_t src = a32(ctx, 1), dst = a32(ctx, 2), finish = a32(ctx, 4), userdata = a32(ctx, 6);
    if (!finish || !vm::range_mapped(finish, 8)) return ret(ctx, ERR_PARAM);
    LOG_WARN("cellStorage",
             "cellStorageDataImportMove('%s' -> '%s'): no file copied, the reference implementation does "
             "nothing here; funcFinish(CELL_OK) is delivered anyway so the title does not wait",
             gstr(src, 1024).c_str(), gstr(dst, 1024).c_str());
    arm_finish(finish, userdata, "ImportMove");
    ret(ctx, 0);
}

HLE_FUNC(cellSysutil, cellStorageDataImport) {
    const uint32_t src = a32(ctx, 1), dst = a32(ctx, 2), finish = a32(ctx, 4), userdata = a32(ctx, 6);
    if (!finish || !vm::range_mapped(finish, 8)) return ret(ctx, ERR_PARAM);
    LOG_WARN("cellStorage",
             "cellStorageDataImport('%s' -> '%s'): no file copied (reference implementation is a stub); "
             "funcFinish(CELL_OK) delivered",
             gstr(src, 1024).c_str(), gstr(dst, 1024).c_str());
    arm_finish(finish, userdata, "Import");
    ret(ctx, 0);
}

HLE_FUNC(cellSysutil, cellStorageDataExport) {
    const uint32_t src = a32(ctx, 1), dst = a32(ctx, 2), finish = a32(ctx, 4), userdata = a32(ctx, 6);
    if (!finish || !vm::range_mapped(finish, 8)) return ret(ctx, ERR_PARAM);
    LOG_WARN("cellStorage",
             "cellStorageDataExport('%s' -> '%s'): no file copied (reference implementation is a stub); "
             "funcFinish(CELL_OK) delivered",
             gstr(src, 1024).c_str(), gstr(dst, 1024).c_str());
    arm_finish(finish, userdata, "Export");
    ret(ctx, 0);
}

}  // namespace hle
