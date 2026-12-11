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

}  // namespace hle
