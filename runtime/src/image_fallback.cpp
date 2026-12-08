/* ps3base -- empty tables for the optional image data a lift may not carry.
 *
 * The generated table.cpp defines the images, the imports, the exports and the
 * functions. Landmarks, function spans and inline-hook sites were added later,
 * and a lift made before them does not define them at all.
 *
 * On ELF the declarations in image.h are weak, so such a reference resolves to
 * null and every reader is bounded by the matching count (zero). PE/COFF has no
 * weak data reference with that meaning (see image.h), so the runtime supplies
 * empty tables instead.
 *
 * A lift can carry SOME of the three and not the others -- measured on Minecraft:
 * its table has landmarks and function_spans but no inline_hook_sites. So each
 * table is guarded by the flag CMake sets when it FINDS that symbol in the
 * generated table, and only the missing ones are defined here. Defining all
 * three unconditionally fails the link with 'multiple definition' as soon as a
 * lift carries one of them.
 *
 * The arrays have one slot and are never indexed: every loop is bounded by the
 * count, which is zero.
 */
#include "runtime/image.h"

namespace image {

#if !defined(PS3BASE_HAS_LANDMARKS)
extern const LandmarkEntry landmarks[1] = {};
extern const uint32_t landmark_count = 0;
#endif

#if !defined(PS3BASE_HAS_FUNCTION_SPANS)
extern const FunctionSpan function_spans[1] = {};
extern const uint32_t function_span_count = 0;
#endif

#if !defined(PS3BASE_HAS_INLINE_HOOK_SITES)
extern const uint32_t inline_hook_sites[1] = {};
extern const uint32_t inline_hook_site_count = 0;
#endif

}  // namespace image
