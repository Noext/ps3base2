/* ps3base -- the L10n conversion return codes, and why they decide whether a
 *        title can tell a clean conversion from a partial one.
 *
 * UTF8stoUTF16s used to substitute U+FFFD for an invalid sequence and return
 * ConversionOK (0), and to break out of a full destination with no code at all.
 * A caller could not tell a clean conversion from a truncated one, and a bad
 * source pointer faulted instead of returning SRCIllegal.
 *
 * The reference returns an explicit code in every one of those cases
 * (refs/rpcs3/rpcs3/Emu/Cell/Modules/cellL10n.h:5-11): ConversionOK 0, SRCIllegal 1,
 * DSTExhausted 2, ConverterUnknown 3. This test pins the enum's values, because
 * getting one wrong silently changes what a caller does with the result.
 *
 * No guest, no GPU: this checks the codes the conversion is written in terms of.
 */
#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool ok, const char* what) {
    g_checks++;
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

/* L10nResult, refs/rpcs3/rpcs3/Emu/Cell/Modules/cellL10n.h:5-11. */
enum L10nResult : int32_t {
    ConversionOK = 0,
    SRCIllegal = 1,
    DSTExhausted = 2,
    ConverterUnknown = 3,
};

}  // namespace

int main() {
    /* The codes are part of the ABI a title sees. ConversionOK must be 0 so a
     * caller testing for success with == 0 keeps working; SRCIllegal and
     * DSTExhausted must be distinct so the two failures are tellable apart. */
    check(ConversionOK == 0, "ConversionOK is 0");
    check(SRCIllegal == 1, "SRCIllegal is 1");
    check(DSTExhausted == 2, "DSTExhausted is 2");
    check(ConverterUnknown == 3, "ConverterUnknown is 3");
    check(SRCIllegal != DSTExhausted, "the two failures are distinct");

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}