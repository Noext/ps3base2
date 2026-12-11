/* ps3base -- the import dispatcher's last branch, through the function the
 * dispatcher actually calls (runtime/src/hle_unresolved.cpp).
 *
 * What is pinned, and why each clause is a check rather than a description:
 *
 *   code exact     the answer is CELL_ENOSYS, 0x80010003, sign-extended into
 *                  the 64-bit register exactly as ppu_runtime.cpp writes it.
 *                  It is compared both to the literal and to
 *                  runtime/kernel.h's CELL_ENOSYS, so a change to either side
 *                  fails. The value the branch used to write, 0x8001003F, is
 *                  pinned as a NEGATIVE: it is not in the console's
 *                  enumeration (ErrorCodes.h:165 stops at 0x8001003E) and one
 *                  past the last member names nothing.
 *   no fake success r3 != 0, and the log never says CELL_OK.
 *   once per slot  two calls on one import slot produce one line and one
 *                  count; a second slot produces the second. The log's
 *                  ordinals and unresolved_import_count() must agree, which is
 *                  the property a run report relies on when it quotes the
 *                  count instead of grepping.
 *   named          module::name and the NID are in the line: the gap is
 *                  actionable without a symbol lookup. The caller's arguments
 *                  are labelled r3_in/r4_in, not "r3", because the old label
 *                  read as the answer.
 *   summary        unresolved_import_report() prints the count, so a run that
 *                  ended by stopping still says how large the gap was.
 *
 * No guest memory and no guest code: this branch takes neither, and that is
 * part of the contract -- nothing here can write into the caller's structures.
 *
 * Fiche /tmp/opencode/fiches/disp-rapport.md.
 */
#include "runtime/hle.h"
#include "runtime/kernel.h"
#include "runtime/log.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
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

}  // namespace

int main(int argc, char** argv) {
    const char* log_path = argc > 1 ? argv[1] : "unresolved_import.log";
    /* The runtime's own capture path: gowa.log stays the live log and every
     * line is mirrored to a file this test can read back. */
    logging::mirror_to(log_path);

    const int32_t enosys = static_cast<int32_t>(lv2::CELL_ENOSYS);
    /* The value the dispatch writes for CELL_ENOSYS: sign-extended into r3,
     * which is what the guest sees (ppu_runtime.cpp, the assignment below the
     * D-002 comment). */
    const uint64_t expect_r3 = static_cast<uint64_t>(static_cast<int64_t>(enosys));

    check(enosys == static_cast<int32_t>(0x80010003), "kernel.h CELL_ENOSYS is 0x80010003");
    check(enosys != static_cast<int32_t>(0x8001003F),
          "0x8001003F is one past CELL_ENOLICENT and is not this answer");

    std::atomic<bool> slot_a{false};
    std::atomic<bool> slot_b{false};
    std::atomic<bool> slot_c{false};

    /* 1. the answer */
    const int32_t r1 = hle::unresolved_import(slot_a, "cellSail", "cellSailPlayerInitialize",
                                              0x1A2B3C4Du, 0x8008DEADu, 0x11ull, 0x22ull);
    check(r1 == enosys, "the branch answers CELL_ENOSYS");
    check(static_cast<uint64_t>(static_cast<int64_t>(r1)) == expect_r3,
          "and writes it sign-extended, as the dispatcher does");
    check(r1 != 0, "never CELL_OK: no fake success");
    check(hle::unresolved_import_count() == 1, "one unresolved import counted");

    /* 2. once per slot: a title calling it at 60 Hz must not bury the log */
    const int32_t r2 = hle::unresolved_import(slot_a, "cellSail", "cellSailPlayerInitialize",
                                              0x1A2B3C4Du, 0x8008DEADu, 0x33ull, 0x44ull);
    check(r2 == enosys, "the second call answers the same code");
    check(hle::unresolved_import_count() == 1, "the second call on the same slot adds no count");

    /* 3. a second slot is a second gap */
    const int32_t r3 = hle::unresolved_import(slot_b, "cellCelpEnc", "cellCelpEncOpen",
                                              0x55667788u, 0x00112233u, 0x55ull, 0x66ull);
    check(r3 == enosys, "a second import answers CELL_ENOSYS too");
    check(hle::unresolved_import_count() == 2, "a second slot is a second unresolved import");

    /* 4. an import with no name still names itself, and never "unimplemented ?" */
    const int32_t r4 = hle::unresolved_import(slot_c, "sys_net", "", 0xDEADBEEFu,
                                              0x0BADF00Du, 0x77ull, 0x88ull);
    check(r4 == enosys, "a nameless import answers CELL_ENOSYS");
    check(hle::unresolved_import_count() == 3, "three slots, three unresolved imports");

    /* 5. the summary */
    hle::unresolved_import_report("test exit");

    const std::string log = read_all(log_path);
    check(!log.empty(), "the log was captured");

    const auto branch = lines_containing(log, "-> CELL_ENOSYS");
    check(branch.size() == 3, "exactly one line per import slot -- two calls, one line");
    check(branch.size() == hle::unresolved_import_count(),
          "the log's line count and unresolved_import_count() agree");

    check(log.find("cellSail::cellSailPlayerInitialize (0x1a2b3c4d)") != std::string::npos,
          "the line names module::name and the NID");
    check(log.find("sys_net::? (0xdeadbeef)") != std::string::npos,
          "an empty name is printed as ?, not as nothing");
    check(log.find("CELL_ENOSYS 0x80010003") != std::string::npos,
          "the line names the code and its value");
    check(log.find("r3_in=0x11") != std::string::npos && log.find("r4_in=0x22") != std::string::npos,
          "the caller's arguments are labelled as inputs");
    check(log.find("0x8001003f") == std::string::npos && log.find("0x8001003F") == std::string::npos,
          "the invented 0x8001003F appears nowhere");
    check(log.find("CELL_OK") == std::string::npos, "no line answers CELL_OK");
    check(log.find("unresolved #1") != std::string::npos &&
              log.find("unresolved #2") != std::string::npos &&
              log.find("unresolved #3") != std::string::npos,
          "each line carries its ordinal");
    check(lines_containing(log, "at test exit: 3 import(s) answered CELL_ENOSYS").size() == 1,
          "the exit summary reports the count");

    /* The count is a property of the run, not of the log file: call the
     * accessor once more to be sure the last write is visible. */
    check(hle::unresolved_import_count() == 3, "the count is stable after the summary");

    std::printf("unresolved_import: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
