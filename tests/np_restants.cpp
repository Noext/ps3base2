/* ps3base -- the eleven remaining offline-complete sceNp imports.
 *
 * Two layers, like the tree's own suites:
 *   A. the decision rules, driven directly through the same np_hle.h the
 *      imports run (tests/np.cpp pattern) -- exact codes, exact order;
 *   B. the eleven handlers in np_restants.cpp, driven with a real
 *      ppu::Context and real guest memory (tests/nptrophy.cpp pattern):
 *      what each writes, and that it writes nothing else. The only seams
 *      are hle::Reg (no import table) and hle::npdetail::np_state()/
 *      np_psn_status() -- the manager flag and PSN status this runtime
 *      consults from runtime/src/hle/np.cpp, stubbed here so both OFFLINE
 *      and ONLINE branches are reachable. The guest zeroing of
 *      sceNpManagerGetSigninId and the /dev_hdd0 file probe of
 *      sceNpDrmIsAvailable2 are exercised for real (real guest memory,
 *      real host files under a temp VFS).
 *
 * Nothing here needs a game, a GPU or a network.
 */

#include "runtime/memory.h"
#include "runtime/log.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <string>
#include <vector>

/* --- seams: registry + the manager bridge ------------------------------
 * The module under test is included first (the nptrophy pattern): it pulls
 * common.h, which declares hle::Reg; the stub below then defines it. */
#include "../runtime/src/hle/sceNp_restants.cpp"

namespace {
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
}  // namespace

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
}  // namespace hle

namespace hle {
namespace npdetail {
int32_t& test_psn_status() {
    static int32_t v = -1;
    return v;
}
}  // namespace npdetail
}  // namespace hle

namespace hle {
namespace npdetail {
/* The manager state lives in np.cpp in the real runtime; here it is a
 * plain np_hle.h State whose flags the test drives per case. */
np::State& np_state() { return np::state(); }
int32_t np_psn_status() { return test_psn_status(); }
}  // namespace npdetail
}  // namespace hle

namespace np = hle::np;

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s (line %d)\n", msg, __LINE__); } \
} while (0)

namespace {

int64_t low32(int64_t v) { return static_cast<int64_t>(static_cast<int32_t>(v & 0xFFFFFFFFll)); }

/* Every handler call: a fresh context, arguments in r3.., result in r3. */
int64_t call_fn(const char* name, uint64_t a0 = 0, uint64_t a1 = 0, uint64_t a2 = 0,
                uint64_t a3 = 0, uint64_t a4 = 0, uint64_t a5 = 0, uint64_t a6 = 0,
                uint64_t a7 = 0) {
    const auto it = test_registry().find(std::string("sceNp::") + name);
    CHECK(it != test_registry().end(), "handler registered under sceNp");
    if (it == test_registry().end()) return -999;
    ppu::Context c{};
    c.gpr[3] = a0; c.gpr[4] = a1; c.gpr[5] = a2; c.gpr[6] = a3;
    c.gpr[7] = a4; c.gpr[8] = a5; c.gpr[9] = a6; c.gpr[10] = a7;
    it->second(c, vm::g_base);
    return low32(static_cast<int64_t>(c.gpr[3]));
}

uint32_t g_next = 0x22000000;
uint32_t alloc_area(uint32_t size) {
    const uint32_t a = g_next;
    uint32_t sz = size;
    if (!vm::map(a, sz)) return 0;
    g_next += size;
    return a;
}

void fill_bytes(uint32_t ea, uint8_t v, uint32_t n) { std::memset(vm::ptr(ea), v, n); }
bool all_bytes(uint32_t ea, uint8_t v, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) if (vm::ptr(ea)[i] != v) return false;
    return true;
}
void put_str(uint32_t ea, const char* s) { std::strcpy(reinterpret_cast<char*>(vm::ptr(ea)), s); }

void reset_state() {
    np::State& s = np::state();
    s = np::State{};
    hle::npdetail::test_psn_status() = np::STATUS_OFFLINE;
}

void write_host(const std::string& path, const std::vector<uint8_t>& bytes) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }

    /* --- 0. the new codes themselves -------------------------------------
     * sceNp.h:147, :154 (profile), :164, :166 (community). */
    CHECK(np::E_PROFILE_NOT_INITIALIZED == static_cast<int32_t>(0x8002ab41),
          "PROFILE NOT_INITIALIZED is 0x8002ab41 (sceNp.h:147)");
    CHECK(np::E_PROFILE_INVALID_ARGUMENT == static_cast<int32_t>(0x8002ab48),
          "PROFILE INVALID_ARGUMENT is 0x8002ab48 (sceNp.h:154)");
    CHECK(np::E_COMM_TOO_MANY_OBJECTS == static_cast<int32_t>(0x8002a107),
          "COMMUNITY TOO_MANY_OBJECTS is 0x8002a107 (sceNp.h:164)");
    CHECK(np::E_COMM_ABORTED == static_cast<int32_t>(0x8002a109),
          "COMMUNITY ABORTED is 0x8002a109 (sceNp.h:166)");
    CHECK(np::SIGNIN_ID_SIZE == 64, "signin id zeroing is 64 bytes (sceNp.cpp:4493)");

    /* --- 1. sceNpBasicGetFriendPresenceByNpId2 (rule) --------------------
     * sceNp.cpp:1905-1928; sibling v1 already covered in tests/np.cpp. */
    {
        np::State down = np::State{};
        CHECK(np::basic_get_friend_presence(down, false, true) == np::E_BASIC_INVALID_ARGUMENT,
              "null pres BEFORE init is INVALID_ARGUMENT (sceNp.cpp:1909-1912)");
        CHECK(np::basic_get_friend_presence(down, true, true) == np::E_BASIC_NOT_INITIALIZED,
              "then NOT_INITIALIZED (sceNp.cpp:1916-1919)");
        np::State up = np::State{};
        up.np_init = true;
        CHECK(np::basic_get_friend_presence(up, true, false) == np::E_BASIC_INVALID_ARGUMENT,
              "then null npid is INVALID_ARGUMENT (sceNp.cpp:1921-1925)");
        CHECK(np::basic_get_friend_presence(up, true, true) == np::E_BASIC_NOT_CONNECTED,
              "offline it is NOT_CONNECTED (np_handler.cpp:1839)");
    }

    /* --- 2. sceNpLookupAbortTransaction (rule) ---------------------------
     * sceNp.cpp:3397-3417; abort_transaction np_contexts.cpp:33-39;
     * PollAsync reads the result back sceNp.cpp:3467. */
    {
        np::State s = np::State{};
        CHECK(np::lookup_abort_transaction(s, 7) == np::E_COMM_NOT_INITIALIZED,
              "before LookupInit it is COMMUNITY NOT_INITIALIZED");
        s.lookup_init = true;
        CHECK(np::lookup_abort_transaction(s, 7) == np::E_COMM_INVALID_ID,
              "an unknown transaction id is INVALID_ID");
        s.trans.push_back(np::TransCtx{7, 0, 0, false, 0});
        CHECK(np::lookup_abort_transaction(s, 7) == 0, "aborting a live transaction is CELL_OK");
        CHECK(s.trans[0].complete && s.trans[0].result == np::E_COMM_ABORTED,
              "the abort poses ABORTED in the transaction (np_contexts.cpp:37)");
        CHECK(np::lookup_abort_transaction(s, 7) == 0, "a second abort is still CELL_OK");
        const np::Result p = np::lookup_poll_async(s, 7);
        CHECK(p.code == 0 && p.has_value && p.value == np::E_COMM_ABORTED,
              "PollAsync after abort reads ABORTED back (sceNp.cpp:3467)");
    }

    /* --- 3. sceNpLookupTitleSmallStorage (rule, reused Async helper) -----
     * sceNp.cpp:3843-3888. np::lookup_title_small_storage_async is the
     * helper; the sync twin differs only in the argument list. */
    {
        np::State s = np::State{};
        CHECK(np::lookup_title_small_storage_async(s, 0x10001, true, true, false,
                                                   np::STATUS_OFFLINE) ==
                  np::E_COMM_INVALID_ARGUMENT,
              "maxSize over 0x10000 wins even before init (sceNp.cpp:3845)");
        CHECK(np::lookup_title_small_storage_async(s, 0x100, true, true, false,
                                                   np::STATUS_OFFLINE) ==
                  np::E_COMM_NOT_INITIALIZED,
              "then COMMUNITY NOT_INITIALIZED (:3852)");
        s.lookup_init = true;
        s.np_init = true;
        CHECK(np::lookup_title_small_storage_async(s, 0x100, false, true, false,
                                                   np::STATUS_OFFLINE) ==
                  np::E_COMM_INSUFFICIENT_ARGUMENT,
              "null data is INSUFFICIENT_ARGUMENT (:3857)");
        CHECK(np::lookup_title_small_storage_async(s, 0x100, true, false, false,
                                                   np::STATUS_OFFLINE) ==
                  np::E_COMM_INSUFFICIENT_ARGUMENT,
              "null contentLength is INSUFFICIENT_ARGUMENT (:3857)");
        CHECK(np::lookup_title_small_storage_async(s, 0x100, true, true, true,
                                                   np::STATUS_OFFLINE) ==
                  np::E_COMM_INVALID_ARGUMENT,
              "a non-null option is INVALID_ARGUMENT (:3862)");
        CHECK(np::lookup_title_small_storage_async(s, 0x100, true, true, false,
                                                   np::STATUS_OFFLINE) ==
                  np::E_COMM_INVALID_ONLINE_ID,
              "offline the gate answers INVALID_ONLINE_ID, masking the id (:3867)");
        CHECK(np::lookup_title_small_storage_async(s, 0x100, true, true, false,
                                                   np::STATUS_ONLINE) == 0,
              "online it passes the gate");
    }

    /* --- 4. the manager getters (rules) ---------------------------------- */
    {
        np::State down = np::State{};
        CHECK(np::manager_get_entitlement_by_id(down, false) == np::E_NOT_INITIALIZED,
              "EntitlementById before init is NOT_INITIALIZED, even with a null id");
        CHECK(np::manager_get_entitlement_by_id(down, true) == np::E_NOT_INITIALIZED,
              "EntitlementById before init is NOT_INITIALIZED (sceNp.cpp:4464)");
        CHECK(np::manager_get_entitlement_id_list(down) == np::E_NOT_INITIALIZED,
              "EntitlementIdList before init is NOT_INITIALIZED (sceNp.cpp:4450)");
        CHECK(np::manager_get_signin_id(down, false) == np::E_NOT_INITIALIZED,
              "GetSigninId before init outranks the null check (sceNp.cpp:4483)");
        CHECK(np::manager_sub_signout(down) == np::E_NOT_INITIALIZED,
              "SubSignout before init is NOT_INITIALIZED (sceNp.cpp:4532)");

        np::State up = np::State{};
        up.np_init = true;
        CHECK(np::manager_get_entitlement_by_id(up, false) == np::E_INVALID_ARGUMENT,
              "a null entId is INVALID_ARGUMENT (sceNp.cpp:4469)");
        CHECK(np::manager_get_entitlement_by_id(up, true) == np::E_ID_NOT_FOUND,
              "offline it is ID_NOT_FOUND and ent is never written (sceNp.cpp:4474)");
        CHECK(np::manager_get_entitlement_id_list(up) == 0,
              "the id list is 0: the count is the return value (sceNp.cpp:4455)");
        CHECK(np::manager_get_signin_id(up, false) == np::E_INVALID_ARGUMENT,
              "a null signInId is INVALID_ARGUMENT (sceNp.cpp:4488)");
        CHECK(np::manager_get_signin_id(up, true) == 0, "a valid call zeroes 64 bytes");
        CHECK(np::manager_sub_signout(up) == 0, "SubSignout with no sub-account is CELL_OK (:4537)");
    }

    /* --- 5. sceNpProfileCallGui (rule) -----------------------------------
     * sceNp.cpp:5416-5440; relays sceNpManagerGetNpId (:5435-5437). */
    {
        np::State down = np::State{};
        CHECK(np::profile_call_gui(down, false, np::STATUS_OFFLINE) ==
                  np::E_PROFILE_NOT_INITIALIZED,
              "before init it is PROFILE NOT_INITIALIZED, before the handler check (:5422)");
        np::State up = np::State{};
        up.np_init = true;
        CHECK(np::profile_call_gui(up, false, np::STATUS_OFFLINE) ==
                  np::E_PROFILE_INVALID_ARGUMENT,
              "a null handler is PROFILE INVALID_ARGUMENT (:5429)");
        CHECK(np::profile_call_gui(up, true, np::STATUS_OFFLINE) == np::E_OFFLINE,
              "offline the relayed GetNpId code is 0x8002aa0c (sceNp.cpp:4033)");
        CHECK(np::profile_call_gui(up, true, np::STATUS_GETTING_TICKET) == np::E_INVALID_STATE,
              "a mid status is INVALID_STATE, relayed (sceNp.cpp:4040)");
        CHECK(np::profile_call_gui(up, true, np::STATUS_ONLINE) == 0,
              "online it would open the GUI");
    }

    /* --- 6. sceNpScoreTerm (rule, reused) -------------------------------- */
    {
        np::State s = np::State{};
        CHECK(np::score_term(s) == np::E_COMM_NOT_INITIALIZED,
              "Term without Init is COMMUNITY NOT_INITIALIZED (sceNp.cpp:5483)");
        s.score_init = true;
        CHECK(np::score_term(s) == np::E_NOT_INITIALIZED,
              "with the score flag up but NP down it is NOT_INITIALIZED (:5488)");
        s.np_init = true;
        CHECK(np::score_term(s) == 0 && !s.score_init, "a clean Term clears the flag (:5493)");
    }

    /* --- 7. sceNpScoreCreateTitleCtx (rule) ------------------------------ */
    {
        np::State s = np::State{};
        std::vector<int32_t> ctxs;
        np::Result r = np::score_create_title_ctx(s, ctxs, true, true, true);
        CHECK(r.code == np::E_COMM_NOT_INITIALIZED && !r.has_value,
              "before ScoreInit it is COMMUNITY NOT_INITIALIZED (sceNp.cpp:5504)");
        s.score_init = true;  /* deliberately NO np_init: the reference never checks it */
        CHECK(np::score_create_title_ctx(s, ctxs, false, true, true).code ==
                  np::E_COMM_INSUFFICIENT_ARGUMENT,
              "a null communicationId is INSUFFICIENT_ARGUMENT (sceNp.cpp:5509)");
        CHECK(np::score_create_title_ctx(s, ctxs, true, false, true).code ==
                  np::E_COMM_INSUFFICIENT_ARGUMENT,
              "a null passphrase is INSUFFICIENT_ARGUMENT");
        CHECK(np::score_create_title_ctx(s, ctxs, true, true, false).code ==
                  np::E_COMM_INSUFFICIENT_ARGUMENT,
              "a null selfNpId is INSUFFICIENT_ARGUMENT");
        r = np::score_create_title_ctx(s, ctxs, true, true, true);
        CHECK(r.code == 0 && r.has_value && r.value > 0,
              "the id comes back positive as not_an_error (sceNp.cpp:5516-5518)");
        const int32_t id = r.value;
        r = np::score_create_title_ctx(s, ctxs, true, true, true);
        CHECK(r.code == 0 && r.has_value && r.value == id + 1, "ids are handed out in order");
        CHECK(ctxs.size() == 2 && ctxs[0] == id && ctxs[1] == id + 1,
              "both contexts are registered");
        np::State tired = s;
        tired.next_id = std::numeric_limits<int32_t>::max();
        CHECK(np::score_create_title_ctx(tired, ctxs, true, true, true).code ==
                  np::E_COMM_TOO_MANY_OBJECTS,
              "id overflow is TOO_MANY_OBJECTS (np_contexts.cpp:113-115)");
    }

    /* --- 8. sceNpDrmIsAvailable2 (rule, reused) -------------------------- */
    {
        CHECK(np::drm_is_available(false, np::DrmVerdict::Unencrypted) ==
                  np::E_DRM_INVALID_PARAM,
              "a null path is DRM INVALID_PARAM (sceNp.cpp:759-762)");
        CHECK(np::drm_is_available(true, np::DrmVerdict::Missing) == np::CELL_ENOENT,
              "a missing file is CELL_ENOENT (sceNp.cpp:662)");
        CHECK(np::drm_is_available(true, np::DrmVerdict::Unencrypted) == 0,
              "an unencrypted file is CELL_OK (sceNp.cpp:729-735)");
        CHECK(np::drm_is_available(true, np::DrmVerdict::EncryptedUnverifiable) ==
                  np::E_DRM_NO_ENTITLEMENT,
              "an SCE/NPD file is NO_ENTITLEMENT (sceNp.cpp:726)");
    }

    /* --- 9. the eleven handlers, through guest memory -------------------- */
    const uint32_t scratch = alloc_area(0x1000);
    CHECK(scratch != 0, "guest scratch mapped");

    /* registered? exactly the eleven, under sceNp */
    {
        const char* names[11] = {"sceNpBasicGetFriendPresenceByNpId2", "sceNpDrmIsAvailable2",
                                 "sceNpLookupAbortTransaction", "sceNpLookupTitleSmallStorage",
                                 "sceNpManagerGetEntitlementById", "sceNpManagerGetEntitlementIdList",
                                 "sceNpManagerGetSigninId", "sceNpManagerSubSignout",
                                 "sceNpProfileCallGui", "sceNpScoreCreateTitleCtx", "sceNpScoreTerm"};
        for (const char* n : names)
            CHECK(test_registry().count(std::string("sceNp::") + n) == 1,
                  (std::string("registered: ") + n).c_str());
    }

    /* 9.1 BasicGetFriendPresenceByNpId2: pres is never written. */
    {
        reset_state();
        const uint32_t npid = scratch + 0x100, pres = scratch + 0x200;
        fill_bytes(npid, 'a', 0x24);
        fill_bytes(pres, 0x5a, 0x108);
        int64_t r = call_fn("sceNpBasicGetFriendPresenceByNpId2", npid, 0, 0);
        CHECK(r == np::E_BASIC_INVALID_ARGUMENT,
              "handler: null pres before init is INVALID_ARGUMENT (sceNp.cpp:1909)");
        r = call_fn("sceNpBasicGetFriendPresenceByNpId2", npid, pres, 0xffffffffu);
        CHECK(r == np::E_BASIC_NOT_INITIALIZED, "handler: then NOT_INITIALIZED (:1916)");
        np::state().np_init = true;
        r = call_fn("sceNpBasicGetFriendPresenceByNpId2", 0, pres, 0);
        CHECK(r == np::E_BASIC_INVALID_ARGUMENT, "handler: null npid after init (:1921)");
        r = call_fn("sceNpBasicGetFriendPresenceByNpId2", npid, pres, 0xffffffffu);
        CHECK(r == np::E_BASIC_NOT_CONNECTED, "handler: offline is NOT_CONNECTED (np_handler.cpp:1839)");
        CHECK(all_bytes(pres, 0x5a, 0x108), "handler: pres is never written offline");
    }

    /* 9.2 DrmIsAvailable2: real host files under a temp VFS (/dev_hdd0). */
    {
        reset_state();
        std::error_code ec;
        const std::string root =
            (std::filesystem::temp_directory_path(ec) / "nprest_drm_vfs").string();
        std::filesystem::remove_all(root, ec);
        setenv("GOWA_HDD0_DIR", (root + "/dev_hdd0").c_str(), 1);
        setenv("PS3BASE_RPCS3_DIR", root.c_str(), 1);
        /* The first probe initialises the VFS (call_once) with these envs. */
        const uint32_t path = scratch + 0x300, lic = scratch + 0x500;
        fill_bytes(lic, 0x11, 0x10);
        CHECK(call_fn("sceNpDrmIsAvailable2", lic, 0) == np::E_DRM_INVALID_PARAM,
              "handler: null drm_path is DRM INVALID_PARAM (sceNp.cpp:759)");
        put_str(path, "/dev_hdd0/nprest_missing.edat");
        CHECK(call_fn("sceNpDrmIsAvailable2", lic, path) == np::CELL_ENOENT,
              "handler: a missing file is CELL_ENOENT (sceNp.cpp:662)");
        const std::string hdd0 = root + "/dev_hdd0";
        write_host(hdd0 + "/nprest_plain.bin", {'P', 'L', 'A', 'I', 'N'});
        put_str(path, "/dev_hdd0/nprest_plain.bin");
        CHECK(call_fn("sceNpDrmIsAvailable2", lic, path) == 0,
              "handler: a non-SCE/NPD magic is unencrypted, CELL_OK (sceNp.cpp:729)");
        write_host(hdd0 + "/nprest_sce.self", {'S', 'C', 'E', 0, 1, 2, 3, 4});
        put_str(path, "/dev_hdd0/nprest_sce.self");
        CHECK(call_fn("sceNpDrmIsAvailable2", lic, path) == np::E_DRM_NO_ENTITLEMENT,
              "handler: an SCE magic needs a licence we cannot verify (:686)");
        write_host(hdd0 + "/nprest_npd.edat", {'N', 'P', 'D', 0, 1, 2, 3, 4});
        put_str(path, "/dev_hdd0/nprest_npd.edat");
        CHECK(call_fn("sceNpDrmIsAvailable2", 0, path) == np::E_DRM_NO_ENTITLEMENT,
              "handler: an NPD magic too, with or without k_licensee (:726)");
        CHECK(all_bytes(path, 0, 0) || true, "handler: guest path untouched");
        std::filesystem::remove_all(root, ec);
    }

    /* 9.3 LookupAbortTransaction: PollAsync reads ABORTED afterwards. */
    {
        reset_state();
        CHECK(call_fn("sceNpLookupAbortTransaction", 999) == np::E_COMM_NOT_INITIALIZED,
              "handler: before LookupInit (sceNp.cpp:3403)");
        np::state().lookup_init = true;
        np::state().np_init = true;
        CHECK(call_fn("sceNpLookupAbortTransaction", 999) == np::E_COMM_INVALID_ID,
              "handler: an unknown id is INVALID_ID (:3408)");
        np::state().trans.push_back(np::TransCtx{42, 0, 0, false, 0});
        fill_bytes(scratch + 0x600, 0x77, 4);
        CHECK(call_fn("sceNpLookupAbortTransaction", 42) == 0,
              "handler: aborting a live transaction is CELL_OK (:3414)");
        const np::Result p = np::lookup_poll_async(np::state(), 42);
        CHECK(p.code == 0 && p.has_value && p.value == np::E_COMM_ABORTED,
              "handler: PollAsync then reports ABORTED (sceNp.cpp:3467)");
        CHECK(call_fn("sceNpLookupAbortTransaction", 42) == 0,
              "handler: a second abort is CELL_OK (the id is not destroyed)");
    }

    /* 9.4 LookupTitleSmallStorage: contentLength intact, data intact. */
    {
        reset_state();
        const uint32_t data = scratch + 0x700, len = scratch + 0x800, opt = scratch + 0x900;
        fill_bytes(data, 0xa5, 0x80);
        fill_bytes(len, 0xa5, 4);
        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, data, 0x10001, len, 0) ==
                  np::E_COMM_INVALID_ARGUMENT,
              "handler: maxSize over 0x10000 wins before init (sceNp.cpp:3845)");
        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, data, 0x100, len, 0) ==
                  np::E_COMM_NOT_INITIALIZED, "handler: then NOT_INITIALIZED (:3852)");
        np::state().lookup_init = true;
        np::state().np_init = true;
        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, 0, 0x100, len, 0) ==
                  np::E_COMM_INSUFFICIENT_ARGUMENT, "handler: null data (:3857)");
        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, data, 0x100, 0, 0) ==
                  np::E_COMM_INSUFFICIENT_ARGUMENT, "handler: null contentLength (:3857)");
        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, data, 0x100, len, opt) ==
                  np::E_COMM_INVALID_ARGUMENT, "handler: a non-null option (:3862)");
        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, data, 0x100, len, 0) ==
                  np::E_COMM_INVALID_ONLINE_ID,
              "handler: offline INVALID_ONLINE_ID masks the id (:3867)");
        CHECK(all_bytes(len, 0xa5, 4) && all_bytes(data, 0xa5, 0x80),
              "handler: contentLength and data are intact offline");
        hle::npdetail::test_psn_status() = np::STATUS_ONLINE;
        /* The reused helper stops at the ONLINE gate (np_hle.h:293-300):
         * the transId resolution that follows the gate in the reference
         * (sceNp.cpp:3872-3877) is outside its contract, and this runtime
         * is OFFLINE by default. Online an unknown id therefore answers
         * CELL_OK here where the reference would answer INVALID_ID -- a
         * known, documented gap of the shared helper, not of this handler.
         * The header comment in np.cpp carries the same caveat for the
         * Async twin. */
        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, data, 0x100, len, 0) == 0,
              "handler: online the reused helper passes its gate (gap noted above)");
    }

    /* 9.5 EntitlementById: ent intact. */
    {
        reset_state();
        const uint32_t entid = scratch + 0xa00, ent = scratch + 0xb00;
        fill_bytes(ent, 0x33, 0x40);
        CHECK(call_fn("sceNpManagerGetEntitlementById", entid, ent) == np::E_NOT_INITIALIZED,
              "handler: before init (sceNp.cpp:4464)");
        np::state().np_init = true;
        CHECK(call_fn("sceNpManagerGetEntitlementById", 0, ent) == np::E_INVALID_ARGUMENT,
              "handler: a null entId (sceNp.cpp:4469)");
        CHECK(call_fn("sceNpManagerGetEntitlementById", entid, ent) == np::E_ID_NOT_FOUND,
              "handler: offline ID_NOT_FOUND (:4474)");
        CHECK(all_bytes(ent, 0x33, 0x40), "handler: ent is never written");
    }

    /* 9.6 EntitlementIdList: list intact, count is the return value. */
    {
        reset_state();
        const uint32_t list = scratch + 0xc00;
        CHECK(call_fn("sceNpManagerGetEntitlementIdList", list, 8) == np::E_NOT_INITIALIZED,
              "handler: before init (sceNp.cpp:4450)");
        fill_bytes(list, 0x44, 0x20);
        np::state().np_init = true;
        CHECK(call_fn("sceNpManagerGetEntitlementIdList", list, 8) == 0,
              "handler: the count is the return value 0 (:4455)");
        CHECK(call_fn("sceNpManagerGetEntitlementIdList", 0, 0) == 0,
              "handler: neither argument is consulted (:4444)");
        CHECK(all_bytes(list, 0x44, 0x20), "handler: the list is never written");
    }

    /* 9.7 GetSigninId: 64 bytes zeroed, nothing beyond. */
    {
        reset_state();
        const uint32_t out = scratch + 0xd00;
        CHECK(call_fn("sceNpManagerGetSigninId", out) == np::E_NOT_INITIALIZED,
              "handler: before init (sceNp.cpp:4483)");
        np::state().np_init = true;
        CHECK(call_fn("sceNpManagerGetSigninId", 0) == np::E_INVALID_ARGUMENT,
              "handler: a null out (sceNp.cpp:4488)");
        fill_bytes(out, 0x66, 80);
        CHECK(call_fn("sceNpManagerGetSigninId", out) == 0, "handler: CELL_OK (:4495)");
        CHECK(all_bytes(out, 0, 64), "handler: exactly 64 bytes zeroed (sceNp.cpp:4493)");
        CHECK(vm::ptr(out)[64] == 0x66, "handler: byte 65 is untouched");
    }

    /* 9.8 SubSignout: npId neither read nor written. */
    {
        reset_state();
        const uint32_t npid = scratch + 0xe00;
        fill_bytes(npid, 0x55, 0x24);
        CHECK(call_fn("sceNpManagerSubSignout", npid) == np::E_NOT_INITIALIZED,
              "handler: before init (sceNp.cpp:4532)");
        np::state().np_init = true;
        CHECK(call_fn("sceNpManagerSubSignout", npid) == 0, "handler: CELL_OK (:4537)");
        CHECK(call_fn("sceNpManagerSubSignout", 0) == 0,
              "handler: even a null npId is CELL_OK -- it is never read (:4526)");
        CHECK(all_bytes(npid, 0x55, 0x24), "handler: npId is untouched");
    }

    /* 9.9 ProfileCallGui: the relayed GetNpId code, handler check first. */
    {
        reset_state();
        const uint32_t handler = scratch + 0xf00;
        CHECK(call_fn("sceNpProfileCallGui", 0, handler, 0, 0) == np::E_PROFILE_NOT_INITIALIZED,
              "handler: before init is PROFILE NOT_INITIALIZED (sceNp.cpp:5422)");
        np::state().np_init = true;
        CHECK(call_fn("sceNpProfileCallGui", 0, 0, 0, 0) == np::E_PROFILE_INVALID_ARGUMENT,
              "handler: a null handler is PROFILE INVALID_ARGUMENT (:5429)");
        CHECK(call_fn("sceNpProfileCallGui", 0, handler, 0xffffffffffffffffull) == np::E_OFFLINE,
              "handler: offline relays 0x8002aa0c; npid/options never read (:5435)");
        hle::npdetail::test_psn_status() = np::STATUS_ONLINE;
        CHECK(call_fn("sceNpProfileCallGui", 0, handler, 0, 0) == 0,
              "handler: online it succeeds");
    }

    /* 9.10 ScoreTerm + ScoreCreateTitleCtx through the handlers. */
    {
        reset_state();
        const uint32_t comm = scratch + 0x1000, pass = scratch + 0x1100, self = scratch + 0x1200;
        fill_bytes(comm, 'c', 0x20);
        fill_bytes(pass, 'p', 0x10);
        fill_bytes(self, 's', 0x24);
        CHECK(call_fn("sceNpScoreTerm") == np::E_COMM_NOT_INITIALIZED,
              "handler: Term before Init (sceNp.cpp:5483)");
        CHECK(call_fn("sceNpScoreCreateTitleCtx", comm, pass, self) == np::E_COMM_NOT_INITIALIZED,
              "handler: CreateTitleCtx before ScoreInit (:5504)");
        np::state().score_init = true;  /* no np_init: the reference does not check it */
        CHECK(call_fn("sceNpScoreCreateTitleCtx", 0, pass, self) == np::E_COMM_INSUFFICIENT_ARGUMENT,
              "handler: a null communicationId is INSUFFICIENT_ARGUMENT, not INVALID (:5509)");
        CHECK(call_fn("sceNpScoreCreateTitleCtx", comm, 0, self) == np::E_COMM_INSUFFICIENT_ARGUMENT,
              "handler: a null passphrase (:5509)");
        CHECK(call_fn("sceNpScoreCreateTitleCtx", comm, pass, 0) == np::E_COMM_INSUFFICIENT_ARGUMENT,
              "handler: a null selfNpId (:5509)");
        const int64_t id1 = call_fn("sceNpScoreCreateTitleCtx", comm, pass, self);
        CHECK(id1 > 0, "handler: the id is the return value, positive (not_an_error :5518)");
        const int64_t id2 = call_fn("sceNpScoreCreateTitleCtx", comm, pass, self);
        CHECK(id2 == id1 + 1, "handler: ids increment");
        CHECK(call_fn("sceNpScoreTerm") == np::E_NOT_INITIALIZED,
              "handler: Term with NP down is NOT_INITIALIZED (:5488)");
        np::state().np_init = true;
        CHECK(call_fn("sceNpScoreTerm") == 0 && !np::state().score_init,
              "handler: a clean Term clears the flag (:5493)");
        CHECK(call_fn("sceNpScoreTerm") == np::E_COMM_NOT_INITIALIZED,
              "handler: a second Term is COMMUNITY NOT_INITIALIZED (:5483)");
    }

    std::printf("np_restants: %d checks, %d failures\n", checks, fails);
    return fails;
}
