/* Build identity: the one string that says WHICH binary is running.
 *
 * Why this file exists (measured, 2026-12-11): a package labelled 0.8.226 was
 * found to carry the 0.8.206 DLL, and stages were assembled by hand. From then
 * on the runtime carries its own identity, logs it as the FIRST line of
 * gowa.log, and exposes it to the shell so it can be shown on screen.
 *
 * PS3BASE_BUILD_ID is defined by tools/xbox/package.sh at compile time; a build
 * made outside that script says "unversioned" instead of inventing a version. */
#include "runtime/build_id.h"
#include "runtime/log.h"

/* The export attribute is a Windows DLL concept. On Linux the symbol has to be
 * visible in the executable instead; without this the file does not compile at
 * all with gcc, which is why the first Linux build of this branch stopped here.
 * tools/xbox/package.sh still defines PS3BASE_BUILD_ID at compile time. */
#if defined(_WIN32)
#  define PS3BASE_BUILD_ID_EXPORT __declspec(dllexport)
#else
#  define PS3BASE_BUILD_ID_EXPORT __attribute__((visibility("default")))
#endif

namespace {

bool g_logged = false;

}  // namespace

extern "C" PS3BASE_BUILD_ID_EXPORT const char* ps3base_build_id(void) {
    return PS3BASE_BUILD_ID;
}

/* Log the identity once, as early as possible. Called from the UWP entry right
 * after PS3BASE_LOG_FILE points at LocalState\\gowa.log, so this is the first
 * line of that file: the deployment verifier reads it back and refuses a
 * package whose identity does not match its MANIFEST.txt. */
extern "C" void ps3base_log_build_id(void) {
    if (g_logged) return;
    g_logged = true;
    LOG_INFO("build", "id %s", PS3BASE_BUILD_ID);
}
