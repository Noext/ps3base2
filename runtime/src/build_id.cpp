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

/* The full identity is <commit>[-dirty][+<port>[-dirty]]-<date>: the two
 * commit tokens are hexadecimal, so '-' ends the first token and '+' starts the
 * port's. Keep at most eight characters of each, as the tool emits. */
std::string compact_identity(const char* id) {
    if (!*id || std::strcmp(id, "unversioned") == 0) return "ID UNVERSIONED";

    char text[40] = {};
    size_t n = 0;
    text[n++] = 'I';
    text[n++] = 'D';
    text[n++] = ' ';
    const char* p = id;
    size_t k = 0;
    while (*p && *p != '-' && *p != '+' && k < 8 && n + 1 < sizeof text) {
        text[n++] = char(std::toupper(static_cast<unsigned char>(*p++)));
        ++k;
    }
    if (*p == '+') {
        if (n + 1 < sizeof text) text[n++] = '+';
        ++p;
        k = 0;
        while (*p && *p != '-' && *p != '+' && k < 8 && n + 1 < sizeof text) {
            text[n++] = char(std::toupper(static_cast<unsigned char>(*p++)));
            ++k;
        }
    }
    if (std::strstr(id, "dirty") && n + 1 < sizeof text) text[n++] = '*';
    return text;
}

}

extern "C" PS3BASE_BUILD_ID_EXPORT const char* ps3base_build_id(void) {
    return PS3BASE_BUILD_ID;
}

extern "C" PS3BASE_BUILD_ID_EXPORT const char* ps3base_build_id_osd(void) {
    /* A local static is initialised once, thread-safely, and the string lives
     * for the process; the returned pointer stays valid for every draw. */
    static const std::string text = compact_identity(PS3BASE_BUILD_ID);
    return text.c_str();
}

extern "C" void ps3base_log_build_id(void) {
    if (g_logged) return;
    g_logged = true;
    LOG_INFO("build", "id %s", PS3BASE_BUILD_ID);
}
