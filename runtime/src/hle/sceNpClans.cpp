/* ps3base -- sceNpClans, the PlayStation Network "clans" API.
 *
 * rc2 imports exactly TWO of this module's 39 entry points
 * (docs/conformite/data/console-map.json, module "sceNpClans":
 * imported 2, ours_absent 2, fns 39):
 *
 *     sceNpClansInit  NID 9B820047
 *     sceNpClansTerm  NID 42332CB7
 *
 * so exactly those two are implemented here. The other 37 stay unregistered and
 * therefore log as unimplemented, which is what they are: every one of them
 * needs a clan ON A SERVER (sceNpClansCreateRequest, GetClanList, JoinClan...),
 * and this runtime has no PSN. Registering them with a CELL_OK would tell the
 * caller a clan was joined that does not exist -- the fake success AGENTS.md
 * forbids, and here it would be worse than a stub: the title would read the
 * uninitialised output structures as real clan data.
 *
 * THE TWO IMPORTED ONES ARE LOCAL OBJECTS, NOT NETWORK CALLS. This is the whole
 * reason a contract exists offline:
 *
 *   - sceNpClansInit allocates a client object and sets a flag
 *     (sceNpClans.cpp:104-107). clans_client's constructor only loads its
 *     config file (clans_client.cpp:182-185: `g_cfg_clans.load();`) -- no
 *     socket, no NP handler, no server. Its four answers are a flag test and
 *     two argument tests (:89-102), so all four are defined without a network.
 *   - sceNpClansTerm clears the flag and frees the object (:118-126), so its
 *     two answers are defined too.
 *
 * RPCS3 does NOT require sceNpInit/sceNp2Init first: the manager is its own
 * fxo (clans_client.h:124-128: `atomic_t<bool> is_initialized` plus a
 * shared_ptr), and neither function touches np_handler. Gating Init on our
 * NpState::init would make a title that initialises clans before NP take a
 * failure path RPCS3 never produces, so we do not gate it.
 *
 * RPCS3 also does NOT read the caller's structures. commId and passphrase are
 * only compared against NULL (:94); pool and poolSize are not looked at at all
 * (-- they are the caller's own heap, which the real client would draw from,
 * and the reference simply ignores them). We match that: no dereference, so an
 * unmapped commId is not an error here, and the test asserts it
 * (tests-style proof in clans_handlers.cpp).
 *
 * References: refs/rpcs3/rpcs3/Emu/Cell/Modules/sceNpClans.cpp:83-110, :112-126;
 * sceNpClans.h:6-63 (codes); Emu/NP/clans_client.h:124-128 (manager);
 * Emu/NP/clans_client.cpp:182-185 (constructor).
 */
#include "common.h"

#include <cstdlib>

namespace hle {

namespace {

namespace clans {

/* SCE_NP_CLANS_ERROR_*, sceNpClans.h:6-26. The enum is u32 (:6), so each value
 * reaches the guest sign-extended from its low 32 bits, exactly as RPCS3's
 * error_code does (cellSysutil-style error_code is s32 in r3). */
constexpr int64_t kSuccess = 0;
constexpr int64_t kAlreadyInitialized = static_cast<int64_t>(static_cast<int32_t>(0x80022701));
constexpr int64_t kNotInitialized = static_cast<int64_t>(static_cast<int32_t>(0x80022702));
constexpr int64_t kNotSupported = static_cast<int64_t>(static_cast<int32_t>(0x80022703));
constexpr int64_t kInvalidArgument = static_cast<int64_t>(static_cast<int32_t>(0x80022705));

/* sce_np_clans_manager, clans_client.h:124-128: `is_initialized` and the
 * client owned with a shared_ptr. We own no client -- there is nothing to talk
 * to -- so the flag and the arguments that came with it are the whole state.
 * Keeping them makes the log self-explanatory when a title inits twice with
 * different communication ids, which is the sign of its own state bug. */
struct State {
    bool init = false;
    uint32_t comm_id = 0;    /* SceNpCommunicationId*, the caller's own memory */
    uint32_t passphrase = 0; /* SceNpCommunicationPassphrase* */
    uint32_t flags = 0;      /* the only accepted value is 0 (sceNpClans.cpp:99) */
};

State& state() {
    static State s;
    return s;
}

/* The rules, separated from the register plumbing so that clans_handlers.cpp
 * drives the same code the import runs. The ORDER is the reference's:
 * initialized first (:89), then the NULL pair (:94), then flags (:99). A second
 * Init with NULL arguments is ALREADY_INITIALIZED, not INVALID_ARGUMENT --
 * getting that backwards changes which branch the title takes on a retry. */
int64_t init(State& s, bool comm_id, bool passphrase, uint32_t flags) {
    if (s.init) return kAlreadyInitialized;
    if (!comm_id || !passphrase) return kInvalidArgument;
    if (flags != 0) return kNotSupported;
    s.init = true;
    return kSuccess;
}

/* sceNpClans.cpp:118-126. The client is released (:123) and the flag cleared
 * (:124); no network teardown happens because none was set up. */
int64_t term(State& s) {
    if (!s.init) return kNotInitialized;
    s.init = false;
    return kSuccess;
}

}  // namespace clans

}  // namespace

/* sceNpClansInit(commId, passphrase, pool, poolSize, flags)
 *   r3 = SceNpCommunicationId*   (sceNp.h:1258-1263, 12 bytes)
 *   r4 = SceNpCommunicationPassphrase* (u8 data[SCE_NP_COMMUNICATION_PASSPHRASE_SIZE])
 *   r5 = void* pool              -- ignored by the reference
 *   r6 = u32* poolSize           -- ignored by the reference
 *   r7 = flags                   -- 0 only; anything else NOT_SUPPORTED
 *
 * Nothing is dereferenced: pool is the guest's own heap and the two structures
 * are only null-checked, so an unmapped pointer is not detected here and must
 * not be, or we would answer an error the console does not answer. */
HLE_FUNC(sceNpClans, sceNpClansInit) {
    const uint32_t comm_id = a32(ctx, 0);
    const uint32_t passphrase = a32(ctx, 1);
    const uint32_t pool = a32(ctx, 2);
    const uint32_t pool_size = a32(ctx, 3);
    const uint32_t flags = a32(ctx, 4);

    const int64_t r = clans::init(clans::state(), comm_id != 0, passphrase != 0, flags);
    if (r == clans::kSuccess) {
        clans::state().comm_id = comm_id;
        clans::state().passphrase = passphrase;
        clans::state().flags = flags;
    }
    LOG_INFO("sceNpClans", "sceNpClansInit commId=0x%08x passphrase=0x%08x pool=0x%08x "
             "poolSize=0x%08x flags=0x%x -> %d (0x%08x)",
             comm_id, passphrase, pool, pool_size, flags,
             static_cast<int32_t>(r), static_cast<uint32_t>(r));
    ret(ctx, r);
}

/* sceNpClansTerm() -- sceNpClans.cpp:112-126. No arguments, and no request
 * objects to destroy: a title that leaked requests would leak them here too,
 * since the reference resets the client's idm table on destruction. */
HLE_FUNC(sceNpClans, sceNpClansTerm) {
    const int64_t r = clans::term(clans::state());
    LOG_INFO("sceNpClans", "sceNpClansTerm -> %d (0x%08x)",
             static_cast<int32_t>(r), static_cast<uint32_t>(r));
    ret(ctx, r);
}

}  // namespace hle
