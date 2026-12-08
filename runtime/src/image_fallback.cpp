/* ps3base -- empty tables for the optional image data a lift may not carry.
 *
 * The generated table.cpp defines the images, the imports, the exports and the
 * functions. Landmarks, function spans and inline-hook sites were added later,
 * and a lift made before them does not define them at all.
 *
 * On ELF the declarations in image.h are weak, so such a reference resolves to
 * null and every reader is bounded by the matching count (zero). PE/COFF has no
 * weak data reference with that meaning (see image.h), so the runtime supplies
 * empty tables instead. CMake looks for the symbols in the generated table and
 * compiles THIS FILE ONLY when they are missing: a fresh lift keeps its own
 * definitions and this one is never linked.
 *
 * The arrays have one slot and are never indexed: every loop is bounded by the
 * count, which is zero.
 */
#include "runtime/image.h"

namespace image {

extern const LandmarkEntry landmarks[1] = {};
extern const uint32_t landmark_count = 0;
extern const FunctionSpan function_spans[1] = {};
extern const uint32_t function_span_count = 0;
extern const uint32_t inline_hook_sites[1] = {};
extern const uint32_t inline_hook_site_count = 0;

}  // namespace image
