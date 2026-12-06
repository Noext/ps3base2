/* ps3base -- the extent of a CellOskDialogInputFieldInfo, as a decision a test can drive.
 *
 * cellOskDialogLoadAsync checked `info` for null and then read three words from it. The
 * size was implicit in the reads, so nothing could be tested and nothing failed if one of
 * them moved past the end.
 *
 * Layout:
 *   +0x00 u32 message      (guest pointer)
 *   +0x04 u32 init_text    (guest pointer)
 *   +0x08 u32 limit_length
 */
#ifndef PS3BASE_RUNTIME_OSK_DIALOG_INFO_H
#define PS3BASE_RUNTIME_OSK_DIALOG_INFO_H

#include <cstdint>

namespace oskfmt {

constexpr uint32_t kMessageOffset = 0x00;
constexpr uint32_t kInitTextOffset = 0x04;
constexpr uint32_t kLimitLengthOffset = 0x08;
constexpr uint32_t kFieldWidth = 4;

/* The structure ends after limit_length. */
constexpr uint32_t kInputFieldInfoBytes = kLimitLengthOffset + kFieldWidth;

inline bool input_field_fits(uint32_t mapped_bytes) { return mapped_bytes >= kInputFieldInfoBytes; }

}  // namespace oskfmt

#endif