#pragma once

/* What a linker installs for an export, and what a call stub may do with it.
 *
 * This is the one place that knows the difference between an exported function
 * and an exported variable (runtime/image.h, ExportKind). Everything else reads
 * the result:
 *
 *   function -> ld32(base, opd)   the code address; the second word is the TOC
 *   variable -> opd               the address of the data; never dereferenced
 *   tls      -> CELL_ENOSYS       no fixed address to link
 *   unknown  -> CELL_ENOSYS       the lifter could not classify it
 *
 * The variable case is what a data import needs: the value written into the
 * importing image's ref list is the provider's `opd` -- which the lifter has
 * already resolved to image base + offset (libdmuxpamf: 0x10000000 + 0xb8d8 =
 * 0x1000b8d8). The runtime does not relocate it; the images are placed at the
 * VAs the table was generated for, exactly like a function's OPD.
 *
 * `callable` is a separate answer on purpose. A variable HAS a link value (its
 * address) but is NOT callable, and the call path must refuse it by name rather
 * than transfer control to the first word of the object.
 */

#include "ppu/ops.h"
#include "runtime/image.h"
#include "runtime/kernel.h"
#include "runtime/log.h"

#include <cstdint>

namespace ppu {

inline const char* export_kind_name(image::ExportKind kind) {
    switch (kind) {
    case image::kExportFunction: return "function";
    case image::kExportVariable: return "variable";
    case image::kExportTls: return "tls-variable";
    default: return "unknown";
    }
}

struct ExportLink {
    /* Code address for a function, data address for a variable, 0 when the
     * kind has no linkable address. */
    uint32_t value = 0;
    /* 0 when `value` is meaningful, otherwise the error the caller returns. */
    int32_t status = lv2::CELL_OK;
    /* True only for a function: `value` is then a guest code address. */
    bool callable = false;
};

/* Resolve one export entry.
 *
 * `base` is the guest memory base the loader uses; the function case reads the
 * OPD through it. A variable case does no read at all, which is the point: on
 * the measured firmware the read succeeds and is wrong. */
inline ExportLink link_export(const image::ExportEntry& e, uint8_t* base) {
    ExportLink link;
    const image::ExportKind kind = static_cast<image::ExportKind>(e.kind);
    switch (kind) {
    case image::kExportFunction:
        link.value = ld32(base, e.opd);
        link.callable = true;
        break;
    case image::kExportVariable:
        link.value = e.opd;
        break;
    default:
        link.status = lv2::CELL_ENOSYS;
        LOG_WARN("import", "export %s::%s (0x%08x) has kind %s: no linkable address -> CELL_ENOSYS",
                 e.module ? e.module : "?",
                 (e.name && *e.name) ? e.name : "?",
                 e.nid, export_kind_name(kind));
        break;
    }
    return link;
}

}
