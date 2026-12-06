/* ps3base -- the extent of a CellPngDecSrc, as a decision a test can drive.
 *
 * The handler used to spell the size inline: vm::range_mapped(src_ea, 28). A number
 * written at the call site cannot be tested, and its being wrong is invisible -- an
 * earlier version of read_src_bytes read up to src_ea + 24 with no guard at all.
 *
 * Layout (RPCS3 cellPngDec.h):
 *   +0x00 s32  srcSelect
 *   +0x04 char* fileName
 *   +0x08 s64  fileOffset
 *   +0x10 u32  fileSize
 *   +0x14 u32  streamPtr    (buffer form)
 *   +0x18 u32  streamSize   (buffer form)
 */
#ifndef PS3BASE_RUNTIME_PNGDEC_SRC_H
#define PS3BASE_RUNTIME_PNGDEC_SRC_H

#include <cstdint>

namespace pngdec {

constexpr uint32_t kStreamPtrOffset = 0x14;
constexpr uint32_t kStreamSizeOffset = 0x18;
constexpr uint32_t kStreamSizeWidth = 4;

/* The last field ends at kStreamSizeOffset + kStreamSizeWidth; the structure is
 * exactly that many bytes. */
constexpr uint32_t kSrcBytes = kStreamSizeOffset + kStreamSizeWidth;

/* True when the caller's structure spans every field this port reads. */
inline bool src_fits(uint32_t mapped_bytes) { return mapped_bytes >= kSrcBytes; }

/* CellPngDecThreadInParam. Layout recorded in cellImageDec.cpp:
 *   +0x0C u32 cbCtrlMallocFunc   (called with arg, size)
 *   +0x10 u32 cbCtrlMallocArg
 *   +0x14 u32 cbCtrlFreeFunc
 *   +0x18 u32 cbCtrlFreeArg      <- last documented field
 */
constexpr uint32_t kMallocFuncOffset = 0x0C;
constexpr uint32_t kMallocArgOffset = 0x10;
constexpr uint32_t kFreeArgOffset = 0x18;
constexpr uint32_t kThreadInParamWidth = 4;

/* The structure ends after cbCtrlFreeArg, so its extent is that offset plus a word. */
constexpr uint32_t kThreadInParamBytes = kFreeArgOffset + kThreadInParamWidth;

inline bool thread_in_fits(uint32_t mapped_bytes) { return mapped_bytes >= kThreadInParamBytes; }

}  // namespace pngdec

#endif