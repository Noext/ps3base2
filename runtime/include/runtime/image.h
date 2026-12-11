#pragma once

#include "ppu/context.h"

namespace image {

struct FuncEntry {
    uint32_t addr;
    ppu::Func fn;
};

/* A landmark: an address a report must be able to name, generated at lift time
 * from a seed written as (image, offset).
 *
 * The seed FORM is what makes this stable. An absolute seed is resolved once and
 * goes stale on the next relayout; "liblv2+0xc7e8" is resolved by the lifter
 * against the base it actually gave liblv2, so the same landmark survives every
 * move of the module band.
 *
 * `entry` is the entry of the lifted function that CONTAINS this address, which
 * is the difference between "0x3000c7e8 (not lifted)" and
 * "liblv2 spurs-abort-tail+0x58". The byte is not a function entry: it is the
 * return address of the call at f_3000c790+0x54, and only the span says so.
 */
struct LandmarkEntry {
    const char* image;
    const char* label;
    /* The specification name the module exports for the function that contains
     * this address, or "" when it exports none. Kept beside the entry address
     * because the two answer different questions: the symbol is Sony's name for
     * the function, f_XXXX is the lifter's. */
    const char* symbol;
    uint32_t addr;
    uint32_t entry;
    uint32_t offset;
};

/* One lifted function's instruction range: [lo, hi] inclusive, and the image
 * that owns it.
 *
 * The dispatch table is keyed by entry, so "is there lifted code at this PC"
 * was false for every byte that was not a function's first instruction --
 * including the return address of every call. That is what produced
 * "lr=0x3000c7e8 (not lifted)" for a PC inside a lifted, running function.
 * The interval is what makes the question answerable.
 */
struct FunctionSpan {
    uint32_t lo;
    uint32_t hi;
    uint32_t entry;
    uint32_t image;
};

struct ImportEntry {
    const char* module;
    uint32_t nid;
    const char* name;
    uint32_t image;
};

/* What an export's `opd` field means.
 *
 * A function export is an OPD descriptor: `opd` is the address of an {code, toc}
 * pair and the linker must read the first word to reach the code. A variable
 * export's `opd` IS the address of the data; dereferencing it reads the first
 * four bytes of the object as if they were a code pointer.
 *
 * Measured on libdmuxpamf: g_cell_dmux_core_ops_pamf is exported at 0x1000b8d8
 * and its first word is 0x1000ba20 -- another OPD inside .data. So ld32(opd)
 * "works" and calls a real lifted function with the wrong signature. That is
 * the false success the kind exists to refuse (docs/conformite/audit/
 * data-import-lifter.md, risk R7).
 *
 * The lifter classifies from the export table's num_func/num_var split: the
 * first num_func entries are functions, the next num_var are data, the rest are
 * TLS. The value is emitted only for non-functions, so every table generated
 * before this field existed still compiles and still means "function" for its
 * 1457 entries. */
enum ExportKind : uint8_t {
    kExportFunction = 0,
    kExportVariable = 1,
    kExportTls = 2,
    kExportUnknown = 3,
};

struct ExportEntry {
    const char* module;
    uint32_t nid;
    const char* name;
    uint32_t image;
    uint32_t opd;
    /* Last on purpose: an aggregate without it is a function, which is what
     * every table written before the lifter emitted the field is. Placed after
     * `nid` it would occupy existing padding and keep sizeof at 32, but it would
     * then need a value in all 1457 lines of every generated table -- a diff
     * that says nothing. Here the table diff is exactly the variable lines. */
    uint8_t kind;
};

/* One entry of a variable import's ref list. `type` is RPCS3's ppu_patch_refs
 * encoding: 1 = 32-bit address, 4 = 16-bit low half, 6 = 16-bit high half,
 * 57 = 16-bit TOC-relative. `addr` is the guest address to patch and `addend`
 * is added to the provider's address before the write. */
struct ImportVarRef {
    uint32_t type;
    uint32_t addr;
    uint32_t addend;
};

/* A variable import as the lifter emits it: (module, VNID) plus the refs that
 * must receive the provider's data address. `image` is the IMPORTING image. */
struct ImportVarEntry {
    const char* module;
    uint32_t vnid;
    const char* name;
    uint32_t image;
    uint32_t ref_first;
    uint32_t ref_count;
};

struct ImageEntry {
    const char* name;
    const char* file;
    bool prx;
    uint32_t text_lo;
    uint32_t text_hi;
    uint32_t toc;
    uint32_t entry;
};

/* Weak: the unit-test executables link runtime/src/memory.cpp (for the
 * allocator) without the generated table.cpp, and a strong symbol there would
 * fail the link. The real binaries always provide both.
 *
 * PE/COFF has no weak DATA reference with this meaning. mingw emits the
 * reference, marks the definition a COFF weak external, and the linker still
 * refuses to bind a `.refptr` to it -- measured: eight undefined references in
 * the Windows platform build. So on Windows the table is a REQUIRED definition
 * instead, and a binary with no lift supplies an impossible-to-get-wrong empty
 * one (tests/platform_image_table.cpp). Nothing changes on ELF. */
#if defined(_WIN32)
#define PS3BASE_WEAK_TABLE
#else
#define PS3BASE_WEAK_TABLE __attribute__((weak))
#endif

extern const ImageEntry images[] PS3BASE_WEAK_TABLE;
extern const uint32_t image_count PS3BASE_WEAK_TABLE;
extern const FuncEntry functions[];
extern const uint32_t function_count;

/* Weak for the same reason images[] is: a unit-test executable links the runtime
 * for one subsystem and provides no landmark table. */
extern const LandmarkEntry landmarks[] PS3BASE_WEAK_TABLE;
extern const uint32_t landmark_count PS3BASE_WEAK_TABLE;

/* Weak for the same reason images[] is: a generated table from a lift that the
 * landmark/span support predates links this file with no span table at all, and
 * a strong undefined symbol would break that link rather than degrade. */
extern const FunctionSpan function_spans[] PS3BASE_WEAK_TABLE;
extern const uint32_t function_span_count PS3BASE_WEAK_TABLE;

/* Guest addresses that got an inline hook emitted before an instruction. The
 * emitter can now place a flag test before any instruction, so these ARE
 * reachable, and set_hook_flag() must accept them even though they are not
 * function entries. Empty (and the pointer null) on a tree lifted before
 * inline hooks existed. */
extern const uint32_t inline_hook_sites[] PS3BASE_WEAK_TABLE;
extern const uint32_t inline_hook_site_count PS3BASE_WEAK_TABLE;
extern const ImportEntry imports[];
extern const uint32_t import_count;
extern const ExportEntry exports[];
extern const uint32_t export_count;

/* Variable imports. Weak for the same reason as images[]: a table from a lift
 * that predates data imports has neither array, and the loader pass must
 * degrade to a no-op rather than fail the link. On PE, where this macro is
 * empty, the empty pair lives in tests/platform_image_table.cpp. */
extern const ImportVarRef import_var_refs[] PS3BASE_WEAK_TABLE;
extern const ImportVarEntry import_vars[] PS3BASE_WEAK_TABLE;
extern const uint32_t import_var_count PS3BASE_WEAK_TABLE;
extern const uint32_t import_var_ref_count PS3BASE_WEAK_TABLE;

}
