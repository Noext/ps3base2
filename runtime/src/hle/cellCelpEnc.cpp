/* ps3base -- cellCelpEnc: the CELP voice encoder, refused by name.
 *
 * Fiche docs/conformite/scan/celp-justification.md. Sources, all read-only:
 * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellCelpEnc.{cpp,h} and the decrypted
 * firmware module itself.
 *
 * The surface is ten exports and one title imports eight of them. The eight are
 * the ssx EBOOT's own libstub entries (docs/conformite/data/console-map.json,
 * games.ssx.rows, 336 imports total):
 *
 *     6B148570 QueryAttr    77B3B29A Open      15EC0CCA Close   55DC23DE Start
 *     F2B85DFF End          81FE030C EncodeFrame
 *     9B244272 WaitForOutput     3773692F GetAu
 *
 * The two it does not import are OpenEx (9EB084DB) and OpenExt (BA50BC23); they
 * are refused below too, because a registered name that answers r3 = 0 is the
 * same fake success whether or not today's title reaches it.
 *
 * WHY A REFUSAL AND NOT A BODY. The reference has no body to port: all ten
 * handlers are `cellCelpEnc.todo(...)` followed by `return CELL_OK`
 * (cellCelpEnc.cpp:27-31 QueryAttr, :33-37 Open, :39-43 OpenEx, :45-49 OpenExt,
 * :51-55 Close, :57-61 Start, :63-67 End, :69-73 EncodeFrame, :75-79
 * WaitForOutput, :81-85 GetAu). Not one of them writes a byte of the caller's
 * structures, and `UNIMPLEMENTED_FUNC` does not appear in the file at all --
 * RPCS3 gets away with it only because libcelpenc.sprx is loaded LLE by default
 * (g_prx_list flag 0, docs/conformite/scan/prx-lle.json), so this HLE module is
 * dead code upstream. Copying CELL_OK from it is precisely the fake success
 * AGENTS.md forbids: QueryAttr would leave the 12-byte CellCelpEncAttr
 * (cellCelpEnc.h:45-50) untouched, Open would hand out a handle to nothing, and
 * the failure would surface frames later as an empty bitstream.
 *
 * WHAT THE CODEC ACTUALLY IS, measured on this machine:
 *   - `ls fw/4.91/ | grep -i celp` prints nothing. fw/4.91 holds 33 .prx, all
 *     ELF (7f454c46...), and no CELP module among them -- so the eight imports
 *     resolve nowhere and fall into the unresolved branch (r3 = 0,
 *     ppu_runtime.cpp:942-945).
 *   - the raw dump does have it: donnees/devflash-out/dev_flash/sys/external/
 *     libcelpenc.sprx, 66545 bytes, header 5343450000000002 -- an SCE envelope,
 *     not an ELF.
 *   - decrypted it is a 93632-byte ELF whose export table carries exactly these
 *     ten NIDs (tools/inventory.py: exports [('', 4), ('cellCelpEnc', 10)]),
 *     plus the module_start/module_stop pair BC9A0086/AB779874. It imports 19
 *     functions: 16 from cellSpurs and 3 from sysPrxForUser, and it embeds one
 *     SPU image. The encoder is therefore a PPU library that schedules an SPU
 *     kernel -- not something that can be reimplemented in a C++ handler, and
 *     not something whose sizes and bitstream a stub could invent.
 *
 * So the unblock is the LLE line, not ten bodies: drop the decrypted
 * libcelpenc.prx into fw/4.91, add it to the port's files.firmware, lift it,
 * and resolve() takes export (a) before it ever consults this file
 * (ppu_runtime.cpp:181-206). All 19 of its imports already resolve from
 * libsre.prx (16/16 of the cellSpurs ones) and liblv2.prx (3/3 of the
 * sysPrxForUser ones), both present in fw/4.91 -- measured, fiche section 4.
 *
 * Until then the honest answer is the one below: CELL_ENOSYS (0x80010003,
 * runtime/include/runtime/kernel.h:14) plus the export's name in the log. That
 * code is deliberately outside the module's own error space
 * (CELL_CELPENC_ERROR_* = 0x80614001..0x80614083, cellCelpEnc.h:12-17): a codec
 * error says the encoder ran and rejected its input, ENOSYS says there is no
 * encoder. Nothing is written into any caller structure, so a title that
 * ignores the return value reads its own untouched buffer rather than a
 * half-filled one.
 *
 * The log is budgeted at three lines per export. An encoder is called per
 * frame; cellAdec's unconditional line is fine for a decoder that is opened
 * once, but here it would bury the run in the same sentence. The third line
 * still names the export, and the answer never changes with the budget.
 */
#include "common.h"

#include <atomic>

namespace hle {

namespace {
/* 0x80010003, the tree's named refusal: "not implemented", not a codec error. */
constexpr int32_t CELP_ENOSYS = static_cast<int32_t>(0x80010003);
}

#define CELP_REFUSAL(export, why)                                              \
    HLE_FUNC(cellCelpEnc, export) {                                            \
        (void)base;                                                            \
        static std::atomic<int> warned{0};                                     \
        if (warned.fetch_add(1, std::memory_order_relaxed) < 3)                \
            LOG_WARN("cellCelpEnc", #export ": " why " -> CELL_ENOSYS");        \
        ret(ctx, CELP_ENOSYS);                                                 \
    }

/* QueryAttr must fill CellCelpEncAttr {workMemSize, celpEncVerUpper,
 * celpEncVerLower} (cellCelpEnc.h:45-50): the work-memory size is the codec's
 * own, and no codec exists here to have one. */
CELP_REFUSAL(cellCelpEncQueryAttr,
             "no CELP codec owns a work-memory size; the reference returns CELL_OK "
             "without writing the 12-byte attr (cellCelpEnc.cpp:27-31)")

/* Open must carve the encoder out of the caller's memblock and write a handle
 * (CellCelpEncResource, cellCelpEnc.h:52-59); a handle here would name nothing. */
CELP_REFUSAL(cellCelpEncOpen,
             "Open must allocate an encoder and return a handle, and nothing here "
             "can encode a frame afterwards (cellCelpEnc.cpp:33-37)")

/* OpenEx carries a cellSpurs pointer (CellCelpEncResourceEx, cellCelpEnc.h:
 * 83-90): the encoder it opens runs as a Spurs taskset with its own SPU image. */
CELP_REFUSAL(cellCelpEncOpenEx,
             "OpenEx takes a cellSpurs for the codec's SPU kernel, and this port has "
             "no kernel to schedule (cellCelpEnc.cpp:39-43)")

/* OpenExt is declared with no parameters at all in the reference: there is not
 * even an argument shape to honour. */
CELP_REFUSAL(cellCelpEncOpenExt,
             "the reference declares this one with no parameters and no body, so "
             "there is no shape to implement (cellCelpEnc.cpp:45-49)")

/* Close would acknowledge a handle that was never created -- and a title that
 * sees CELL_OK here stops looking for the real failure. */
CELP_REFUSAL(cellCelpEncClose,
             "no handle was ever created; CELL_OK would tell the title its encoder "
             "lived (cellCelpEnc.cpp:51-55)")

/* Start accepts the mode/rate/word-size triple and the output buffer
 * (CellCelpEncParam, cellCelpEnc.h:61-69); accepting them with no codec behind
 * is the fake success in its purest form. */
CELP_REFUSAL(cellCelpEncStart,
             "Start would accept 16 kHz/RPE and an output buffer, then never produce "
             "a bitstream (cellCelpEnc.cpp:57-61)")

/* End terminates a sequence. Nothing is running, and there is nothing to flush. */
CELP_REFUSAL(cellCelpEncEnd,
             "no sequence is running, and CELL_OK would report a flush that did not "
             "happen (cellCelpEnc.cpp:63-67)")

/* EncodeFrame IS the encoder: RPE analysis, the synthesis filter and the bit
 * packing. Neither this port nor the reference has one. */
CELP_REFUSAL(cellCelpEncEncodeFrame,
             "this is the encoder itself -- RPE analysis, synthesis filter and bit "
             "packing -- and no implementation exists here (cellCelpEnc.cpp:69-73)")

/* WaitForOutput blocks on a queue that EncodeFrame fills. A queue that never
 * fills cannot be waited on; CELL_OK would claim a frame is ready. */
CELP_REFUSAL(cellCelpEncWaitForOutput,
             "the output queue is never filled, so CELL_OK would claim a frame is "
             "ready (cellCelpEnc.cpp:75-79)")

/* GetAu writes the AU bytes into outBuffer and {startAddr,size} into auItem
 * (CellCelpEncAuInfo, cellCelpEnc.h:71-75). Leaving both untouched is the
 * difference between a diagnosable refusal and a silent empty bitstream. */
CELP_REFUSAL(cellCelpEncGetAu,
             "GetAu must write the AU bytes and {startAddr,size}; refusing leaves "
             "the caller's buffer whole instead of half-filled (cellCelpEnc.cpp:81-85)")

}  // namespace hle
