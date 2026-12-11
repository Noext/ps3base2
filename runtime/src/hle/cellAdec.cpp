/* ps3base -- cellAdec: the audio decoder dispatcher.
 *
 * Fiche docs/conformite/scan/codecs.json and media.json (the ADEC fiche cited
 * here earlier, scan/adec-impl.md, was never committed), measured against the
 * firmware and the reference:
 *   - the public surface is ten NIDs (QueryAttr, Open, OpenEx, OpenExt, Close,
 *     StartSeq, EndSeq, DecodeAu, GetPcm, GetPcmItem); there is no Init/Term/
 *     Create, and fw/4.91/libadec.prx exports exactly the same ten;
 *   - the module never reads a bitstream: it is an orchestrator that hands work
 *     to one of twelve CellAdecCoreOps slots, and only LPCM and ATRAC3+ have a
 *     body. Every other codec's table comes from its own firmware PRX (LLE);
 *   - ssx does not use LPCM. Its journal shows ADEC_CELP -> libadec ->
 *     libcelpdec, then CELPENC and libmic (voice messaging). The codec it needs
 *     is libcelpdec.sprx, which is LLE.
 *
 * So there is nothing honest to compute here yet: without a codec table, a real
 * QueryAttr would have to invent sizes and an Open would hand out a handle that
 * can never decode. Answering CELL_ENOSYS and naming the codec path leaves the
 * title with a diagnosable failure instead of r3 = 0 -- the fake success this
 * module used to produce (one log for the whole process, structure untouched).
 *
 * The next step is the LLE line for libcelpdec in the port's files.firmware, not
 * twelve handlers.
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
