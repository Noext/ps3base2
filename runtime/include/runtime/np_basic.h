/* ps3base -- what sceNpBasicSetPresenceDetails2 decides, separated from the handler.
 *
 * The decision could not be tested where it lived: np.cpp pulls in sysutil (deferred guest
 * callbacks) and cbwatch (code watch), so calling the handler needs almost the whole runtime
 * linked. tests/commerce2_hle.cpp shows the technique works -- but only for a module whose only
 * dependencies are memory and logging.
 *
 * The rule itself is pure: arguments, then extent, then payload size. Keeping it here makes the
 * order testable, and the order is what the defect was about -- the extent check was added
 * AFTER reads that already ran past the pointer.
 */
#ifndef PS3BASE_RUNTIME_NP_BASIC_H
#define PS3BASE_RUNTIME_NP_BASIC_H

#include <cstdint>

namespace npbasic {

/* From np_hle.h and kernel.h -- read, never retyped. */
constexpr int32_t kOk = 0;
constexpr int32_t kInvalidArgument = static_cast<int32_t>(0x8002a665);   /* E_BASIC_INVALID_ARGUMENT */
constexpr int32_t kExceedsMax = static_cast<int32_t>(0x8002a66b);        /* E_BASIC_EXCEEDS_MAX */

constexpr int32_t kMinOptions = 1;
constexpr int32_t kMaxOptions = 3;
constexpr uint32_t kMaxPayload = 128;      /* np::MAX_PRESENCE_SIZE */
constexpr uint32_t kStructureBytes = 0x20C; /* nppresence::kPresenceBytes */

/* The answer, in the order the firmware checks it: the pointer and the options first, then
 * the extent, then the payload size. `mapped` must be true only when the WHOLE structure is
 * reachable -- a caller that passes a four-byte window gets InvalidArgument, not a read past
 * it. */
inline int32_t answer(bool pres_non_null, int32_t options, bool mapped, uint32_t size) {
    if (!pres_non_null) return kInvalidArgument;
    if (options < kMinOptions || options > kMaxOptions) return kInvalidArgument;
    if (!mapped) return kInvalidArgument;
    if (size > kMaxPayload) return kExceedsMax;
    return kOk;
}

}  // namespace npbasic

#endif