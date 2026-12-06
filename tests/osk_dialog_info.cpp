/* ps3base -- CellOskDialogInputFieldInfo's extent, driven as a decision. */
#include "runtime/osk_dialog_info.h"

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
    check(oskfmt::kInputFieldInfoBytes == oskfmt::kLimitLengthOffset + oskfmt::kFieldWidth,
          "kInputFieldInfoBytes covers the last declared field");
    check(oskfmt::kMessageOffset + 4 <= oskfmt::kInputFieldInfoBytes, "message is inside the structure");
    check(oskfmt::kInitTextOffset + 4 <= oskfmt::kInputFieldInfoBytes, "init_text is inside the structure");
    check(oskfmt::kLimitLengthOffset + 4 <= oskfmt::kInputFieldInfoBytes, "limit_length is inside the structure");

    check(!oskfmt::input_field_fits(0), "a zero-byte mapping is refused");
    check(!oskfmt::input_field_fits(oskfmt::kInputFieldInfoBytes - 1), "one byte short is refused");
    check(oskfmt::input_field_fits(oskfmt::kInputFieldInfoBytes), "exactly kInputFieldInfoBytes is accepted");
    check(oskfmt::input_field_fits(oskfmt::kInputFieldInfoBytes + 8), "a larger mapping is accepted");

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}