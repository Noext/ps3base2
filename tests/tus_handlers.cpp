/* ps3base -- sceNpTus's three imported handlers, driven through the module
 * INCLUDED WHOLE, with a real ppu::Context and real guest memory.
 *
 * The subject is what lands in r3 and in the context table, i.e. what the title
 * reads back, plus the one thing that is easy to get backwards in this module:
 * the two different NOT_INITIALIZED codes.
 *
 *   - the MODULE's flag false (sceNpTusInit never called) answers
 *     SCE_NP_COMMUNITY_ERROR_NOT_INITIALIZED, 0x8002a102;
 *   - the MANAGER's flag false (sceNpInit never called) answers
 *     SCE_NP_ERROR_NOT_INITIALIZED, 0x8002aa01 (sceNpTus.cpp:46-49, :62-65, :67-70).
 *
 * Every rule is cited by RPCS3 line; the counts printed at the end are the
 * proof this file exists to produce.
 *
 * Reachable sequence asserted in block 6: sceNpTusInit, then sceNpTerm, then
 * sceNpTusTerm. np.cpp's sceNpTerm does not clear the TUS flag, so that state
 * is real and Term there answers the MANAGER's code while the module is up.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../runtime/src/hle/sceNpTus.cpp"

namespace {
/* hle::Reg normally registers into the import table (ppu_runtime.cpp:195-198).
 * This test calls the handlers directly, so the constructor records the key in
 * a local map instead of pulling in the whole PPU runtime. A map, not a set, so
 * the registration NAME is checked too: the dispatcher builds "module::name"
 * from the lifted import table and looks it up, and a typo there makes the
 * import resolve nowhere while the handler still compiles. Function-local for
 * the same reason as tests/cellgameexec.cpp: the static hle::Reg objects inside
 * the included module run before any namespace-scope object declared after it. */
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
}

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
}

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {

uint32_t g_next = 0x20000000;

uint32_t alloc_area(uint32_t size = 0x1000) {
    const uint32_t a = g_next;
    if (!vm::map(a, size)) return 0;
    g_next += size;
    return a;
}

/* The import path's calling convention: r3.. hold the arguments, r3 holds the
 * answer. */
int64_t call(ppu::Context& ctx, void (*fn)(ppu::Context&, uint8_t*), uint64_t a0 = 0,
             uint64_t a1 = 0, uint64_t a2 = 0) {
    ctx = ppu::Context{};
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    fn(ctx, vm::g_base);
    return static_cast<int64_t>(ctx.gpr[3]);
}

int32_t low32(int64_t v) { return static_cast<int32_t>(v & 0xFFFFFFFFll); }

/* A fresh module: flag false, no context, no counter. */
void reset() { hle::tus::state() = hle::tus::State{}; }

/* The NP manager, as sceNpInit/sceNpTerm set it in runtime/src/hle/np.cpp. */
void np_up() { hle::np::state().np_init = true; }
void np_down() { hle::np::state().np_init = false; }

/* An address that is definitely NOT mapped, for the "non-NULL but unreadable"
 * cases. */
uint32_t unmapped_address() {
    uint32_t a = 0x60000000;
    while (a < 0x6ffff000 && vm::range_mapped(a, 0x1000)) a += 0x1000;
    return a;
}

constexpr int64_t E_ALREADY   = 0xFFFFFFFF8002A101ll;
constexpr int64_t E_NOT_INIT  = 0xFFFFFFFF8002A102ll;
constexpr int64_t E_TOO_MANY  = 0xFFFFFFFF8002A107ll;
constexpr int64_t E_INSUFF    = 0xFFFFFFFF8002A1A1ll;
constexpr int64_t E_NP_NOT_INIT = 0xFFFFFFFF8002AA01ll;

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    const uint32_t area = alloc_area(0x1000);
    CHECK(area != 0, "guest memory for the caller's structures");
    if (!area) return 1;

    /* SceNpCommunicationId 12 bytes, SceNpCommunicationPassphrase 128 bytes,
     * SceNpId 36 bytes (sceNp.h:1258-1263, :1353-1356, :1278-1291). */
    const uint32_t comm = area;
    const uint32_t pass = area + 0x40;
    const uint32_t npid = area + 0x100;
    const uint32_t canary = area + 0x200;

    {
        uint8_t* c = vm::ptr(comm);
        std::memset(c, 0, 12);
        std::memcpy(c, "NPWR12345", 9);   /* nine [0-9A-Z] characters */
        c[9] = 0;                          /* term */
        c[10] = 3;                         /* num <= 99 */
        c[11] = 0;                         /* dummy */
        std::memset(vm::ptr(pass), 0x5a, 128);
        std::memset(vm::ptr(npid), 0x11, 36);
        std::memset(vm::ptr(canary), 0xcc, 16);
    }

    /* --- 1. the registration set -------------------------------------
     * This disc imports exactly three entry points of the module's 62
     * (docs/conformite/data/console-map.json, module sceNpTus). The keys are
     * the ones the dispatcher builds from the import table. */
    {
        const char* const imported[] = {
            "sceNpTusInit", "sceNpTusTerm", "sceNpTusCreateTitleCtx",
        };
        int registered = 0;
        for (const char* n : imported)
            if (test_registry().count(std::string("sceNpTus::") + n)) registered++;
        CHECK(registered == 3, "all 3 imported names are registered under \"sceNpTus::\"");
        CHECK(sizeof(imported) / sizeof(imported[0]) == 3,
              "the list holds 3 distinct names, so the count cannot be met by a duplicate");
        CHECK(test_registry().size() == 3,
              "exactly 3 entries are registered -- the other 59 must stay unresolved, "
              "not answer r3 = 0");

        /* The neighbouring name is NOT registered: it is a real function of the
         * module that this disc does not import. */
        CHECK(test_registry().count("sceNpTus::sceNpTusDestroyTitleCtx") == 0,
              "sceNpTusDestroyTitleCtx is not registered (not imported)");
        /* The bridge symbols the test calls are the ones HLE_FUNC generates. */
        CHECK(test_registry()["sceNpTus::sceNpTusInit"] == hle::hle_sceNpTus_sceNpTusInit,
              "sceNpTusInit maps to the handler the module defines");
        CHECK(test_registry()["sceNpTus::sceNpTusCreateTitleCtx"]
                  == hle::hle_sceNpTus_sceNpTusCreateTitleCtx,
              "sceNpTusCreateTitleCtx maps to the handler the module defines");
    }

    /* --- 2. the constants ------------------------------------------- */
    {
        CHECK(hle::tus::E_COMM_ALREADY_INITIALIZED == E_ALREADY,
              "COMMUNITY ALREADY_INITIALIZED is 0x8002a101, sign-extended");
        CHECK(hle::tus::E_COMM_NOT_INITIALIZED == E_NOT_INIT,
              "COMMUNITY NOT_INITIALIZED is 0x8002a102, sign-extended");
        CHECK(hle::tus::E_COMM_TOO_MANY_OBJECTS == E_TOO_MANY,
              "COMMUNITY TOO_MANY_OBJECTS is 0x8002a107, sign-extended");
        CHECK(hle::tus::E_COMM_INSUFFICIENT_ARGUMENT == E_INSUFF,
              "COMMUNITY INSUFFICIENT_ARGUMENT is 0x8002a1a1, sign-extended");
        CHECK(hle::tus::E_NP_NOT_INITIALIZED == E_NP_NOT_INIT,
              "the MANAGER's NOT_INITIALIZED is 0x8002aa01, not 0x8002a102");
        CHECK(low32(hle::tus::E_COMM_NOT_INITIALIZED) != low32(hle::tus::E_NP_NOT_INITIALIZED),
              "the two NOT_INITIALIZED codes are distinct values, not aliases");
        CHECK(hle::tus::COMM_ID_SIZE == 12 && hle::tus::PASSPHRASE_SIZE == 128,
              "SceNpCommunicationId is 12 bytes, the passphrase 128");
        CHECK(hle::tus::TITLE_CTX_ID_BASE == 0x7001 && hle::tus::TITLE_CTX_MAX == 32,
              "title contexts start at 0x7001 with 32 slots (np_contexts.h:133-135)");
    }

    /* --- 3. sceNpTusInit, sceNpTus.cpp:35-54 ------------------------- */
    {
        reset();
        np_down();
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusInit) == E_NP_NOT_INIT,
              "Init before sceNpInit is the MANAGER's NOT_INITIALIZED (0x8002aa01, :46-49)");
        CHECK(hle::tus::state().tus_init == false,
              "a refused Init leaves the module flagged down");

        np_up();
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusInit, 0) == 0,
              "Init with the manager up is CELL_OK");
        CHECK(hle::tus::state().tus_init == true, "Init sets is_NP_TUS_init (:51)");
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusInit, 0) == E_ALREADY,
              "a second Init is COMMUNITY ALREADY_INITIALIZED (:41-44)");
        /* The already-init check comes FIRST: with the manager down, a module
         * that is already up still answers ALREADY_INITIALIZED. */
        np_down();
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusInit, 0) == E_ALREADY,
              "ALREADY_INITIALIZED is checked BEFORE the manager (:41-44 precedes :46-49)");
        np_up();

        /* prio does not reach any decision in the reference. */
        reset();
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusInit, 0x7fffffff) == 0,
              "prio 0x7fffffff is accepted (the argument is unused)");
        reset();
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusInit, static_cast<uint64_t>(-1)) == 0,
              "prio -1 is accepted too");

        /* The exact 64-bit shape: an error is sign-extended from 32 bits. */
        reset();
        np_down();
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusInit) == 0xFFFFFFFF8002AA01ll,
              "the error lands in r3 sign-extended to 64 bits, not 0x000000008002aa01");
    }

    /* --- 4. sceNpTusTerm, sceNpTus.cpp:56-75 ------------------------- */
    {
        reset();
        np_up();
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusTerm) == E_NOT_INIT,
              "Term before Init is COMMUNITY NOT_INITIALIZED (:62-65) -- not CELL_OK");
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusTerm) == 0xFFFFFFFF8002A102ll,
              "that code is sign-extended in r3");

        reset();
        np_up();
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusInit) == 0, "Init for the Term checks");
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusTerm) == 0, "Term after Init is CELL_OK");
        CHECK(hle::tus::state().tus_init == false, "Term clears is_NP_TUS_init (:72)");
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusTerm) == E_NOT_INIT,
              "a second Term is COMMUNITY NOT_INITIALIZED");
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusInit) == 0,
              "Init succeeds again after Term (the flag is not sticky)");
    }

    /* --- 5. sceNpTusCreateTitleCtx, sceNpTus.cpp:77-101 --------------- */
    {
        reset();
        np_up();
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusCreateTitleCtx, comm, pass, npid)
                  == E_NOT_INIT,
              "CreateTitleCtx before Init is COMMUNITY NOT_INITIALIZED (:83-86)");
        CHECK(hle::tus::state().created == 0,
              "a refused CreateTitleCtx creates nothing");

        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusInit) == 0, "Init for the argument checks");
        /* The three null checks, in the reference's order (:88-91). */
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusCreateTitleCtx, 0, pass, npid)
                  == E_INSUFF,
              "a NULL communicationId is INSUFFICIENT_ARGUMENT (0x8002a1a1)");
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusCreateTitleCtx, comm, 0, npid)
                  == E_INSUFF,
              "a NULL passphrase is INSUFFICIENT_ARGUMENT");
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusCreateTitleCtx, comm, pass, 0)
                  == E_INSUFF,
              "a NULL selfNpId is INSUFFICIENT_ARGUMENT -- even though it is never read");
        CHECK(hle::tus::state().created == 0, "none of the three refusals created a context");

        /* The id is the ANSWER: positive, unextended, first slot 0x7001. */
        const int64_t id1 = call(ctx, hle::hle_sceNpTus_sceNpTusCreateTitleCtx, comm, pass, npid);
        CHECK(id1 == 0x7001ll, "the first title ctx id is 0x7001 as not_an_error(id) (:93-100)");
        CHECK(low32(id1) == 0x7001 && (id1 & 0xFFFFFFFF00000000ll) == 0,
              "the id is NOT sign-extended: r3 is 0x0000000000007001");
        CHECK(hle::tus::state().ctx[0].used, "slot 0 is taken");
        CHECK(std::memcmp(hle::tus::state().ctx[0].comm_id, vm::ptr(comm), 12) == 0,
              "the communicationId is copied into the context (np_contexts.cpp:55-63)");
        CHECK(std::memcmp(hle::tus::state().ctx[0].passphrase, vm::ptr(pass), 128) == 0,
              "the passphrase is copied into the context");
        CHECK(hle::tus::state().created == 1, "the census says one context");

        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusCreateTitleCtx, comm, pass, npid) == 0x7002ll,
              "the second id is 0x7002 -- idm takes the lowest free id");

        /* selfNpId is only NULL-tested, never dereferenced (:88-91 passes it
         * nowhere). A non-NULL unreadable address is therefore not an error. */
        const uint32_t bad = unmapped_address();
        CHECK(bad != 0 && !vm::range_mapped(bad, 1), "the test found an unmapped address");
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusCreateTitleCtx, comm, pass, bad) == 0x7003ll,
              "selfNpId is never read: an unmapped non-NULL value still succeeds");

        /* The caller's own memory is NOT written by any of the three: the id is
         * in r3, not in a structure. */
        bool untouched = true;
        for (int i = 0; i < 16; i++) untouched = untouched && vm::ptr(canary)[i] == 0xcc;
        CHECK(untouched, "CreateTitleCtx writes nothing into guest memory");
    }

    /* --- 6. the two flags, and Term does not destroy the contexts ---- */
    {
        /* TUS up, then sceNpTerm: np.cpp's sceNpTerm leaves the TUS flag alone,
         * so this state is reachable and Term must answer the MANAGER's code. */
        reset();
        np_up();
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusInit) == 0, "Init");
        np_down();
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusTerm) == E_NP_NOT_INIT,
              "with the module up but the manager down, Term is 0x8002aa01 (:67-70)");
        CHECK(hle::tus::state().tus_init == true,
              "that refusal does NOT clear the module flag (the reference returns first)");
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusCreateTitleCtx, comm, pass, npid) == 0x7001ll,
              "the module is still up, so CreateTitleCtx still works");

        /* Term clears the flag, not the idm contexts: after Term the next id is
         * the next FREE one, and the contexts created before it are still there. */
        reset();
        np_up();
        call(ctx, hle::hle_sceNpTus_sceNpTusInit);
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusCreateTitleCtx, comm, pass, npid) == 0x7001ll,
              "one context before Term");
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusTerm) == 0, "Term");
        CHECK(hle::tus::state().ctx[0].used,
              "Term does NOT free the title contexts -- RPCS3's Term clears only the flag");
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusInit) == 0, "Init again");
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusCreateTitleCtx, comm, pass, npid) == 0x7002ll,
              "the next id is 0x7002: 0x7001 is still allocated");
    }

    /* --- 7. the 33rd context is TOO_MANY_OBJECTS -------------------- */
    {
        reset();
        np_up();
        call(ctx, hle::hle_sceNpTus_sceNpTusInit);
        int ids_ok = 0;
        int32_t last = 0, first = 0;
        for (int i = 0; i < 32; i++) {
            const int64_t r = call(ctx, hle::hle_sceNpTus_sceNpTusCreateTitleCtx, comm, pass, npid);
            if (r > 0) { ids_ok++; last = low32(r); if (i == 0) first = low32(r); }
        }
        CHECK(ids_ok == 32, "32 contexts are created, id_count is 32 (np_contexts.h:135)");
        CHECK(first == 0x7001 && last == 0x7020,
              "the ids run 0x7001..0x7020 with no gap");
        CHECK(call(ctx, hle::hle_sceNpTus_sceNpTusCreateTitleCtx, comm, pass, npid) == E_TOO_MANY,
              "the 33rd is COMMUNITY TOO_MANY_OBJECTS (np_contexts.cpp:66-73)");
        CHECK(hle::tus::state().created == 32, "the census is still 32 after the refusal");
    }

    /* --- 8. a non-NULL but unreadable communicationId ---------------- */
    {
        /* RPCS3 memcpy's without a range check and faults here. This runtime
         * skips the copy, still creates the context (the reference has no error
         * code for "unreadable argument") and leaves the stored id zeroed. */
        reset();
        np_up();
        call(ctx, hle::hle_sceNpTus_sceNpTusInit);
        const uint32_t bad = unmapped_address();
        const int64_t r = call(ctx, hle::hle_sceNpTus_sceNpTusCreateTitleCtx, bad, pass, npid);
        CHECK(r == 0x7001ll, "an unreadable communicationId still creates the context");
        bool zeroed = true;
        for (int i = 0; i < 12; i++) zeroed = zeroed && hle::tus::state().ctx[0].comm_id[i] == 0;
        CHECK(zeroed, "nothing is copied from an unreadable pointer (no host read past a mapping)");
    }

    /* --- 9. the communicationId validator --------------------------- */
    {
        uint8_t good[12] = {'N','P','W','R','1','2','3','4','5', 0, 5, 0};
        CHECK(hle::tus::validate_communication_id(good), "\"NPWR12345\" num 5 is valid");
        uint8_t lower[12] = {'n','p','w','r','1','2','3','4','5', 0, 5, 0};
        CHECK(!hle::tus::validate_communication_id(lower),
              "lowercase is invalid (np_contexts.cpp:31 accepts only 0-9 and A-Z)");
        uint8_t many[12] = {'N','P','W','R','1','2','3','4','5', 0, 100, 0};
        CHECK(!hle::tus::validate_communication_id(many), "num 100 is invalid (the limit is 99)");
    }

    std::printf("tus: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
