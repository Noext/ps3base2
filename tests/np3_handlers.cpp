/* ps3base -- the three sceNp imports of /tmp/opencode/fiches/np-restants.md
 * classes (b) and (c): sceNpManagerRequestTicket2, sceNpLookupUserProfileWith
 * AvatarSizeAsync and sceNpManagerSubSignin.
 *
 * Two layers, like the tree's own suites (tests/np.cpp, tests/np_restants.cpp):
 *   A. the decision rules, driven through the same np_hle.h the imports run:
 *      exact codes, exact order, and the branches the fiche says are ordered
 *      against intuition (init before argument in RequestTicket2; the gate
 *      before the transaction id in the profile lookup);
 *   B. the three handlers in sceNp_3.cpp, driven with a real ppu::Context and
 *      real guest memory: what they return and -- the point of classes (b) and
 *      (c) -- that they write NOTHING. The twelve-argument profile call sets its
 *      last four arguments on the guest stack, at sp+0x70.., so the option read
 *      is exercised through the PPU ABI and not through r11.
 *
 * The only seams are hle::Reg (no import table) and hle::npdetail::np_state()/
 * np_psn_status(): the manager flags and PSN status np.cpp owns, stubbed here so
 * both OFFLINE and ONLINE branches are reachable.
 *
 * Nothing here needs a game, a GPU or a network.
 */

#include "runtime/memory.h"
#include "runtime/log.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

/* The module under test is included first (the nptrophy/np_restants pattern):
 * it pulls common.h, which declares hle::Reg; the stub below defines it. */
#include "../runtime/src/hle/sceNp_3.cpp"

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
/* The manager state lives in np.cpp in the real runtime; here it is a plain
 * np_hle.h State whose flags the test drives per case. */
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

/* r3 is a 32-bit code. The console writes it zero-extended and this runtime
 * sign-extends a negative int32_t; the top half is not part of the contract any
 * guest reads, so every comparison here is on the low 32 bits, as in
 * tests/np_restants.cpp. */
int64_t low32(int64_t v) { return static_cast<int64_t>(static_cast<int32_t>(v & 0xFFFFFFFFll)); }

constexpr uint32_t PAGE = 0x10000;

/* A handler call: a fresh context, first eight arguments in r3..r10, the rest
 * on a guest stack the caller prepared, result read out of r3. */
struct Call {
    ppu::Context c{};
    uint32_t sp = 0;

    explicit Call(uint32_t stack = 0) : sp(stack) { c.gpr[1] = stack; }

    Call& reg(int i, uint64_t v) {
        c.gpr[3 + i] = v;
        return *this;
    }
    /* The 9th argument and beyond: gpr[1] + 0x30 + 8*(index-1), big-endian
     * doubleword slot (refs/rpcs3/rpcs3/Emu/Cell/PPUThread.cpp get_stack_arg). */
    Call& stack_arg(int index, uint64_t v) {
        vm::write64(sp + 0x30u + 8u * static_cast<uint32_t>(index - 1), v);
        return *this;
    }
    int64_t run(const char* name) {
        const auto it = test_registry().find(std::string("sceNp::") + name);
        CHECK(it != test_registry().end(), "handler registered under sceNp");
        if (it == test_registry().end()) return -999;
        it->second(c, vm::g_base);
        return low32(static_cast<int64_t>(c.gpr[3]));
    }
};

uint32_t g_next = 0x22000000;
uint32_t alloc_area(uint32_t size) {
    const uint32_t a = g_next;
    if (!vm::map(a, size)) return 0;
    g_next += size;
    return a;
}

void fill_bytes(uint32_t ea, uint8_t v, uint32_t n) { std::memset(vm::ptr(ea), v, n); }
bool all_bytes(uint32_t ea, uint8_t v, uint32_t n) {
    for (uint32_t i = 0; i < n; i++)
        if (vm::ptr(ea)[i] != v) return false;
    return true;
}

void reset_state(int32_t psn) {
    np::state() = np::State{};
    hle::npdetail::test_psn_status() = psn;
}

/* The scalar half of np::State, to prove a handler changed no manager flag and
 * armed no callback. The vectors are compared by size: nothing in this batch
 * creates, completes or destroys an object. */
struct Snapshot {
    bool np_init, lookup_init, score_init, basic_handler_registered;
    uint32_t basic_handler, basic_arg, manager_cb, manager_cb_arg, ticket_size;
    int32_t next_id, next_req_id;
    size_t title_ctxs, trans, sigs, conns;

    static Snapshot of(const np::State& s) {
        return Snapshot{s.np_init,        s.lookup_init,   s.score_init,
                        s.basic_handler_registered,       s.basic_handler, s.basic_arg,
                        s.manager_cb,     s.manager_cb_arg, s.ticket_size,
                        s.next_id,        s.next_req_id,   s.title_ctxs.size(),
                        s.trans.size(),   s.sigs.size(),   s.conns.size()};
    }
    bool operator==(const Snapshot& o) const {
        return np_init == o.np_init && lookup_init == o.lookup_init &&
               score_init == o.score_init &&
               basic_handler_registered == o.basic_handler_registered &&
               basic_handler == o.basic_handler && basic_arg == o.basic_arg &&
               manager_cb == o.manager_cb && manager_cb_arg == o.manager_cb_arg &&
               ticket_size == o.ticket_size && next_id == o.next_id &&
               next_req_id == o.next_req_id && title_ctxs == o.title_ctxs &&
               trans == o.trans && sigs == o.sigs && conns == o.conns;
    }
};

/* "Does any manager field still hold this address?" -- the proof that a
 * callback pointer was not stored anywhere, not merely not called. */
bool state_holds(const np::State& s, uint32_t ea) {
    return s.basic_handler == ea || s.basic_arg == ea || s.manager_cb == ea ||
           s.manager_cb_arg == ea;
}

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }

    const uint32_t stack = alloc_area(PAGE);
    const uint32_t sp = stack + 0x800;

    /* Scratch guest memory: npId (0x24), a serviceId string, a cookie, an
     * entitlement id, and the six profile outputs. Every one of them is filled
     * with a canary and checked afterwards. */
    const uint32_t npid_ea = alloc_area(0x40);
    const uint32_t service_ea = alloc_area(0x40);
    const uint32_t cookie_ea = alloc_area(0x40);
    const uint32_t ent_ea = alloc_area(0x40);
    fill_bytes(npid_ea, 0xCD, 0x40);
    std::strcpy(reinterpret_cast<char*>(vm::ptr(service_ea)), "EP9012-NPXS00000_00");
    fill_bytes(cookie_ea, 0xCD, 0x40);
    std::strcpy(reinterpret_cast<char*>(vm::ptr(ent_ea)), "EP9012-NPXS00000_00-ENT");

    const uint32_t user_info_ea = alloc_area(0x40);
    const uint32_t about_me_ea = alloc_area(0x40);
    const uint32_t languages_ea = alloc_area(0x40);
    const uint32_t country_ea = alloc_area(0x40);
    const uint32_t avatar_ea = alloc_area(PAGE);
    const uint32_t avatar_size_ea = alloc_area(0x40);

    CHECK(npid_ea && service_ea && cookie_ea && ent_ea && user_info_ea && about_me_ea &&
              languages_ea && country_ea && avatar_ea && avatar_size_ea && stack,
          "guest scratch memory is mapped");

    /* --- 0. the register names -------------------------------------------
     * The dispatch is a map keyed "module::name" (ppu_runtime.cpp:74-83); a
     * handler registered under another spelling is dead code. */
    CHECK(test_registry().count("sceNp::sceNpManagerRequestTicket2") == 1,
          "sceNpManagerRequestTicket2 registers as sceNp::sceNpManagerRequestTicket2");
    CHECK(test_registry().count("sceNp::sceNpLookupUserProfileWithAvatarSizeAsync") == 1,
          "LookupUserProfileWithAvatarSizeAsync registers under its own name");
    CHECK(test_registry().count("sceNp::sceNpManagerSubSignin") == 1,
          "sceNpManagerSubSignin registers under its own name");
    CHECK(test_registry().count("sceNp::sceNpManagerRequestTicket") == 0,
          "the new file does not re-register the v1 RequestTicket handler");

    /* =====================================================================
     * 1. sceNpManagerRequestTicket2, sceNp.cpp:4349-4380.
     * ===================================================================== */

    /* --- 1a. the rule: init FIRST, then the argument test (:4357-4365).
     * This is the opposite order to sceNpBasicGetFriendPresenceByNpId2, and it
     * is what a title probing the API before sceNpInit observes. */
    {
        np::State down = np::State{};
        CHECK(np::manager_request_ticket2(down, false, false, 0, np::STATUS_OFFLINE) ==
                  np::E_NOT_INITIALIZED,
              "before NP init it is NOT_INITIALIZED, even with no npId (:4357-4360)");
        np::State up = np::State{};
        up.np_init = true;
        CHECK(np::manager_request_ticket2(up, false, true, 0, np::STATUS_OFFLINE) ==
                  np::E_AUTH_INVALID_ARGUMENT,
              "then a null npId is AUTH_EINVALID_ARGUMENT 0x8002a015 (:4362-4365)");
        CHECK(np::manager_request_ticket2(up, true, false, 0, np::STATUS_OFFLINE) ==
                  np::E_AUTH_INVALID_ARGUMENT,
              "a null serviceId is AUTH_EINVALID_ARGUMENT (:4362-4365)");
        CHECK(np::manager_request_ticket2(up, true, true, 1025, np::STATUS_OFFLINE) ==
                  np::E_AUTH_INVALID_ARGUMENT,
              "cookieSize 1025 is AUTH_EINVALID_ARGUMENT (:4362-4365)");
        CHECK(np::manager_request_ticket2(up, true, true, 1024, np::STATUS_OFFLINE) ==
                  np::E_OFFLINE,
              "cookieSize 1024 passes and offline answers OFFLINE, a value (:4367-4370)");
        CHECK(np::manager_request_ticket2(up, true, true, 0, np::STATUS_LOGGING_IN) == 0,
              "LOGGING_IN is past the gate: CELL_OK (:4377-4379)");
        CHECK(np::manager_request_ticket2(up, true, true, 0, np::STATUS_ONLINE) == 0,
              "ONLINE is past the gate: CELL_OK (:4377-4379)");
        CHECK(np::manager_request_ticket2(up, true, true, 0, np::STATUS_GETTING_TICKET) ==
                  np::E_INVALID_STATE,
              "any other status is INVALID_STATE 0x8002aa0a (:4372-4375)");
    }

    /* --- 1b. the handler, offline ---------------------------------------- */
    {
        reset_state(np::STATUS_OFFLINE);
        /* No npId AND no np_init: if the argument test ran first this would be
         * 0x8002a015. It is 0x8002aa01, which is the order of :4357 vs :4362. */
        CHECK(Call().run("sceNpManagerRequestTicket2") == np::E_NOT_INITIALIZED,
              "handler: uninitialised + null npId answers NOT_INITIALIZED, not AUTH");

        reset_state(np::STATUS_OFFLINE);
        np::state().np_init = true;
        CHECK(Call().reg(0, 0).reg(2, service_ea).run("sceNpManagerRequestTicket2") ==
                  np::E_AUTH_INVALID_ARGUMENT,
              "handler: null npId is 0x8002a015");
        CHECK(Call().reg(0, npid_ea).reg(2, 0).run("sceNpManagerRequestTicket2") ==
                  np::E_AUTH_INVALID_ARGUMENT,
              "handler: null serviceId is 0x8002a015");
        CHECK(Call().reg(0, npid_ea).reg(2, service_ea).reg(4, 1025)
                  .run("sceNpManagerRequestTicket2") == np::E_AUTH_INVALID_ARGUMENT,
              "handler: cookieSize 1025 is 0x8002a015 (cookieSize is argument 5, r7)");

        /* The offline answer, with version left null: the reference never reads
         * it (:4352-4353 log only, last line :4379), so a null version must NOT
         * become 0x8002a015. */
        fill_bytes(npid_ea, 0x11, np::NPID_SIZE);
        CHECK(Call()
                      .reg(0, npid_ea)
                      .reg(1, 0) /* version */
                      .reg(2, service_ea)
                      .reg(3, cookie_ea)
                      .reg(4, 1024)
                      .reg(5, ent_ea)
                      .reg(6, 1)
                      .run("sceNpManagerRequestTicket2") == np::E_OFFLINE,
              "handler: offline is 0x8002aa0c even with a null version (:4367-4370)");
        CHECK(all_bytes(npid_ea, 0x11, np::NPID_SIZE),
              "RequestTicket2 writes nothing into npId");
        CHECK(all_bytes(cookie_ea, 0xCD, 0x40), "RequestTicket2 writes nothing into the cookie");

        /* LOGGING_IN / ONLINE: the reference's CELL_OK, and still no write. */
        reset_state(np::STATUS_LOGGING_IN);
        np::state().np_init = true;
        CHECK(Call().reg(0, npid_ea).reg(2, service_ea).reg(4, 0)
                  .run("sceNpManagerRequestTicket2") == 0,
              "handler: LOGGING_IN answers CELL_OK (:4377-4379)");
        reset_state(np::STATUS_ONLINE);
        np::state().np_init = true;
        CHECK(Call().reg(0, npid_ea).reg(2, service_ea).reg(4, 0)
                  .run("sceNpManagerRequestTicket2") == 0,
              "handler: ONLINE answers CELL_OK (:4377-4379)");
        CHECK(all_bytes(npid_ea, 0x11, np::NPID_SIZE),
              "RequestTicket2 writes nothing into npId on the online path either");
    }

    /* =====================================================================
     * 2. sceNpLookupUserProfileWithAvatarSizeAsync, sceNp.cpp:3724-3756.
     * ===================================================================== */

    /* --- 2a. the rule: four tests, in this order (:3734-3752). --- */
    {
        np::State down = np::State{};
        CHECK(np::lookup_user_profile_with_avatar_size_async(down, false, true,
                                                             np::STATUS_OFFLINE) ==
                  np::E_COMM_NOT_INITIALIZED,
              "before LookupInit it is COMMUNITY NOT_INITIALIZED, before any argument test");
        np::State up = np::State{};
        up.lookup_init = true;
        CHECK(np::lookup_user_profile_with_avatar_size_async(up, false, true,
                                                             np::STATUS_OFFLINE) ==
                  np::E_COMM_INSUFFICIENT_ARGUMENT,
              "then a null npId is INSUFFICIENT_ARGUMENT 0x8002a1a1, not INVALID_ARGUMENT");
        CHECK(np::lookup_user_profile_with_avatar_size_async(up, true, true,
                                                             np::STATUS_OFFLINE) ==
                  np::E_COMM_INVALID_ARGUMENT,
              "a non-null option is INVALID_ARGUMENT 0x8002a104, before the gate");
        CHECK(np::lookup_user_profile_with_avatar_size_async(up, true, false,
                                                             np::STATUS_OFFLINE) ==
                  np::E_COMM_INVALID_ONLINE_ID,
              "offline it is INVALID_ONLINE_ID 0x8002a1a4 (:3749-3752)");
        CHECK(np::lookup_user_profile_with_avatar_size_async(up, true, false,
                                                             np::STATUS_ONLINE) == 0,
              "online it reaches lookup_user_profile and answers CELL_OK (:3754-3755)");
        /* No np_init check of its own: lookup_init alone opens the door. */
        CHECK(np::lookup_user_profile_with_avatar_size_async(up, true, false,
                                                             np::STATUS_OFFLINE) ==
                  np::E_COMM_INVALID_ONLINE_ID,
              "the rule reads lookup_init only, never np_init (:3734)");
    }

    /* --- 2b. the handler, offline: exact code, nothing written ----------- */
    {
        reset_state(np::STATUS_OFFLINE);
        np::state().np_init = true;
        np::state().lookup_init = true;
        const Snapshot before = Snapshot::of(np::state());
        fill_bytes(npid_ea, 0x22, np::NPID_SIZE);
        fill_bytes(user_info_ea, 0xCD, 0x40);
        fill_bytes(about_me_ea, 0xCD, 0x40);
        fill_bytes(languages_ea, 0xCD, 0x40);
        fill_bytes(country_ea, 0xCD, 0x40);
        fill_bytes(avatar_ea, 0xCD, PAGE);
        fill_bytes(avatar_size_ea, 0xCD, 0x40);
        /* transId 0x7fffffff does not exist: offline the gate answers before the
         * id is ever looked up, so it is INVALID_ONLINE_ID, never INVALID_ID. */
        const int64_t r = Call(sp)
                              .reg(0, 0x7fffffff)
                              .reg(1, 0)
                              .reg(2, npid_ea)
                              .reg(3, user_info_ea)
                              .reg(4, about_me_ea)
                              .reg(5, languages_ea)
                              .reg(6, country_ea)
                              .reg(7, avatar_ea)
                              .stack_arg(9, 0x1000)
                              .stack_arg(10, avatar_size_ea)
                              .stack_arg(11, 0)
                              .stack_arg(12, 0)
                              .run("sceNpLookupUserProfileWithAvatarSizeAsync");
        CHECK(r == np::E_COMM_INVALID_ONLINE_ID,
              "handler: offline is 0x8002a1a4, and a bogus transId stays 0x8002a1a4");
        CHECK(all_bytes(user_info_ea, 0xCD, 0x40), "offline: SceNpUserInfo is not written");
        CHECK(all_bytes(about_me_ea, 0xCD, 0x40), "offline: SceNpAboutMe is not written");
        CHECK(all_bytes(languages_ea, 0xCD, 0x40), "offline: SceNpMyLanguages is not written");
        CHECK(all_bytes(country_ea, 0xCD, 0x40), "offline: SceNpCountryCode is not written");
        CHECK(all_bytes(avatar_ea, 0xCD, PAGE), "offline: avatarImageData is not written");
        CHECK(all_bytes(avatar_size_ea, 0xCD, 0x40), "offline: avatarImageDataSize is not written");
        CHECK(Snapshot::of(np::state()) == before,
              "offline: no transaction is created, completed or aborted");
    }

    /* --- 2c. the handler: order and the stack-resident option ------------ */
    {
        /* Init first: lookup not initialised with a null npId is 0x8002a102. */
        reset_state(np::STATUS_OFFLINE);
        np::state().np_init = true;
        CHECK(Call(sp).run("sceNpLookupUserProfileWithAvatarSizeAsync") ==
                  np::E_COMM_NOT_INITIALIZED,
              "handler: uninitialised lookup + null npId answers 0x8002a102");

        reset_state(np::STATUS_OFFLINE);
        np::state().np_init = true;
        np::state().lookup_init = true;
        CHECK(Call(sp)
                      .stack_arg(12, 0)
                      .run("sceNpLookupUserProfileWithAvatarSizeAsync") ==
                  np::E_COMM_INSUFFICIENT_ARGUMENT,
              "handler: null npId is 0x8002a1a1");

        /* option is the TWELFTH argument, at sp+0x88: a register read would miss
         * it and answer 0x8002a1a4 here. */
        CHECK(Call(sp)
                      .reg(2, npid_ea)
                      .stack_arg(12, 0x22123450)
                      .run("sceNpLookupUserProfileWithAvatarSizeAsync") ==
                  np::E_COMM_INVALID_ARGUMENT,
              "handler: non-null option read from sp+0x88 is 0x8002a104");

        /* npId is tested before option (:3739 vs :3744): both wrong answers
         * INSUFFICIENT_ARGUMENT, not INVALID_ARGUMENT. */
        CHECK(Call(sp)
                      .stack_arg(12, 0x22123450)
                      .run("sceNpLookupUserProfileWithAvatarSizeAsync") ==
                  np::E_COMM_INSUFFICIENT_ARGUMENT,
              "handler: null npId wins over a non-null option (0x8002a1a1, not 0x8002a104)");

        /* A context with no stack at all must not fault: the slot is unreadable,
         * the handler says so and treats option as null. */
        CHECK(Call(0)
                      .reg(2, npid_ea)
                      .run("sceNpLookupUserProfileWithAvatarSizeAsync") ==
                  np::E_COMM_INVALID_ONLINE_ID,
              "handler: an unreadable stack slot does not fault and does not invent an argument");
    }

    /* =====================================================================
     * 3. sceNpManagerSubSignin, sceNp.cpp:4498-4510.
     * ===================================================================== */

    /* --- 3a. the rule: one test, then CELL_OK --------------------------- */
    {
        np::State down = np::State{};
        CHECK(np::manager_sub_signin(down) == np::E_NOT_INITIALIZED,
              "before NP init it is NOT_INITIALIZED (:4504-4507)");
        np::State up = np::State{};
        up.np_init = true;
        CHECK(np::manager_sub_signin(up) == 0, "initialised: CELL_OK, the reference's answer (:4509)");
    }

    /* --- 3b. the handler: CELL_OK, nothing written, no callback armed ---- */
    {
        const uint32_t cb_func = 0x22123450, cb_arg = 0x22123480;
        reset_state(np::STATUS_OFFLINE);
        const Snapshot before = Snapshot::of(np::state());
        CHECK(Call().reg(0, 1).reg(1, cb_func).reg(2, cb_arg).reg(3, 0)
                  .run("sceNpManagerSubSignin") == np::E_NOT_INITIALIZED,
              "handler: uninitialised answers 0x8002aa01 (:4504-4507)");

        reset_state(np::STATUS_OFFLINE);
        np::state().np_init = true;
        const Snapshot init_before = Snapshot::of(np::state());
        fill_bytes(npid_ea, 0x33, np::NPID_SIZE);
        CHECK(Call().reg(0, 1).reg(1, cb_func).reg(2, cb_arg).reg(3, 0)
                  .run("sceNpManagerSubSignin") == 0,
              "handler: initialised answers CELL_OK (:4509)");
        CHECK(Snapshot::of(np::state()) == init_before,
              "SubSignin changes no manager flag and creates no object");
        CHECK(!state_holds(np::state(), cb_func) && !state_holds(np::state(), cb_arg),
              "the reference does not store cb_func/cb_arg (:4509) -- nothing is armed");
        CHECK(all_bytes(npid_ea, 0x33, np::NPID_SIZE),
              "SubSignin writes nothing: it does not even read userId");
        (void)before;
    }

    std::printf("%d checks, %d failures\n", checks, fails);
    return fails == 0 ? 0 : 1;
}
