/* ps3base -- the ref patcher for variable imports.
 *
 * The one measured form is type 1, a 32-bit word written big-endian. The
 * 16-bit forms (4 low half, 6 high half, 57 TOC-relative) are part of the
 * format and are written the way the PPU's own loaders treat them: the low and
 * high halves are literally the two halves of the address, and the TOC-relative
 * form keeps the two low bits of the field and stores the offset shifted right
 * by two, which is what a 14-bit signed TOC displacement can hold.
 *
 * They are labelled unmeasured here and in the header: no PRX on this machine
 * exercises them, so the only honest claim is "this is the format's arithmetic",
 * not "this is what the console does".
 */
#include "runtime/var_link.h"

#include "runtime/log.h"
#include "runtime/memory.h"
#include "runtime/pgwrite.h"

#include <cstring>

namespace var_link {

Result apply(uint32_t type, uint32_t addr, uint32_t value, uint32_t toc) {
    switch (type) {
    case 1: {
        if (!vm::range_mapped(addr, 4)) return {Outcome::RefusedUnmapped, 0};
        const uint32_t be = __builtin_bswap32(value);
        pgw::write(addr, &be, 4);
        return {Outcome::Written, 4};
    }
    case 4:
    case 6:
    case 57: {
        if (!vm::range_mapped(addr, 2)) return {Outcome::RefusedUnmapped, 0};
        uint16_t half;
        if (type == 4) {
            half = static_cast<uint16_t>(value & 0xFFFFu);          /* low half */
        } else if (type == 6) {
            half = static_cast<uint16_t>(value >> 16);              /* high half */
        } else {
            /* TOC-relative, 14 bits of displacement plus the field's own two
             * low bits, which the format keeps (D-form displacement >> 2). */
            const uint16_t old = static_cast<uint16_t>(
                (static_cast<uint32_t>(vm::ptr(addr)[0]) << 8) | vm::ptr(addr)[1]);
            const uint32_t delta = (value - toc) & 0x3FFFu;
            half = static_cast<uint16_t>((old & 0x3u) | (delta << 2));
        }
        const uint16_t be = __builtin_bswap16(half);
        pgw::write(addr, &be, 2);
        return {Outcome::Written, 2};
    }
    default:
        return {Outcome::RefusedType, 0};
    }
}

const char* known_types() { return "1 (32-bit), 4/6 (16-bit halves), 57 (TOC-relative)"; }

}  // namespace var_link
