#pragma once

/* ps3base -- the sceNp return codes np_restants.cpp needs that np_hle.h does
 * not define yet, each cited to the reference header it comes from
 * (refs/rpcs3/rpcs3/Emu/Cell/Modules/sceNp.h). Kept apart here because
 * np_hle.h is read-only in this worktree; when the handlers land, these four
 * codes and the one size belong in np_hle.h next to their neighbours. */

#include <cstdint>

namespace hle {
namespace np {

/* sceNp.h:147 -- SCE_NP_PROFILE_ERROR_NOT_INITIALIZED. */
constexpr int32_t E_PROFILE_NOT_INITIALIZED = static_cast<int32_t>(0x8002ab41);
/* sceNp.h:154 -- SCE_NP_PROFILE_ERROR_INVALID_ARGUMENT. */
constexpr int32_t E_PROFILE_INVALID_ARGUMENT = static_cast<int32_t>(0x8002ab48);

/* sceNp.h:164 -- SCE_NP_COMMUNITY_ERROR_TOO_MANY_OBJECTS. */
constexpr int32_t E_COMM_TOO_MANY_OBJECTS = static_cast<int32_t>(0x8002a107);
/* sceNp.h:166 -- SCE_NP_COMMUNITY_ERROR_ABORTED. */
constexpr int32_t E_COMM_ABORTED = static_cast<int32_t>(0x8002a109);

/* sceNp.cpp:4493 -- sceNpManagerGetSigninId zeroes 64 bytes ("signInId seems
 * to be a 64 byte thing"). There is no SceNpSigninId structure in sceNp.h:
 * 64 is an observed size, so it is a named constant here, not a structure. */
constexpr uint32_t SIGNIN_ID_SIZE = 64;

}  // namespace np
}  // namespace hle
