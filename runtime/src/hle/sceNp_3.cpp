/* ps3base -- the three remaining sceNp imports that are not "offline complete
 * by return code alone": the two that stop at a gate before doing any work, and
 * the one whose CELL_OK promises a callback the reference never arms.
 *
 * Reference: refs/rpcs3/rpcs3/Emu/Cell/Modules/sceNp.cpp, cited per function;
 * refs/rpcs3/rpcs3/Emu/Cell/ErrorCodes.h:75-84 for not_an_error;
 * refs/rpcs3/rpcs3/Emu/NP/np_handler.cpp:872-875 for get_psn_status(), which
 * only ever answers ONLINE or OFFLINE -- so with this runtime standing at
 * OFFLINE, every gate below takes its offline branch, exactly as the fiche
 * /tmp/opencode/fiches/np-restants.md classes (b) and (c) describe.
 *
 * The rules live in namespace np, inline, in the style of np_hle.h (which is
 * read-only in this worktree) so that tests/np3_test.cpp drives the same code
 * the imports run. Two of the three reuse a rule that already exists:
 *   - sceNpManagerRequestTicket2: np::manager_request_ticket (np_hle.h:376-383),
 *     the same sequence with two parameters the reference never reads;
 *   - sceNpLookupUserProfileWithAvatarSizeAsync: np::lookup_gate (np_hle.h:277-279)
 *     behind three tests, the same shape as np::lookup_npid_async;
 * and sceNpManagerSubSignin is one test and CELL_OK, as sceNp.cpp:4504-4509.
 *
 * State bridge: np.cpp owns g_np and defines hle::npdetail::np_state() (:198)
 * and np_psn_status() (:137). This file only declares them -- the pattern
 * sceNp_restants.cpp uses -- so no second copy of the manager flag exists.
 */

#include "common.h"

#include "np_hle.h"

namespace hle {

namespace npdetail {
/* Defined in runtime/src/hle/np.cpp; declared here so this file links against
 * the one manager state instead of carrying its own. */
np::State& np_state();
int32_t np_psn_status();
}  // namespace npdetail

namespace np {

/* ---- sceNpManagerRequestTicket2, sceNp.cpp:4349-4380 --------------------
 * sceNpManagerRequestTicket (:4318-4347) with `version` inserted as the second
 * parameter; nothing else differs. The three argument tests are the same three
 * (:4362-4365) and the version handed to req_ticket is the constant 0x00020001
 * (:4377), not the caller's version. version is never compared ANYWHERE
 * (:4352-4353 is the log and the last line is :4379), so a null version passes
 * -- adding a test here would answer 0x8002a015 where the console answers the
 * offline value.
 *
 * OFFLINE is not_an_error(SCE_NP_ERROR_OFFLINE) (:4367-4370): the code travels
 * in r3 as a value, with no error report. The distinction is host-side in
 * RPCS3 and there is no error report here, so what matters -- and what is
 * tested -- is that r3 is 0x8002aa0c and not 0. */
inline int64_t manager_request_ticket2(State& s, bool have_npid, bool have_service,
                                       uint32_t cookie_size, int32_t psn_status) {
    return manager_request_ticket(s, have_npid, have_service, cookie_size, psn_status);
}

/* ---- sceNpLookupUserProfileWithAvatarSizeAsync, sceNp.cpp:3724-3756 -----
 * Four tests, in this order (:3734-3752):
 *   1. !is_NP_Lookup_init -> COMMUNITY NOT_INITIALIZED;
 *   2. !npId             -> COMMUNITY INSUFFICIENT_ARGUMENT;
 *   3. option != null    -> COMMUNITY INVALID_ARGUMENT ("at least until fw 4.71");
 *   4. psn != ONLINE     -> COMMUNITY INVALID_ONLINE_ID.
 * transId is NOT resolved before the gate: the reference only consults it in
 * complete_lookup_async (:3214-3227, reached at :3755), so offline a bogus id
 * answers INVALID_ONLINE_ID and never INVALID_ID. avatarSizeType, avatarImage-
 * DataMaxSize and prio are not validated at all.
 *
 * Nothing is written: the six outputs (userInfo, aboutMe, languages,
 * countryCode, avatarImageData, avatarImageDataSize) are passed straight into
 * lookup_user_profile (:3755), which the gate never reaches, and no transaction
 * is created, completed or aborted. */
inline int64_t lookup_user_profile_with_avatar_size_async(State& s, bool have_npid,
                                                          bool have_option, int32_t psn_status) {
    if (!s.lookup_init) return E_COMM_NOT_INITIALIZED;        /* :3734-3737 */
    if (!have_npid) return E_COMM_INSUFFICIENT_ARGUMENT;      /* :3739-3742 */
    if (have_option) return E_COMM_INVALID_ARGUMENT;          /* :3744-3747 */
    return lookup_gate(psn_status);                           /* :3749-3752 */
}

/* ---- sceNpManagerSubSignin, sceNp.cpp:4498-4510 ------------------------
 * ONE test: !is_NP_init -> NOT_INITIALIZED (:4504-4507). Then CELL_OK (:4509).
 * userId, cb_func, cb_arg and flag are not read, and cb_func is not stored
 * anywhere -- the contract the ABI documents is "open the sub-sign-in GUI, then
 * call cb_func(userId, result, cb_arg)", and neither the GUI nor the PSN
 * session a sub-account needs exists here. The code is the reference's, so it
 * is returned as-is: inventing an error would be a contract the console does
 * not have. The handler names the missing callback in its log; what changes
 * against the unresolved branch is that the promise becomes visible instead of
 * silent. */
inline int64_t manager_sub_signin(State& s) {
    if (!s.np_init) return E_NOT_INITIALIZED;                 /* :4504-4507 */
    return 0;                                                 /* :4509 */
}

}  // namespace np

/* A stack argument of a twelve-argument call: under the PPU ABI arguments 9..
 * live at gpr[1] + 0x30 + 8*(i-1) (refs/rpcs3/rpcs3/Emu/Cell/PPUThread.cpp
 * get_stack_arg), and each slot holds a big-endian doubleword. a32(ctx, 8) is
 * r11, which is not an argument -- reading the ninth argument as a register is
 * the cellSaveData fault (cellSaveData.cpp:918-931). Returns false when the
 * slot cannot be read, so the caller can say so instead of silently treating a
 * real argument as null. */
namespace {
bool np_stack_arg32(ppu::Context& ctx, int index, uint32_t& out) {
    const uint32_t sp = static_cast<uint32_t>(ctx.gpr[1]);
    out = 0;
    if (!sp) return false;
    const uint32_t ea = sp + 0x30u + 8u * static_cast<uint32_t>(index - 1);
    if (!vm::range_mapped(ea, 8)) return false;
    out = static_cast<uint32_t>(vm::read64(ea) & 0xffffffffu);
    return true;
}
}  // namespace

/* ------------------------------------------------------------------------
 * sceNpManagerRequestTicket2(npId, version, serviceId, cookie, cookieSize,
 * entitlementId, consumedCount), sceNp.cpp:4349-4380.
 *
 * Seven arguments, all in registers: npId r3, version r4, serviceId r5,
 * cookie r6, cookieSize r7, entitlementId r8, consumedCount r9. Note cookieSize
 * is the FIFTH argument here, not the fourth as in sceNpManagerRequestTicket
 * (:4318) -- the version slipped in before it.
 *
 * Nothing is written: the reference's only effects are req_ticket (:4377) and
 * that is past the offline gate. serviceId is read for the log, bounded and
 * null-guarded, exactly as the v1 handler in np.cpp does; version is logged by
 * address and never dereferenced. */
HLE_FUNC(sceNp, sceNpManagerRequestTicket2) {
    const uint32_t npid = a32(ctx, 0);
    const uint32_t version = a32(ctx, 1);
    const uint32_t service = a32(ctx, 2);
    const uint32_t cookie = a32(ctx, 3);
    const uint32_t cookie_size = a32(ctx, 4);
    const uint32_t entitlement = a32(ctx, 5);
    const uint32_t consumed = a32(ctx, 6);
    const int64_t r = np::manager_request_ticket2(npdetail::np_state(), npid != 0, service != 0,
                                                  cookie_size, npdetail::np_psn_status());
    LOG_INFO("sceNp",
             "ManagerRequestTicket2 npId=0x%08x version=0x%08x service=%s cookie=0x%08x "
             "cookieSize=%u entitlement=0x%08x consumed=%u -> 0x%08x%s",
             npid, version, gstr(service, 32).c_str(), cookie, cookie_size, entitlement, consumed,
             static_cast<uint32_t>(r),
             r == np::E_OFFLINE ? " (OFFLINE, not_an_error: a value, not an error)" : "");
    if (r == 0) {
        /* The reference's only effect past the gate is req_ticket (:4377). This
         * runtime has no RPCN/HTTP path, so no request is issued and GetTicket
         * keeps reading the empty ticket. Named rather than silent: the code is
         * the console's, the missing effect is ours. */
        LOG_WARN("sceNp",
                 "ManagerRequestTicket2: no ticket was requested -- this runtime has no RPCN "
                 "path, so sceNpManagerGetTicket will still read an empty ticket");
    }
    ret(ctx, r);
}

/* ------------------------------------------------------------------------
 * sceNpLookupUserProfileWithAvatarSizeAsync(transId, avatarSizeType, npId,
 * userInfo, aboutMe, languages, countryCode, avatarImageData,
 * avatarImageDataMaxSize, avatarImageDataSize, prio, option),
 * sceNp.cpp:3724-3756.
 *
 * Twelve arguments: r3..r10 are the first eight, the remaining four are on the
 * stack at sp+0x70 (avatarImageDataMaxSize), sp+0x78 (avatarImageDataSize),
 * sp+0x80 (prio) and sp+0x88 (option). Only option takes part in the contract;
 * the others are not validated by the reference and the gate precedes their
 * use, so they are not read here.
 *
 * The six outputs are never written -- the handler has no write path at all --
 * and transId is not looked up, which is why a bogus id answers
 * 0x8002a1a4 and not 0x8002a1a3. */
HLE_FUNC(sceNp, sceNpLookupUserProfileWithAvatarSizeAsync) {
    const int32_t trans_id = s32(ctx, 0);
    const int32_t avatar_size_type = s32(ctx, 1);
    const uint32_t npid = a32(ctx, 2);
    uint32_t option = 0;
    const bool have_option_slot = np_stack_arg32(ctx, 12, option);
    if (!have_option_slot)
        LOG_WARN("sceNp",
                 "LookupUserProfileWithAvatarSizeAsync: stack argument option (sp+0x88) is not "
                 "readable; treating it as null");
    const int64_t r = np::lookup_user_profile_with_avatar_size_async(
        npdetail::np_state(), npid != 0, option != 0, npdetail::np_psn_status());
    LOG_INFO("sceNp",
             "LookupUserProfileWithAvatarSizeAsync transId=%d avatarSizeType=%d npId=0x%08x "
             "option=0x%08x -> 0x%08x (no output written)",
             trans_id, avatar_size_type, npid, option, static_cast<uint32_t>(r));
    if (r == 0) {
        /* Past the gate the reference calls lookup_user_profile and
         * complete_lookup_async (:3755), which is the HTTP thread. With no such
         * thread the transaction is never queued, so PollAsync never completes
         * and the six outputs stay untouched. The gap is shared with every other
         * sceNpLookup request in np.cpp; it is named here rather than left to a
         * title that waits on a completion nobody will post. */
        LOG_WARN("sceNp",
                 "LookupUserProfileWithAvatarSizeAsync: no lookup is queued and no completion is "
                 "posted -- this runtime has no HTTP path, so sceNpLookupPollAsync will never "
                 "complete transaction %d",
                 trans_id);
    }
    ret(ctx, r);
}

/* ------------------------------------------------------------------------
 * sceNpManagerSubSignin(userId, cb_func, cb_arg, flag), sceNp.cpp:4498-4510.
 *
 * Four arguments in registers, none of them read by the reference past the init
 * test. The log is the whole point of this handler: the value CELL_OK is the
 * console's, but it announces a callback (cb_func(userId, result, cb_arg)) that
 * this runtime will never issue, so it is named here rather than left to be
 * inferred from a callback that never arrives. */
HLE_FUNC(sceNp, sceNpManagerSubSignin) {
    const int32_t user_id = s32(ctx, 0);
    const uint32_t cb_func = a32(ctx, 1);
    const uint32_t cb_arg = a32(ctx, 2);
    const int32_t flag = s32(ctx, 3);
    const int64_t r = np::manager_sub_signin(npdetail::np_state());
    LOG_INFO("sceNp",
             "ManagerSubSignin userId=%d cb_func=0x%08x cb_arg=0x%08x flag=%d -> 0x%08x",
             user_id, cb_func, cb_arg, flag, static_cast<uint32_t>(r));
    if (r == 0) {
        /* No sub-account GUI, no session: the reference does not even store
         * cb_func (:4509), so no callback is armed and none will be posted. */
        LOG_WARN("sceNp",
                 "ManagerSubSignin: cb_func 0x%08x is NOT armed -- no sub-signin GUI and no "
                 "PSN session here, so cb_func(userId=%d, result, arg=0x%08x) will never be "
                 "called; the console's code is returned unchanged",
                 cb_func, user_id, cb_arg);
    }
    ret(ctx, r);
}

}  // namespace hle
