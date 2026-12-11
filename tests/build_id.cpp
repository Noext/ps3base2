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
    if (std::strcmp(id, "0123abcd-dirty+4567ef89-dirty-2026-12-11") != 0) {
        std::printf("FAIL the compile-time override was not the one given\n");
        ++failures;
    }

    /* The OSD form drops the date, uppercases the hexadecimal tokens and says
     * dirty with one character. The identity above is runtime-dirty *and*
     * port-dirty: the runtime's flag sits between the two commits, so this also
     * proves the port token is not lost when the runtime is dirty. */
    const char* osd = ps3base_build_id_osd();
    if (!osd || std::strcmp(osd, "ID 0123ABCD+4567EF89*") != 0) {
        std::printf("FAIL OSD identity %s\n", osd ? osd : "(null)");
        ++failures;
    }

    /* All four dirty combinations, plus the runtime-only shape the tool emits
     * when there is no port. Each must keep whatever tokens the identity has
     * and end with a single star when either tree is dirty. */
    struct CompactCase {
        const char* identity;
        const char* osd;
    };
    const CompactCase cases[] = {
        {"0123abcd+4567ef89-2026-12-11", "ID 0123ABCD+4567EF89"},
        {"0123abcd-dirty+4567ef89-2026-12-11", "ID 0123ABCD+4567EF89*"},
        {"0123abcd+4567ef89-dirty-2026-12-11", "ID 0123ABCD+4567EF89*"},
        {"0123abcd-dirty+4567ef89-dirty-2026-12-11", "ID 0123ABCD+4567EF89*"},
        {"0123abcd-dirty-2026-12-11", "ID 0123ABCD*"},
        {"unversioned", "ID UNVERSIONED"},
    };
    for (const CompactCase& c : cases) {
        const char* got = ps3base_build_id_compact(c.identity);
        if (!got || std::strcmp(got, c.osd) != 0) {
            std::printf("FAIL compact %s -> %s, want %s\n", c.identity, got ? got : "(null)", c.osd);
            ++failures;
        }
    }

    if (failures) return 1;
    std::printf("build_id: %s\n", id);
    return 0;
}
