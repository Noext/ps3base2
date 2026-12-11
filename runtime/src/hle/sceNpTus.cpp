/* ps3base -- sceNpTus, the title-user-storage API, for the three entry points
 * Ratchet & Clank 2 imports: sceNpTusInit, sceNpTusTerm and
 * sceNpTusCreateTitleCtx (NIDs 8F87A06B, 225AED26, 7CAF58EE;
 * docs/conformite/data/console-map.json, module sceNpTus: 62 functions in the
 * reference, 3 imported by this disc, 0 implemented before this file).
 *
 * THE SPECIFICATION IS RPCS3's, by file and line:
 *   refs/rpcs3/rpcs3/Emu/Cell/Modules/sceNpTus.cpp:35-54, :56-75, :77-101
 *   refs/rpcs3/rpcs3/Emu/NP/np_contexts.cpp:55-76
 *   refs/rpcs3/rpcs3/Emu/NP/np_contexts.h:128-144
 *
 * There is no PSN in this runtime, and none of these three functions needs one.
 * That is the whole reason they are worth implementing rather than refusing:
 * they are LOCAL objects in the reference -- a boolean and an id -- and the
 * console answers CELL_OK to them with no network at all. What the network
 * costs is everything downstream (SetData, GetVariable, ...), which this disc
 * does not import.
 *
 *   1. Init sets is_NP_TUS_init and answers CELL_OK once the NP MANAGER is up
 *      (:35-54). It refuses a second Init with COMMUNITY ALREADY_INITIALIZED
 *      BEFORE looking at the manager, and refuses with SCE_NP_ERROR
 *      NOT_INITIALIZED when the manager is down.
 *   2. Term clears the same flag (:56-75). A Term on a module that was never
 *      initialised is COMMUNITY NOT_INITIALIZED, not CELL_OK -- the opposite of
 *      Commerce2's Term, which has no guard at all.
 *   3. CreateTitleCtx checks the flag, then the three pointers, then allocates
 *      an idm context from base 0x7001 (:77-101, np_contexts.h:133). The id is
 *      the RETURN VALUE as not_an_error(id), so r3 holds 0x7001, positive and
 *      unextended. The 33rd call is TOO_MANY_OBJECTS.
 *
 * Those checks are in `namespace hle::tus` below, on plain host values, so
 * tests/tus_test.cpp drives the same code the handlers run.
 *
 * WHAT IS DELIBERATELY NOT DONE:
 *   - Term does NOT destroy the title contexts. RPCS3's Term only clears
 *     is_NP_TUS_init; the contexts live in idm and outlive it. Freeing them
 *     here would make an id handed out before a Term invalid after it, which
 *     is not the console's behaviour.
 *   - an invalid SceNpCommunicationId is WARNED, not refused. RPCS3's ensure()
 *     (np_contexts.cpp:57) is a debug assertion; a release build creates the
 *     context, and there is no error code in the module for "bad comm id"
 *     (the three-pointer check is the only INSUFFICIENT_ARGUMENT path).
 *   - the other 59 entry points stay UNREGISTERED. This disc imports none of
 *     them, and registering them would answer r3 = 0 -- the fake success
 *     AGENTS.md forbids. Left out, the dispatcher logs the import by name
 *     (PS3BASE_RESOLVE_LOG) instead of pretending it ran.
 */
#include "common.h"
#include "runtime/pgwrite.h"
#include "np_hle.h"

#include <cstring>

namespace hle {
namespace tus {

/* ---- return codes ------------------------------------------------
 * sceNp.h:158-176 NP Community. */
constexpr int64_t E_COMM_ALREADY_INITIALIZED   = static_cast<int32_t>(0x8002a101);
constexpr int64_t E_COMM_NOT_INITIALIZED       = static_cast<int32_t>(0x8002a102);
constexpr int64_t E_COMM_TOO_MANY_OBJECTS      = static_cast<int32_t>(0x8002a107);
constexpr int64_t E_COMM_INSUFFICIENT_ARGUMENT = static_cast<int32_t>(0x8002a1a1);
/* sceNp.h:57 -- the MANAGER's code, not the module's. sceNpTusInit and
 * sceNpTusTerm answer this one when is_NP_init is false, while they answer
 * E_COMM_NOT_INITIALIZED when their OWN flag is false (sceNpTus.cpp:46-49,
 * :62-65, :67-70). Getting the two mixed up is the defect this file exists to avoid. */
constexpr int64_t E_NP_NOT_INITIALIZED         = static_cast<int32_t>(0x8002aa01);

/* ---- structure sizes ---------------------------------------------
 * SceNpCommunicationId: char data[9+1], u8 num, char dummy -- sceNp.h:1258-1263,
 * 12 bytes. SceNpCommunicationPassphrase: u8 data[128] -- sceNp.h:1353-1356,
 * with SCE_NP_COMMUNICATION_PASSPHRASE_SIZE at :1052. Only the copy sizes
 * matter here: neither structure is interpreted by these three functions. */
constexpr uint32_t COMM_ID_SIZE    = 12;
constexpr uint32_t PASSPHRASE_SIZE = 128;

/* ---- id space ----------------------------------------------------
 * refs/.../np_contexts.h:133-135: id_base 0x7001, id_step 1, id_count
 * SCE_NP_TUS_MAX_CTX_NUM (sceNpTus.h:12, 32). idm allocates the LOWEST free id,
 * so a fresh module hands out 0x7001 and the 33rd request has none left. */
constexpr uint32_t TITLE_CTX_ID_BASE = 0x7001;
constexpr uint32_t TITLE_CTX_MAX     = 32;

/* np_contexts.cpp:29-32: nine characters in '0'-'9'/'A'-'Z' and num <= 99.
 * Used only to WARN (see the header comment); it never changes a return code. */
inline bool validate_communication_id(const uint8_t* comm) {
    if (!comm) return false;
    for (int i = 0; i < 9; i++) {
        const uint8_t c = comm[i];
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z'))) return false;
    }
    return comm[10] <= 99;  /* data[10] is u8 num: data[9] is the terminator */
}

/* One title context, the part of tus_ctx that these three functions can
 * observe: which slot is taken and the two blobs copied from the caller
 * (np_contexts.cpp:55-63 memcpy's sizeof(SceNpCommunicationId) and
 * sizeof(SceNpCommunicationPassphrase) into the object). */
struct TitleCtx {
    bool used = false;
    uint8_t comm_id[COMM_ID_SIZE] = {};
    uint8_t passphrase[PASSPHRASE_SIZE] = {};
};

struct State {
    /* refs/.../np_handler.h:139 is_NP_TUS_init. */
    bool tus_init = false;
    TitleCtx ctx[TITLE_CTX_MAX];
    /* How many ids have ever been handed out. A census, not a rule: the
     * console has no counter, but a run should be able to say whether a title
     * created a context at all. */
    uint32_t created = 0;
};

inline State& state() {
    static State s;
    return s;
}

/* A result for the one function that writes its answer into r3 as a positive
 * value. has_id distinguishes "0x7001 is the id" from "0 is CELL_OK". */
struct Result {
    int64_t code = 0;
    bool has_id = false;
    int32_t id = 0;
};

/* sceNpTusInit, sceNpTus.cpp:35-54. prio is unused by the reference and by the
 * console path it models: the parameter does not reach any decision. */
inline int64_t init(State& s, bool np_manager_up) {
    if (s.tus_init) return E_COMM_ALREADY_INITIALIZED;  /* :41-44 */
    if (!np_manager_up) return E_NP_NOT_INITIALIZED;    /* :46-49 */
    s.tus_init = true;                                  /* :51 */
    return 0;
}

/* sceNpTusTerm, sceNpTus.cpp:56-75. Order is the module flag first, then the
 * manager. It does NOT free the contexts (see the header comment). */
inline int64_t term(State& s, bool np_manager_up) {
    if (!s.tus_init) return E_COMM_NOT_INITIALIZED;     /* :62-65 */
    if (!np_manager_up) return E_NP_NOT_INITIALIZED;    /* :67-70 */
    s.tus_init = false;                                 /* :72 */
    return 0;
}

/* sceNpTusCreateTitleCtx, sceNpTus.cpp:77-101. `comm`/`pass` are host pointers
 * to the caller's bytes once they are known readable; they are what
 * create_tus_context copies. `self_np_id` is NOT copied by the reference -- it
 * is only tested for null (:88-91) -- so it is not a parameter here. */
inline Result create_title_ctx(State& s, bool has_comm, bool has_pass, bool has_self,
                               const uint8_t* comm, const uint8_t* pass) {
    if (!s.tus_init) return Result{E_COMM_NOT_INITIALIZED, false, 0};   /* :83-86 */
    if (!has_comm || !has_pass || !has_self)
        return Result{E_COMM_INSUFFICIENT_ARGUMENT, false, 0};          /* :88-91 */

    for (uint32_t i = 0; i < TITLE_CTX_MAX; i++) {
        if (s.ctx[i].used) continue;
        s.ctx[i].used = true;
        if (comm) std::memcpy(s.ctx[i].comm_id, comm, COMM_ID_SIZE);
        if (pass) std::memcpy(s.ctx[i].passphrase, pass, PASSPHRASE_SIZE);
        s.created++;
        /* create_tus_context returns the id, and :93-100 wraps it in
         * not_an_error: a positive value, not sign-extended. */
        return Result{0, true, static_cast<int32_t>(TITLE_CTX_ID_BASE + i)};
    }

    /* idm::make returns id_traits::invalid when the space is exhausted, and
     * create_tus_context turns that into TOO_MANY_OBJECTS
     * (np_contexts.cpp:66-73). */
    return Result{E_COMM_TOO_MANY_OBJECTS, false, 0};
}

}  // namespace tus
}  // namespace hle

namespace hle {

namespace {

/* PS3BASE_TUS_LOG reports every call with its arguments and its answer, which
 * is how a run shows the offline path was taken rather than inferred. The
 * unconditional LOG_INFO on each call mirrors np.cpp's sceNp handlers. */
#define TUS_ENTER(name, ...)                                                   \
    do {                                                                       \
        static const bool on = std::getenv("PS3BASE_TUS_LOG") != nullptr;      \
        if (on) LOG_INFO("sceNpTus", name " " __VA_ARGS__);                    \
    } while (0)

}  // namespace

/* sceNpTusInit(prio), sceNpTus.cpp:35-54.
 *
 * The manager's flag is read from hle::np's state -- the same object
 * sceNpInit sets and sceNpTerm clears in runtime/src/hle/np.cpp
 * (NpState::init + np::state().np_init). Declaring a second copy of that flag
 * here is how two modules end up disagreeing about whether sceNpInit happened. */
HLE_FUNC(sceNpTus, sceNpTusInit) {
    const int32_t prio = s32(ctx, 0);
    const bool np_up = np::state().np_init;
    const int64_t r = tus::init(tus::state(), np_up);
    TUS_ENTER("sceNpTusInit", "prio=%d np=%s", prio, np_up ? "up" : "down");
    LOG_INFO("sceNpTus", "sceNpTusInit(prio=%d) -> 0x%08x", prio,
             static_cast<uint32_t>(r));
    ret(ctx, r);
}

/* sceNpTusTerm(), sceNpTus.cpp:56-75. */
HLE_FUNC(sceNpTus, sceNpTusTerm) {
    const bool np_up = np::state().np_init;
    const int64_t r = tus::term(tus::state(), np_up);
    TUS_ENTER("sceNpTusTerm", "np=%s", np_up ? "up" : "down");
    LOG_INFO("sceNpTus", "sceNpTusTerm -> 0x%08x", static_cast<uint32_t>(r));
    ret(ctx, r);
}

/* sceNpTusCreateTitleCtx(communicationId, passphrase, selfNpId),
 * sceNpTus.cpp:77-101.
 *
 * The three arguments are pointers, and the reference tests them for NULL only.
 * The bytes behind the first two are copied into the context; the bytes behind
 * the third are never read. A pointer that is non-NULL but unmapped would fault
 * on the console and in RPCS3 (the memcpy is unguarded), so the copy is skipped
 * and the call still creates the context -- refusing with an invented error
 * code would be further from the reference than copying nothing. */
HLE_FUNC(sceNpTus, sceNpTusCreateTitleCtx) {
    const uint32_t comm_addr = a32(ctx, 0);
    const uint32_t pass_addr = a32(ctx, 1);
    const uint32_t self_addr = a32(ctx, 2);

    const uint8_t* comm_bytes =
        comm_addr && vm::range_mapped(comm_addr, tus::COMM_ID_SIZE) ? vm::ptr(comm_addr) : nullptr;
    const uint8_t* pass_bytes =
        pass_addr && vm::range_mapped(pass_addr, tus::PASSPHRASE_SIZE) ? vm::ptr(pass_addr) : nullptr;

    if (comm_addr && !comm_bytes)
        LOG_WARN("sceNpTus", "CreateTitleCtx: communicationId 0x%08x is not %u bytes of mapped memory",
                 comm_addr, tus::COMM_ID_SIZE);
    if (pass_addr && !pass_bytes)
        LOG_WARN("sceNpTus", "CreateTitleCtx: passphrase 0x%08x is not %u bytes of mapped memory",
                 pass_addr, tus::PASSPHRASE_SIZE);
    if (comm_bytes && !tus::validate_communication_id(comm_bytes))
        LOG_WARN("sceNpTus", "CreateTitleCtx: communicationId is not 9 x [0-9A-Z] + num <= 99 "
                             "(RPCS3 asserts here, np_contexts.cpp:57; the context is still created)");

    const tus::Result r = tus::create_title_ctx(tus::state(), comm_addr != 0, pass_addr != 0,
                                                self_addr != 0, comm_bytes, pass_bytes);

    TUS_ENTER("sceNpTusCreateTitleCtx", "comm=0x%08x pass=0x%08x self=0x%08x",
              comm_addr, pass_addr, self_addr);
    /* The id is a positive r3 value, not an error: print it as one so a log
     * reads "-> 0x7001" rather than "-> 0x8002a101"-style noise for a success. */
    if (r.has_id)
        LOG_INFO("sceNpTus", "sceNpTusCreateTitleCtx(comm=0x%08x) -> id 0x%x",
                 comm_addr, static_cast<uint32_t>(r.id));
    else
        LOG_INFO("sceNpTus", "sceNpTusCreateTitleCtx(comm=0x%08x pass=0x%08x self=0x%08x) -> 0x%08x",
                 comm_addr, pass_addr, self_addr, static_cast<uint32_t>(r.code));

    ret(ctx, r.has_id ? static_cast<int64_t>(r.id) : r.code);
}

}  // namespace hle
