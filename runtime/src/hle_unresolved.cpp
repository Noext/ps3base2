/* ps3base -- the import dispatcher's last branch: no lifted export, no HLE
 * handler, so nothing in this runtime can answer what the console answers.
 *
 * ---------------------------------------------------------------------------
 * 1. The code, and why it is CELL_ENOSYS and not 0x8001003F
 * ---------------------------------------------------------------------------
 *   CELL_ENOSYS is 0x80010003, "The feature is not yet implemented"
 *   (refs/rpcs3/rpcs3/Emu/Cell/ErrorCodes.h:106; the same value this tree
 *   already carries at runtime/include/runtime/kernel.h:14). An import nobody
 *   implemented is exactly that case, and it is the code the syscall half of
 *   this same dispatcher returns for a number nobody implemented
 *   (runtime/src/ppu_runtime.cpp:1101-1112). One dispatcher, one meaning.
 *
 *   0x8001003F is NOT a Sony code. The console's enumeration stops at
 *   CELL_ENOLICENT = 0x8001003E (ErrorCodes.h:165), so 0x8001003F is one past
 *   the last member and names nothing. The second copy of that table on this
 *   machine says the same: refs/ps3recomp/include/ps3emu/error_codes.h defines
 *   CELL_ENOSYS = 0x80010003 (:21) and stops its 0x800100xx range at
 *   CELL_ENOLICENT = 0x8001003E (:79) -- 127 CELL_ names, none of them
 *   0x8001003F. It is the predecessor's sentinel:
 *   refs/ps3recomp/runtime/ppu/ppu_hle.cpp:187-211 is where it comes from:
 *   ps3_hle_unresolved() declares `enum { CELL_ERROR_ERROR = (int)0x8001003Fu };
 *   // generic CELL failure`, then -- by default -- fakes CELL_OK (gpr[3] = 0,
 *   :204-211) and only returns the sentinel when PS3_HLE_UNRESOLVED=fail. So
 *   0x8001003F is the predecessor's "fail instead of faking" marker, not an
 *   answer the console gives; and the same function documents why a fake
 *   CELL_OK is wrong ("to find load-bearing ones"). A sentinel
 *   that means "anything" reads downstream as a licence, a busy lock or a bad
 *   disc depending on which enum the caller consults, because 0x8001003F is
 *   not in any of them.
 *
 *   What the console does in this situation is not a runtime question: an
 *   import that cannot be resolved is a load-time linkage failure, so no Sony
 *   error code describes a function that ran and returned it. There is
 *   therefore no console code to copy, and the choice is between the generic
 *   "not implemented" of the SDK and an invented value. RPCS3's own answer to
 *   the same case is a logging stub: an unresolved import is patched to
 *   ppu_function_manager's "unregistered" entry (Emu/Cell/PPUModule.cpp:1034),
 *   which writes gpr[3] = 0 and logs "Unregistered function called"
 *   (Emu/Cell/PPUFunction.cpp:1963-1969). That is the fabricated success
 *   D-002 forbids (docs/decisions.md:23), so it is not copied either.
 *
 * ---------------------------------------------------------------------------
 * 2. Once per import slot, and counted
 * ---------------------------------------------------------------------------
 *   A title can call an import it never resolved at 60 Hz; a line per call
 *   buries the diagnosis. The line is written once per ImportSlot, the same
 *   rule the syscall branch applies with lv2::g_warned (:1101), and each line
 *   carries its ordinal, so `grep '-> CELL_ENOSYS' | wc -l` and
 *   hle::unresolved_import_count() are the same number by construction.
 *
 *   The arguments are labelled r3_in/r4_in: in the old line "r3=0x…" was the
 *   CALLER's first argument, not the answer, which is the kind of ambiguity
 *   that gets a log read backwards (docs/conformite/audit/resolve-fallback.md
 *   :1.2). The answer is 0x80010003 by name, so it cannot be mistaken for it.
 *
 * Nothing here writes guest memory and nothing here returns 0: the failure is
 * the answer, and it is delivered where the caller reads it.
 */
#include "runtime/hle.h"

#include "runtime/kernel.h"
#include "runtime/log.h"

#include <atomic>
#include <cstdint>

namespace hle {

namespace {

/* Distinct import slots sent to CELL_ENOSYS. Relaxed: it is a counter, not a
 * synchronisation point, and the log line ordering is the log's business. */
std::atomic<uint32_t> g_unresolved{0};

}

int32_t unresolved_import(std::atomic<bool>& warned, const char* module, const char* name,
                          uint32_t nid, uint32_t lr, uint64_t arg3, uint64_t arg4) {
    const int32_t code = static_cast<int32_t>(lv2::CELL_ENOSYS);
    if (!warned.exchange(true, std::memory_order_relaxed)) {
        const uint32_t n = g_unresolved.fetch_add(1, std::memory_order_relaxed) + 1;
        LOG_WARN("import",
                 "unimplemented %s::%s (0x%08x) -> CELL_ENOSYS 0x%08x, lr=0x%08x, r3_in=0x%llx r4_in=0x%llx, unresolved #%u",
                 module, name && *name ? name : "?", nid,
                 static_cast<uint32_t>(code), lr,
                 static_cast<unsigned long long>(arg3),
                 static_cast<unsigned long long>(arg4), n);
    }
    return code;
}

uint32_t unresolved_import_count() {
    return g_unresolved.load(std::memory_order_relaxed);
}

void unresolved_import_report(const char* where) {
    const uint32_t n = unresolved_import_count();
    if (!n) {
        LOG_INFO("import", "at %s: no import reached CELL_ENOSYS", where);
        return;
    }
    /* WARN because each of these is a gap the title ran into, and the count is
     * the size of the gap, not a crash: a title that ignores the error and
     * falls back runs on. */
    LOG_WARN("import", "at %s: %u import(s) answered CELL_ENOSYS -- no lifted export and no handler",
             where, n);
}

}  // namespace hle
