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
 * ---------------------------------------------------------------------------
 * 3. Why the module is absent: a table, not 24 refusal handlers
 * ---------------------------------------------------------------------------
 *   "unimplemented cellHttp::cellHttpInit" says where the title fell, not what
 *   to do about it, and the answer differs per module: libhttp is a PRX that is
 *   already decrypted and should be LLE (docs/conformite/scan/http-decision.md
 *   :8-21), sys_net's missing names are libnet exports and not lv2 syscalls
 *   (docs/conformite/scan/sysnet-resolution.md:6-9), cellAdec is a dispatcher
 *   whose codec core lives in another PRX that is not decrypted
 *   (docs/conformite/scan/adec-justification.md:14-22), and cxml has no header
 *   anywhere in refs (docs/conformite/scan/cxml-sources.md:19-27). Writing an
 *   HLE handler that returns an error would answer none of that.
 *
 *   So the census carries the reason: kAbsentModules holds one short line per
 *   known-absent module, the log line ends with it, and the exit summary groups
 *   by module so a run says "these are the modules to lift, and why". The list
 *   is documentation in code and goes stale; every entry cites the scan that
 *   decided it, and a module that is not in the table gets a line with no
 *   reason rather than an invented one.
 *
 * Nothing here writes guest memory and nothing here returns 0: the failure is
 * the answer, and it is delivered where the caller reads it.
 */
#include "runtime/hle.h"

#include "runtime/kernel.h"
#include "runtime/log.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>

namespace hle {

namespace {

/* Known-absent modules and what lifting them would take. Kept to one line: it
 * is printed inside a log line and inside the exit summary, and a paragraph
 * there reads as a crash. The citation is in the comment above each group. */
struct AbsentModule {
    const char* module;
    const char* why;
};

constexpr AbsentModule kAbsentModules[] = {
    /* libhttp.prx carries both: 181 cellHttp exports + 20 cellHttpUtil, all
     * pointing into its own text, and the transport is inside the PRX rather
     * than in an HLE layer (docs/conformite/scan/http-decision.md:8-21,36-52). */
    {"cellHttp", "libhttp.prx not in this port's files.firmware; 181 exports, the transport is in the PRX"},
    {"cellHttpUtil", "libhttp.prx not loaded (LLE); 20 exports in the same PRX as cellHttp"},
    /* libssl.prx: 114 exports, the firmware's own OpenSSL, which libhttp imports
     * (docs/conformite/scan/http-decision.md:14-18,46-52). */
    {"cellSsl", "libssl.prx not in this port's files.firmware; 114 exports, the firmware's OpenSSL"},
    /* libsail.prx: 137 exports, and it needs cellPamf, cellDmux and cellVdec
     * before it can run (docs/conformite/scan/sail-decision.md:1-10,20-30). */
    {"cellSail", "libsail.prx absent; needs 48 imports (cellPamf 16 HLE, 21 blocked on data imports)"},
    /* socket/bind/connect are exports of libnet.sprx, not lv2 syscalls; the
     * dispatcher cannot answer them and the title never loaded libnet
     * (docs/conformite/scan/sysnet-resolution.md:6-9). */
    {"sys_net", "libnet.prx not loaded: these are libnet exports, not lv2 syscalls"},
    /* libadec.prx imports the codec's CellAdecCoreOps table as a variable; the
     * decoder itself is libcelpdec for the title measured
     * (docs/conformite/scan/adec-justification.md:14-22). */
    {"cellAdec", "libadec.prx is a dispatcher without a core; the core is in lib<codec>dec, not decrypted"},
    /* CELP encoder: dev_flash/external/libcelpenc.sprx, still SCE-encrypted, so
     * there is no export table to lift (docs/conformite/scan/adec-impl.md:230). */
    {"cellCelpEnc", "libcelpenc.sprx (dev_flash/external) not decrypted; nothing to lift yet"},
    /* cxml is a C++ interface under cellSysutil; no header exists in any of the
     * 28 refs, so names, sizes and error codes cannot be cited
     * (docs/conformite/scan/cxml-sources.md:19-27). */
    {"cxml", "cxml is C++ in cellSysutil; no header in refs, names and sizes unverifiable"},
    {"cellFont", "no import in our four games; 283 functions, liftable (libfont 85, libfontFT 43, libfreetype 155)"},
};

constexpr size_t kAbsentModuleCount = sizeof(kAbsentModules) / sizeof(kAbsentModules[0]);

const char* reason_for(const char* module) {
    if (!module) return nullptr;
    for (const AbsentModule& entry : kAbsentModules) {
        if (std::strcmp(entry.module, module) == 0) return entry.why;
    }
    return nullptr;
}

/* Distinct import slots sent to CELL_ENOSYS. Relaxed: it is a counter, not a
 * synchronisation point, and the log line ordering is the log's business. */
std::atomic<uint32_t> g_unresolved{0};

/* Per-module tally for the exit summary: which modules make up the count, so
 * the census names the work instead of only sizing it. The module pointer is
 * the dispatcher's own import-table string (ppu_runtime.cpp), which lives as
 * long as the process, so storing the pointer is safe; the comparison is by
 * content because two tables may spell the same module twice. */
struct ModuleTally {
    const char* module;
    uint32_t count;
};

constexpr size_t kMaxTally = 32;
ModuleTally g_tally[kMaxTally]{};
size_t g_tally_used = 0;
uint32_t g_tally_lost = 0;
std::mutex g_tally_lock;

void tally_module(const char* module) {
    std::lock_guard<std::mutex> lk(g_tally_lock);
    for (size_t i = 0; i < g_tally_used; ++i) {
        if (std::strcmp(g_tally[i].module, module) == 0) {
            ++g_tally[i].count;
            return;
        }
    }
    if (g_tally_used < kMaxTally) {
        g_tally[g_tally_used].module = module;
        g_tally[g_tally_used].count = 1;
        ++g_tally_used;
        return;
    }
    /* The table is a diagnostic bound, not a data structure: dropping the group
     * is acceptable, dropping it silently is not, so the summary says so. */
    ++g_tally_lost;
}

}  // namespace

const char* unresolved_reason(const char* module) { return reason_for(module); }

int32_t unresolved_import(std::atomic<bool>& warned, const char* module, const char* name,
                          uint32_t nid, uint32_t lr, uint64_t arg3, uint64_t arg4) {
    const int32_t code = static_cast<int32_t>(lv2::CELL_ENOSYS);
    if (!warned.exchange(true, std::memory_order_relaxed)) {
        const uint32_t n = g_unresolved.fetch_add(1, std::memory_order_relaxed) + 1;
        const char* mod = module ? module : "?";
        const char* why = reason_for(mod);
        tally_module(mod);
        /* One format string for both cases: a known module appends its reason,
         * an unknown one ends at the ordinal and claims nothing. */
        LOG_WARN("import",
                 "unimplemented %s::%s (0x%08x) -> CELL_ENOSYS 0x%08x, lr=0x%08x, r3_in=0x%llx r4_in=0x%llx, unresolved #%u%s%s",
                 mod, name && *name ? name : "?", nid,
                 static_cast<uint32_t>(code), lr,
                 static_cast<unsigned long long>(arg3),
                 static_cast<unsigned long long>(arg4), n,
                 why ? ", reason: " : "", why ? why : "");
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

    /* The count by module, with the reason from the table: this is the line the
     * next session reads to know what to lift, rather than grepping the whole
     * log for each import. */
    std::lock_guard<std::mutex> lk(g_tally_lock);
    for (size_t i = 0; i < g_tally_used; ++i) {
        const char* why = reason_for(g_tally[i].module);
        if (why) {
            LOG_WARN("import", "  %s: %u import(s) -- %s", g_tally[i].module, g_tally[i].count, why);
        } else {
            LOG_WARN("import", "  %s: %u import(s) -- no reason recorded (not a module in the reasons table)",
                     g_tally[i].module, g_tally[i].count);
        }
    }
    if (g_tally_lost) {
        LOG_WARN("import", "  plus %u import(s) in modules beyond the %u-module tally",
                 g_tally_lost, static_cast<unsigned>(kMaxTally));
    }
}

}  // namespace hle
