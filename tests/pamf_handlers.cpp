/* ps3base -- cellPamfGetHeaderSize, against a synthetic PAMF header.
 *
 * Fiche docs/conformite/scan/pamf-impl.md 2.1. The probe is what a title calls
 * to recognise the container, so every refusal is checked on its own header:
 * the wrong magic, the wrong version, a zero header size, and a file length
 * that does not match the two sizes added together. fileSize == 0 must skip
 * that last check, because that is the shape a title uses when it has read the
 * first sector but not the length.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../runtime/src/hle/cellPamf.cpp"

namespace {
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
}

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
}

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {
int64_t call(ppu::Context& ctx, void (*fn)(ppu::Context&, uint8_t*), uint64_t a0 = 0,
             uint64_t a1 = 0, uint64_t a2 = 0, uint64_t a3 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    ctx.gpr[6] = a3;
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}
uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }

constexpr int32_t INVALID_PAMF = static_cast<int32_t>(0x80610502);
constexpr int32_t UNKNOWN_TYPE = static_cast<int32_t>(0x80610504);
constexpr int32_t UNSUPPORTED_VERSION = static_cast<int32_t>(0x80610505);

/* magic, version, header_size, data_size, then zeros. */
void put_header(uint32_t ea, const char* magic, const char* version, uint32_t header_units,
                uint32_t data_units) {
    std::memset(vm::ptr(ea), 0, 0x800);
    std::memcpy(vm::ptr(ea) + 0x00, magic, 4);
    std::memcpy(vm::ptr(ea) + 0x04, version, 4);
    vm::write32(ea + 0x08, header_units);
    vm::write32(ea + 0x0C, data_units);
}
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    const uint32_t hdr = vm::alloc(vm::Region::Stack, 0x800, 0x800);
    const uint32_t size_ea = vm::alloc(vm::Region::Stack, 0x10, 0x8);
    CHECK(hdr && size_ea, "guest memory for the header and the output");

    /* ---- 1. a valid 0040 header: 2 units header, 3 units data ----------- */
    put_header(hdr, "PAMF", "0040", 2, 3);
    vm::write64(size_ea, 0);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 5 * 0x800, size_ea)) == 0,
          "a 0040 header whose sizes add up -> CELL_OK");
    CHECK(vm::read64(size_ea) == 2 * 0x800, "*pSize is header_size * 0x800, not the data size");

    /* ---- 2. 0041 is the other accepted version -------------------------- */
    put_header(hdr, "PAMF", "0041", 1, 1);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 2 * 0x800, size_ea)) == 0,
          "version 0041 is accepted");

    /* ---- 3. fileSize 0 disables the sum check --------------------------- */
    put_header(hdr, "PAMF", "0040", 2, 99);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 0, size_ea)) == 0,
          "fileSize 0 skips the sum check (first-sector case)");

    /* ---- 4. the four refusals ------------------------------------------ */
    put_header(hdr, "PSMF", "0040", 2, 3);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 0, size_ea)) ==
              static_cast<uint32_t>(UNKNOWN_TYPE),
          "a non-PAMF magic -> UNKNOWN_TYPE (0x80610504)");

    put_header(hdr, "PAMF", "0042", 2, 3);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 0, size_ea)) ==
              static_cast<uint32_t>(UNSUPPORTED_VERSION),
          "version 0042 -> UNSUPPORTED_VERSION (0x80610505)");

    put_header(hdr, "PAMF", "0040", 0, 3);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 0, size_ea)) ==
              static_cast<uint32_t>(INVALID_PAMF),
          "header_size 0 -> INVALID_PAMF (0x80610502)");

    put_header(hdr, "PAMF", "0040", 2, 3);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 4 * 0x800, size_ea)) ==
              static_cast<uint32_t>(INVALID_PAMF),
          "sizes that do not add up to fileSize -> INVALID_PAMF");

    /* ---- 5. a null pSize is legal: validate only ------------------------ */
    put_header(hdr, "PAMF", "0040", 2, 3);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 5 * 0x800, 0)) == 0,
          "a null pSize still validates and answers CELL_OK");

    /* ---- 6. ReaderInitialize + the stream table ------------------------- */
    uint32_t stream = 0;
    uint32_t self = 0;
    {
        /* A minimal but structurally exact header: seq at 0x50, one period at
         * 0x72, one group at 0x84, one AVC stream at 0x8A. */
        put_header(hdr, "PAMF", "0040", 2, 3);
        vm::ptr(hdr + 0x50)[0x1F] = 1;                 /* grouping_period_num */
        vm::ptr(hdr + 0x50 + 0x20)[0x11] = 1;          /* period: group_num */
        vm::ptr(hdr + 0x50 + 0x20 + 0x12)[0x05] = 1;   /* group: stream_num */
        stream = hdr + 0x50 + 0x20 + 0x12 + 0x06;
        vm::ptr(stream)[0x00] = 0x1b;                  /* coding_type AVC */
        vm::ptr(stream)[0x04] = 0xE2;                  /* stream_id: channel 2 */
        vm::write16(hdr + 0x50 + 0x0C, 0);             /* end_pts_high */
        vm::write32(hdr + 0x50 + 0x0E, 0x12345678);    /* end_pts_low */

        self = vm::alloc(vm::Region::Stack, 0x100, 0x10);
        std::memset(vm::ptr(self), 0xEE, 0x100);
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderInitialize, self, hdr, 5 * 0x800, 0)) == 0,
              "ReaderInitialize(attribute 0) -> CELL_OK");
        CHECK(vm::read32(self + 0x18) == 0, "currentGroupingPeriodIndex is 0, not -1");
        CHECK(vm::read32(self + 0x20) == 0, "SetStreamWithIndex(0) ran: currentStreamIndex is 0");
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetNumberOfStreams, self)) == 1,
              "GetNumberOfStreams returns the u8 count (1), not a code");

        const uint32_t type_ea = vm::alloc(vm::Region::Stack, 0x10, 0x4);
        const uint32_t ch_ea = vm::alloc(vm::Region::Stack, 0x10, 0x4);
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetStreamTypeAndChannel, self, type_ea,
                         ch_ea)) == 0,
              "GetStreamTypeAndChannel -> CELL_OK");
        CHECK(vm::ptr(type_ea)[0] == 0, "type 0 is AVC");
        CHECK(vm::ptr(ch_ea)[0] == 2, "channel is stream_id & 0x0f, so 2");

        const uint32_t ts = vm::alloc(vm::Region::Stack, 0x10, 0x8);
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetPresentationEndTime, self, ts)) == 0,
              "GetPresentationEndTime -> CELL_OK");
        CHECK(vm::read32(ts + 4) == 0x12345678, "it copies end_pts_low from the sequence info");

        /* VERIFY_ON is refused, not faked: we do not have the twenty-step
         * validator, and answering OK would claim the table was checked. */
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderInitialize, self, hdr, 5 * 0x800, 1)) ==
                  static_cast<uint32_t>(INVALID_PAMF),
              "ReaderInitialize with VERIFY_ON -> INVALID_PAMF (validator absent)");
    }

    {
        /* case 6's last check runs ReaderInitialize with VERIFY_ON, which zeroes
         * the reader before refusing -- so restore the state first. */
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderInitialize, self, hdr, 5 * 0x800, 0)) == 0,
              "ReaderInitialize again -> CELL_OK");
        const uint32_t info = vm::alloc(vm::Region::Stack, 0x40, 0x10);
        std::memset(vm::ptr(info), 0xEE, 0x40);
        vm::ptr(stream)[0x10 + 2] = 0xC5;
        vm::ptr(stream)[0x10 + 3] = 0x01;
        /* the sizes sit past the two reserved bytes: union+0x09 and +0x0B */
        vm::ptr(stream)[0x10 + 9] = 80;
        vm::ptr(stream)[0x10 + 11] = 45;
        const uint32_t rc = static_cast<uint32_t>(
            call(ctx, hle::hle_cellPamf_cellPamfReaderGetStreamInfo, self, info, 0x20));
        CHECK(rc == 0, "GetStreamInfo(AVC, size 0x20) -> CELL_OK");
        CHECK(vm::ptr(info)[0x02] == 1, "frameMbsOnlyFlag is x2 >> 7");
        CHECK(vm::ptr(info)[0x04] == 4, "AVC frameRateInfo is (x2 & 0xf) - 1, so 4");
        CHECK(vm::read16(info + 0x0A) == 1280 && vm::read16(info + 0x0C) == 720,
              "sizes are the octets times 16");
        CHECK(vm::read16(info + 0x06) == 0, "sarWidth is 0 unless aspectRatioIdc is 0xff");
        /* 0x05 IS written: it is aspectRatioIdc, copied from d[3] (fiche 4.6).
         * The untouched bytes are the padding ones, not this field. */
        CHECK(vm::ptr(info)[0x05] == 0x01, "aspectRatioIdc at 0x05 is copied from d[3]");
        CHECK(static_cast<uint32_t>(call(ctx, hle::hle_cellPamf_cellPamfReaderGetStreamInfo, self,
                                         info, 0x10)) == 0x80610503u,
              "size below the structure -> INVALID_ARG");
    }

    /* ---- 8. StreamTypeToEsFilterId: be32 at 0x00 and 0x04 ---------------- */
    {
        const uint32_t es = vm::alloc(vm::Region::Stack, 0x20, 0x10);
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfStreamTypeToEsFilterId, 0 /*AVC*/, 2, es)) == 0,
              "StreamTypeToEsFilterId(AVC, ch 2) -> CELL_OK");
        CHECK(vm::read32(es + 0x00) == 0xe0, "filterIdMajor is 0xe0 for AVC, big-endian at 0x00");
        CHECK(vm::read32(es + 0x04) == 0x02, "filterIdMinor is the channel, at 0x04");
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfStreamTypeToEsFilterId, 3 /*LPCM*/, 1, es)) == 0,
              "StreamTypeToEsFilterId(LPCM, ch 1) -> CELL_OK");
        CHECK(vm::read32(es + 0x00) == 0xbd, "LPCM major is 0xbd");
        CHECK(vm::read32(es + 0x04) == 0x41, "LPCM minor is 0x40 | channel");
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfStreamTypeToEsFilterId, 9, 0, es)) ==
                  0x80610503u,
              "an unknown type -> INVALID_ARG");
    }

    /* ---- 9. the ten libsail entry points -------------------------------- */
    {
        /* Rebuild the header: put_header zeroes the whole 0x800 bytes. */
        put_header(hdr, "PAMF", "0040", 2, 3);
        vm::ptr(hdr + 0x50)[0x1F] = 1;                 /* grouping_period_num */
        vm::ptr(hdr + 0x50 + 0x20)[0x11] = 1;          /* group_num */
        vm::ptr(hdr + 0x50 + 0x20 + 0x12)[0x05] = 1;   /* stream_num */
        stream = hdr + 0x50 + 0x20 + 0x12 + 0x06;
        vm::ptr(stream)[0x00] = 0x1b;                  /* AVC */
        vm::ptr(stream)[0x04] = 0xE2;                  /* channel 2 */
        vm::write16(hdr + 0x50 + 0x06, 0);             /* start_pts_high */
        vm::write32(hdr + 0x50 + 0x08, 0xABCD1234);    /* start_pts_low */
        vm::write32(hdr + 0x50 + 0x12, 0xFFFFFFFF);    /* mux_rate_bound, top bits set */
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderInitialize, self, hdr, 5 * 0x800, 0)) == 0,
              "ReaderInitialize again for the libsail cases -> CELL_OK");

        /* GetPresentationStartTime: the mirror of EndTime, on 0x06/0x08. */
        const uint32_t ts2 = vm::alloc(vm::Region::Stack, 0x10, 0x8);
        std::memset(vm::ptr(ts2), 0xEE, 0x10);
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetPresentationStartTime, self, ts2)) == 0,
              "GetPresentationStartTime -> CELL_OK");
        CHECK(vm::read32(ts2 + 0) == 0, "start_pts_high (u16 at 0x06) reaches upper");
        CHECK(vm::read32(ts2 + 4) == 0xABCD1234u, "start_pts_low (u32 at 0x08) reaches lower");

        /* GetStreamOffsetAndSize: BOTH sizes, in units of 0x800. */
        const uint32_t off = vm::alloc(vm::Region::Stack, 0x10, 0x8);
        const uint32_t osz = vm::alloc(vm::Region::Stack, 0x10, 0x8);
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetStreamOffsetAndSize, hdr, 5 * 0x800, off,
                         osz)) == 0,
              "GetStreamOffsetAndSize -> CELL_OK");
        CHECK(vm::read64(off) == 0x1000, "the offset is header_size * 0x800 (2 * 0x800)");
        CHECK(vm::read64(osz) == 0x1800, "the size is data_size * 0x800 (3 * 0x800)");
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetStreamOffsetAndSize, hdr, 0x1234, off,
                         osz)) == static_cast<uint32_t>(INVALID_PAMF),
              "a file length the two sizes do not add up to -> INVALID_PAMF");
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetStreamOffsetAndSize, hdr, 5 * 0x800, 0,
                         0)) == 0,
              "null outputs only validate, and still answer CELL_OK");

        /* The four accessors. */
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetStreamIndex, self)) == 0,
              "GetStreamIndex returns the stored index (0)");
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetMuxRateBound, self)) == 0x3FFFFFu,
              "GetMuxRateBound masks to the 22 valid bits");
        vm::write32(stream + 0x0C, 3);
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetNumberOfEp, self)) == 3,
              "GetNumberOfEp reads ep_num as a be32 (cellPamf.h:296)");

        /* Three entry points at hdr+0x600. */
        vm::write32(stream + 0x08, 0x600);
        for (uint32_t i = 0; i < 3; i++) {
            const uint32_t ep = hdr + 0x600 + i * 12;
            vm::write16(ep + 0, static_cast<uint16_t>((i << 14) | 0x0010));
            vm::write16(ep + 2, 0);
            vm::write32(ep + 4, 100 + i * 400);        /* 100, 500, 900 */
            vm::write32(ep + 8, 4);                    /* rpnOffset in 0x800 units */
        }

        const uint32_t it = vm::alloc(vm::Region::Stack, 0x20, 0x10);
        const uint32_t ep_out = vm::alloc(vm::Region::Stack, 0x40, 0x8);
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetEpIteratorWithIndex, self, 1, it)) == 0,
              "GetEpIteratorWithIndex(1) -> CELL_OK");
        CHECK(vm::ptr(it)[0x00] == 1, "the iterator says PAMF (isPamf 1)");
        CHECK(vm::read32(it + 0x04) == 1, "index is the requested one");
        CHECK(vm::read32(it + 0x08) == 3, "num is ep_num");
        CHECK(vm::read32(it + 0x0C) == hdr + 0x600 + 12, "pCur is header + ep_offset + 1*12");
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetEpIteratorWithIndex, self, 3, it)) ==
                  static_cast<uint32_t>(0x80610503),
              "an index past ep_num -> INVALID_ARG");

        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetEpIteratorWithIndex, self, 0, it)) == 0,
              "GetEpIteratorWithIndex(0) -> CELL_OK");
        std::memset(vm::ptr(ep_out), 0xEE, 0x40);
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfEpIteratorGetEp, it, ep_out)) == 0,
              "EpIteratorGetEp -> CELL_OK");
        CHECK(vm::read32(ep_out + 0x00) == 1, "indexN is the 2-bit field + 1");
        CHECK(vm::read32(ep_out + 0x04) == 0x8800, "nThRefPictureOffset is (0x10 * 0x800) + 0x800");
        CHECK(vm::read32(ep_out + 0x0C) == 100, "pts.lower is copied");
        CHECK(vm::read64(ep_out + 0x10) == 0x2000, "rpnOffset is in 0x800 units");

        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfEpIteratorMove, it, 1, ep_out)) == 1,
              "EpIteratorMove(+1) returns the steps actually applied");
        CHECK(vm::read32(it + 0x04) == 1 && vm::read32(ep_out + 0x0C) == 500,
              "the move lands on entry point 1 and unpacks it");
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfEpIteratorMove, it, 10, ep_out)) == 1,
              "a move past the end is clamped: 1 is applied, not 10");
        CHECK(vm::read32(it + 0x04) == 2, "the index is clamped to num - 1");
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfEpIteratorMove, it, -5, ep_out)) == -2,
              "a move before the start is clamped to -index");
        CHECK(vm::read32(it + 0x04) == 0, "the index is back at 0");

        /* Descending search: the last entry point at or before the stamp. */
        const uint32_t stamp = vm::alloc(vm::Region::Stack, 0x10, 0x8);
        vm::write32(stamp + 0, 0);
        vm::write32(stamp + 4, 500);
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetEpIteratorWithTimeStamp, self, stamp,
                         it)) == 0,
              "GetEpIteratorWithTimeStamp -> CELL_OK");
        CHECK(vm::read32(it + 0x04) == 1, "stamp 500 lands on entry point 1, not 0 and not 2");
        CHECK(vm::read32(it + 0x0C) == hdr + 0x600 + 12, "pCur follows the index");

        vm::write32(stamp + 4, 1);   /* before every entry point: always ep 0 */
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetEpIteratorWithTimeStamp, self, stamp,
                         it)) == 0,
              "a stamp before all of them -> CELL_OK");
        CHECK(vm::read32(it + 0x04) == 0, "it lands on entry point 0, as the reference does");

        vm::write32(stream + 0x0C, 0);
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetEpIteratorWithTimeStamp, self, stamp,
                         it)) == static_cast<uint32_t>(0x80610507),
              "ep_num 0 -> EP_NOT_FOUND (0x80610507)");
        vm::write32(stream + 0x0C, 3);

        /* MINIMUM_HEADER: the table is not in the header, so NOT_AVAILABLE. */
        vm::write32(self + 0x10, 2);
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetEpIteratorWithIndex, self, 0, it)) ==
                  static_cast<uint32_t>(0x80610508),
              "attribute MINIMUM_HEADER -> NOT_AVAILABLE (0x80610508)");
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderGetEpIteratorWithTimeStamp, self, stamp,
                         it)) == static_cast<uint32_t>(0x80610508),
              "GetEpIteratorWithTimeStamp refuses it too");
        vm::write32(self + 0x10, 0);

        /* SetStreamWithTypeAndIndex: the return is the GLOBAL index. */
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderSetStreamWithTypeAndIndex, self, 20,
                         0)) == 0,
              "type VIDEO, index 0 -> the stream's global index (0)");
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderSetStreamWithTypeAndIndex, self, 21,
                         0)) == static_cast<uint32_t>(0x80610501),
              "no audio stream -> STREAM_NOT_FOUND (0x80610501)");
        CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfReaderSetStreamWithTypeAndIndex, self, 20,
                         1)) == static_cast<uint32_t>(0x80610503),
              "index past stream_num -> INVALID_ARG");
    }

    std::printf("pamf_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
