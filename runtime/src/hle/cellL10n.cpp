/* ps3base -- cellL10n, the localisation helpers.

 * A title converts its own strings with these. UTF16stoUTF8s is the one that
 * matters at boot: it turns the menu and title text into something it can draw.
 * Returning ENOSYS left the caller with an empty string, so the UI came up with
 * no labels at all -- not a crash, just a screen with nothing on it, which is
 * the hardest kind of missing feature to notice.
 */
#include "common.h"

#include <cstdint>
#include <cstring>
#include <string>

namespace hle {

namespace {

/* L10nResult, in the order the reference gives it
 * (refs/rpcs3/rpcs3/Emu/Cell/Modules/cellL10n.h:5-11). ConversionOK is 0, so a
 * clean conversion is unchanged; the other two are the failures a caller has to
 * be able to tell apart -- an illegal source versus a destination too small. */
enum L10nResult : int32_t {
    ConversionOK = 0,
    SRCIllegal = 1,
    DSTExhausted = 2,
    ConverterUnknown = 3,
};
/* cellL10n.h:28-31: the two code pages this runtime converts between. */
constexpr int32_t L10N_CODE_UTF8 = 0;
constexpr int32_t L10N_CODE_UTF16 = 1;

/* Encode one code point as UTF-8. Returns the number of bytes written. */
size_t utf8_encode(uint32_t cp, uint8_t* out)
{
    if (cp < 0x80) { out[0] = static_cast<uint8_t>(cp); return 1; }
    if (cp < 0x800) {
        out[0] = static_cast<uint8_t>(0xC0 | (cp >> 6));
        out[1] = static_cast<uint8_t>(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        out[0] = static_cast<uint8_t>(0xE0 | (cp >> 12));
        out[1] = static_cast<uint8_t>(0x80 | ((cp >> 6) & 0x3F));
        out[2] = static_cast<uint8_t>(0x80 | (cp & 0x3F));
        return 3;
    }
    out[0] = static_cast<uint8_t>(0xF0 | (cp >> 18));
    out[1] = static_cast<uint8_t>(0x80 | ((cp >> 12) & 0x3F));
    out[2] = static_cast<uint8_t>(0x80 | ((cp >> 6) & 0x3F));
    out[3] = static_cast<uint8_t>(0x80 | (cp & 0x3F));
    return 4;
}

}  // namespace

/* cellL10n UTF16stoUTF8s( src, src_len, &dst, dst_len, &written ) --
 * src_len is a count of UTF-16 code units, dst_len a count of bytes. */
HLE_FUNC(cellL10n, UTF16stoUTF8s) {
    /* The signature is
     *   s32 UTF16stoUTF8s(cptr<u16> src, u32* src_len, ptr<u8> dst, u32* dst_len)
     * -- both lengths are POINTERS, in and out. Reading them as values made the
     * source length a guest address (0xD0040001) and the conversion then copied
     * across the whole address space.
     */
    const uint32_t src = a32(ctx, 0);
    const uint32_t src_len_ea = a32(ctx, 1);
    const uint32_t dst_ea = a32(ctx, 2);
    const uint32_t dst_len_ea = a32(ctx, 3);
    /* Both lengths are POINTERS: read them only if they are mapped, else a bad
     * pointer faults here rather than returning an error. */
    const uint32_t src_len = (src_len_ea && vm::range_mapped(src_len_ea, 4)) ? vm::read32(src_len_ea) : 0;
    const uint32_t dst_len = (dst_len_ea && vm::range_mapped(dst_len_ea, 4)) ? vm::read32(dst_len_ea) : 0;
    const uint32_t written_ea = 0;

    /* Same shape as the guard the reverse direction now has: the destination is
     * the caller's buffer, dst_len is its size in BYTES, and the loop writes at
     * most dst_len of them through memcpy -- which the write detector cannot see
     * because it is not a vm::write*. An unmapped destination therefore faulted
     * here with nothing reported, one line above a sibling that refuses. */
    if (dst_ea && dst_len && !vm::range_mapped(dst_ea, dst_len)) {
        LOG_WARN("cellL10n", "UTF16stoUTF8s: destination 0x%08x+%u is unmapped -> DSTExhausted",
                 dst_ea, dst_len);
        return ret(ctx, DSTExhausted);
    }

    uint8_t* dst = dst_ea ? vm::ptr(dst_ea) : nullptr;
    uint32_t produced = 0;

    for (uint32_t i = 0; i < src_len; i++) {
        if (src && !vm::range_mapped(src + i * 2, 2)) break;
        uint32_t unit = vm::read16(src + i * 2);
        /* A high surrogate takes its low half with it. An unpaired one becomes
         * U+FFFD rather than silently truncating the string. */
        if (unit >= 0xD800 && unit <= 0xDBFF && i + 1 < src_len) {
            const uint32_t low = vm::read16(src + (i + 1) * 2);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                unit = 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00);
                i++;
            } else {
                unit = 0xFFFD;
            }
        } else if (unit >= 0xDC00 && unit <= 0xDFFF) {
            unit = 0xFFFD;
        }

        uint8_t enc[4];
        const size_t n = utf8_encode(unit, enc);
        if (dst && produced + n > dst_len) break;   /* never write past the buffer */
        if (dst) std::memcpy(dst + produced, enc, n);
        produced += static_cast<uint32_t>(n);
    }

    /* The bytes written go back through the dst_len pointer. */
    if (dst_len_ea && vm::range_mapped(dst_len_ea, 4)) vm::write32(dst_len_ea, produced);
    LOG_TRACE("cellL10n", "UTF16stoUTF8s: %u code units -> %u bytes", src_len, produced);
    ret(ctx, 0);
}

/* The reverse direction, same shape. */
HLE_FUNC(cellL10n, UTF8stoUTF16s) {
    /* Same pointer-shaped lengths as the other direction. */
    const uint32_t src = a32(ctx, 0);
    const uint32_t src_len_ea = a32(ctx, 1);
    const uint32_t dst_ea = a32(ctx, 2);
    const uint32_t dst_len_ea = a32(ctx, 3);
    /* Both lengths are POINTERS: read them only if they are mapped, else a bad
     * pointer faults here rather than returning an error. */
    const uint32_t src_len = (src_len_ea && vm::range_mapped(src_len_ea, 4)) ? vm::read32(src_len_ea) : 0;
    const uint32_t dst_len = (dst_len_ea && vm::range_mapped(dst_len_ea, 4)) ? vm::read32(dst_len_ea) : 0;
    const uint32_t written_ea = 0;

    /* The source pointer is guarded, like the reverse direction does: a bad src
     * returns SRCIllegal rather than faulting on the first byte. */
    if (src_len && (!src || !vm::range_mapped(src, src_len))) return ret(ctx, SRCIllegal);

    /* The destination is the caller's buffer and dst_len is its size in BYTES,
     * so this one check covers every vm::write16 below: the loop already refuses
     * to write past dst_len/2 units, and a buffer that is not mapped for the
     * length the caller declared cannot receive the conversion at all.
     * DSTExhausted is the handler's own answer for a destination nothing fits
     * into; the reference faults on the first store, which is the deviation this
     * turns into a named result. */
    if (dst_ea && dst_len && !vm::range_mapped(dst_ea, dst_len)) {
        LOG_WARN("cellL10n", "UTF8stoUTF16s: destination 0x%08x+%u is unmapped -> DSTExhausted",
                 dst_ea, dst_len);
        return ret(ctx, DSTExhausted);
    }

    uint32_t out_units = 0;
    bool illegal = false;
    bool exhausted = false;

    for (uint32_t i = 0; i < src_len;) {
        if (!vm::range_mapped(src + i, 1)) return ret(ctx, SRCIllegal);
        const uint8_t b0 = vm::ptr(src)[i];
        uint32_t cp = 0;
        uint32_t adv = 1;
        if (b0 < 0x80) { cp = b0; }
        else if ((b0 & 0xE0) == 0xC0 && i + 1 < src_len) {
            cp = ((b0 & 0x1Fu) << 6) | (vm::ptr(src)[i + 1] & 0x3Fu); adv = 2;
        } else if ((b0 & 0xF0) == 0xE0 && i + 2 < src_len) {
            cp = ((b0 & 0x0Fu) << 12) | ((vm::ptr(src)[i + 1] & 0x3Fu) << 6) |
                 (vm::ptr(src)[i + 2] & 0x3Fu); adv = 3;
        } else if ((b0 & 0xF8) == 0xF0 && i + 3 < src_len) {
            cp = ((b0 & 0x07u) << 18) | ((vm::ptr(src)[i + 1] & 0x3Fu) << 12) |
                 ((vm::ptr(src)[i + 2] & 0x3Fu) << 6) | (vm::ptr(src)[i + 3] & 0x3Fu);
            adv = 4;
        } else {
            /* An invalid leading byte, or a truncated multi-byte sequence, is
             * SRCIllegal -- not a silent U+FFFD substitution with ConversionOK.
             * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellL10n.cpp:2590 returns
             * SRCIllegal when UTF8toUTF16 rejects the sequence. */
            illegal = true;
            cp = 0xFFFD;
        }
        i += adv;

        if (cp >= 0x10000) {
            if (dst_ea && out_units + 2 > dst_len / 2) { exhausted = true; break; }
            const uint32_t v = cp - 0x10000;
            if (dst_ea) {
                vm::write16(dst_ea + out_units * 2, static_cast<uint16_t>(0xD800 + (v >> 10)));
                vm::write16(dst_ea + (out_units + 1) * 2, static_cast<uint16_t>(0xDC00 + (v & 0x3FF)));
            }
            out_units += 2;
        } else {
            if (dst_ea && out_units + 1 > dst_len / 2) { exhausted = true; break; }
            if (dst_ea) vm::write16(dst_ea + out_units * 2, static_cast<uint16_t>(cp));
            out_units++;
        }
    }

    if (dst_len_ea && vm::range_mapped(dst_len_ea, 4)) vm::write32(dst_len_ea, out_units);
    /* A truncated or invalid sequence reports SRCIllegal, a destination too
     * small DSTExhausted, while the units decoded so far are still written and
     * counted -- the caller can tell a clean conversion from a partial one by
     * the return code. */
    ret(ctx, illegal ? SRCIllegal : (exhausted ? DSTExhausted : ConversionOK));
}

/* l10n_get_converter( s32 src_code, s32 dst_code, s32* conv_id ) -- a handle for
 * an encoding pair. This runtime has one conversion that matters (UTF-16 to
 * UTF-8), so every pair maps to the same id; the conversion itself is done by
 * UTF16stoUTF8s / UTF8stoUTF16s above. */
HLE_FUNC(cellL10n, l10n_get_converter) {
    /* The signature is (u32 src_code, u32 dst_code) and the return value IS the
     * converter: (src << 16) | dst. There is no out-parameter. Treating
     * argument 3 as one wrote through whatever happened to be there -- a null,
     * at offset 0x18. */
    const uint32_t src_code = a32(ctx, 0);
    const uint32_t dst_code = a32(ctx, 1);
    const uint32_t conv = (src_code << 16) | (dst_code & 0xFFFFu);
    LOG_INFO("cellL10n", "l10n_get_converter(%u, %u) -> 0x%x", src_code, dst_code, conv);
    ret(ctx, conv);
}

/* l10n_convert_str( conv_id, src, src_len, dst, dst_len, u32* written ) --
 * one entry point for whatever pair the converter named. UTF-16 in, UTF-8 out,
 * which is the only direction a PS3 title uses for its own UI text. */
HLE_FUNC(cellL10n, l10n_convert_str) {
    /* l10n_convert_str( s32 cd, cptr<void> src, cptr<u32> src_len,
     *                   ptr<void> dst, ptr<u32> dst_len )
     * -- five arguments, and BOTH lengths are pointers, in and out. Reading
     * them as values made the source length a guest pointer and the conversion
     * then read across the address space. */
    const uint32_t src_ea = a32(ctx, 1);
    const uint32_t src_len_ea = a32(ctx, 2);
    const uint32_t dst_ea = a32(ctx, 3);
    const uint32_t dst_len_ea = a32(ctx, 4);
    /* Both lengths are POINTERS: read them only if they are mapped, else a bad
     * pointer faults here rather than returning an error. */
    const uint32_t src_len = (src_len_ea && vm::range_mapped(src_len_ea, 4)) ? vm::read32(src_len_ea) : 0;
    const uint32_t dst_len = (dst_len_ea && vm::range_mapped(dst_len_ea, 4)) ? vm::read32(dst_len_ea) : 0;
    const uint32_t written_ea = 0;

    uint8_t* dst = dst_ea ? vm::ptr(dst_ea) : nullptr;
    uint32_t produced = 0;
    for (uint32_t i = 0; i < src_len; i++) {
        if (src_ea && !vm::range_mapped(src_ea + i * 2, 2)) break;
        uint32_t unit = vm::read16(src_ea + i * 2);
        if (unit >= 0xD800 && unit <= 0xDBFF && i + 1 < src_len) {
            const uint32_t low = vm::read16(src_ea + (i + 1) * 2);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                unit = 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00);
                i++;
            } else {
                unit = 0xFFFD;
            }
        } else if (unit >= 0xDC00 && unit <= 0xDFFF) {
            unit = 0xFFFD;
        }
        uint8_t enc[4];
        const size_t n = utf8_encode(unit, enc);
        if (dst && produced + n > dst_len) break;
        if (dst) std::memcpy(dst + produced, enc, n);
        produced += static_cast<uint32_t>(n);
    }
    if (dst_len_ea && vm::range_mapped(dst_len_ea, 4)) vm::write32(dst_len_ea, produced);
    ret(ctx, 0);
}

/* --- L10nConvertStr, the general converter rc2 imports --------------------
 * cellL10n.cpp:1693-1697 over _L10nConvertStr (:267-273) and _ConvertStr
 * (:189-...). Six arguments, and the two lengths are POINTERS:
 *   L10nConvertStr( s32 src_code, cptr<void> src, u32* src_len,
 *                   s32 dst_code, ptr<void> dst, u32* dst_len )
 *
 * The result is a CONVERSION code, not a CELL error (cellL10n.h:6-12):
 *   0 ConversionOK, 1 SRCIllegal, 2 DSTExhausted, 3 ConverterUnknown.
 * On return *dst_len holds the number of BYTES written (iconv's
 * "*dst_len -= dstLen"), and with dst == nullptr it holds the size the caller
 * would need -- the reference walks a 16-byte scratch buffer to count it.
 *
 * Scope, stated: this runtime converts the two directions a PS3 title uses for
 * its own text, UTF-16 <-> UTF-8 (code pages 1 and 0, cellL10n.h:28-31). Any
 * other pair answers ConverterUnknown with the pair in the log -- the same code
 * the reference returns for a pair it does not know -- rather than pretending a
 * conversion happened. Same page on both sides is a bounded copy.
 *
 * Deviation, stated: with dst == nullptr the reference declares a 16-byte
 * scratch buffer and then passes the null pointer to iconv anyway, which is a
 * glibc abort, not a size query (scan/l10n-convert-impl.md measured exit 134).
 * Counting the bytes is what the code above the bug intends, and a faithful
 * copy of an abort is not a behaviour worth reproducing.
 *
 * Pointer policy: the reference dereferences src_len and dst_len with no test.
 * An unmapped one here answers ConverterUnknown and says so, because a fault
 * inside the converter would surface far from the caller's mistake. */
HLE_FUNC(cellL10n, L10nConvertStr) {
    const int32_t src_code = s32(ctx, 0);
    const uint32_t src = a32(ctx, 1);
    const uint32_t src_len_ea = a32(ctx, 2);
    const int32_t dst_code = s32(ctx, 3);
    const uint32_t dst = a32(ctx, 4);
    const uint32_t dst_len_ea = a32(ctx, 5);

    if (!src_len_ea || !vm::range_mapped(src_len_ea, 4) || !dst_len_ea ||
        !vm::range_mapped(dst_len_ea, 4)) {
        LOG_WARN("cellL10n", "L10nConvertStr: a length pointer is unmapped -> ConverterUnknown");
        return ret(ctx, ConverterUnknown);
    }
    const uint32_t src_len = vm::read32(src_len_ea);
    const uint32_t dst_cap = vm::read32(dst_len_ea);
    if (src_len && (!src || !vm::range_mapped(src, src_len))) {
        LOG_WARN("cellL10n", "L10nConvertStr: source 0x%x+%u is unmapped -> ConverterUnknown", src,
                 src_len);
        return ret(ctx, ConverterUnknown);
    }
    if (dst && dst_cap && !vm::range_mapped(dst, dst_cap)) {
        LOG_WARN("cellL10n", "L10nConvertStr: destination 0x%x+%u is unmapped -> ConverterUnknown",
                 dst, dst_cap);
        return ret(ctx, ConverterUnknown);
    }
    const uint8_t* in = src ? vm::ptr(src) : nullptr;

    /* Same page on both sides: a copy, bounded by the caller's space. */
    if (src_code == dst_code) {
        const uint32_t n = src_len < dst_cap ? src_len : dst_cap;
        if (dst) pgw::write(dst, in, n);
        vm::write32(dst_len_ea, dst ? n : src_len);
        return ret(ctx, dst ? (n < src_len ? DSTExhausted : ConversionOK) : ConversionOK);
    }

    if (src_code == L10N_CODE_UTF16 && dst_code == L10N_CODE_UTF8) {
        uint32_t produced = 0;
        bool exhausted = false;
        for (uint32_t i = 0; i < src_len / 2; i++) {
            uint32_t unit = static_cast<uint16_t>(in[i * 2] << 8 | in[i * 2 + 1]);
            if (unit >= 0xD800 && unit <= 0xDBFF && i + 1 < src_len / 2) {
                const uint32_t low =
                    static_cast<uint16_t>(in[(i + 1) * 2] << 8 | in[(i + 1) * 2 + 1]);
                if (low >= 0xDC00 && low <= 0xDFFF) {
                    unit = 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00);
                    i++;
                } else {
                    unit = 0xFFFD;
                }
            } else if (unit >= 0xDC00 && unit <= 0xDFFF) {
                unit = 0xFFFD;
            }
            uint8_t enc[4];
            const size_t n = utf8_encode(unit, enc);
            if (dst && produced + n > dst_cap) { exhausted = true; break; }
            if (dst) std::memcpy(vm::ptr(dst) + produced, enc, n);
            produced += static_cast<uint32_t>(n);
        }
        vm::write32(dst_len_ea, produced);
        return ret(ctx, exhausted ? DSTExhausted : ConversionOK);
    }

    if (src_code == L10N_CODE_UTF8 && dst_code == L10N_CODE_UTF16) {
        uint32_t produced = 0;                      /* in BYTES */
        bool exhausted = false;
        for (uint32_t i = 0; i < src_len;) {
            const uint8_t b0 = in[i];
            uint32_t cp = 0;
            uint32_t adv = 1;
            if (b0 < 0x80) {
                cp = b0;
            } else if ((b0 & 0xE0) == 0xC0 && i + 1 < src_len) {
                cp = ((b0 & 0x1Fu) << 6) | (in[i + 1] & 0x3Fu);
                adv = 2;
            } else if ((b0 & 0xF0) == 0xE0 && i + 2 < src_len) {
                cp = ((b0 & 0x0Fu) << 12) | ((in[i + 1] & 0x3Fu) << 6) | (in[i + 2] & 0x3Fu);
                adv = 3;
            } else if ((b0 & 0xF8) == 0xF0 && i + 3 < src_len) {
                cp = ((b0 & 0x07u) << 18) | ((in[i + 1] & 0x3Fu) << 12) |
                     ((in[i + 2] & 0x3Fu) << 6) | (in[i + 3] & 0x3Fu);
                adv = 4;
            } else {
                return ret(ctx, SRCIllegal);   /* a malformed sequence, not a truncation */
            }
            i += adv;
            const uint32_t units = cp >= 0x10000 ? 2 : 1;
            if (dst && produced + units * 2 > dst_cap) { exhausted = true; break; }
            if (dst) {
                if (units == 2) {
                    const uint32_t v = cp - 0x10000;
                    const uint16_t hi = static_cast<uint16_t>(0xD800 + (v >> 10));
                    const uint16_t lo = static_cast<uint16_t>(0xDC00 + (v & 0x3FF));
                    vm::write16(dst + produced, hi);
                    vm::write16(dst + produced + 2, lo);
                } else {
                    vm::write16(dst + produced, static_cast<uint16_t>(cp));
                }
            }
            produced += units * 2;
        }
        vm::write32(dst_len_ea, produced);
        return ret(ctx, exhausted ? DSTExhausted : ConversionOK);
    }

    LOG_WARN("cellL10n", "L10nConvertStr: pair %d -> %d is not one this runtime converts -> "
             "ConverterUnknown", src_code, dst_code);
    ret(ctx, ConverterUnknown);
}

}  // namespace hle
