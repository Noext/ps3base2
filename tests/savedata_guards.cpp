/* ps3base -- the guards added to cellSaveData during the 2026-12-07 triage.
 *
 * Eight of the twenty-three fixes that session landed in cellSaveData.cpp, and none of
 * them was covered: tests/savedata.cpp drives the list/delete RULES through
 * savedata_hle.h and never reaches fill_stat, write_param, fill_param or auto_op. Those
 * tests would have passed with every one of those guards deleted.
 *
 * This test is static on purpose. Those functions take a ppu::Context& and call back
 * into the guest, so driving them would mean building a context and a fake guest, and a
 * test that elaborate would be testing the harness. What it checks is narrower and worth
 * checking: that a range guard is present in the function that writes -- the rule the
 * file documents, and the shape the write detector can record.
 */
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int g_fail = 0;

void fail(const char* fmt, const char* a = "", const char* b = "") {
    std::printf("FAIL: ");
    std::printf(fmt, a, b);
    std::printf("\n");
    ++g_fail;
}

/* The body of a function, from its opening brace to the matching close. Crude on
 * purpose: the file is C++ this test also reads, and a real parser would be more code
 * than the thing it checks. It looks for the DEFINITION -- a name at the start of a line
 * followed by an open paren -- because these helpers are called before they are written,
 * and searching for the bare name used to land on a call site and report a lost guard
 * that was never in that body. */
std::string body_of(const std::string& src, const std::string& name) {
    /* A definition starts a line with its return type: "void write_param(", "bool fill_stat(".
     * Searching for "\n" + name lands on nothing, and searching for the bare name lands
     * on a call site. Anchoring on the newline plus a type is what tells the two apart. */
    size_t at = std::string::npos;
    for (const char* type : {"void ", "bool ", "int ", "uint32_t ", "int32_t ", "uint64_t "}) {
        const size_t hit = src.find("\n" + std::string(type) + name + "(");
        if (hit != std::string::npos && (at == std::string::npos || hit < at)) at = hit;
    }
    if (at == std::string::npos) return std::string();
    const size_t open = src.find('{', at);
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

}  // namespace

int main(int argc, char** argv) {
    /* The file this reads is source, not data, so the root comes from the caller: ctest
     * runs from the build directory and a hard-coded relative path failed there. */
    const std::string root = (argc > 1) ? argv[1] : "..";
    const std::string path = root + "/runtime/src/hle/cellSaveData.cpp";
    std::ifstream in(path);
    if (!in) {
        fail("cannot open %s", path.c_str());
        return 1;
    }
    std::stringstream buf;
    buf << in.rdbuf();
    const std::string src = buf.str();
    if (src.empty()) {
        fail("%s is empty", path.c_str());
        return 1;
    }

    struct Case {
        const char* fn;
        const char* guard;
    };
    /* write_param moved to savedata_sfo.cpp when it was lifted out of ps3base_runtime so a
     * test could link it. Search that file too. */
    std::ifstream in2(root + "/runtime/src/hle/savedata_sfo.cpp");
    std::stringstream buf2;
    buf2 << in2.rdbuf();
    const std::string src_sfo = buf2.str();

    const Case cases[] = {
        /* op.set_buf is NOT checked in fill_stat: its guard is at the caller, in
         * cellSaveDataListAutoLoad -- the category that tripped the read detector twenty
         * times. Listing it here would assert a guard in a function that is not supposed to
         * have one. */
        {"fill_stat", "range_mapped(buf"},
        {"write_param", "range_mapped(param"},
        {"fill_param", "range_mapped(param"},
    };

    for (const Case& c : cases) {
        std::string body = body_of(src, c.fn);
        if (body.empty()) body = body_of(src_sfo, c.fn);
        if (body.empty()) {
            fail("%s not found -- renamed? update this test", c.fn);
            continue;
        }
        if (body.find(c.guard) == std::string::npos) {
            fail("%s has no %s -- a guard was lost", c.fn, c.guard);
        }
    }

    if (g_fail) {
        std::printf("%d savedata guard(s) missing\n", g_fail);
        return 1;
    }
    std::printf("ok: %d savedata guards present\n", int(sizeof(cases) / sizeof(cases[0])));
    return 0;
}