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

namespace {

bool g_logged = false;

}  // namespace

extern "C" __declspec(dllexport) const char* ps3base_build_id(void) {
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
