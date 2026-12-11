/* ps3base -- cellAdec: the audio decoder dispatcher.
 *
 * Fiche docs/conformite/scan/codecs.json and media.json (the ADEC fiche cited
 * here earlier, scan/adec-impl.md, was never committed), measured against the
 * firmware and the reference, and re-measured for this comment in
 * adec-faisabilite.md:
 *   - the public surface is ten NIDs (QueryAttr, Open, OpenEx, OpenExt, Close,
 *     StartSeq, EndSeq, DecodeAu, GetPcm, GetPcmItem); there is no Init/Term/
 *     Create, and fw/4.91/libadec.prx exports exactly the same ten;
 *   - the module never reads a bitstream: it is an orchestrator that hands work
 *     to one of twelve CellAdecCoreOps slots. Only LPCM has a body (850 lines in
 *     the reference, no external decoder); every other codec's twelve slots are
 *     a *data import*, a variable imported from that codec's own PRX;
 *   - ssx imports eight of the ten and does not use LPCM. Its journal shows
 *     ADEC_CELP -> libadec -> libcelpdec, then CELPENC and libmic (voice
 *     messaging); manches 363 and 365 measured zero calls into this module.
 *
 * "The codec lives in its firmware PRX, so lift it" is true and incomplete. What
 * adec-faisabilite.md measured about that path:
 *   - libcelpdec.sprx does decrypt here (tools/unself.py, 35 360 -> 54 712
 *     bytes), imports 0 variables, and exports the table the eight ssx entries
 *     reach through: FFE42C22, one CellAdecCoreOps of twelve function pointers.
 *     libadec imports 26 such variables from 23 modules; the lifter drops them
 *     (elf.rs:219, `let _ = num_var;`), which is 80 lines of plumbing, not the
 *     obstacle;
 *   - the decoder is not PPU code. libcelpdec carries an SPU program of 41 168
 *     bytes at file offset 0x1e80 (entry 0x3050) and runs it as a SPURS *task*:
 *     its 18 cellSpurs imports are the taskset API (CreateTaskset, CreateTask,
 *     QueuePushBody/PopBody), and this runtime has event flags and LFQueue only;
 *   - the table does not exist before the module runs either: the word at 0xc6dc
 *     is 0 in the decrypted image and still 0 after tools/prx_relocate.py, so a
 *     library start has to publish it, and no lifted module in this tree runs
 *     one -- loader.cpp links images at fixed bases and calls no start;
 *   - nine of the 28 VNIDs this family uses have no provider in 4.91 at all
 *     (DTS Core, DTS-HD, DTS-HD Core, WMA Pro, WMA LSL, TRHD, 2AAC, MP3S,
 *     M4Aac2chmod), so "lift the PRX" is not even a complete policy.
 *
 * So there is nothing honest to compute here yet: without a codec table, a real
 * QueryAttr would have to invent sizes and an Open would hand out a handle that
 * can never decode. Answering CELL_ENOSYS and naming the codec path leaves the
 * title with a diagnosable failure instead of r3 = 0 -- the fake success this
 * module used to produce (one log for the whole process, structure untouched).
 *
 * What would unblock the CELP path is a SPURS taskset in the runtime and the
 * ability to run an SPU ELF carried inside a PRX; running module starts and
 * resolving the imported data tables are the two smaller doors in front. Adding
 * libcelpdec to the port's files.firmware is not that step: an image linked at a
 * fixed base would call through a table nobody published.
 */
#include "common.h"

namespace hle {

namespace {
constexpr int32_t ADEC_ENOSYS = static_cast<int32_t>(0x80010003);
}

#define ADEC_REFUSAL(export)                                                   \
    static void adec_refuse_##export(ppu::Context& c, uint8_t*) {              \
        LOG_WARN("cellAdec",                                                   \
                 #export ": no audio decoder table in this runtime -> "        \
                 "CELL_ENOSYS (the codec lives in its firmware PRX: "          \
                 "libcelpdec/libatxdec, LLE)");                                \
        ret(c, ADEC_ENOSYS);                                                   \
    }                                                                          \
    static hle::Reg adec_reg_##export("cellAdec", #export, adec_refuse_##export)

ADEC_REFUSAL(cellAdecQueryAttr);
ADEC_REFUSAL(cellAdecOpen);
ADEC_REFUSAL(cellAdecOpenEx);
ADEC_REFUSAL(cellAdecOpenExt);
ADEC_REFUSAL(cellAdecClose);
ADEC_REFUSAL(cellAdecStartSeq);
ADEC_REFUSAL(cellAdecEndSeq);
ADEC_REFUSAL(cellAdecDecodeAu);
ADEC_REFUSAL(cellAdecGetPcm);
ADEC_REFUSAL(cellAdecGetPcmItem);

}  // namespace hle
