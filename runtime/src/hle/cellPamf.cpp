/* ps3base -- cellPamf, the PS3 media container (PAMF).
 *
 * Fiche docs/conformite/scan/pamf-impl.md. This first commit is the probe only:
 * GetHeaderSize, which is what a title calls to recognise the container and
 * learn where its data block starts. The stream table (ReaderInitialize,
 * GetNumberOfStreams, the six stream calls) follows in the next commit; the
 * point of separating them is that this one is small enough to test exactly.
 *
 * Header layout, from the reference's PamfHeader (cellPamf.h:418-430):
 *   0x00 magic "PAMF", 0x04 version "0040" or "0041",
 *   0x08 header_size, 0x0C data_size, both in units of 0x800 bytes.
 * Nothing past 0x54 is read here, so a 0x800-byte buffer is enough.
 *
 * The four refusals are the console's own codes:
 *   UNKNOWN_TYPE        0x80610504  magic is not "PAMF"
 *   UNSUPPORTED_VERSION 0x80610505  version is neither 0040 nor 0041
 *   INVALID_PAMF        0x80610502  header_size == 0, or the sizes do not add up
 *   INVALID_ARG         0x80610503  (used by the stream calls, not here)
 */
#include "common.h"

namespace hle {

namespace {
constexpr int32_t PAMF_STREAM_NOT_FOUND = static_cast<int32_t>(0x80610501);
constexpr int32_t PAMF_INVALID_PAMF = static_cast<int32_t>(0x80610502);
constexpr int32_t PAMF_INVALID_ARG = static_cast<int32_t>(0x80610503);
constexpr int32_t PAMF_UNKNOWN_TYPE = static_cast<int32_t>(0x80610504);
constexpr int32_t PAMF_UNSUPPORTED_VERSION = static_cast<int32_t>(0x80610505);

constexpr uint32_t PAMF_UNIT = 0x800;

uint32_t be32(uint32_t ea) { return vm::read32(ea); }

/* "0040" and "0041" as the big-endian words the header carries. */
constexpr uint32_t TAG_0040 = 0x30303430u;
constexpr uint32_t TAG_0041 = 0x30303431u;
constexpr uint32_t TAG_PAMF = 0x50414D46u;
}  // namespace

/* cellPamfGetHeaderSize( const void* pAddr, u64 fileSize, u64* pSize ) -> s32.
 * Fiche 2.1, reference cellPamf.cpp:671 -> :68-96.
 *
 * fileSize == 0 disables the sum check: that is the shape a title uses when it
 * has read the first sector but does not know the file length yet. pSize may be
 * null -- the reference then only validates. */
HLE_FUNC(cellPamf, cellPamfGetHeaderSize) {
    const uint32_t addr = a32(ctx, 0);
    const uint64_t file_size = a64(ctx, 1);
    const uint32_t size_ea = a32(ctx, 2);

    if (!addr || !vm::range_mapped(addr, 0x54)) {
        LOG_WARN("cellPamf", "GetHeaderSize: header at 0x%08x is not readable -> INVALID_ARG", addr);
        return ret(ctx, PAMF_INVALID_ARG);
    }
    if (be32(addr + 0x00) != TAG_PAMF) {
        LOG_WARN("cellPamf", "GetHeaderSize: magic 0x%08x is not PAMF -> UNKNOWN_TYPE", be32(addr));
        return ret(ctx, PAMF_UNKNOWN_TYPE);
    }
    const uint32_t version = be32(addr + 0x04);
    if (version != TAG_0040 && version != TAG_0041) {
        LOG_WARN("cellPamf", "GetHeaderSize: version 0x%08x -> UNSUPPORTED_VERSION", version);
        return ret(ctx, PAMF_UNSUPPORTED_VERSION);
    }
    const uint64_t header_size = uint64_t(be32(addr + 0x08)) * PAMF_UNIT;
    const uint64_t data_size = uint64_t(be32(addr + 0x0C)) * PAMF_UNIT;
    if (header_size == 0 || (file_size != 0 && header_size + data_size != file_size)) {
        LOG_WARN("cellPamf", "GetHeaderSize: header 0x%llx + data 0x%llx != fileSize 0x%llx -> INVALID_PAMF",
                 static_cast<unsigned long long>(header_size),
                 static_cast<unsigned long long>(data_size),
                 static_cast<unsigned long long>(file_size));
        return ret(ctx, PAMF_INVALID_PAMF);
    }
    if (size_ea && vm::range_mapped(size_ea, 8)) vm::write64(size_ea, header_size);
    LOG_INFO("cellPamf", "GetHeaderSize: header 0x%llx data 0x%llx",
             static_cast<unsigned long long>(header_size), static_cast<unsigned long long>(data_size));
    ret(ctx, 0);
}

/* --- the reader state ----------------------------------------------------
 * Offsets read from the reference's own structures (cellPamf.h, all packed
 * align 1):
 *   CellPamfReader  0x80: headerSize 0x00 u64, dataSize 0x08 u64,
 *        attribute 0x10, isPsmf 0x14 u16, version 0x16 u16,
 *        currentGroupingPeriodIndex 0x18, currentGroupIndex 0x1C,
 *        currentStreamIndex 0x20, then header 0x24, sequenceInfo 0x28,
 *        currentGroupingPeriod 0x2C, currentGroup 0x30, currentStream 0x34.
 *   PamfSequenceInfo: start_pts_high 0x06, start_pts_low 0x08,
 *        end_pts_high 0x0C (u16!), end_pts_low 0x0E, mux_rate_bound 0x12,
 *        total_stream_num 0x1A, grouping_period_num 0x1F,
 *        grouping_periods 0x20. The end_pts_high field is a u16, not a u32:
 *        transcribing it as u32 shifted everything after it by two bytes
 *        (audit/pamf-review.md).
 *   PamfGroupingPeriod: group_num 0x11, groups 0x12.
 *   PamfGroup: stream_num 0x05, streams 0x06 (48 bytes each).
 *   PamfStreamHeader: coding_type 0x00, stream_id 0x04,
 *        private_stream_id 0x05, data[32] at 0x10.
 */
namespace {
constexpr uint32_t READER_SIZE = 0x80;
constexpr uint32_t R_HEADER_SIZE = 0x00;
constexpr uint32_t R_DATA_SIZE = 0x08;
constexpr uint32_t R_ATTRIBUTE = 0x10;
constexpr uint32_t R_ISPAMF = 0x14;
constexpr uint32_t R_VERSION = 0x16;
constexpr uint32_t R_GPI = 0x18;
constexpr uint32_t R_GI = 0x1C;
constexpr uint32_t R_SI = 0x20;
constexpr uint32_t R_HEADER = 0x24;
constexpr uint32_t R_SEQ = 0x28;
constexpr uint32_t R_PERIOD = 0x2C;
constexpr uint32_t R_GROUP = 0x30;
constexpr uint32_t R_STREAM = 0x34;

constexpr uint32_t SEQ_GROUPING_PERIOD_NUM = 0x1F;
constexpr uint32_t SEQ_PERIODS = 0x20;
constexpr uint32_t PERIOD_GROUP_NUM = 0x11;
constexpr uint32_t PERIOD_GROUPS = 0x12;
constexpr uint32_t GROUP_STREAM_NUM = 0x05;
constexpr uint32_t GROUP_STREAMS = 0x06;
constexpr uint32_t STREAM_SIZE = 48;
constexpr uint32_t STREAM_CODING_TYPE = 0x00;
constexpr uint32_t STREAM_ID = 0x04;
constexpr uint32_t STREAM_PRIVATE_ID = 0x05;

void set_stream_with_index(uint32_t self, uint32_t index);
}

/* cellPamfReaderInitialize( pSelf, pAddr, u64 fileSize, attribute ) -> s32.
 * Fiche 2.2, reference :730-772. attribute & 1 asks for pamfVerify, which this
 * runtime does not implement yet: headerSize and dataSize then stay 0, exactly
 * as on the console when verification is skipped. */
HLE_FUNC(cellPamf, cellPamfReaderInitialize) {
    const uint32_t self = a32(ctx, 0), addr = a32(ctx, 1);
    const uint64_t file_size = a64(ctx, 2);
    const uint32_t attribute = a32(ctx, 3);
    if (!self || !vm::range_mapped(self, READER_SIZE)) return ret(ctx, PAMF_INVALID_ARG);
    if (!addr || !vm::range_mapped(addr, 0x54)) return ret(ctx, PAMF_INVALID_ARG);

    pgw::fill(self, 0, READER_SIZE);
    vm::write32(self + R_ATTRIBUTE, attribute);
    if (attribute & 1) {
        /* VERIFY_ON: the validator is a twenty-step checker we do not have yet.
         * Refuse explicitly rather than pretend the stream table was verified. */
        LOG_WARN("cellPamf", "ReaderInitialize: attribute VERIFY_ON is not implemented -> INVALID_PAMF");
        return ret(ctx, PAMF_INVALID_PAMF);
    }
    (void)file_size;
    vm::write32(self + R_HEADER, addr);
    vm::write32(self + R_SEQ, addr + 0x50);
    vm::write32(self + R_GPI, 0xFFFFFFFFu);
    vm::write32(self + R_GI, 0xFFFFFFFFu);
    vm::write32(self + R_SI, 0xFFFFFFFFu);
    if (!vm::ptr(addr + 0x50)[SEQ_GROUPING_PERIOD_NUM]) {
        LOG_WARN("cellPamf", "ReaderInitialize: grouping_period_num is 0 -> INVALID_PAMF");
        return ret(ctx, PAMF_INVALID_PAMF);
    }
    vm::write32(self + R_GPI, 0);
    vm::write32(self + R_PERIOD, addr + 0x50 + SEQ_PERIODS);
    if (vm::ptr(addr + 0x50 + SEQ_PERIODS)[PERIOD_GROUP_NUM]) {
        vm::write32(self + R_GI, 0);
        vm::write32(self + R_GROUP, addr + 0x50 + SEQ_PERIODS + PERIOD_GROUPS);
        set_stream_with_index(self, 0);   /* the reference ignores its result */
    }
    LOG_INFO("cellPamf", "ReaderInitialize: attribute 0x%x, periods at 0x%08x", attribute,
             addr + 0x50);
    ret(ctx, 0);
}

namespace {
void set_stream_with_index(uint32_t self, uint32_t index) {
    const uint32_t group = vm::read32(self + R_GROUP);
    if (!group) return;
    const uint8_t num = vm::ptr(group)[GROUP_STREAM_NUM];
    if (index >= num) return;
    vm::write32(self + R_SI, index);
    vm::write32(self + R_STREAM, group + GROUP_STREAMS + index * STREAM_SIZE);
}
}

/* cellPamfReaderSetStreamWithIndex( pSelf, index ) -> s32, reference :878-901. */
HLE_FUNC(cellPamf, cellPamfReaderSetStreamWithIndex) {
    const uint32_t self = a32(ctx, 0), index = a32(ctx, 1);
    if (!self || !vm::range_mapped(self, READER_SIZE)) return ret(ctx, PAMF_INVALID_ARG);
    const uint32_t group = vm::read32(self + R_GROUP);
    if (!group) return ret(ctx, PAMF_INVALID_PAMF);
    if (index >= vm::ptr(group)[GROUP_STREAM_NUM]) return ret(ctx, PAMF_INVALID_ARG);
    set_stream_with_index(self, index);
    ret(ctx, 0);
}

/* cellPamfReaderGetNumberOfStreams( pSelf ) -> u8 in r3, NOT a code.
 * Reference :832-838 reads currentGroup->stream_num with no validation. */
HLE_FUNC(cellPamf, cellPamfReaderGetNumberOfStreams) {
    const uint32_t self = a32(ctx, 0);
    if (!self || !vm::range_mapped(self, READER_SIZE)) return ret(ctx, 0);
    const uint32_t group = vm::read32(self + R_GROUP);
    if (!group || !vm::range_mapped(group, GROUP_STREAMS)) return ret(ctx, 0);
    ret(ctx, vm::ptr(group)[GROUP_STREAM_NUM]);
}

/* --- stream type <-> channel, reference :214-296 and :1031-1081 ---------- */
namespace {
bool stream_type_and_channel(uint8_t coding, uint8_t stream_id, uint8_t private_id, uint8_t* type,
                             uint8_t* channel) {
    auto ch = [&](uint8_t id) { return static_cast<uint8_t>(id & 0x0f); };
    switch (coding) {
    case 0x1b: *type = 0; *channel = ch(stream_id); return true;          /* AVC */
    case 0x02: *type = 1; *channel = ch(stream_id); return true;          /* M2V */
    case 0xdc: *type = 2; *channel = ch(private_id); return true;         /* ATRAC3+ */
    case 0x80: *type = 3; *channel = ch(private_id); return true;         /* LPCM */
    case 0x81: *type = 4; *channel = ch(private_id); return true;         /* AC3 */
    case 0xdd: *type = 5; *channel = ch(private_id); return true;         /* USER_DATA */
    case 0xff:                                                            /* PSMF */
        if (stream_id == 0xe0 || stream_id == 0xbd) {
            *type = static_cast<uint8_t>(stream_id == 0xe0 ? 6 : 7);
            *channel = ch(private_id);
            return true;
        }
        return false;
    default: return false;
    }
}
}

/* cellPamfReaderGetStreamTypeAndChannel( pSelf, pType, pCh ) -> s32, :1065. */
HLE_FUNC(cellPamf, cellPamfReaderGetStreamTypeAndChannel) {
    const uint32_t self = a32(ctx, 0), type_ea = a32(ctx, 1), ch_ea = a32(ctx, 2);
    if (!self || !vm::range_mapped(self, READER_SIZE)) return ret(ctx, PAMF_INVALID_ARG);
    const uint32_t stream = vm::read32(self + R_STREAM);
    if (!stream || !vm::range_mapped(stream, STREAM_SIZE)) return ret(ctx, PAMF_INVALID_PAMF);
    const uint8_t* p = vm::ptr(stream);
    uint8_t type = 0, ch = 0;
    if (!stream_type_and_channel(p[STREAM_CODING_TYPE], p[STREAM_ID], p[STREAM_PRIVATE_ID], &type, &ch))
        return ret(ctx, PAMF_STREAM_NOT_FOUND);
    if (type_ea) vm::ptr(type_ea)[0] = type;
    if (ch_ea) vm::ptr(ch_ea)[0] = ch;
    ret(ctx, 0);
}

/* cellPamfStreamTypeToEsFilterId( type, ch, pEsFilterId ) -> s32, :1031-1054.
 * CellCodecEsFilterId is 16 bytes; the ids are built the console's way. */
HLE_FUNC(cellPamf, cellPamfStreamTypeToEsFilterId) {
    const uint32_t type = a32(ctx, 0), ch = a32(ctx, 1), out = a32(ctx, 2);
    if (!out || !vm::range_mapped(out, 16)) return ret(ctx, PAMF_INVALID_ARG);
    pgw::fill(out, 0, 16);
    /* CellCodecEsFilterId: filterIdMajor is a be32 at 0x00, filterIdMinor a
     * be32 at 0x04 (scan/pamf-offsets.md). Writing single bytes at 0x08/0x09 put
     * the ids where nothing reads them. */
    uint32_t major = 0, minor = 0;
    switch (type) {
    case 0:            /* AVC  */
    case 1:            /* M2V  */
        major = 0xe0; minor = ch & 0x0f; break;
    case 2:            /* ATRAC3+ */
        major = 0xbd; minor = ch & 0x0f; break;
    case 3:            /* LPCM */
        major = 0xbd; minor = 0x40 | (ch & 0x0f); break;
    case 4:            /* AC3  */
        major = 0xbd; minor = 0x30 | (ch & 0x0f); break;
    case 5:            /* USER_DATA */
        major = 0xbd; minor = 0x20 | (ch & 0x0f); break;
    default: return ret(ctx, PAMF_INVALID_ARG);
    }
    vm::write32(out + 0x00, major);
    vm::write32(out + 0x04, minor);
    ret(ctx, 0);
}

/* cellPamfReaderGetPresentationEndTime( pSelf, pTimeStamp ) -> s32.
 * Reference :796-816 copies sequenceInfo->end_pts_high/low and always succeeds.
 * CellCodecTimeStamp is 8 bytes: upper u32 then lower u32. */
HLE_FUNC(cellPamf, cellPamfReaderGetPresentationEndTime) {
    const uint32_t self = a32(ctx, 0), ts = a32(ctx, 1);
    if (!self || !vm::range_mapped(self, READER_SIZE)) return ret(ctx, PAMF_INVALID_ARG);
    if (!ts || !vm::range_mapped(ts, 8)) return ret(ctx, PAMF_INVALID_ARG);
    const uint32_t seq = vm::read32(self + R_SEQ);
    if (!seq || !vm::range_mapped(seq, 0x14)) return ret(ctx, PAMF_INVALID_PAMF);
    vm::write32(ts + 0, vm::read16(seq + 0x0C));
    vm::write32(ts + 4, vm::read32(seq + 0x0E));
    ret(ctx, 0);
}

/* cellPamfReaderGetStreamInfo( pSelf, pInfo, size ) -> s32.
 * Fiche 4.6, reference :1108-1348: one structure per stream type, written FIELD
 * BY FIELD -- the padding bytes the caller seeded are left as they were, which
 * is why there is no memset here. Guards: size below the structure's size is
 * INVALID_ARG, and USER_DATA has no structure at all.
 *
 * CellPamfAvcInfo 0x20, CellPamfM2vInfo 0x18, audio structures 8 bytes. */
HLE_FUNC(cellPamf, cellPamfReaderGetStreamInfo) {
    const uint32_t self = a32(ctx, 0), info = a32(ctx, 1), size = a32(ctx, 2);
    if (!self || !vm::range_mapped(self, READER_SIZE)) return ret(ctx, PAMF_INVALID_ARG);
    if (!info) return ret(ctx, PAMF_INVALID_ARG);
    const uint32_t stream = vm::read32(self + R_STREAM);
    if (!stream || !vm::range_mapped(stream, STREAM_SIZE)) return ret(ctx, PAMF_INVALID_PAMF);
    const uint8_t* p = vm::ptr(stream);
    uint8_t type = 0, ch = 0;
    if (!stream_type_and_channel(p[STREAM_CODING_TYPE], p[STREAM_ID], p[STREAM_PRIVATE_ID], &type, &ch))
        return ret(ctx, PAMF_INVALID_PAMF);
    if (!vm::range_mapped(info, size)) return ret(ctx, PAMF_INVALID_ARG);
    const uint8_t* d = p + 0x10;   /* PamfStreamHeader::data[32] */

    switch (type) {
    case 0: {   /* AVC */
        if (size < 0x20) return ret(ctx, PAMF_INVALID_ARG);
        const uint8_t flags = d[2];
        const bool vsi = (flags >> 6) & 1;
        vm::ptr(info)[0x00] = d[0];
        vm::ptr(info)[0x01] = d[1];
        vm::ptr(info)[0x02] = static_cast<uint8_t>(flags >> 7);
        vm::ptr(info)[0x03] = static_cast<uint8_t>(vsi ? 1 : 0);
        /* frameRateInfo is (x2 & 0x0f) - 1 for AVC: the console's off-by-one. */
        vm::ptr(info)[0x04] = static_cast<uint8_t>((flags & 0x0f) - 1);
        vm::ptr(info)[0x05] = d[3];
        const bool sar = d[3] == 0xff;
        vm::write16(info + 0x06, sar ? vm::read16(stream + 0x10 + 4) : 0);
        vm::write16(info + 0x08, sar ? vm::read16(stream + 0x10 + 6) : 0);
        /* The two reserved bytes at 0x18/0x1A shift the size/crop block: the
         * sizes are at union+0x09 and +0x0B, not +0x08/+0x09
         * (scan/pamf-offsets.md, measured with offsetof). */
        vm::write16(info + 0x0A, static_cast<uint16_t>(d[9] * 16));
        vm::write16(info + 0x0C, static_cast<uint16_t>(d[11] * 16));
        vm::write16(info + 0x0E, vm::read16(stream + 0x10 + 0x0C));
        vm::write16(info + 0x10, vm::read16(stream + 0x10 + 0x0E));
        vm::write16(info + 0x12, vm::read16(stream + 0x10 + 0x10));
        vm::write16(info + 0x14, vm::read16(stream + 0x10 + 0x12));
        const uint8_t x14 = d[0x14];
        vm::ptr(info)[0x16] = static_cast<uint8_t>(vsi ? (x14 >> 5) : 0);
        vm::ptr(info)[0x17] = static_cast<uint8_t>(vsi ? ((x14 >> 4) & 1) : 0);
        vm::ptr(info)[0x18] = static_cast<uint8_t>(vsi ? d[15] : 0);
        vm::ptr(info)[0x19] = static_cast<uint8_t>(vsi ? d[16] : 0);
        vm::ptr(info)[0x1A] = static_cast<uint8_t>(vsi ? d[17] : 0);
        const uint8_t x18 = d[0x18];
        vm::ptr(info)[0x1B] = static_cast<uint8_t>(x18 >> 7);
        vm::ptr(info)[0x1C] = static_cast<uint8_t>((x18 >> 6) & 1);
        vm::ptr(info)[0x1D] = static_cast<uint8_t>((x18 >> 4) & 3);
        vm::ptr(info)[0x1E] = static_cast<uint8_t>(x18 & 3);
        vm::ptr(info)[0x1F] = d[0x19];
        break;
    }
    case 1: {   /* M2V: same shape, frameRateInfo WITHOUT the minus one */
        if (size < 0x18) return ret(ctx, PAMF_INVALID_ARG);
        const uint8_t flags = d[2];
        const uint8_t pli = d[0];
        vm::ptr(info)[0x00] = static_cast<uint8_t>(pli == 0x44 ? 3 : pli == 0x48 ? 1 : 0xFF);
        vm::ptr(info)[0x01] = static_cast<uint8_t>(flags >> 7);
        const bool vsi = (flags >> 6) & 1;
        vm::ptr(info)[0x02] = static_cast<uint8_t>(vsi ? 1 : 0);
        vm::ptr(info)[0x03] = static_cast<uint8_t>(flags & 0x0f);
        vm::ptr(info)[0x04] = d[3];
        const bool sar = d[3] == 0xff;
        vm::write16(info + 0x06, sar ? vm::read16(stream + 0x10 + 4) : 0);
        vm::write16(info + 0x08, sar ? vm::read16(stream + 0x10 + 6) : 0);
        vm::write16(info + 0x0A, static_cast<uint16_t>(d[9] * 16));
        vm::write16(info + 0x0C, static_cast<uint16_t>(d[11] * 16));
        vm::write16(info + 0x0E, vm::read16(stream + 0x10 + 0x0C));
        vm::write16(info + 0x10, vm::read16(stream + 0x10 + 0x0E));
        const uint8_t x14 = d[0x14];
        vm::ptr(info)[0x12] = static_cast<uint8_t>(vsi ? (x14 >> 5) : 0);
        vm::ptr(info)[0x13] = static_cast<uint8_t>(vsi ? ((x14 >> 4) & 1) : 0);
        vm::ptr(info)[0x14] = static_cast<uint8_t>(vsi ? d[15] : 0);
        vm::ptr(info)[0x15] = static_cast<uint8_t>(vsi ? d[16] : 0);
        vm::ptr(info)[0x16] = static_cast<uint8_t>(vsi ? d[17] : 0);
        break;
    }
    case 2:     /* ATRAC3+ */
    case 3:     /* LPCM */
    case 4: {   /* AC3: sampling frequency is a CODE, not Hz */
        if (size < 8) return ret(ctx, PAMF_INVALID_ARG);
        vm::write32(info + 0x00, vm::read32(stream + 0x10) & 0x0f);
        /* numberOfChannels is data[2]; bitsPerSample is data[4] >> 6
         * (scan/pamf-offsets.md). Reading data[4] gave the bps as channels. */
        vm::ptr(info)[0x04] = static_cast<uint8_t>(d[2] & 0x0f);
        if (type == 3) vm::write16(info + 0x06, static_cast<uint16_t>(d[4] >> 6));
        break;
    }
    case 5:     /* USER_DATA */
    case 9:
        return ret(ctx, PAMF_INVALID_ARG);
    case 6: {   /* PSMF_AVC: two u16 */
        if (size < 4) return ret(ctx, PAMF_INVALID_ARG);
        vm::write16(info + 0, vm::read16(stream + 0x10));
        vm::write16(info + 2, vm::read16(stream + 0x12));
        break;
    }
    default:    /* PSMF audio: two u8 */
        if (size < 2) return ret(ctx, PAMF_INVALID_ARG);
        vm::ptr(info)[0] = d[0];
        vm::ptr(info)[1] = d[1];
        break;
    }
    ret(ctx, 0);
}

/* --- the calls this module does not implement yet -----------------------
 * GetStreamInfo copies a different structure per stream type (240 lines in the
 * reference) and the seven remaining NIDs are outside what our four ports
 * import. Naming them beats the r3 = 0 the unresolved branch produced. */
namespace {
constexpr int32_t PAMF_ENOSYS = static_cast<int32_t>(0x80010003);
}

#define PAMF_REFUSAL(export)                                                   \
    static void pamf_refuse_##export(ppu::Context& c, uint8_t*) {              \
        LOG_WARN("cellPamf", #export ": not implemented -> CELL_ENOSYS");      \
        ret(c, PAMF_ENOSYS);                                                   \
    }                                                                          \
    static hle::Reg pamf_reg_##export("cellPamf", #export, pamf_refuse_##export)

PAMF_REFUSAL(cellPamfVerify);
PAMF_REFUSAL(cellPamfGetHeaderSize2);
PAMF_REFUSAL(cellPamfReaderGetNumberOfSpecificStreams);
PAMF_REFUSAL(cellPamfReaderSetStreamWithTypeAndChannel);
PAMF_REFUSAL(cellPamfReaderGetEsFilterId);
PAMF_REFUSAL(cellPamfReaderGetEpWithTimeStamp);
PAMF_REFUSAL(cellPamfReaderGetEpWithIndex);
PAMF_REFUSAL(cellPamfGetStreamOffsetAndSize);
PAMF_REFUSAL(cellPamfReaderGetPresentationStartTime);
PAMF_REFUSAL(cellPamfReaderGetStreamIndex);
PAMF_REFUSAL(cellPamfReaderGetMuxRateBound);
PAMF_REFUSAL(cellPamfReaderGetNumberOfEp);
PAMF_REFUSAL(cellPamfReaderSetStreamWithTypeAndIndex);
PAMF_REFUSAL(cellPamfReaderGetEpIteratorWithIndex);
PAMF_REFUSAL(cellPamfReaderGetEpIteratorWithTimeStamp);
PAMF_REFUSAL(cellPamfEpIteratorGetEp);
PAMF_REFUSAL(cellPamfEpIteratorMove);

}  // namespace hle
