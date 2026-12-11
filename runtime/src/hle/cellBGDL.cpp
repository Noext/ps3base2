/* ps3base -- cellBGDLUtility, the background-download utility library.
 *
 * ONE IMPORT IN THE WHOLE SET. ssx imports exactly one entry point of this
 * module, cellBGDLGetInfo2 (NID 2AB0D183). Source of that claim, both measured:
 *
 *   modules.cellBGDLUtility.rows  docs/conformite/data/console-map.json
 *     -> { cellBGDLGetInfo 4E9BB95B, cellBGDLGetInfo2 2AB0D183,
 *          cellBGDLSetMode 7E134A90, cellBGDLGetMode 74E57BDF }, fns 4,
 *          stubs 4, imported 1, games ["ssx"]
 *   docs/conformite/audit/prochains-lots.md:212-228  "la reference est un faux
 *     succes" -- and its proposed answer for the row is "CELL_ENOSYS nomme".
 *
 * What this file is, in one sentence: THE NAMED REFUSAL, because the reference
 * does not know the function and the structure it would write is unproven.
 *
 * ---------------------------------------------------------------------------
 * 1. Signature, and the one and only source for it
 * ---------------------------------------------------------------------------
 *   error_code cellBGDLGetInfo2(vm::cptr<char> service_id,
 *                               vm::ptr<CellBGDLInfo> info, s32 num)
 *   refs/rpcs3/rpcs3/Emu/Cell/Modules/cellBgdl.cpp:14
 *   registered as REG_FUNC(cellBGDLUtility, cellBGDLGetInfo2) at :35, inside
 *   DECLARE(ppu_module_manager::cellBGDL)("cellBGDLUtility", ...) at :32.
 *
 * THE MODULE STRING IS "cellBGDLUtility" -- not "cellBGDL", not "cellBgdl".
 * The dispatcher keys on the import's own module name
 * (runtime/src/ppu_runtime.cpp:255, `hle::find(imp.module, imp.name)`), so a
 * handler registered under the file's name would never be reached. This is the
 * same trap cellSearchUtility.cpp:6-9 records for cellSearch, and
 * tests/bgdl_handlers.cpp pins the negative keys.
 *
 * ---------------------------------------------------------------------------
 * 2. What the reference does, and why it cannot be called an implementation
 * ---------------------------------------------------------------------------
 *   cellBgdl.cpp:14-18
 *     cellBGDL.todo("cellBGDLGetInfo2(service_id=%s, info=*0x%x, num=%d)", ...);
 *     return CELL_OK;
 *
 * A todo followed by CELL_OK, with NOTHING written through `info`. That is the
 * fake success AGENTS.md's first section forbids, and here it is in the
 * reference itself: the caller is told its array of `num` CellBGDLInfo entries
 * is ready while the entries still hold whatever the caller's stack held. ssx
 * would then read received_size / content_size / state out of its own garbage.
 * prochains-lots.md:216-219 says the same thing in one line, and its verdict is
 * "Ce qui n'est pas possible : appeler la reference 'implementee'".
 *
 * ---------------------------------------------------------------------------
 * 3. The structure is NOT proven, so it is not written
 * ---------------------------------------------------------------------------
 *   cellBgdl.h:30-36
 *     struct CellBGDLInfo {
 *         be_t<u64> received_size;   // +0x00
 *         be_t<u64> content_size;    // +0x08
 *         be_t<s32> state;           // +0x10  CellBGDLState
 *         vm::bptr<void> reserved;   // +0x14
 *     };                             // 0x18 bytes on the guest ABI
 *
 * Those four offsets and that size are ARITHMETIC OVER A DECLARATION, not a
 * measurement:
 *
 *   - cellBgdl.h contains no CHECK_SIZE / static_assert, while the layouts
 *     RPCS3 has actually validated do carry one. There is therefore no evidence
 *     anywhere that this declaration matches the vendor header, and
 *     AGENTS.md ("Never transcribe a structure, enum or table from memory")
 *     exists precisely because a hand-written layout fails silently: the
 *     CellVideoOutDeviceInfo case wrote 472 bytes past the caller's structure
 *     and the crash appeared several functions away.
 *   - no RPCS3 code path ever writes this structure (the only two that take it,
 *     GetInfo at :8-12 and GetInfo2 at :14-18, are both todos), so no RPCS3 run
 *     has ever exercised the layout either. There is no witness at all.
 *   - we cannot measure it from the caller either: ssx is not lifted in this
 *     tree (no out-ssx/, and `rg -l 2AB0D183` over moteur/ and refs/ returns
 *     nothing), and the audits record that the name never appears in a run log
 *     (import-priority.md:173). There is no call site to read a buffer size off.
 *
 * The tempting shortcut -- write `num` zero-filled entries of 0x18 bytes and
 * answer CELL_OK -- was rejected: it invents both the size and the state. If the
 * real structure is smaller than 0x18, the fill overruns the caller's buffer by
 * num * (0x18 - real_size) bytes; if it is larger, the caller reads a truncated
 * entry as a valid one. And CELL_BGDL_STATE_ERROR = 0 is a real state, not
 * "absent": "no entry" is not a state the header defines, so a zero fill would
 * be a second fake success with a better disguise.
 *
 * ---------------------------------------------------------------------------
 * 4. No LLE escape, measured
 * ---------------------------------------------------------------------------
 *   cd fw/4.91 && grep -rls BGDL --include='*.prx' --include='*.sprx' .
 *     -> no match, over 45 files (33 .prx + 12 .sprx)
 *   sanity, same command with cellFiber -> ./libfiber.prx ./libspurs_jq.prx
 *
 * No firmware PRX exports the module and `libsysutil_bgdl.sprx` is not in the
 * corpus (flag 1, never loaded), so there is no PRX to hand the call to. HLE is
 * the only route, and this HLE does not know the answer.
 *
 * ---------------------------------------------------------------------------
 * 4b. What the tree answers TODAY, and what changes
 * ---------------------------------------------------------------------------
 *   With no handler registered, resolve() returns kNone and call_import_inner's
 *   last branch (ppu_runtime.cpp:1014-1028) logs "unimplemented <module>::<name>"
 *   once and writes r3 = 0x8001003F. So the code the title is handed today is
 *   NOT CELL_ENOSYS: the enumeration ends at CELL_ENOLICENT = 0x8001003E
 *   (refs/rpcs3/rpcs3/Emu/Cell/ErrorCodes.h:165), so 0x8001003F is one past the
 *   last member and names nothing -- resolve-fallback.md:301-308 states it
 *   plainly and adds the rule this file follows: an import refusal must cite a
 *   code from the module's own table or CELL_ENOSYS, "jamais ce littéral".
 *   docs/unification/04-bascule.md:128-131 records the decision for the merged
 *   tree: keep CELL_ENOSYS and align the import path onto it.
 *
 *   So the change is the code, not the naming: 0x8001003F -> 0x80010003, plus
 *   the reason, the arguments and the num in the line. A title that distinguishes
 *   the two constants would be the one to reopen this (04-bascule.md:130); ssx
 *   does not: the name never appears in a run log (import-priority.md:173), so
 *   nothing in our set calls it at all.
 *
 * ---------------------------------------------------------------------------
 * 5. The answer
 * ---------------------------------------------------------------------------
 *   CELL_ENOSYS (0x80010003), sign-extended into r3, plus one log line naming
 *   the module, the export, its three arguments and the reason. Same code and
 *   same channel discipline as the 68 refusals counted in
 *   docs/conformite/audit/refus-chemin-reel.md:40-52 (cellFiber.cpp:885,
 *   cellPamf.cpp:664, sceNpCommerce2.cpp:417 all answer 0x80010003).
 *
 * No argument check is invented. The reference performs none (it does not even
 * read the pointers), and a refusal that returned BGDL_UTIL_ERROR_PARAM for a
 * null `info` would be claiming knowledge of the console's argument contract
 * that nobody has. `num` is therefore not bounded here either -- it is logged.
 *
 * The three siblings (GetInfo 4E9BB95B, SetMode 7E134A90, GetMode 74E57BDF) are
 * deliberately NOT registered: no title of ours imports them (console-map:
 * imported 1, games ["ssx"]), so no resolve() ever reaches them. Registering
 * them would be three more refusals with no caller; if a title ever imports one,
 * the unresolved branch (ppu_runtime.cpp:263) logs the name, and the fix is one
 * more HLE_FUNC here with the same body.
 */
#include "common.h"

namespace hle {

namespace {

/* CELL_ENOSYS. Not a member of this module's own error space: cellBgdl.h:6-13
 * defines CELL_BGDL_UTIL_ERROR_{BUSY,INTERNAL,PARAM,ACCESS_ERROR,INITIALIZE} in
 * 0x8002ce0x, and answering one of those would say "the BGDL service answered
 * this" when no service exists. Inventing a code per module is the cellSpurs
 * mistake that tests/refusal_handlers.cpp:11-14 was written to prevent. */
constexpr int32_t BGDL_ENOSYS = static_cast<int32_t>(0x80010003);

/* The reference prints service_id with "%s" (cellBgdl.cpp:16), which is a
 * hazard the title controls: a guest buffer without a terminator, or one with a
 * newline in it, decides where the log line ends. Bounded to 64 -- a service id
 * is 39 characters ("EP0001-BLES00000_00-<n>") -- and every byte outside
 * 0x20..0x7e replaced, so one refusal stays one line and cannot forge the next. */
std::string printable_service_id(uint32_t ea) {
    std::string s = gstr(ea, 64);
    for (char& c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u > 0x7e) c = '.';
    }
    return s;
}

}  // namespace

/* cellBGDLGetInfo2(service_id, info, num) -- refusal.
 *
 * Reads: the service id string (bounded, mapped-only walking via hle::gstr so an
 * unmapped or unterminated pointer cannot fault), the info pointer and num, for
 * the log. Writes: nothing, anywhere -- not one byte of the caller's array. */
HLE_FUNC(cellBGDLUtility, cellBGDLGetInfo2) {
    const uint32_t service_id = a32(ctx, 0);
    const uint32_t info = a32(ctx, 1);
    const int32_t num = s32(ctx, 2);
    const std::string id = printable_service_id(service_id);
    LOG_WARN("cellBGDLUtility",
             "cellBGDLGetInfo2(service_id=\"%s\", info=0x%08x, num=%d): not implemented -> "
             "CELL_ENOSYS 0x%08x, no CellBGDLInfo written (cellBgdl.h:30-36 has no CHECK_SIZE "
             "and cellBgdl.cpp:14-18 is a todo, so the layout of %d entries is unproven)",
             id.c_str(), info, num, static_cast<uint32_t>(BGDL_ENOSYS), num);
    ret(ctx, BGDL_ENOSYS);
}

}  // namespace hle
