/* ps3base -- the eleven remaining offline-complete sceNp imports.
 *
 * Each handler below answers what the offline console answers, per
 * refs/rpcs3/rpcs3/Emu/Cell/Modules/sceNp.cpp (cited per function). Offline
 * is deterministic here: get_psn_status() can only be ONLINE or OFFLINE
 * (np_handler.cpp:872-875) and this runtime is OFFLINE by default, so every
 * ONLINE gate falls into its offline branch.
 *
 * The decision rules that already exist in np_hle.h are called, not
 * reimplemented:
 *   - sceNpLookupTitleSmallStorage (sync twin of ...Async, sceNp.cpp:3887):
 *     np::lookup_title_small_storage_async (np_hle.h:293-300);
 *   - sceNpDrmIsAvailable2: np::drm_is_available + np::drm_verdict_for
 *     (np_hle.h:694-710), same file probe as sceNpDrmIsAvailable (np.cpp),
 *     minus the follow-up sleep the reference itself comments out (:768-769);
 *   - sceNpScoreTerm: np::score_term (np_hle.h:672-678);
 *   - sceNpBasicGetFriendPresenceByNpId2: np::basic_get_friend_presence
 *     (np_hle.h:537-542), the same rule the ByNpId (v1) handler runs;
 *   - sceNpProfileCallGui relays sceNpManagerGetNpId through
 *     np::manager_get_np_id (np_hle.h:313-319), as sceNp.cpp:5435-5437 does.
 * The rules with no np_hle.h counterpart are written below in the same
 * namespace and style, so tests drive them directly like tests/np.cpp does.
 *
 * State/psn-status bridge: np.cpp owns g_np and defines
 * hle::npdetail::np_state()/np_psn_status() (runtime/src/hle/np.cpp:195,
 * :134); this file only declares them, the same pattern as
 * commerce2::np_manager_initialised (commerce2_hle.h:468, defined in
 * np.cpp:1085). No second copy of the manager flag is kept here.
 */

#include "common.h"
#include "runtime/pgwrite.h"
#include "runtime/vfs.h"

#include "np_hle.h"
#include "np_constantes.h"

#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace hle {

namespace npdetail {
/* Defined in runtime/src/hle/np.cpp; declared here so this file links
 * against the one manager state instead of carrying its own. */
np::State& np_state();
int32_t np_psn_status();
}  // namespace npdetail

namespace np {

/* ---- sceNpLookupAbortTransaction, sceNp.cpp:3397-3417 -------------------
 * abort_transaction() poses result = SCE_NP_COMMUNITY_ERROR_ABORTED and
 * wakes the waiter (np_contexts.cpp:33-39); the id stays alive, so a second
 * abort is CELL_OK, and a later PollAsync reads ABORTED back out. */
inline int64_t lookup_abort_transaction(State& s, int32_t id) {
    if (!s.lookup_init) return E_COMM_NOT_INITIALIZED;      /* :3403-3406 */
    for (auto& t : s.trans) {
        if (t.id != id) continue;
        t.complete = true;
        t.result = E_COMM_ABORTED;
        return 0;                                            /* :3414-3416 */
    }
    return E_COMM_INVALID_ID;                                /* :3408-3412 */
}

/* ---- sceNpManagerGetEntitlementById, sceNp.cpp:4458-4475 ----------------
 * ent is never written and entId is never read beyond the null check. */
inline int64_t manager_get_entitlement_by_id(const State& s, bool have_entid) {
    if (!s.np_init) return E_NOT_INITIALIZED;                /* :4464-4467 */
    if (!have_entid) return E_INVALID_ARGUMENT;              /* :4469-4472 */
    return E_ID_NOT_FOUND;                                   /* :4474 */
}

/* ---- sceNpManagerGetEntitlementIdList, sceNp.cpp:4444-4456 --------------
 * Neither argument is consulted; the count travels in the return value. */
inline int64_t manager_get_entitlement_id_list(const State& s) {
    if (!s.np_init) return E_NOT_INITIALIZED;                /* :4450-4453 */
    return 0;                                                /* not_an_error(0) :4455 */
}

/* ---- sceNpManagerGetSigninId, sceNp.cpp:4477-4496 -----------------------
 * The 64-byte zeroing itself is a guest write, so the rule only decides the
 * code; the handler performs the memset (sceNp.cpp:4493) under range_mapped. */
inline int64_t manager_get_signin_id(const State& s, bool have_out) {
    if (!s.np_init) return E_NOT_INITIALIZED;                /* :4483-4486 */
    if (!have_out) return E_INVALID_ARGUMENT;                /* :4488-4491 */
    return 0;
}

/* ---- sceNpManagerSubSignout, sceNp.cpp:4526-4538 ------------------------
 * npId is neither read nor written and no state changes: there is no
 * sub-account to sign out, so CELL_OK is the reference answer, not a guess. */
inline int64_t manager_sub_signout(const State& s) {
    if (!s.np_init) return E_NOT_INITIALIZED;                /* :4532-4535 */
    return 0;                                                /* :4537 */
}

/* ---- sceNpProfileCallGui, sceNp.cpp:5416-5440 ---------------------------
 * The GUI is never reached offline: an initialised manager delegates to
 * sceNpManagerGetNpId on a guest-stack SceNpId and relays its code
 * (:5434-5437) -- OFFLINE (0x8002aa0c, a value) when signed out. npid and
 * options are never read. Init is checked before the handler pointer, the
 * reverse of sceNpBasicGetFriendPresenceByNpId2. */
inline int64_t profile_call_gui(State& s, bool have_handler, int32_t psn_status) {
    if (!s.np_init) return E_PROFILE_NOT_INITIALIZED;        /* :5422-5425 */
    if (!have_handler) return E_PROFILE_INVALID_ARGUMENT;    /* :5429-5432 */
    return manager_get_np_id(s, true, psn_status);           /* :5435-5437 */
}

/* ---- sceNpScoreCreateTitleCtx, sceNp.cpp:5498-5522 ----------------------
 * No np_init or session check of its own: the score flag and the three
 * pointers are all it tests. The id comes back as a not_an_error VALUE
 * (:5516-5518), and id-manager exhaustion is TOO_MANY_OBJECTS
 * (np_contexts.cpp:109-119, returned at sceNp.cpp:5521). ctxs is the score
 * registry, passed in so the rule stays free of hidden state like every
 * other rule in np_hle.h; the handler owns the process-wide vector. */
inline Result score_create_title_ctx(State& s, std::vector<int32_t>& ctxs,
                                     bool have_comm, bool have_pass, bool have_self) {
    if (!s.score_init) return ok(E_COMM_NOT_INITIALIZED);            /* :5504-5507 */
    if (!have_comm || !have_pass || !have_self)
        return ok(E_COMM_INSUFFICIENT_ARGUMENT);                     /* :5509-5512 */
    if (s.next_id <= 0 || s.next_id == std::numeric_limits<int32_t>::max())
        return ok(E_COMM_TOO_MANY_OBJECTS);                          /* :5521 */
    const int32_t id = s.next_id++;
    ctxs.push_back(id);
    return write(id);                                                /* :5516-5518 */
}

}  // namespace np

namespace {

/* Score title contexts (sceNpScoreCreateTitleCtx). Process-wide like
 * RPCS3's id-manager objects; the ids themselves come from the shared
 * np::State counter. */
std::vector<int32_t>& score_ctx_registry() {
    static std::vector<int32_t> v;
    return v;
}

}  // namespace

/* ------------------------------------------------------------------------
 * sceNpBasicGetFriendPresenceByNpId2(npid, pres, options), sceNp.cpp:1905-1928.
 * Order is pres, then init, then npid (:1909-1925) -- probing before
 * sceNpInit reads 0x8002a665, not 0x8002a662. Offline the lookup exits at
 * np_handler.cpp:1837-1839 (NOT_CONNECTED) before onlinedata_to_presencedetails
 * (:1856), so pres is never written. options is unchecked (:1923 TODO). */
HLE_FUNC(sceNp, sceNpBasicGetFriendPresenceByNpId2) {
    const uint32_t npid = a32(ctx, 0), pres = a32(ctx, 1), options = a32(ctx, 2);
    const int64_t r = np::basic_get_friend_presence(npdetail::np_state(), pres != 0, npid != 0);
    LOG_INFO("sceNp", "BasicGetFriendPresenceByNpId2 npid=0x%08x pres=0x%08x opt=0x%x -> 0x%08x",
             npid, pres, options, static_cast<uint32_t>(r));
    ret(ctx, r);
}

/* sceNpDrmIsAvailable2(k_licensee, drm_path), sceNp.cpp:755-772: the body of
 * sceNpDrmIsAvailable (:738-753 via npDrmIsAvailable :634-736) WITHOUT the
 * trailing lv2_sleep(5'000) -- commented out at :768-769. The reference's
 * lv2_obj::sleep (:764) has no HLE_FUNC counterpart in this runtime (the
 * existing sceNpDrmIsAvailable handler omits both sleeps the same way);
 * the return codes are unaffected. k_licensee is read by the reference only
 * to feed licence verification (:686, :695), which this runtime cannot
 * perform, so -- as in the existing v1 handler -- only its address is
 * logged, never dereferenced. */
HLE_FUNC(sceNp, sceNpDrmIsAvailable2) {
    const uint32_t k_lic = a32(ctx, 0), path = a32(ctx, 1);
    std::string guest;
    np::DrmVerdict verdict = np::DrmVerdict::Missing;
    uint32_t first_word = 0;
    if (path) {
        guest = gstr(path, 0x100);
        if (!guest.empty()) {
            const std::string host = vfs::host_path(guest);
            FILE* f = host.empty() ? nullptr : std::fopen(host.c_str(), "rb");
            if (f) {
                uint8_t word[4] = {};
                const bool got = std::fread(word, 1, 4, f) == 4;
                std::fclose(f);
                if (got) {
                    first_word = (static_cast<uint32_t>(word[0]) << 24) |
                                 (static_cast<uint32_t>(word[1]) << 16) |
                                 (static_cast<uint32_t>(word[2]) << 8) | word[3];
                    verdict = np::drm_verdict_for(first_word);
                }
            }
        }
    }
    const int64_t r = np::drm_is_available(path != 0, verdict);
    LOG_INFO("sceNp", "DrmIsAvailable2 k_licensee=0x%08x path=%s magic=0x%08x -> 0x%08x", k_lic,
             guest.c_str(), first_word, static_cast<uint32_t>(r));
    ret(ctx, r);
}

/* sceNpLookupAbortTransaction(transId), sceNp.cpp:3397-3417. */
HLE_FUNC(sceNp, sceNpLookupAbortTransaction) {
    const int32_t id = s32(ctx, 0);
    const int64_t r = np::lookup_abort_transaction(npdetail::np_state(), id);
    LOG_INFO("sceNp", "LookupAbortTransaction(%d) -> 0x%08x", id, static_cast<uint32_t>(r));
    ret(ctx, r);
}

/* sceNpLookupTitleSmallStorage(transId, data, maxSize, contentLength,
 * option), sceNp.cpp:3884-3888: scenp_lookup_title_small_storage(..., false)
 * (:3843-3882), byte-identical to the Async twin already handled in np.cpp.
 * Five arguments -- there is no prio here. contentLength is never written:
 * the ONLINE gate (:3867-3870) precedes lookup_get_tss (:3879).
 *
 * Known gap, inherited from the shared helper: np_hle.h:293-300 stops at
 * the gate and does not resolve transId afterwards (the reference does,
 * sceNp.cpp:3872-3877, answering INVALID_ID for an unknown id online).
 * Offline the gate masks the id, so the offline contract below is exact;
 * online with a bogus id this handler answers CELL_OK instead of
 * INVALID_ID. The same gap exists in the Async handler that already uses
 * the helper (np.cpp:534-546). */
HLE_FUNC(sceNp, sceNpLookupTitleSmallStorage) {
    const int32_t id = s32(ctx, 0);
    const uint32_t data = a32(ctx, 1);
    const uint32_t max_size = a32(ctx, 2);
    const uint32_t len = a32(ctx, 3);
    const uint32_t option = a32(ctx, 4);
    const int64_t r = np::lookup_title_small_storage_async(
        npdetail::np_state(), max_size, data != 0, len != 0, option != 0,
        npdetail::np_psn_status());
    LOG_INFO("sceNp", "LookupTitleSmallStorage(%d, max 0x%x) -> 0x%08x", id, max_size,
             static_cast<uint32_t>(r));
    ret(ctx, r);
}

/* ---- the manager ------------------------------------------------------- */
/* sceNpManagerGetEntitlementById(entId, ent), sceNp.cpp:4458-4475. */
HLE_FUNC(sceNp, sceNpManagerGetEntitlementById) {
    const uint32_t entid = a32(ctx, 0), ent = a32(ctx, 1);
    const int64_t r = np::manager_get_entitlement_by_id(npdetail::np_state(), entid != 0);
    LOG_INFO("sceNp", "ManagerGetEntitlementById entId=0x%08x ent=0x%08x -> 0x%08x", entid, ent,
             static_cast<uint32_t>(r));
    ret(ctx, r);
}

/* sceNpManagerGetEntitlementIdList(entIdList, entIdListNum),
 * sceNp.cpp:4444-4456. */
HLE_FUNC(sceNp, sceNpManagerGetEntitlementIdList) {
    const uint32_t list = a32(ctx, 0), num = a32(ctx, 1);
    const int64_t r = np::manager_get_entitlement_id_list(npdetail::np_state());
    LOG_INFO("sceNp", "ManagerGetEntitlementIdList list=0x%08x num=%u -> 0x%08x", list, num,
             static_cast<uint32_t>(r));
    ret(ctx, r);
}

/* sceNpManagerGetSigninId(signInId), sceNp.cpp:4477-4496: 64 bytes zeroed
 * (:4493) under the range_mapped guard this runtime uses for host writes. */
HLE_FUNC(sceNp, sceNpManagerGetSigninId) {
    const uint32_t out = a32(ctx, 0);
    const int64_t r = np::manager_get_signin_id(npdetail::np_state(), out != 0);
    if (r == 0 && out && vm::range_mapped(out, np::SIGNIN_ID_SIZE))
        pgw::fill(out, 0, np::SIGNIN_ID_SIZE);
    LOG_INFO("sceNp", "ManagerGetSigninId out=0x%08x -> 0x%08x", out, static_cast<uint32_t>(r));
    ret(ctx, r);
}

/* sceNpManagerSubSignout(npId), sceNp.cpp:4526-4538. */
HLE_FUNC(sceNp, sceNpManagerSubSignout) {
    const uint32_t npid = a32(ctx, 0);
    const int64_t r = np::manager_sub_signout(npdetail::np_state());
    LOG_INFO("sceNp", "ManagerSubSignout npId=0x%08x -> 0x%08x", npid, static_cast<uint32_t>(r));
    ret(ctx, r);
}

/* ---- sceNpProfile ------------------------------------------------------ */
/* sceNpProfileCallGui(npid, handler, userArg, options), sceNp.cpp:5416-5440.
 * options is a u64 argument; npid/userArg are never read. */
HLE_FUNC(sceNp, sceNpProfileCallGui) {
    const uint32_t npid = a32(ctx, 0), handler = a32(ctx, 1), user_arg = a32(ctx, 2);
    const uint64_t options = a64(ctx, 3);
    const int64_t r = np::profile_call_gui(npdetail::np_state(), handler != 0,
                                           npdetail::np_psn_status());
    LOG_INFO("sceNp", "ProfileCallGui npid=0x%08x handler=0x%08x arg=0x%08x opt=0x%llx -> 0x%08x",
             npid, handler, user_arg, static_cast<unsigned long long>(options),
             static_cast<uint32_t>(r));
    ret(ctx, r);
}

/* ---- sceNpScore -------------------------------------------------------- */
/* sceNpScoreTerm(), sceNp.cpp:5477-5496 -> np::score_term (np_hle.h:672-678). */
HLE_FUNC(sceNp, sceNpScoreTerm) {
    const int64_t r = np::score_term(npdetail::np_state());
    LOG_INFO("sceNp", "ScoreTerm -> 0x%08x", static_cast<uint32_t>(r));
    ret(ctx, r);
}

/* sceNpScoreCreateTitleCtx(communicationId, passphrase, selfNpId),
 * sceNp.cpp:5498-5522. The id is the RETURN VALUE (not_an_error(id),
 * :5516-5518), so -- unlike the memory-write helpers -- a value result is
 * returned in r3 itself. */
HLE_FUNC(sceNp, sceNpScoreCreateTitleCtx) {
    const uint32_t comm = a32(ctx, 0), pass = a32(ctx, 1), self = a32(ctx, 2);
    const np::Result r = np::score_create_title_ctx(npdetail::np_state(), score_ctx_registry(),
                                                    comm != 0, pass != 0, self != 0);
    LOG_INFO("sceNp", "ScoreCreateTitleCtx comm=0x%08x pass=0x%08x self=0x%08x -> 0x%08x (id %d)",
             comm, pass, self, static_cast<uint32_t>(r.code), r.value);
    ret(ctx, r.has_value ? static_cast<int64_t>(r.value) : r.code);
}

}  // namespace hle
