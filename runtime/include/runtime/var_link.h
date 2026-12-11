/* The ref patching a variable import needs, separated from the loader.
 *
 * A PRX that imports a VARIABLE carries, next to the import entry, a list of
 * refs {type, addr, addend} that the loader must patch with the address of the
 * provider's object (ppu_patch_refs in the reference). Only the first form is
 * measured: on the 4.91 firmware all 59 refs of the 142 decrypted modules are
 * type 1, a 32-bit word in a writable file-backed segment.
 *
 * The 16-bit forms exist in the format (4 low half, 6 high half, 57 TOC
 * relative) and are implemented here because a PRX from another firmware may
 * use them, but they are NOT measured on this machine and the code says so:
 * a wrong half written silently would corrupt the importer's immediate field,
 * which is the failure this whole file exists to avoid.
 *
 * Separated so a test can drive it: ppu_runtime.cpp is one translation unit
 * with the dispatch table, and a test that links it drags in the world.
 */
#pragma once

#include <cstdint>

namespace var_link {

enum class Outcome {
    Written,          /* the ref now holds the provider's address */
    RefusedUnmapped,  /* the ref address is not guest memory: nothing written */
    RefusedType,      /* the ref type is not one this runtime patches */
};

struct Result {
    Outcome outcome;
    uint32_t bytes;   /* 4 or 2 when Written, 0 otherwise */
};

/* Patch ONE ref with `value` (the provider's data address). `toc` is the
 * importing image's TOC, needed by the type-57 form. Writes through pgw so a
 * reservation on the word is invalidated, exactly as the function path does. */
Result apply(uint32_t type, uint32_t addr, uint32_t value, uint32_t toc);

/* The type list this runtime knows, as text for a log line. */
const char* known_types();

}  // namespace var_link
