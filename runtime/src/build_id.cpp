/* Build identity: the one string that says WHICH binary is running.
 *
 * A stage assembled by hand can carry yesterday's objects; the runtime then
 * behaves like a build nobody can name. From here on the binary carries its own
 * identity, logs it as the first line of gowa.log, and exposes it to the OSD so
 * the same string is readable on screen.
 *
 * PS3BASE_BUILD_ID is defined at compile time by the packaging build, through
 * tools/gen_build_id.py. A build made outside it says "unversioned" instead of
 * inventing a version. */
#include "runtime/build_id.h"
#include "runtime/log.h"

#include <cctype>
#include <cstring>
#include <string>

namespace {

bool g_logged = false;

/* The full identity is <commit>[-dirty][+<port>[-dirty]]-<date>. The two commit
 * tokens are hexadecimal; '-' or '+' ends a token, and only the suffix "-dirty"
 * is a flag rather than the token boundary. Keep at most eight characters of
 * each, as the tool emits.
 *
 * The runtime's own dirty flag sits *between* its commit and the port's
 * ("aaaa-dirty+bbbb-date"), so the parser must not treat the first '-' as the
 * end of the identity: the port token still has to be read after it. */
constexpr size_t kCompactSize = 40;
thread_local char g_compact[kCompactSize];

void append(char* text, size_t& n, char c) {
    if (n + 1 < kCompactSize) text[n++] = c;
}

void append_token(char* text, size_t& n, const char*& p) {
    size_t k = 0;
    while (*p && *p != '-' && *p != '+' && k < 8) {
        append(text, n, char(std::toupper(static_cast<unsigned char>(*p++))));
        ++k;
    }
    /* A longer revision is still one token: skip the rest so the flag and the
     * port token that follow are seen. */
    while (*p && *p != '-' && *p != '+') ++p;
}

}

extern "C" PS3BASE_BUILD_ID_EXPORT const char* ps3base_build_id(void) {
    return PS3BASE_BUILD_ID;
}

extern "C" PS3BASE_BUILD_ID_EXPORT const char* ps3base_build_id_compact(const char* id) {
    char* text = g_compact;
    size_t n = 0;
    text[0] = '\0';
    if (!id || !*id || std::strcmp(id, "unversioned") == 0) {
        const char* bare = "ID UNVERSIONED";
        std::strncpy(text, bare, kCompactSize - 1);
        text[kCompactSize - 1] = '\0';
        return text;
    }

    append(text, n, 'I');
    append(text, n, 'D');
    append(text, n, ' ');
    const char* p = id;
    append_token(text, n, p);

    bool dirty = false;
    if (std::strncmp(p, "-dirty", 6) == 0) {
        dirty = true;
        p += 6;
    }
    if (*p == '+') {
        ++p;
        append(text, n, '+');
        append_token(text, n, p);
        if (std::strncmp(p, "-dirty", 6) == 0) dirty = true;
    }
    if (dirty) append(text, n, '*');
    text[n] = '\0';
    return text;
}

extern "C" PS3BASE_BUILD_ID_EXPORT const char* ps3base_build_id_osd(void) {
    /* A local static is initialised once, thread-safely, and the string lives
     * for the process; the returned pointer stays valid for every draw. */
    static const std::string text = ps3base_build_id_compact(PS3BASE_BUILD_ID);
    return text.c_str();
}

extern "C" void ps3base_log_build_id(void) {
    if (g_logged) return;
    g_logged = true;
    LOG_INFO("build", "id %s", PS3BASE_BUILD_ID);
}
