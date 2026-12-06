/* ps3base -- where a fibre's guest stack pointer starts, as a decision a test can drive.
 *
 * prepare_guest_stack does:
 *
 *   top = (stack_lo + stack_size) & ~0xF
 *   sp  = top - 0x100
 *   vm::write64(sp, sp)        // back chain, then the guest runs on it
 *
 * Two things must hold for that write to stay inside the title's buffer: the stack must be
 * larger than the reserve, and the aligned top must not fall below stack_lo. Today the
 * handler rejects anything under 0x1000, so both hold -- but the check lives at the handler
 * and the arithmetic lives here, and nothing ties them together.
 */
#ifndef PS3BASE_RUNTIME_FIBER_STACK_H
#define PS3BASE_RUNTIME_FIBER_STACK_H

#include <cstdint>

namespace fiberstack {

/* Smallest stack the handler accepts (cellFiberCreateFiber). */
constexpr uint32_t kMinStackSize = 0x1000;

/* Words reserved below the aligned top for the back chain. */
constexpr uint32_t kReserve = 0x100;

/* Aligned top of the usable stack. */
inline uint32_t top_of(uint32_t stack_lo, uint32_t stack_size) {
    return (stack_lo + stack_size) & ~0xFull;
}

/* The guest sp. Only meaningful when sp_fits(). */
inline uint32_t sp_of(uint32_t stack_lo, uint32_t stack_size) {
    return top_of(stack_lo, stack_size) - kReserve;
}

/* True when the reserved area lies wholly inside the title's buffer: the sp is at or above
 * stack_lo, and the eight bytes written there are below the top. */
inline bool sp_fits(uint32_t stack_lo, uint32_t stack_size) {
    if (stack_size < kReserve) return false;
    const uint32_t sp = sp_of(stack_lo, stack_size);
    return sp >= stack_lo && sp + 8 <= stack_lo + stack_size;
}

}  // namespace fiberstack

#endif