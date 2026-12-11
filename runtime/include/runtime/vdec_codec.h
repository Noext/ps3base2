/* ps3base -- the cellVdec codec contract, as far as this tree is willing to answer it.
 *
 * Every value below is READ, not remembered:
 *   /root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/cellVdec.h
 *     CellVdecError         :4-14      error codes
 *     CellVdecCodecType     :16-28     the type values (sparse: 4, 6, 8, 10, 12 are absent)
 *     CellVdecAttr          :104-110   the 16 bytes cellVdecQueryAttr writes
 *     MPEG2_level           :510-516   the four MPEG-2 levels
 *   .../cellVdec.cpp
 *     check_codec_type()    :1214-1217 which codec_type values are legal at all
 *     get_internal_profile_level<mpeg2>() :811-848  level > MP_HL is refused
 *     cellVdecQueryAttrEx() :1302-1468 zeroes memSize (:1311) before it validates,
 *                                     and refuses with CELL_VDEC_ERROR_ARG
 *
 * The split this header draws is the one the runtime actually has:
 *
 *   MPEG-2  decoded natively (media::Codec::Mpeg2), the attribute is written whole.
 *   the rest  the console accepts these codec types, we do not decode them. They are
 *             refused by NAME with CELL_ENOSYS -- never CELL_VDEC_ERROR_ARG, which
 *             would blame the caller for a limit of ours -- and nothing is written
 *             into the caller's structure. The codec-specific structures
 *             (CellVdecAvcInfo, CellVdecMpeg4Info, ...) are produced by decoding, so
 *             there is no honest way to fill them here; inventing one is the fake
 *             success this file exists to avoid.
 *   a type value the console itself rejects keeps the reference's CELL_VDEC_ERROR_ARG
 *   and its write-then-refuse order.
 */
#ifndef PS3BASE_RUNTIME_VDEC_CODEC_H
#define PS3BASE_RUNTIME_VDEC_CODEC_H

#include "runtime/vdec_slots.h"

#include <cstdint>
#include <cstring>

namespace vdec_codec {

/* CellVdecError, cellVdec.h:4-14. */
enum : int32_t {
    ERR_ARG = static_cast<int32_t>(0x80610101u),
    ERR_SEQ = static_cast<int32_t>(0x80610102u),
    ERR_BUSY = static_cast<int32_t>(0x80610103u),
    ERR_EMPTY = static_cast<int32_t>(0x80610104u),
    ERR_FATAL = static_cast<int32_t>(0x80610180u),
};

/* CELL_ENOSYS (runtime/include/runtime/kernel.h:14): "not implemented here". It is
 * deliberately NOT a member of the module's own error space -- inventing one of the
 * module's codes for a limit of ours is the cellSpurs mistake. */
constexpr int32_t ERR_NOSYS = static_cast<int32_t>(0x80010003u);

/* CellVdecCodecType, cellVdec.h:16-28. */
enum : uint32_t {
    MPEG2 = 0,
    AVC = 1,
    MPEG4 = 2,
    VC1 = 3,
    DIVX = 5,
    JVT = 7,
    DIVX3_11 = 9,
    MVC = 11,
    MVC2 = 13,
    TYPE_MAX = 14,
};

/* MPEG2_level, cellVdec.h:510-516. */
enum : uint32_t { MP_LL = 0, MP_ML = 1, MP_H14 = 2, MP_HL = 3 };

/* CellVdecAttr: memSize(4) + cmdDepth(u8 at 4, padded to 8) + decoderVerUpper(8) +
 * decoderVerLower(12) = 16 bytes, which is what cellVdecQueryAttr hands the caller. */
constexpr uint32_t kAttrBytes = 16;
/* The amount of guest memory the decoder asks the caller for. It is the same pool the
 * slot geometry carves up, so the number lives in one place: vdec_slots.h. */
constexpr uint32_t kMemSize = vdecslots::kMemSize;
constexpr uint8_t kCmdDepth = 4;
/* The reference hard-codes the upper version word (cellVdec.cpp:1465). The lower one is
 * the firmware decoder's, which RPCS3 asks of libsmvd2 (smvd2GetVersionNumber); this
 * tree has no libsmvd2 handler to ask, so the previous value is kept -- it is the one
 * field of the attribute that is not measured. */
constexpr uint32_t kVerUpper = 0x4890000;
constexpr uint32_t kVerLower = 0x00020000;

/* check_codec_type(), cellVdec.cpp:1214-1217:
 *     codec_type <= MPEG4 || (codec_type < MAX && (codec_type & 1)) */
inline bool valid_type(uint32_t codec) {
    return codec <= MPEG4 || (codec < TYPE_MAX && (codec & 1u));
}

/* The only codec this runtime decodes. */
inline bool implemented(uint32_t codec) { return codec == MPEG2; }

/* The name the refusal log carries, so a run reads which codec stopped it. */
inline const char* name(uint32_t codec) {
    switch (codec) {
    case MPEG2: return "MPEG-2";
    case AVC: return "H.264/AVC";
    case MPEG4: return "MPEG-4 part 2";
    case VC1: return "VC-1";
    case DIVX: return "DivX";
    case JVT: return "JVT/H.264";
    case DIVX3_11: return "DivX 3.11";
    case MVC: return "MVC";
    case MVC2: return "MVC2";
    default: return "unknown";
    }
}

enum class Verdict : uint8_t {
    /* MPEG-2 with a level it accepts: the whole attribute is written, CELL_OK. */
    Ok,
    /* A type value or level the console itself refuses: memSize = 0 then
     * CELL_VDEC_ERROR_ARG, in the reference's order. */
    ArgZero,
    /* Legal on the console, not decoded here: CELL_ENOSYS, nothing written. */
    Refused,
};

inline Verdict query_verdict(uint32_t codec, uint32_t level) {
    if (!valid_type(codec)) return Verdict::ArgZero;
    if (implemented(codec)) return level <= MP_HL ? Verdict::Ok : Verdict::ArgZero;
    return Verdict::Refused;
}

/* The 16 bytes of CellVdecAttr, big-endian on the wire. Written in one place so the
 * handler and the test cannot disagree about a field. */
inline void write_attr(uint8_t* dst) {
    std::memset(dst, 0, kAttrBytes);
    dst[0] = uint8_t(kMemSize >> 24);
    dst[1] = uint8_t(kMemSize >> 16);
    dst[2] = uint8_t(kMemSize >> 8);
    dst[3] = uint8_t(kMemSize);
    dst[4] = kCmdDepth;
    dst[8] = uint8_t(kVerUpper >> 24);
    dst[9] = uint8_t(kVerUpper >> 16);
    dst[10] = uint8_t(kVerUpper >> 8);
    dst[11] = uint8_t(kVerUpper);
    dst[12] = uint8_t(kVerLower >> 24);
    dst[13] = uint8_t(kVerLower >> 16);
    dst[14] = uint8_t(kVerLower >> 8);
    dst[15] = uint8_t(kVerLower);
}

}  // namespace vdec_codec

#endif
