/* ps3base -- CellPngDecSrc's extent, driven as a decision.
 *
 * read_src_bytes used to spell 28 inline. A size written at a call site cannot be
 * tested: change it, and nothing fails. This pins the layout decisions and checks them
 * against the offsets the code actually reads. */
#include "runtime/pngdec_src.h"

#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

}  // namespace

int main() {
    /* The structure must cover the last field it declares. */
    check(pngdec::kSrcBytes == pngdec::kStreamSizeOffset + pngdec::kStreamSizeWidth,
          "kSrcBytes covers the last declared field");

    /* And the buffer-form offsets the reader uses must be inside it. */
    check(pngdec::kStreamPtrOffset + 4 <= pngdec::kSrcBytes, "streamPtr is inside the structure");
    check(pngdec::kStreamSizeOffset + 4 <= pngdec::kSrcBytes, "streamSize is inside the structure");

    /* Boundaries: one byte short is not enough, exactly enough is. */
    check(!pngdec::src_fits(0), "a zero-byte mapping is refused");
    check(!pngdec::src_fits(pngdec::kSrcBytes - 1), "one byte short is refused");
    check(pngdec::src_fits(pngdec::kSrcBytes), "exactly kSrcBytes is accepted");
    check(pngdec::src_fits(pngdec::kSrcBytes + 4), "a larger mapping is accepted");

    if (g_failures) {
        std::printf("FAILED %d checks\n", g_failures);
        return 1;
    }
    std::printf("ok: 7 checks\n");
    return 0;
}