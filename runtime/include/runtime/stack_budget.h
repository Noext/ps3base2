/* ps3base -- does a guest stack push fit?
 *
 * `push_strings` walked the guest stack pointer down without any bound: a long
 * enough GOWA_ARGS, or enough of them, took it into the guard page below the
 * stack and faulted several frames from the real cause. The budget is computed
 * before anything is written, and this is the decision it asks.
 *
 * The floor is the same one every guest write must stay inside: pgw::write
 * enforces the 4 GiB ceiling, this is the matching floor.
 */
#ifndef PS3BASE_RUNTIME_STACK_BUDGET_H
#define PS3BASE_RUNTIME_STACK_BUDGET_H

#include <cstdint>

namespace stackbudget {

/* The lowest guest address a stack push may reach. Below this is the region the
 * process itself uses; the guard page under a guest thread sits far above it. */
constexpr uint32_t kFloor = 0x10000u;

/* `sp` is the current top, `need` the bytes the push will consume below it.
 * Both conditions matter: `need > sp` would wrap the subtraction, and
 * `sp - need < kFloor` would land outside the addressable guest region. */
inline bool fits(uint32_t sp, uint64_t need) {
    return need <= sp && (static_cast<uint64_t>(sp) - need) >= kFloor;
}

}  // namespace stackbudget

#endif