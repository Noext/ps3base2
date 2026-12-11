/* ps3base -- the reason column of the import dispatcher's last branch.
 *
 * runtime/src/hle_unresolved.cpp answers CELL_ENOSYS for an import that has no
 * lifted export and no handler. That code says "not implemented" but not
 * "which module to lift"; the static table added there names the module and one
 * short reason (libhttp not loaded, libnet exports not syscalls, codec core in
 * an undecrypted PRX, ...). This test pins the three properties the table has
 * to have to be worth reading:
 *
 *   known module  the reason is present, non-empty and short, and it is the one
 *                 printed on the log line -- not a lookup that the logger then
 *                 forgets to use.
 *   unknown       no reason is invented: unresolved_reason() returns nullptr and
 *                 the log line ends at the ordinal. A guess here would become a
 *                 claim in the census and a wrong ticket in the next session.
 *   the code      still CELL_ENOSYS, still not 0 and still not the predecessor's
 *                 0x8001003F: a diagnostic string never changes the answer.
 *
 * It also pins the exit summary, which is where the census is read from: one
 * line per module with its tally and its reason, the total unchanged, and a
 * module outside the table labelled as having no recorded reason.
 *
 * Fiche /tmp/opencode/fiches/reasons-rapport.md.
 */
#include "runtime/hle.h"
#include "runtime/kernel.h"
#include "runtime/log.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

int g_checks = 0;
int g_fail = 0;

void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_fail;
        std::printf("[FAIL] %s\n", what);
    }
}

std::string read_all(const char* path) {
    std::ifstream in(path);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::vector<std::string> lines_containing(const std::string& log, const std::string& needle) {
    std::vector<std::string> out;
    for (size_t p = 0; p < log.size();) {
        size_t e = log.find('\n', p);
        if (e == std::string::npos) e = log.size();
        std::string line = log.substr(p, e - p);
        if (line.find(needle) != std::string::npos) out.push_back(line);
        p = e + 1;
    }
    return out;
}

/* The eight modules the table is required to name, in the order the census
 * groups them: network, media, markup. Kept as strings so the test fails if an
 * entry is renamed or dropped. */
const char* const kRequired[] = {
    "cellHttp", "cellSsl", "cellHttpUtil", "cellSail",
    "sys_net", "cellAdec", "cellCelpEnc", "cxml",
};

}  // namespace

int main(int argc, char** argv) {
    const char* log_path = argc > 1 ? argv[1] : "reasons_test.log";
    logging::mirror_to(log_path);

    /* 1. the table, read directly: every required module has a reason, it is
     * short enough to sit inside a log line, and no two entries are the same
     * string (two identical reasons mean one of them is a copy-paste, and a
     * copied reason is a wrong census line). */
    std::vector<std::string> reasons;
    for (const char* module : kRequired) {
        const char* why = hle::unresolved_reason(module);
        check(why != nullptr, "a required module has a reason");
        if (!why) {
            std::printf("  missing reason for %s\n", module);
            continue;
        }
        check(*why != '\0', "the reason is not empty");
        check(std::strlen(why) <= 100, "the reason fits one log line");
        check(std::strchr(why, '\n') == nullptr, "the reason is a single line");
        reasons.push_back(why);
        std::printf("  %-12s %s\n", module, why);
    }
    /* 1b. LITERAL anchors. Everything above compares the table to itself: with
     * the cellSail reason put back to the old, false "libsail.prx not loaded",
     * this test still passed 94/94 (audit/mutations-tests.md). These three lines
     * are the regression for that exact text: the reason must say the PRX is
     * ABSENT from this port, not that it failed to load, because it does load in
     * the three ports that carry it. */
    {
        const char* sail = hle::unresolved_reason("cellSail");
        check(sail && std::strstr(sail, "absent") != nullptr,
              "the cellSail reason says the PRX is absent, the measured truth");
        check(sail && std::strstr(sail, "not loaded") == nullptr,
              "and not the stale 'not loaded', which was false for three ports");
        /* cellHttp's truthful wording is "not in this port's files.firmware":
         * the PRX exists and loads in every port that lists it. */
        const char* http = hle::unresolved_reason("cellHttp");
        check(http && std::strstr(http, "not in this port") != nullptr,
              "the cellHttp reason says the PRX is not in this port, not that it failed to load");
        check(http && std::strstr(http, "not loaded") == nullptr,
              "and it does not claim a load failure either");
    }

    check(reasons.size() == sizeof(kRequired) / sizeof(kRequired[0]),
          "all required modules are in the table");
    for (size_t i = 0; i < reasons.size(); ++i) {
        for (size_t j = i + 1; j < reasons.size(); ++j) {
            check(reasons[i] != reasons[j], "two modules do not share one reason string");
        }
    }

    /* 2. unknown is unknown: a module the table does not name gets no invented
     * reason, and neither does a null pointer. */
    check(hle::unresolved_reason("cellPad") == nullptr,
          "a module outside the table has no reason");
    check(hle::unresolved_reason("") == nullptr, "an empty module name has no reason");
    check(hle::unresolved_reason(nullptr) == nullptr, "a null module has no reason");

    /* 3. the answer does not move because a reason exists. */
    const int32_t enosys = static_cast<int32_t>(lv2::CELL_ENOSYS);
    check(enosys == static_cast<int32_t>(0x80010003), "kernel.h CELL_ENOSYS is 0x80010003");
    check(enosys != static_cast<int32_t>(0x8001003F),
          "0x8001003F is not the answer, with or without a reason");

    std::atomic<bool> slot_http_a{false};
    std::atomic<bool> slot_http_b{false};
    std::atomic<bool> slot_cxml{false};
    std::atomic<bool> slot_other{false};

    const int32_t r_http = hle::unresolved_import(slot_http_a, "cellHttp", "cellHttpInit",
                                                  0x0D27D32Bu, 0x8008DEADu, 0x11ull, 0x22ull);
    const int32_t r_http2 = hle::unresolved_import(slot_http_b, "cellHttp", "cellHttpCreateClient",
                                                   0x6A94D0C1u, 0x8008DEADu, 0x33ull, 0x44ull);
    const int32_t r_cxml = hle::unresolved_import(slot_cxml, "cxml", "cxmlCreate",
                                                  0x0D27D32Bu, 0x8008DEADu, 0x55ull, 0x66ull);
    const int32_t r_other = hle::unresolved_import(slot_other, "cellPad", "cellPadInit",
                                                   0xDEADBEEFu, 0x0BADF00Du, 0x77ull, 0x88ull);
    for (int32_t r : {r_http, r_http2, r_cxml, r_other}) {
        check(r == enosys, "the branch still answers CELL_ENOSYS");
        check(r != 0, "never CELL_OK, reason or not");
    }
    check(hle::unresolved_import_count() == 4, "four slots, four unresolved imports");

    hle::unresolved_import_report("reasons_test");

    const std::string log = read_all(log_path);
    check(!log.empty(), "the log was captured");

    const auto branch = lines_containing(log, "-> CELL_ENOSYS");
    check(branch.size() == 4, "one line per slot");
    check(branch.size() == hle::unresolved_import_count(),
          "the log's line count and unresolved_import_count() agree");

    /* 4. the known module's line carries the table's reason, verbatim. */
    const auto http = lines_containing(log, "cellHttp::cellHttpInit");
    check(http.size() == 1, "the cellHttp line is there once");
    if (!http.empty()) {
        const char* why = hle::unresolved_reason("cellHttp");
        check(why && http[0].find(why) != std::string::npos,
              "the log line carries the table's reason, verbatim");
        check(http[0].find(", reason: ") != std::string::npos, "the reason is labelled");
        check(http[0].find("CELL_ENOSYS 0x80010003") != std::string::npos,
              "the known module still answers CELL_ENOSYS with its value");
    }
    const auto cxml = lines_containing(log, "cxml::cxmlCreate");
    check(cxml.size() == 1 && cxml[0].find(", reason: ") != std::string::npos,
          "a second table module carries a reason too");

    /* 5. the unknown module gets the generic line: named, answered, no reason. */
    const auto other = lines_containing(log, "cellPad::cellPadInit");
    check(other.size() == 1, "the unknown module still gets its line");
    if (!other.empty()) {
        check(other[0].find(", reason: ") == std::string::npos,
              "no reason is invented for a module outside the table");
        check(other[0].find("CELL_ENOSYS 0x80010003") != std::string::npos,
              "and it is answered the same way");
    }
    check(log.find("0x8001003f") == std::string::npos && log.find("0x8001003F") == std::string::npos,
          "the invented 0x8001003F appears nowhere");
    check(log.find("CELL_OK") == std::string::npos, "no line answers CELL_OK");

    /* 6. the summary: the total as before, then one line per module with its
     * tally and its reason -- this is the line the census quotes. */
    check(lines_containing(log, "at reasons_test: 4 import(s) answered CELL_ENOSYS").size() == 1,
          "the exit summary reports the total");
    const auto per_module = lines_containing(log, "cellHttp: 2 import(s) -- ");
    check(per_module.size() == 1, "the summary groups the two cellHttp slots into one line");
    check(!per_module.empty() && per_module[0].find(hle::unresolved_reason("cellHttp")) != std::string::npos,
          "the grouped line carries the reason");
    check(lines_containing(log, "  cxml: 1 import(s) -- ").size() == 1,
          "a second table module is grouped and named");
    const auto unrecorded = lines_containing(log, "cellPad: 1 import(s) -- no reason recorded");
    check(unrecorded.size() == 1,
          "a module outside the table is labelled as having no recorded reason");

    check(hle::unresolved_import_count() == 4, "the count is stable after the summary");

    std::printf("reasons_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
