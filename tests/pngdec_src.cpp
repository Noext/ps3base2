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
int g_checks = 0;   /* counted, never written by hand: a hand-maintained total drifts */

void check(bool ok, const char* what) {
    g_checks++;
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

    /* CellPngDecThreadInParam: the offsets the allocator path reads must be inside it. */
    check(pngdec::kThreadInParamBytes == pngdec::kFreeArgOffset + pngdec::kThreadInParamWidth,
          "kThreadInParamBytes covers the last declared field");
    check(pngdec::kMallocFuncOffset + 4 <= pngdec::kThreadInParamBytes,
          "cbCtrlMallocFunc is inside the structure");
    check(pngdec::kMallocArgOffset + 4 <= pngdec::kThreadInParamBytes,
          "cbCtrlMallocArg is inside the structure");
    check(!pngdec::thread_in_fits(pngdec::kThreadInParamBytes - 1), "thread-in one byte short is refused");
    check(pngdec::thread_in_fits(pngdec::kThreadInParamBytes), "thread-in exactly kThreadInParamBytes is accepted");

    /* Boundaries: one byte short is not enough, exactly enough is. */
    check(!pngdec::src_fits(0), "a zero-byte mapping is refused");
    check(!pngdec::src_fits(pngdec::kSrcBytes - 1), "one byte short is refused");
    check(pngdec::src_fits(pngdec::kSrcBytes), "exactly kSrcBytes is accepted");
    check(pngdec::src_fits(pngdec::kSrcBytes + 4), "a larger mapping is accepted");

    if (g_failures) {
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}