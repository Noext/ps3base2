/* ps3base -- an undeclared RSX method is reported, not swallowed.
 *
 * The console's RSX dispatch is a 16384-entry table filled with invalid_method
 * and then assigned (refs/rpcs3 .../rsx_methods.cpp:1277-1782). A method number
 * outside it reaches invalid_method, which logs the method, its argument, the
 * packet's start and its count, then recovers (rsx_methods.cpp:19-31). This
 * runtime latched the value and said nothing, and the latch happened on a fast
 * path in rsx.cpp that never even calls gpu::rsx::method().
 *
 * What is checked here, without a GPU and without linking the renderer:
 *
 *   1. the generated table is complete and well formed -- every name the
 *      reference's enum declares is declared in the bitmap, ids are sorted, and
 *      the ranges this renderer dispatches on are covered end to end;
 *   2. numbers the PS3 does not have are NOT declared -- including holes inside
 *      the surface window, which is where a desynchronised FIFO lands;
 *   3. the counter and the log line: first occurrence named with every field,
 *      repeats counted but not re-logged, a second id counted separately, and the
 *      4096th occurrence logged again;
 *   4. the audit is actually wired into the FIFO walker -- a source check, since
 *      rsx.cpp cannot be linked here.
 *
 * The table itself is generated: tools/gen_rsx_method_table.py. Nothing below
 * is a transcription from memory; the numbers come from that file.
 */
#include "gpu/rsx_method.h"

#include "runtime/log.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { checks++; if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } } while (0)

static std::string slurp(const char* path)
{
    std::string out;
    std::FILE* f = std::fopen(path, "rb");
    if (!f) return out;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return out;
}

static unsigned count_substr(const std::string& hay, const char* needle)
{
    unsigned n = 0;
    for (size_t at = hay.find(needle); at != std::string::npos; at = hay.find(needle, at + 1)) n++;
    return n;
}

int main(int argc, char** argv)
{
    const char* src_root = argc > 1 ? argv[1] : ".";

    /* ---- 1. the declared set ------------------------------------------- */
    CHECK(gpu::rsx::method_known(0x0000), "NV4097_SET_OBJECT is declared");
    CHECK(gpu::rsx::method_known(0x0100), "NV4097_NO_OPERATION is declared");
    CHECK(gpu::rsx::method_known(0x0200), "NV4097_SET_SURFACE_CLIP_HORIZONTAL is declared");
    CHECK(gpu::rsx::method_known(0x1808), "NV4097_SET_BEGIN_END is declared");
    CHECK(gpu::rsx::method_known(0x1D94), "NV4097_CLEAR_SURFACE is declared");
    CHECK(gpu::rsx::method_known(0x1EFC), "SET_TRANSFORM_CONSTANT_LOAD is declared");
    CHECK(gpu::rsx::method_known(0xE920), "GCM_FLIP_HEAD is declared");
    CHECK(gpu::rsx::method_known(0xF1F8), "FIFO_DRAW_BARRIER is declared");

    /* The packet header carries a word address; the low two bits are not part of
     * the method. The reference masks them the same way ((reg & 0xffff) >> 2). */
    CHECK(gpu::rsx::method_known(0x1809) && gpu::rsx::method_known(0x180B), "the low two bits are ignored");

    /* Every range the renderer dispatches on, end to end: if any single id in
     * these was missing, a legitimate title would be reported as broken. */
    const struct { uint32_t lo, hi; const char* what; } ranges[] = {
        {0x0A80, 0x0B00, "SET_VERTEX_DATA_SCALED4S_M x32"},
        {0x0B80, 0x0C00, "SET_TRANSFORM_PROGRAM x32"},
        {0x1500, 0x1600, "SET_VERTEX_DATA3F_M x64"},
        {0x1880, 0x1900, "SET_VERTEX_DATA2F_M x32"},
        {0x1A00, 0x1A80, "texture unit 0, all eight fields"},
        {0x1A00, 0x1C00, "all 16 texture units"},
        {0x1C00, 0x1D00, "SET_VERTEX_DATA4F_M x64"},
        {0x1E40, 0x1E80, "SET_VERTEX_DATA4UB_M x16"},
        {0x1F00, 0x1F80, "SET_TRANSFORM_CONSTANT x32"},
    };
    for (const auto& r : ranges) {
        unsigned missing = 0;
        for (uint32_t a = r.lo; a < r.hi; a += 4) if (!gpu::rsx::method_known(a)) missing++;
        checks++;
        if (missing) {
            fails++;
            std::fprintf(stderr, "[FAIL] %s: %u of %u ids not declared\n", r.what, missing, (r.hi - r.lo) / 4);
        }
    }

    /* ---- 2. what the PS3 does not have --------------------------------- */
    const uint32_t absent[] = {0x0004, 0x0010, 0x1400, 0x1D40, 0x1DA0, 0xFF00, 0xFFFC, 0x2ABC};
    for (uint32_t a : absent) {
        checks++;
        if (gpu::rsx::method_known(a)) {
            fails++;
            std::fprintf(stderr, "[FAIL] 0x%04x is declared; the table is too permissive\n", a);
        }
    }
    CHECK(gpu::rsx::method_name(0x2ABC) == nullptr, "an undeclared method has no name");
    CHECK(gpu::rsx::method_name(0x1808) != nullptr && std::strcmp(gpu::rsx::method_name(0x1808), "NV4097_SET_BEGIN_END") == 0,
          "a declared method carries the console's name");
    CHECK(gpu::rsx::method_name(0x1A04) != nullptr && std::strcmp(gpu::rsx::method_name(0x1A04), "NV4097_SET_TEXTURE_FORMAT") == 0,
          "a bounded range names the register inside it");

    /* ---- 3. the counter and the line ----------------------------------- */
    const char* mirror = "rsx2_test.mirror.log";
    std::remove(mirror);
    logging::mirror_to(mirror);
    gpu::rsx::reset_unknown_methods();

    gpu::rsx::UnknownMethod a = gpu::rsx::note_unknown_method(0x2ABC, 0xDEADBEEF, 0x2AB8, 4);
    /* The recovery is opt-in: "log" (the default) latches and counts, "drop" also
     * refuses the latch and makes the walker discard the packet. */
    const char* mode = std::getenv("PS3BASE_RSX_UNKNOWN");
    const bool expect_drop = mode && std::strcmp(mode, "drop") == 0;
    CHECK(a.drop == expect_drop, "drop mode follows PS3BASE_RSX_UNKNOWN");
    CHECK(a.first, "the first occurrence of an id is the first");
    CHECK(a.occurrences == 1, "first occurrence counts 1");
    CHECK(a.total == 1, "the total counts every unknown method");
    CHECK(a.distinct == 1, "one distinct id so far");
    CHECK(a.packet_start == 0x2AB8 && a.packet_count == 4, "the packet the report names is the caller's");

    gpu::rsx::UnknownMethod b = gpu::rsx::note_unknown_method(0x2ABC, 0x11111111, 0x2AB8, 4);
    CHECK(!b.first, "the second occurrence of the same id is not a first");
    CHECK(b.occurrences == 2, "the id's own counter advances");
    CHECK(b.total == 2, "the total advances");
    CHECK(b.distinct == 1, "a repeat does not add a distinct id");

    gpu::rsx::UnknownMethod c = gpu::rsx::note_unknown_method(0x4000, 0, 0x4000, 1);
    CHECK(c.first && c.distinct == 2, "a second, different id is counted separately");
    CHECK(gpu::rsx::unknown_method_total() == 3, "the accessor agrees with the records");
    CHECK(gpu::rsx::unknown_method_distinct() == 2, "the distinct accessor agrees");

    std::string log = slurp(mirror);
    CHECK(count_substr(log, "unknown RSX method 0x2abc") == 1, "the first occurrence is logged once");
    CHECK(count_substr(log, "unknown RSX method 0x4000") == 1, "each new id is logged once");
    CHECK(count_substr(log, "occurrence 2") == 0, "a repeat is counted, not re-logged");
    CHECK(log.find("(not a PS3 method)") != std::string::npos, "the line says the console has no such method");
    CHECK(log.find("arg 0xdeadbeef") != std::string::npos, "the line carries the value");
    CHECK(log.find("start 0x2ab8") != std::string::npos, "the line carries the packet start");
    CHECK(log.find("count 4") != std::string::npos, "the line carries the packet count");
    CHECK(log.find("1 unknown total") != std::string::npos, "the line carries the running total");

    /* The 4096th occurrence of one id is logged again, so a flood that lasts is
     * still visible in the log without one line per event. */
    for (int i = 0; i < 4094; i++) gpu::rsx::note_unknown_method(0x2ABC, 0, 0x2AB8, 4);
    CHECK(gpu::rsx::unknown_method_total() == 4097, "4096 occurrences of one id are all counted");
    log = slurp(mirror);
    CHECK(count_substr(log, "occurrence 4096") == 1, "the 4096th occurrence is logged again");

    /* The counter table is the size of the id space, so it cannot be grown by a
     * garbage stream: 200 different undeclared ids are 200 distinct counters. */
    gpu::rsx::reset_unknown_methods();
    for (uint32_t i = 0; i < 200; i++) gpu::rsx::note_unknown_method(0x3000 + i * 4, 0, 0x3000, 200);
    CHECK(gpu::rsx::unknown_method_distinct() == 200, "every distinct id gets its own counter");
    CHECK(gpu::rsx::unknown_method_total() == 200, "every occurrence is counted");

    /* The index is the method id, not the byte address: the reference masks the
     * low two bits ((reg & 0xffff) >> 2), so 0x2abc and 0x2abd are one method. */
    gpu::rsx::reset_unknown_methods();
    gpu::rsx::note_unknown_method(0x2ABC, 1, 0, 1);
    gpu::rsx::UnknownMethod same = gpu::rsx::note_unknown_method(0x2ABD, 2, 0, 1);
    CHECK(same.occurrences == 2 && same.distinct == 1, "two byte addresses of one method share a counter");

    /* The line is a pure function of the record: the wording can be pinned
     * without the logging system at all. */
    gpu::rsx::UnknownMethod u;
    u.reg = 0x1808;
    u.arg = 0x00000003;
    u.packet_start = 0x1808;
    u.packet_count = 1;
    u.occurrences = 7;
    u.total = 9;
    u.distinct = 2;
    u.first = false;
    u.drop = false;
    char line[256];
    int n = gpu::rsx::format_unknown_method(line, sizeof line, u);
    CHECK(n > 0 && size_t(n) < sizeof line, "the formatter reports its length");
    CHECK(std::strstr(line, "(NV4097_SET_BEGIN_END)") != nullptr, "a declared id is named in the line");
    CHECK(std::strstr(line, "occurrence 7") != nullptr, "the occurrence is in the line");
    CHECK(std::strstr(line, "9 unknown total") != nullptr, "the total is in the line");
    CHECK(std::strstr(line, "2 distinct") != nullptr, "the distinct count is in the line");
    u.drop = true;
    gpu::rsx::format_unknown_method(line, sizeof line, u);
    CHECK(std::strstr(line, "packet dropped") != nullptr, "drop mode says so in the line");

    /* ---- 4. the audit is wired into the walker -------------------------- */
    const std::string rsx = slurp((std::string(src_root) + "/runtime/src/lv2/rsx.cpp").c_str());
    CHECK(!rsx.empty(), "runtime/src/lv2/rsx.cpp is readable (pass the tree root as argv[1])");
    CHECK(rsx.find("gpu::rsx::method_known(reg)") != std::string::npos, "the FIFO walker asks whether the method is declared");
    CHECK(rsx.find("gpu::rsx::note_unknown_method(reg, arg, method, count)") != std::string::npos,
          "the FIFO walker reports an undeclared method with its id, value and packet");
    /* Both argument paths -- the block path (method_run) and the general one --
     * must go through it, or one of them stays silent. Definition + two calls. */
    CHECK(count_substr(rsx, "unknown_method(") >= 3, "both FIFO argument paths audit the method id");
    CHECK(rsx.find("if (u.drop && i + 1 < count)") != std::string::npos, "the FIFO walker discards the packet in drop mode");
    CHECK(rsx.find("(noninc ? method : method + i * 4) & 0xFFFF") != std::string::npos,
          "the FIFO walker bounds the method id to 16 bits");

    std::printf("rsx2: %d checks, %d failures\n", checks, fails);
    if (fails) {
        std::fprintf(stderr, "rsx2: %d of %d FAILED\n", fails, checks);
        return 1;
    }
    return 0;
}
