/* ps3base -- the four cellSaveData gaps of fiches/ecarts-1-2.md section 1,
 * driven through the header the import uses (runtime/src/hle/savedata_hle.h),
 * plus source guards for the parts that need a ppu::Context& and a guest.
 *
 * What each check covers, and what it does NOT:
 *
 *   1. overlay flag: the state the setter stores and the getter answers
 *      (savedata::overlay_enabled). The two HLE_FUNC bodies that read and write
 *      it are not reachable from a host test, so a source guard asserts that
 *      cellSaveDataEnableOverlay stores a32(ctx, 0) and that
 *      cellSaveDataGetEnableOverlay returns the flag -- a handler that returns a
 *      constant again would pass the state test and fail the guard.
 *   2. hddFreeSizeKB: the constant, the DoneGet default that uses it, and a
 *      source guard that fill_stat writes the constant and not a literal.
 *   3. the 200/80 ms and 630 ms bounds: exact values, the composition of the
 *      630 ms formula, and the "remaining" arithmetic. Nothing here measures a
 *      real clock -- the delays are lower bounds measured from the start of the
 *      call, so the only thing that can be asserted without sleeping is the
 *      budget the handler asks for; the sleep itself is
 *      wait_until_elapsed(run_op's op_start, budget) in cellSaveData.cpp and is
 *      covered by the source guard plus the constant checks.
 *   4. NOSPACE / SIZEOVER / NOTSUPPORTED: nothing to test, because the fix is a
 *      recorded decision not to answer them (the reference never does). The
 *      guard below checks the record is still there and that no handler has
 *      started answering ERR_NOSPACE behind its back.
 */
#include "hle/savedata_hle.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace sd = hle::savedata;

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {

std::string read_file(const std::string& path) {
    std::ifstream in(path);
    std::stringstream buf;
    buf << in.rdbuf();
    return buf.str();
}

/* Same crude body finder as tests/savedata_guards.cpp: a definition starts a
 * line with its return type, because these helpers are called before they are
 * written and a bare-name search lands on a call site. */
std::string body_at(const std::string& src, size_t open) {
    if (open == std::string::npos) return std::string();
    int depth = 1;
    for (size_t i = open + 1; i < src.size(); i++) {
        if (src[i] == '{') {
            ++depth;
        } else if (src[i] == '}') {
            if (--depth == 0) return src.substr(open, i - open);
        }
    }
    return std::string();
}

std::string body_of(const std::string& src, const std::string& name) {
    size_t at = std::string::npos;
    for (const char* type : {"void ", "bool ", "int ", "uint32_t ", "int32_t ", "uint64_t "}) {
        const size_t hit = src.find("\n" + std::string(type) + name + "(");
        if (hit != std::string::npos && (at == std::string::npos || hit < at)) at = hit;
    }
    if (at == std::string::npos) return std::string();
    return body_at(src, src.find('{', at));
}

/* An HLE handler is not a plain definition: HLE_FUNC(module, name) expands to
 * one, so there is no "void name(" line to anchor on. The definition is the
 * line that starts with the macro. */
std::string handler_body(const std::string& src, const std::string& name) {
    const std::string key = ", " + name + ")";
    size_t at = 0;
    while ((at = src.find("\nHLE_FUNC(", at)) != std::string::npos) {
        const size_t close = src.find(')', at);
        if (close == std::string::npos) return std::string();
        if (src.substr(at, close - at + 1).find(key) != std::string::npos)
            return body_at(src, src.find('{', close));
        at = close;
    }
    return std::string();
}

}  // namespace

int main(int argc, char** argv) {
    const std::string root = (argc > 1) ? argv[1] : "..";
    const std::string src_path = root + "/runtime/src/hle/cellSaveData.cpp";
    const std::string src = read_file(src_path);
    if (src.empty()) {
        std::printf("FAIL: cannot read %s\n", src_path.c_str());
        return 1;
    }

    /* --- 1. the overlay flag ------------------------------------------------ */

    /* Nothing has enabled it in this process, so the answer is RPCS3's (0). */
    CHECK(sd::overlay_enabled() == false, "overlay flag starts disabled");

    sd::overlay_enabled() = true;
    CHECK(sd::overlay_enabled() == true, "overlay flag stores enable=1 and reads it back");
    sd::overlay_enabled() = false;
    CHECK(sd::overlay_enabled() == false, "overlay flag stores enable=0 and reads it back");
    sd::overlay_enabled() = true;    /* leave it set: the getter check below is the same state */
    CHECK(sd::overlay_enabled() == true, "overlay flag keeps a later write");

    {
        const std::string body = handler_body(src, "cellSaveDataEnableOverlay");
        CHECK(!body.empty(), "cellSaveDataEnableOverlay is defined in cellSaveData.cpp");
        CHECK(body.find("savedata::overlay_enabled() = enable != 0") != std::string::npos,
              "the setter stores enable != 0 in the flag");
        CHECK(body.find("a32(ctx, 0)") != std::string::npos,
              "the setter reads the enable argument (r3)");
    }
    {
        const std::string body = handler_body(src, "cellSaveDataGetEnableOverlay");
        CHECK(!body.empty(), "cellSaveDataGetEnableOverlay has a handler");
        CHECK(body.find("savedata::overlay_enabled()") != std::string::npos,
              "the getter answers the stored flag, not a constant");
        CHECK(body.find("ret(ctx, on)") != std::string::npos,
              "the getter returns the flag in r3");
    }
    sd::overlay_enabled() = false;

    /* --- 2. hddFreeSizeKB --------------------------------------------------- */

    CHECK(sd::HDD_FREE_SIZE_KB == 40 * 1024 * 1024 - 256,
          "HDD_FREE_SIZE_KB is 40 GiB - 256 KiB");
    {
        sd::DoneGet d;
        CHECK(d.hdd_free_size_kb == 40 * 1024 * 1024 - 256,
              "CellSaveDataDoneGet reports 40 GiB - 256 KiB");
        CHECK(d.hdd_free_size_kb == sd::HDD_FREE_SIZE_KB,
              "DoneGet and StatGet share one constant");
    }
    {
        const std::string body = body_of(src, "fill_stat");
        CHECK(!body.empty(), "fill_stat is defined in cellSaveData.cpp");
        CHECK(body.find("SG_FREE_KB, static_cast<uint32_t>(savedata::HDD_FREE_SIZE_KB)") !=
                  std::string::npos,
              "fill_stat writes SG_FREE_KB from the shared constant");
        CHECK(body.find("40 * 1024 * 1024)") == std::string::npos,
              "fill_stat no longer writes the 40 GiB literal");
    }

    /* --- 3. the 200/80 ms and 630 ms lower bounds --------------------------- */

    CHECK(sd::stat_delay_us(false) == 200'000,
          "funcStat is due 200 ms after the call for an existing save");
    CHECK(sd::stat_delay_us(true) == 80'000,
          "funcStat is due 80 ms after the call for a new save");

    CHECK(sd::save_delay_us(false, 0, 0) == 630'000,
          "an untouched AutoLoad returns no earlier than 630 ms");
    CHECK(sd::save_delay_us(true, 0, 0) == 630'000 + 550'000,
          "a modified save adds 550 ms");
    CHECK(sd::save_delay_us(false, 3, 0) == 630'000 + 3 * 50'000,
          "each file operation adds 50 ms");
    CHECK(sd::save_delay_us(false, 0, 2) == 630'000 + 2 * 280'000,
          "each secure file adds 280 ms");
    CHECK(sd::save_delay_us(true, 4, 1) == 630'000 + 550'000 + 4 * 50'000 + 280'000,
          "the four terms compose as the reference's expression does");

    /* What is left of a bound already partly spent: this is the only part of
     * the delay that can be checked without sleeping. */
    CHECK(sd::delay_remaining_us(200'000, 0) == 200'000, "nothing spent -> the whole bound");
    CHECK(sd::delay_remaining_us(200'000, 50'000) == 150'000, "50 ms spent -> 150 ms left");
    CHECK(sd::delay_remaining_us(200'000, 200'000) == 0, "bound reached -> no wait");
    CHECK(sd::delay_remaining_us(200'000, 900'000) == 0, "a slow host waits not at all");

    {
        const std::string body = body_of(src, "run_op");
        CHECK(body.find("savedata::stat_delay_us(!exists)") != std::string::npos,
              "run_op takes the stat bound before funcStat");
        /* The call must come BEFORE the callback, or the bound is a sleep after
         * the fact instead of a deadline. */
        const size_t wait_at = body.find("wait_until_elapsed(op_start, savedata::stat_delay_us");
        const size_t stat_at = body.find("call_guest(op.ctx, op.func_stat");
        CHECK(wait_at != std::string::npos && stat_at != std::string::npos && wait_at < stat_at,
              "the stat bound is spent before funcStat is called");
        const size_t save_wait = body.find("wait_until_elapsed(op_start, savedata::save_delay_us");
        const size_t done_at = body.find("call_done(op);");
        CHECK(save_wait != std::string::npos, "run_op spends the save bound before returning");
        CHECK(save_wait != std::string::npos && done_at != std::string::npos && done_at < save_wait,
              "the return bound follows the done path (AUTO ops carry no funcDone, so call_done"
              " returns at once)");
        CHECK(body.find("if (result == CB_OK_LAST || result == CB_OK_LAST_NOCONFIRM)") !=
                  std::string::npos,
              "both return bounds are armed only when the file callback ended with OK_LAST");
        CHECK(body.find("wait_until_elapsed(ok_last_at, savedata::list_delay_us(has_modified))") !=
                  std::string::npos,
              "the non-AUTO variants take the 100/500 ms rule from the end of funcFile (:1938)");
    }

    /* --- 4. NOSPACE / SIZEOVER / NOTSUPPORTED: recorded, not invented ------- */

    {
        const std::string header = read_file(root + "/runtime/src/hle/savedata_hle.h");
        CHECK(!header.empty(), "savedata_hle.h is readable");
        CHECK(header.find("NOSPACE and SIZEOVER are declared above and answered by nobody") !=
                  std::string::npos,
              "the decision not to answer NOSPACE/SIZEOVER is recorded at the constants");
        CHECK(header.find("0x8002b40c") != std::string::npos,
              "the record names NOTSUPPORTED, 0x8002b40c -- now declared in this header, still"
              " answered by nobody");
    }
    /* No handler may start answering the two codes the reference never returns:
     * that would be the invented behaviour the fiche asks us not to add. */
    {
        int users = 0;
        for (const char* token : {"ERR_NOSPACE", "ERR_SIZEOVER", "ERR_NOTSUPPORTED"}) {
            /* Skip the declaration lines in the header, which are the constants
             * themselves; anything else is a handler that returns them. */
            size_t at = 0;
            while ((at = src.find(token, at)) != std::string::npos) {
                users++;
                at += std::string(token).size();
            }
        }
        CHECK(users == 0, "cellSaveData.cpp returns none of NOSPACE/SIZEOVER/NOTSUPPORTED");
    }

    std::printf("sd4: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
