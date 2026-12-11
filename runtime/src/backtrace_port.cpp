#include "runtime/backtrace_port.h"

#if defined(__wasm__) || defined(__EMSCRIPTEN__)
namespace backtrace_port {
int capture(void** pcs, int depth) {
    /* No stack walking in wasm. Zero frames is a truthful answer: callers log
     * that they have no trace rather than a fabricated one. */
    (void)pcs;
    (void)depth;
    return 0;
}
}  // namespace backtrace_port
#elif defined(_WIN32)
/* CaptureStackBackTrace, not execinfo: same contract as glibc backtrace(3) --
 * the frames start at capture() itself, which is why every caller here skips
 * index 0 -- and no dependency beyond kernel32. A console build has no
 * dbghelp, and a stack of raw PCs is what the diagnostic actually reads. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace backtrace_port {
int capture(void** pcs, int depth) {
    if (!pcs || depth <= 0) return 0;
    return static_cast<int>(CaptureStackBackTrace(0, static_cast<DWORD>(depth), pcs, nullptr));
}
}  // namespace backtrace_port
#else
#include <execinfo.h>

namespace backtrace_port {
int capture(void** pcs, int depth) { return ::backtrace(pcs, depth); }
}  // namespace backtrace_port
#endif