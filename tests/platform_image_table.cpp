/* ps3base -- the empty image table the platform tests link on PE/COFF.
 *
 * The runtime declares the generated image table weak (runtime/image.h) so a
 * unit test can link memory.cpp or codewatch.cpp without the lifted code. ELF
 * resolves that to null, and the code paths that need the table are skipped.
 *
 * PE/COFF has no weak DATA reference with the same meaning: mingw emits an
 * undefined external, and the link fails on exactly the symbols below. This
 * file is the answer for the Windows platform build -- an empty table, so a
 * reader gets "no images" (the truth for a binary with no lifted code) rather
 * than a link error that says nothing about the platform.
 *
 * It is compiled ONLY into the platform-only test binaries on Windows: the full
 * build links the real table.cpp, and on POSIX the weak declaration works.
 */
#include "runtime/image.h"

namespace image {

/* One slot, never indexed: image_count is zero, and every loop is bounded by
 * it. A zero-length array would be a compiler extension; this is not.
 *
 * `extern` is not decoration: the header declares these weak, and a namespace-
 * scope const definition without it takes internal linkage, so the object is
 * emitted and nothing links to it (measured: eight undefined references
 * stayed). */
extern const ImageEntry images[1] = {};
extern const uint32_t image_count = 0;
extern const FunctionSpan function_spans[1] = {};
extern const uint32_t function_span_count = 0;
extern const LandmarkEntry landmarks[1] = {};
extern const uint32_t landmark_count = 0;
extern const uint32_t inline_hook_sites[1] = {};
extern const uint32_t inline_hook_site_count = 0;

/* Variable imports are weak on ELF for the same reason; on PE the declaration
 * is a required definition, so an empty pair of tables is what a binary with
 * no lifted code supplies. Never indexed: import_var_count is zero. */
extern const ImportVarRef import_var_refs[1] = {};
extern const uint32_t import_var_ref_count = 0;
extern const ImportVarEntry import_vars[1] = {};
extern const uint32_t import_var_count = 0;

}  // namespace image

/* The per-image hook-flag arrays are weak for the same reason (ppu/ops.h:56):
 * a test binary that links ppu_ops.cpp without the generated table has no
 * array, and the generated code tests the flag at each hooked entry. On PE the
 * weak reference does not bind, so the platform build answers with one empty
 * array. It is never indexed: image_count is zero, so no image has a flag byte
 * to read. The type is spelled here rather than through ops.h because the
 * header's weak declaration is exactly what cannot be satisfied on Windows. */
namespace ppu {
extern uint8_t* const hook_flags[1];
uint8_t* const hook_flags[1] = {nullptr};
}  // namespace ppu
