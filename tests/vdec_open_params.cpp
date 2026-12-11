/* ps3base -- the extents cellVdecOpen needs from its caller. */
#include "runtime/vdec_open_params.h"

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
    check(vdecopen::kResBytes == vdecopen::kResPriorityOffset + 4, "kResBytes covers priority");
    check(vdecopen::kCbBytes == vdecopen::kCbArgOffset + 4, "kCbBytes covers cb_arg");

    check(vdecopen::kResMemAddrOffset + 4 <= vdecopen::kResBytes, "mem_addr is inside res");
    check(vdecopen::kResMemSizeOffset + 4 <= vdecopen::kResBytes, "mem_size is inside res");
    check(vdecopen::kCbFuncOffset + 4 <= vdecopen::kCbBytes, "cb_func is inside cb");

    /* The case that used to overrun: a pointer sized for the first word only. */
    check(!vdecopen::resource_fits(4), "a four-byte res is refused");
    check(!vdecopen::callback_fits(4), "a four-byte cb is refused");
    check(!vdecopen::resource_fits(vdecopen::kResBytes - 1), "res one byte short is refused");
    check(vdecopen::resource_fits(vdecopen::kResBytes), "res exactly kResBytes is accepted");
    check(vdecopen::callback_fits(vdecopen::kCbBytes), "cb exactly kCbBytes is accepted");

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}