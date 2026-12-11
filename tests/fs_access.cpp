/* ps3base -- cellFsAccess must not promise what the VFS cannot do. */
#include "runtime/fs_access.h"

#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool ok, const char* what) {
    g_checks++;
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

}  // namespace

int main() {
    using namespace fsaccess;

    /* THE REGRESSION: a missing file must not answer OK. */
    check(answer(false, 0) == kEnoent, "a missing file is ENOENT for F_OK");
    check(answer(false, kRead) == kEnoent, "a missing file is ENOENT for R_OK");
    check(answer(false, kWrite) == kEnoent, "a missing file is ENOENT for W_OK, not EACCES");

    /* An existing file: read and execute are fine, write is refused. */
    check(answer(true, 0) == kOk, "an existing file passes F_OK");
    check(answer(true, kRead) == kOk, "an existing file passes R_OK");
    check(answer(true, kExecute) == kOk, "an existing file passes X_OK");
    check(answer(true, kWrite) == kEacces, "an existing file refuses W_OK on a read-only VFS");
    check(answer(true, kRead | kWrite) == kEacces, "R_OK|W_OK is refused because of the write bit");
    check(answer(true, kRead | kExecute) == kOk, "R_OK|X_OK passes");

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}