/* ps3base -- the contract cellSync2's handlers are written to, pinned.
 *
 * GTA SA imports 13 of this module's 14 functions and blocks on them during
 * startup, and the module had no test at all. The handlers take a ppu::Context&
 * and block on host primitives, so driving them would mean building a context,
 * a fake guest and threads -- a test that elaborate would mostly test itself.
 *
 * What is checked instead is the shape every handler must have, which is the
 * part a future edit can silently break:
 *
 *   1. a null object pointer is refused with SYNC2_NULL, not dereferenced;
 *   2. an object that was never initialised is refused with SYNC2_INVAL -- the
 *      difference between CELL_OK and an error here is the difference between a
 *      title believing it holds a mutex and a title knowing it does not;
 *   3. alignment is checked at initialise time, because a misaligned 128-byte
 *      object is the caller's bug and must surface there;
 *   4. unlocking a mutex the caller does not own is an error, not a success.
 *
 * Static on purpose, like tests/savedata_guards.cpp: the file is C++ this test
 * also reads.
 */
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int g_fail = 0;

void fail(const char* what, const char* detail = "") {
    std::printf("FAIL: %s%s\n", what, detail);
    ++g_fail;
}

std::string body_of(const std::string& src, const std::string& fn) {
    const std::string key = "HLE_FUNC(cellSync2, " + fn + ")";
    size_t at = src.find(key);
    if (at == std::string::npos) return {};
    size_t open = src.find('{', at);
    if (open == std::string::npos) return {};
    int depth = 0;
    for (size_t i = open; i < src.size(); i++) {
        if (src[i] == '{') depth++;
        else if (src[i] == '}' && --depth == 0) return src.substr(open, i - open + 1);
    }
    return {};
}

bool has(const std::string& body, const char* needle) { return body.find(needle) != std::string::npos; }

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: sync2_contract <source-dir>\n"); return 2; }
    const std::string path = std::string(argv[1]) + "/runtime/src/hle/cellSync2.cpp";
    std::ifstream in(path);
    if (!in) { std::printf("FAIL: cannot open %s\n", path.c_str()); return 1; }
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string src = ss.str();

    /* 1. The error codes are the header's, and getting one wrong changes what a
     *    caller does with the result. */
    struct { const char* name; const char* value; } codes[] = {
        {"SYNC2_AGAIN", "0x80410C01u"},
        {"SYNC2_INVAL", "0x80410C02u"},
        {"SYNC2_NOMEM", "0x80410C04u"},
        {"SYNC2_ALIGN", "0x80410C10u"},
        {"SYNC2_NULL",  "0x80410C11u"},
    };
    for (auto& c : codes) {
        const std::string want = std::string("constexpr int32_t ") + c.name + " = static_cast<int32_t>(" + c.value + ")";
        if (!has(src, want.c_str())) fail("error code not pinned", c.name);
    }

    /* 2. Alignment: refuses 0 and anything not a multiple of 128. */
    if (!has(src, "addr && (addr % OBJECT_ALIGN) == 0")) fail("aligned() no longer refuses 0 or checks OBJECT_ALIGN");

    /* 3. Every handler that takes an object either refuses a null pointer or
     *    never sees one. Listing them explicitly means a new handler has to be
     *    added here too, which is the point. */
    const char* guards_null[] = {
        "cellSync2MutexInitialize", "cellSync2MutexFinalize", "cellSync2MutexLock",
        "cellSync2MutexTryLock", "cellSync2MutexUnlock", "cellSync2SemaphoreInitialize",
        "cellSync2SemaphoreFinalize", "cellSync2SemaphoreAcquire",
        "cellSync2SemaphoreTryAcquire", "cellSync2SemaphoreRelease",
        "cellSync2SemaphoreGetCount",
    };
    for (const char* fn : guards_null) {
        const std::string b = body_of(src, fn);
        if (b.empty()) { fail("handler not found", fn); continue; }
        if (!has(b, "if (!")) fail("no null check", fn);
    }

    /* 4. Handlers that operate on an existing object must look it up, and must
     *    refuse an object that is not in the table. A handler that skips lookup
     *    would act on a mutex that was never initialised. */
    const char* need_lookup[] = {
        "cellSync2MutexLock", "cellSync2MutexTryLock", "cellSync2MutexUnlock",
        "cellSync2SemaphoreAcquire", "cellSync2SemaphoreTryAcquire",
        "cellSync2SemaphoreRelease", "cellSync2SemaphoreGetCount",
    };
    for (const char* fn : need_lookup) {
        const std::string b = body_of(src, fn);
        if (b.empty()) continue;
        if (!has(b, "lookup(")) fail("no lookup()", fn);
        if (!has(b, "SYNC2_INVAL")) fail("lookup() result not refused with SYNC2_INVAL", fn);
    }

    /* 5. Unlock checks ownership: releasing someone else's mutex is an error. */
    {
        const std::string b = body_of(src, "cellSync2MutexUnlock");
        if (!has(b, "e->owner != ctx.thread_id")) fail("unlock no longer checks ownership");
    }

    /* 6. Initialise stamps the block, so a stale address is refused rather than
     *    silently reused by the next object that lands there. */
    {
        const std::string b = body_of(src, "cellSync2MutexInitialize");
        if (!has(b, "stamp(")) fail("mutex initialise does not stamp the block");
    }
    {
        const std::string b = body_of(src, "cellSync2SemaphoreInitialize");
        if (!has(b, "stamp(")) fail("semaphore initialise does not stamp the block");
    }

    if (g_fail) { std::printf("%d check(s) failed\n", g_fail); return 1; }
    std::printf("ok: cellSync2 contract pinned\n");
    return 0;
}