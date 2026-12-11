/* build_id: the binary can name itself.
 *
 * The failure this guards is a stage built from stale objects and shipped under
 * a version nobody can check. The runtime now carries the identity and exposes
 * it with ps3base_build_id(); this test builds that file with a known identity
 * and refuses a mismatch between the macro and the accessor.
 *
 * Self-contained: no generated table, no guest memory. It links log.cpp and
 * host.cpp only because ps3base_log_build_id() logs the same string.
 */
#include "runtime/build_id.h"

#include <cstdio>
#include <cstring>

int main() {
    int failures = 0;
    const char* id = ps3base_build_id();

    if (!id || !*id) {
        std::printf("FAIL accessor returned an empty identity\n");
        return 1;
    }
    if (std::strcmp(id, PS3BASE_BUILD_ID) != 0) {
        std::printf("FAIL accessor %s != macro %s\n", id, PS3BASE_BUILD_ID);
        ++failures;
    }
    if (std::strcmp(id, "0123abcd+4567ef89-dirty-2026-12-11") != 0) {
        std::printf("FAIL the compile-time override was not the one given\n");
        ++failures;
    }

    /* The OSD form drops the date, uppercases the hexadecimal tokens and says
     * dirty with one character. */
    const char* osd = ps3base_build_id_osd();
    if (!osd || std::strcmp(osd, "ID 0123ABCD+4567EF89*") != 0) {
        std::printf("FAIL OSD identity %s\n", osd ? osd : "(null)");
        ++failures;
    }

    if (failures) return 1;
    std::printf("build_id: %s\n", id);
    return 0;
}
