/* ps3base -- cellCelpEnc, the eight imports ssx reaches, through the handlers.
 *
 * Fiche /tmp/opencode/fiches/celp2-justification.md. The refusal is the whole
 * contract here, so one CHECK per clause:
 *
 *   - each of the eight answers CELL_ENOSYS (0x80010003) exactly, sign-extended
 *     into r3, and not CELL_OK and not a code of the module's own error space
 *     (CELL_CELPENC_ERROR_* = 0x80614001.., cellCelpEnc.h:12-17 -- inventing one
 *     is the cellSpurs mistake);
 *   - the caller's buffer keeps every byte, for every argument that points at
 *     it: a refusal must not write a structure it cannot fill;
 *   - the answer does not depend on the arguments: all-null and plausible
 *     pointers give the same code;
 *   - the answer does not depend on the log budget: the fourth call still
 *     refuses after the first three named themselves;
 *   - the journal carries that refusal: one WARN line per export, on its first
 *     call, naming the module, the export itself and CELL_ENOSYS, and never
 *     more than the documented three lines however often the export is called.
 *     Reading the journal is the difference between "the refusal names itself"
 *     and a comment that says so: a log budget of zero passed the previous
 *     50/50 version of this test untouched (the open item recorded in
 *     /tmp/opencode/fiches/etat-chantier.md, "Reste ouvert : celp_handlers",
 *     measured with the method of docs/conformite/audit/mutations-tests.md);
 *   - the export is registered under the module name the imports carry,
 *     "cellCelpEnc", and under no other.
 *
 * Plus the two exports ssx does not import (OpenEx, OpenExt): same refusal,
 * because the unresolved branch's r3 = 0 is a fake success whether or not
 * today's title reaches it.
 *
 * No game data, no guest code: a real guest buffer, filled with a known byte.
 * Log capture goes through logging::mirror_to (log.cpp:40), as the runtime's
 * own session and tests/bgdl_handlers.cpp:132 do.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

/* In the tree this line is ../runtime/src/hle/cellCelpEnc.cpp, as in
 * tests/refusal_handlers.cpp; here both files sit in /tmp/opencode/work/celp2. */
#include "cellCelpEnc.cpp"

namespace {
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
constexpr uint32_t TEST_ENOSYS = 0x80010003u;   /* TEST_ENOSYS is an errno macro */
constexpr uint32_t NOT_ENOSYS = 0xFFFFFFFFu;    /* what a missing registration returns */
constexpr uint8_t SEED = 0xEE;

/* Calls dispatched per export, so the budget check on the journal compares the
 * log to what this run actually did rather than to a hard-coded call count. */
std::map<std::string, int>& call_counts() {
    static std::map<std::string, int> m;
    return m;
}

/* A call through the registry, i.e. through the name the import resolves by.
 * Returns the low 32 bits of r3; the full register is checked separately.
 * Every dispatched call is counted: the handler's log budget is per export, so
 * the number of lines an export may leave is min(calls, 3), not a guess. */
uint32_t call(const char* name, ppu::Context& ctx, uint64_t a0, uint64_t a1, uint64_t a2,
              uint64_t a3) {
    auto it = test_registry().find(std::string("cellCelpEnc::") + name);
    if (it == test_registry().end()) return NOT_ENOSYS;
    call_counts()[name]++;
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    ctx.gpr[6] = a3;
    ctx.gpr[7] = 0;   /* GetAu's third argument lives in r5, the fourth in r6 */
    it->second(ctx, nullptr);
    return static_cast<uint32_t>(ctx.gpr[3]);
}

bool untouched(uint32_t ea, uint32_t n) {
    for (uint32_t i = 0; i < n; i++)
        if (vm::ptr(ea)[i] != SEED) return false;
    return true;
}

struct Case {
    const char* name;
    /* The argument slots a real caller fills. 0 means "not a pointer"; every
     * non-zero slot is replaced by the guest buffer, so a handler that writes
     * through any of them is caught. */
    uint64_t args[4];
};

/* The eight NIDs the ssx EBOOT imports (console-map.json, games.ssx.rows):
 * 6B148570, 77B3B29A, 15EC0CCA, 55DC23DE, F2B85DFF, 81FE030C, 9B244272,
 * 3773692F. The order here is the reference's declaration order. */
const Case kSssx[] = {
    {"cellCelpEncQueryAttr", {1, 0, 0, 0}},              /* (attr) */
    {"cellCelpEncOpen", {1, 1, 0, 0}},                   /* (res, handle) */
    {"cellCelpEncClose", {1, 0, 0, 0}},                  /* (handle) */
    {"cellCelpEncStart", {1, 1, 0, 0}},                  /* (handle, param) */
    {"cellCelpEncEnd", {1, 0, 0, 0}},                    /* (handle) */
    {"cellCelpEncEncodeFrame", {1, 1, 0, 0}},            /* (handle, frameInfo) */
    {"cellCelpEncWaitForOutput", {1, 0, 0, 0}},          /* (handle) */
    {"cellCelpEncGetAu", {1, 1, 1, 0}},                  /* (handle, outBuffer, auItem) */
};

/* Exported, never imported by ssx: the same answer. */
const Case kRest[] = {
    {"cellCelpEncOpenEx", {1, 1, 0, 0}},                 /* (res, handle) */
    {"cellCelpEncOpenExt", {0, 0, 0, 0}},                /* () */
};

/* ---- the journal ---------------------------------------------------------
 * The handler's line is LOG_WARN("cellCelpEnc", "<export>: <why> -> CELL_ENOSYS")
 * (cellCelpEnc.cpp:85): one record, one line (log.cpp:76). Matching the record
 * key with its trailing ": " is what keeps "cellCelpEncOpen" from being
 * satisfied by the "cellCelpEncOpenEx" and "cellCelpEncOpenExt" lines. */
std::string record_key(const char* name) {
    return std::string("cellCelpEnc: ") + name + ": ";
}

std::vector<std::string> log_lines(const std::string& log) {
    std::vector<std::string> out;
    for (size_t pos = 0; pos < log.size();) {
        size_t end = log.find('\n', pos);
        if (end == std::string::npos) end = log.size();
        out.push_back(log.substr(pos, end - pos));
        pos = end + 1;
    }
    return out;
}

/* One export, one line, on its FIRST refusal: named, at WARN, carrying the
 * code. The value 0x80010003 is pinned by the r3 checks in main; here the line
 * has to carry the label, because a line that says only "refused" sends the
 * reader to the source instead of to the diagnosis. */
void journal_check(const std::vector<std::string>& lines, const char* name) {
    const std::string key = record_key(name);
    std::string record;
    int found = 0;
    for (const std::string& line : lines) {
        if (line.find(key) == std::string::npos) continue;
        if (!found) record = line;
        found++;
    }
    checks++;
    if (!found) {
        fails++;
        std::fprintf(stderr, "[FAIL] %s refuses without naming itself in the journal\n", name);
        return;
    }
    checks++;
    if (!(record.size() > 1 && record[0] == 'W' && record[1] == ' ')) {
        fails++;
        std::fprintf(stderr, "[FAIL] %s is not a WARN record: %s\n", name, record.c_str());
    }
    checks++;
    if (record.find("CELL_ENOSYS") == std::string::npos) {
        fails++;
        std::fprintf(stderr, "[FAIL] %s's record does not name CELL_ENOSYS: %s\n", name,
                     record.c_str());
    }
}

/* The budget the handler documents -- three lines per export, "the third line
 * still names the export" (cellCelpEnc.cpp:64-67) -- pinned as a number, not
 * compared to itself. An export called n times leaves min(n, 3) lines: a budget
 * of 0 fails on the missing lines, a budget of 100 fails on the surplus. */
void budget_check(const std::vector<std::string>& lines, const char* name) {
    const std::string key = record_key(name);
    int logged = 0;
    for (const std::string& line : lines) {
        if (line.find(key) != std::string::npos) logged++;
    }
    const int calls = call_counts()[name];
    const int expected = calls < 3 ? calls : 3;
    checks++;
    if (logged != expected) {
        fails++;
        std::fprintf(stderr, "[FAIL] %s left %d journal lines for %d calls, the budget is %d\n",
                     name, logged, calls, expected);
    }
}
}  // namespace

int main(int argc, char** argv) {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    const char* log_path = argc > 1 ? argv[1] : "celp_test.log";
    logging::mirror_to(log_path);
    ppu::Context ctx{};
    const uint32_t buf = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    CHECK(buf != 0, "guest memory allocated");

    /* ---- the journal: every export names itself on its first refusal -------
     * This runs before the loops below because the budget is per export and
     * per process: the first call is the only one guaranteed a record. */
    int journal_calls = 0;
    const auto first_refusal = [&](const Case& c) {
        uint64_t a[4];
        for (int k = 0; k < 4; k++) a[k] = c.args[k] ? buf : 0;
        call(c.name, ctx, a[0], a[1], a[2], a[3]);
        journal_calls++;
    };
    for (const Case& c : kSssx) first_refusal(c);
    for (const Case& c : kRest) first_refusal(c);
    {
        std::ifstream in(log_path);
        const std::string log((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());
        const std::vector<std::string> lines = log_lines(log);
        CHECK(!log.empty(), "the refusal journal was captured");
        int warn_records = 0;
        for (const std::string& line : lines) {
            if (line.size() > 1 && line[0] == 'W' && line[1] == ' ' &&
                line.find("cellCelpEnc: ") != std::string::npos)
                warn_records++;
        }
        checks++;
        if (warn_records != journal_calls) {
            fails++;
            std::fprintf(stderr,
                         "[FAIL] %d WARN records for %d first refusals: a refusal is named or "
                         "it is silence\n",
                         warn_records, journal_calls);
        }
        for (const Case& c : kSssx) journal_check(lines, c.name);
        for (const Case& c : kRest) journal_check(lines, c.name);
    }

    /* ---- the eight ssx imports ------------------------------------------- */
    for (const Case& c : kSssx) {
        std::memset(vm::ptr(buf), SEED, 0x100);
        uint64_t a[4];
        for (int i = 0; i < 4; i++) a[i] = c.args[i] ? buf : 0;

        const uint32_t r = call(c.name, ctx, a[0], a[1], a[2], a[3]);
        checks++;
        if (r != TEST_ENOSYS) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s answered 0x%08x, not CELL_ENOSYS\n", c.name, r);
        }
        checks++;
        if (!untouched(buf, 0x100)) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s wrote into the caller's buffer\n", c.name);
        }

        /* Null arguments, i.e. a caller that got everything else wrong: the
         * refusal is not a validation result and must not become CELL_EINVAL. */
        checks++;
        if (call(c.name, ctx, 0, 0, 0, 0) != TEST_ENOSYS) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s with all-null arguments is not CELL_ENOSYS\n", c.name);
        }

        /* The log budget silences the line after the third call, never the
         * answer: three more calls, then the fourth is still ENOSYS. */
        for (int i = 0; i < 4; i++) call(c.name, ctx, a[0], a[1], a[2], a[3]);
        checks++;
        if (static_cast<uint32_t>(ctx.gpr[3]) != TEST_ENOSYS) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s changed its answer after the log budget\n", c.name);
        }
    }

    /* ---- sign extension: an error is a 32-bit code widened into r3 -------- */
    call("cellCelpEncOpen", ctx, buf, buf, 0, 0);
    CHECK(ctx.gpr[3] == 0xFFFFFFFF80010003ull,
          "CELL_ENOSYS is sign-extended in r3 (0xffffffff80010003)");

    /* ---- the two exports ssx never imports -------------------------------- */
    for (const Case& c : kRest) {
        std::memset(vm::ptr(buf), SEED, 0x100);
        uint64_t a[4];
        for (int i = 0; i < 4; i++) a[i] = c.args[i] ? buf : 0;
        const uint32_t r = call(c.name, ctx, a[0], a[1], a[2], a[3]);
        checks++;
        if (r != TEST_ENOSYS) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s answered 0x%08x, not CELL_ENOSYS\n", c.name, r);
        }
        checks++;
        if (!untouched(buf, 0x100)) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s wrote into the caller's buffer\n", c.name);
        }
    }

    /* ---- registration: the module the imports name, and all ten ---------- */
    static const char* const kNames[] = {
        "cellCelpEncQueryAttr", "cellCelpEncOpen",  "cellCelpEncOpenEx", "cellCelpEncOpenExt",
        "cellCelpEncClose",     "cellCelpEncStart", "cellCelpEncEnd",    "cellCelpEncEncodeFrame",
        "cellCelpEncWaitForOutput", "cellCelpEncGetAu",
    };
    int registered = 0;
    for (const char* n : kNames) {
        checks++;
        if (test_registry().count(std::string("cellCelpEnc::") + n) != 1) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s is not registered under module cellCelpEnc\n", n);
        } else {
            registered++;
        }
    }
    CHECK(registered == 10, "ten exports registered, the whole module surface");

    /* Nothing answers under the wrong module: the import table says
     * "cellCelpEnc" and hle::find matches the module byte for byte. */
    checks++;
    if (test_registry().count("cellCelp::cellCelpEncOpen") ||
        test_registry().count("libcelpenc::cellCelpEncOpen") ||
        test_registry().count("cellCelpEnc8::cellCelpEncOpen")) {
        fails++;
        std::fprintf(stderr, "[FAIL] an export is registered under a module the imports never name\n");
    }

    /* ---- the budget: silence after the third line, and never before -------
     * Read the journal again, now that every export has been called more than
     * three times: each must have left exactly three records. Pinned to the
     * literal 3 the handler documents, so neither 0 (silence, the hole this
     * section closes) nor a larger number reads as correct. */
    {
        std::ifstream in(log_path);
        const std::string log((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());
        const std::vector<std::string> lines = log_lines(log);
        for (const Case& c : kSssx) budget_check(lines, c.name);
        for (const Case& c : kRest) budget_check(lines, c.name);
    }

    std::printf("celp_test: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
