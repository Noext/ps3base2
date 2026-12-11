/* ps3base -- sceNpClans's two HANDLERS, called the way the import dispatcher
 * calls them.
 *
 * rc2 imports sceNpClansInit (NID 9B820047) and sceNpClansTerm (42332CB7) and
 * nothing else from this module (docs/conformite/data/console-map.json). This
 * file checks:
 *
 *   1. exactly those two names are registered, under the "module::name" key the
 *      dispatcher builds, and no other clan entry point is -- the 37 unimported
 *      ones must stay unregistered so they log as unimplemented instead of
 *      answering a fabricated CELL_OK;
 *   2. the two answers RPCS3 gives offline are the two we give, with the codes
 *      from sceNpClans.h:6-26 sign-extended into r3 as the guest reads them;
 *   3. the ORDER of Init's checks: already-initialised (:89), then the NULL
 *      pair (:94), then flags (:99);
 *   4. Term before init (:118) and after init (:123-124), including that a
 *      Term'd module can be initialised again;
 *   5. the caller's structures are NOT dereferenced -- RPCS3 only null-checks
 *      commId and passphrase and ignores pool/poolSize outright, so the proof
 *      is that unmapped, non-NULL pointers still succeed. If this file ever
 *      starts reading them the run aborts here, not in a title;
 *   6. Init does not require sceNpInit: nothing in this module touches NP
 *      state, and the test never brings NP up.
 *
 * The module source is compiled INTO this test (same shape as
 * tests/commerce2_hle.cpp): HLE_FUNC's registrations are `static`, so including
 * the translation unit is what makes the registry non-empty and lets us call the
 * real handlers. The dispatcher itself lives in runtime/src/ppu_runtime.cpp;
 * this test supplies hle::Reg with a local map so it does not pull in the PPU
 * runtime.
 */
#include "runtime/hle.h"

#include <cstdint>
#include <cstdio>
#include <map>
#include <string>

/* --- the one runtime service the module needs, replaced ------------------- */

namespace hle {

std::map<std::string, Fn>& test_registry() {
    /* Function-local: the static hle::Reg objects inside the included module
     * run before any later namespace-scope object would be constructed. */
    static std::map<std::string, Fn> m;
    return m;
}

Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}

Fn find(const char* module, const char* name) {
    auto it = test_registry().find(std::string(module) + "::" + name);
    return it == test_registry().end() ? nullptr : it->second;
}

}  // namespace hle

#include "sceNpClans.cpp"

/* --- harness ------------------------------------------------------------ */

static int fails = 0;
static int checks = 0;

#define CHECK(cond, msg) do {                                           \
    checks++;                                                           \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); }  \
} while (0)

static hle::Fn fn(const char* name) { return hle::find("sceNpClans", name); }

/* A fresh guest context with r3..r7 set from `args` and the rest zeroed, so a
 * leftover register cannot make an argument look present. */
static ppu::Context make_ctx(std::initializer_list<uint64_t> args) {
    ppu::Context c{};
    int i = 0;
    for (uint64_t v : args) {
        if (i >= 5) break;
        c.gpr[3 + i] = v;
        i++;
    }
    return c;
}

/* r3 as the guest reads it: a 32-bit signed result sign-extended into the
 * 64-bit register. cellSysutil-style error codes are s32 in r3, and RPCS3's
 * error_code does exactly this on return. */
static int64_t r3(const ppu::Context& c) { return static_cast<int64_t>(c.gpr[3]); }

static uint64_t r3_u32(const ppu::Context& c) { return c.gpr[3] & 0xffffffffull; }

/* The codes themselves: sceNpClans.h:6-26. */
static constexpr int32_t E_ALREADY_INITIALIZED = static_cast<int32_t>(0x80022701);
static constexpr int32_t E_NOT_INITIALIZED = static_cast<int32_t>(0x80022702);
static constexpr int32_t E_NOT_SUPPORTED = static_cast<int32_t>(0x80022703);
static constexpr int32_t E_INVALID_ARGUMENT = static_cast<int32_t>(0x80022705);

/* Two addresses in the guest's low 64 KiB, which this binary never maps. Used
 * as "a pointer the console would accept as non-NULL" that we must not read. */
static constexpr uint32_t UNMAPPED_COMM_ID = 0x00001000;
static constexpr uint32_t UNMAPPED_PASSPHRASE = 0x00002000;
static constexpr uint32_t UNMAPPED_POOL = 0x00003000;
static constexpr uint32_t UNMAPPED_POOL_SIZE = 0x00004000;

static void reset() { hle::clans::state() = hle::clans::State{}; }

/* Every call goes through the registry lookup, exactly like
 * ppu_runtime.cpp:195. A handler that is not registered is a null pointer
 * here rather than a silent fall-through to r3 = 0. */
static int64_t call_init(uint32_t comm_id, uint32_t passphrase, uint32_t pool,
                         uint32_t pool_size, uint32_t flags) {
    ppu::Context c = make_ctx({comm_id, passphrase, pool, pool_size, flags});
    hle::Fn f = fn("sceNpClansInit");
    CHECK(f != nullptr, "sceNpClansInit is registered");
    if (!f) return INT64_MIN;
    f(c, nullptr);
    return r3(c);
}

static int64_t call_term() {
    ppu::Context c = make_ctx({});
    hle::Fn f = fn("sceNpClansTerm");
    CHECK(f != nullptr, "sceNpClansTerm is registered");
    if (!f) return INT64_MIN;
    f(c, nullptr);
    return r3(c);
}

int main() {
    /* --- 1. the registration set ---------------------------------------
     * The key is "module::name" (runtime/src/ppu_runtime.cpp:74-83), built from
     * the IMPORT's module and name. Getting the module string wrong ("sceNp"
     * for instance) leaves the handler unreachable and the import falls
     * through to r3 = 0: a fake success, with the handler sitting right there
     * in the binary. */
    {
        const auto& reg = hle::test_registry();
        CHECK(reg.size() == 2, "sceNpClans registers exactly 2 entry points");
        CHECK(reg.count("sceNpClans::sceNpClansInit") == 1,
              "registry key is sceNpClans::sceNpClansInit");
        CHECK(reg.count("sceNpClans::sceNpClansTerm") == 1,
              "registry key is sceNpClans::sceNpClansTerm");
        /* The 37 that need a server must NOT be here: unregistered is what makes
         * them log as unimplemented (AGENTS.md, "Never a fake success"). */
        CHECK(reg.count("sceNpClans::sceNpClansCreateRequest") == 0,
              "CreateRequest stays unregistered -- it needs a server");
        CHECK(reg.count("sceNpClans::sceNpClansGetClanList") == 0,
              "GetClanList stays unregistered -- it needs a server");
        CHECK(reg.count("sceNpClans::sceNpClansJoinClan") == 0,
              "JoinClan stays unregistered -- it needs a server");
        CHECK(reg.count("sceNp::sceNpClansInit") == 0,
              "not registered under the sceNp module by mistake");
    }

    reset();

    /* --- 2. Init, offline, without sceNpInit ---------------------------
     * sceNpClans.cpp:104-107 allocates a client and sets a flag; the client's
     * constructor only loads config (clans_client.cpp:182-185). There is no
     * data to fetch, so success is the console's answer and it is ours. */
    {
        CHECK(call_init(UNMAPPED_COMM_ID, UNMAPPED_PASSPHRASE, UNMAPPED_POOL,
                        UNMAPPED_POOL_SIZE, 0) == 0,
              "Init with valid arguments and no network -> CELL_OK "
              "(sceNpClans.cpp:109)");
        CHECK(hle::clans::state().init, "Init leaves the module initialised");
        CHECK(r3_u32(make_ctx({})) == 0, "sanity: a fresh context reads r3 = 0");

        /* The arguments we accepted are the ones the log reports; a title that
         * inits twice with different ids is diagnosable from that line. */
        CHECK(hle::clans::state().comm_id == UNMAPPED_COMM_ID,
              "the accepted commId is recorded for the log");
        CHECK(hle::clans::state().flags == 0, "the accepted flags are recorded");
    }

    /* --- 3. double init ------------------------------------------------
     * sceNpClans.cpp:89-92, checked FIRST: a second Init with NULL arguments
     * answers ALREADY_INITIALIZED, not INVALID_ARGUMENT. A title that retries
     * Init after a first success gets the same answer it would get from the
     * console, and the module stays up. */
    {
        CHECK(call_init(UNMAPPED_COMM_ID, UNMAPPED_PASSPHRASE, 0, 0, 0) ==
                  static_cast<int64_t>(E_ALREADY_INITIALIZED),
              "double Init -> 0x80022701 ALREADY_INITIALIZED");
        CHECK(r3_u32(make_ctx({})) == 0, "sanity: r3 still zero in a new context");
        CHECK(call_init(0, 0, 0, 0, 0) == static_cast<int64_t>(E_ALREADY_INITIALIZED),
              "double Init with NULL commId is ALREADY_INITIALIZED: the flag test "
              "comes before the NULL test (sceNpClans.cpp:89 vs :94)");
        CHECK(hle::clans::state().init, "a rejected second Init does not take it down");
    }

    /* --- 4. the codes reach r3 sign-extended ----------------------------
     * The enum is u32 (sceNpClans.h:6) but the return type is error_code, so
     * the guest sees 0xffffffff80022702 in the 64-bit register. A handler that
     * zero-extends makes `r3 < 0` false and the title takes the success path
     * with a failure code. Asserted on the full 64-bit value. */
    {
        reset();
        ppu::Context c = make_ctx({});
        hle::Fn f = fn("sceNpClansTerm");
        if (f) f(c, nullptr);
        CHECK(c.gpr[3] == 0xffffffff80022702ull,
              "Term before init puts the full 0xffffffff80022702 in r3");
        CHECK(r3(c) < 0, "and it reads as negative, so `r3 < 0` is true");
    }

    /* --- 5. Term before init ------------------------------------------- */
    {
        reset();
        CHECK(call_term() == static_cast<int64_t>(E_NOT_INITIALIZED),
              "Term before init -> 0x80022702 NOT_INITIALIZED (sceNpClans.cpp:118-121)");
        CHECK(!hle::clans::state().init, "Term before init leaves the module down");
        CHECK(call_term() == static_cast<int64_t>(E_NOT_INITIALIZED),
              "a second Term before init is NOT_INITIALIZED too -- idempotent refusal");
    }

    /* --- 6. Term after init --------------------------------------------- */
    {
        reset();
        CHECK(call_init(UNMAPPED_COMM_ID, UNMAPPED_PASSPHRASE, 0, 0, 0) == 0,
              "Init then Term: init succeeds");
        CHECK(call_term() == 0, "Term after init -> CELL_OK (sceNpClans.cpp:126)");
        CHECK(!hle::clans::state().init, "Term clears the flag (sceNpClans.cpp:124)");
        CHECK(call_term() == static_cast<int64_t>(E_NOT_INITIALIZED),
              "Term twice -> NOT_INITIALIZED the second time");

        /* A term'd module can be brought up again: the flag is the whole state,
         * and the reference does not keep a deleted manager. A title that tears
         * clans down on leaving its online menu and re-enters must not be
         * locked out. */
        CHECK(call_init(UNMAPPED_COMM_ID, UNMAPPED_PASSPHRASE, 0, 0, 0) == 0,
              "Init after Term succeeds -- the flag is the whole state");
        CHECK(hle::clans::state().init, "and the module is up again");
    }

    /* --- 7. Init's argument checks, in the reference's order ----------- */
    {
        reset();
        /* sceNpClans.cpp:94-97 -- the NULL pair, either one. */
        CHECK(call_init(0, UNMAPPED_PASSPHRASE, 0, 0, 0) ==
                  static_cast<int64_t>(E_INVALID_ARGUMENT),
              "commId NULL -> 0x80022705 INVALID_ARGUMENT");
        CHECK(call_init(UNMAPPED_COMM_ID, 0, 0, 0, 0) ==
                  static_cast<int64_t>(E_INVALID_ARGUMENT),
              "passphrase NULL -> INVALID_ARGUMENT: both are checked, not just one");
        CHECK(call_init(0, 0, 0, 0, 0) == static_cast<int64_t>(E_INVALID_ARGUMENT),
              "both NULL -> INVALID_ARGUMENT");
        CHECK(!hle::clans::state().init,
              "a refused Init does NOT leave the module initialised -- otherwise the "
              "title's next Init gets ALREADY_INITIALIZED for a module that never came up");

        /* sceNpClans.cpp:99-102 -- flags. 1 is the only bit the SDK defines for
         * other NP APIs; clans supports none of it, so any non-zero value is
         * NOT_SUPPORTED rather than silently ignored. */
        CHECK(call_init(UNMAPPED_COMM_ID, UNMAPPED_PASSPHRASE, 0, 0, 1) ==
                  static_cast<int64_t>(E_NOT_SUPPORTED),
              "flags = 1 -> 0x80022703 NOT_SUPPORTED");
        CHECK(call_init(UNMAPPED_COMM_ID, UNMAPPED_PASSPHRASE, 0, 0, 0xffffffff) ==
                  static_cast<int64_t>(E_NOT_SUPPORTED),
              "flags = 0xffffffff -> NOT_SUPPORTED");
        CHECK(!hle::clans::state().init, "a refused flags Init leaves the module down");

        /* The order that matters: NULL is checked BEFORE flags, so a call that
         * is wrong in both ways reports the argument, not the flag. */
        CHECK(call_init(0, 0, 0, 0, 1) == static_cast<int64_t>(E_INVALID_ARGUMENT),
              "NULL commId AND flags != 0 -> INVALID_ARGUMENT: :94 comes before :99");

        /* pool and poolSize are NOT checked (sceNpClans.cpp:83-107 never reads
         * them): a title passing a null pool, or a poolSize of 0, still
         * succeeds. RPCS3 ignores them because the real client allocates from
         * its own heap; refusing here would fail a call the console accepts. */
        CHECK(call_init(UNMAPPED_COMM_ID, UNMAPPED_PASSPHRASE, 0, 0, 0) == 0,
              "pool NULL and poolSize NULL -> CELL_OK: neither is an argument the "
              "reference inspects");
        CHECK(call_term() == 0, "cleanup");
    }

    /* --- 8. nothing is dereferenced ------------------------------------
     * The pointers above are in the guest's unmapped low 64 KiB, so every
     * successful Init in this file already proves commId and passphrase are not
     * read -- RPCS3 only compares them to NULL (:94). This block is the
     * explicit statement of it, with pool/poolSize pointed at the same
     * unmapped page: if the handler ever starts writing the allocated size back
     * through poolSize, the run dies here instead of corrupting a title. */
    {
        reset();
        CHECK(call_init(0x00007000, 0x00007000, 0x00007000, 0x00007000, 0) == 0,
              "unmapped non-NULL commId/passphrase/pool/poolSize -> CELL_OK: the "
              "reference null-checks the first two and ignores the last two");
        CHECK(call_term() == 0, "cleanup");
    }

    /* --- 9. Term takes no arguments ------------------------------------
     * sceNpClansTerm() is void-argument in the reference (:112). Whatever is in
     * r3..r7 is a title's leftover register, and it must not change the answer:
     * a handler that read r3 here would treat a stale pointer as a request
     * handle. */
    {
        reset();
        CHECK(call_init(UNMAPPED_COMM_ID, UNMAPPED_PASSPHRASE, 0, 0, 0) == 0, "Init");
        ppu::Context c = make_ctx({0xdeadbeef, 0xdeadbeef, 0xdeadbeef, 0xdeadbeef,
                                   0xdeadbeef});
        hle::Fn f = fn("sceNpClansTerm");
        CHECK(f != nullptr, "sceNpClansTerm is registered");
        if (f) f(c, nullptr);
        CHECK(r3(c) == 0, "Term ignores r3..r7 -> CELL_OK");
        CHECK(!hle::clans::state().init, "and it still took the module down");
    }

    std::printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
