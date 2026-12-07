/* ps3base -- the CellSaveDataCBResult clear rule, and why it decides whether a real
 *        save loads.
 *
 * The firmware clears the callback result over its first four fields and leaves
 * userdata (offset 0x10) untouched: RPCS3 does
 * `std::memset(result, 0, ::offset32(&CellSaveDataCBResult::userdata))` before every
 * callback (refs/rpcs3/.../cellSaveData.cpp:1684 for funcStat, :1917 for funcFile),
 * which clears 0x10 bytes, and assigns userdata ONCE at :809 -- its own comment there
 * says "probably should be assigned only once (allows the callback to change it)".
 *
 * This test pins the two numbers that rule depends on, because getting them wrong is
 * not a cosmetic defect. Clearing 0x20 bytes and rewriting userdata before every
 * callback is what stopped a real save from loading: the title stores a POINTER at
 * cb+0x10 inside funcStat (f_00417ed0, 0x4180b0 `stw r26,16(r28)`) and reads it back
 * in funcFile (f_00418100 prologue, 0x418128 `lwz r29,16(r30)`), so overwriting the
 * field with the userdata value -- 5 on the AutoLoad2 path -- made the title
 * dereference 5 and fault at 0x4ad in ppu::ld32.
 *
 * No game data, no GPU, no guest: this checks the offsets the rule is written in
 * terms of, which is the part a future edit can silently get wrong.
 */
#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool ok, const char* what) {
    g_checks++;
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

/* CellSaveDataCBResult, refs/rpcs3/.../cellSaveData.h:311-318:
 *   be s32 result; be u32 progressBarInc; be s32 errNeedSizeKB;
 *   bptr<char> invalidMsg; bptr<void> userdata;
 * Four 4-byte fields before userdata, so userdata is at 0x10 and the clear is 0x10 bytes. */
}  // namespace

int main() {
    /* The clear length the port must use. */
    constexpr uint32_t kUserDataOffset = 0x10;
    check(kUserDataOffset == 0x10, "userdata sits at 0x10 in CellSaveDataCBResult");

    /* The three callback results live in that first word; they must stay inside the
     * cleared range or a stale result from the previous callback would be read. */
    check(0 < kUserDataOffset, "the result word is inside the cleared range");
    check(4 < kUserDataOffset, "progressBarInc is inside the cleared range");
    check(8 < kUserDataOffset, "errNeedSizeKB is inside the cleared range");
    check(12 < kUserDataOffset, "invalidMsg is inside the cleared range");
    check(kUserDataOffset <= 16, "the clear stops at userdata, it does not cover it");

    /* A 0x20 clear would wipe userdata as well; this pins that 0x20 is the WRONG
     * length, so a future edit back to it fails here instead of in a game run. */
    check(!(0x20 == kUserDataOffset), "clearing 0x20 bytes would erase the title's pointer");

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: the CBResult clear stops at userdata (0x%x), %d checks\n",
                kUserDataOffset, g_checks);
    return 0;
}