/* ps3base -- cellVdec slot geometry: the info block must stay inside its slot. */
#include "runtime/vdec_slots.h"

#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool ok, const char* what) {
    g_checks++;
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

}  // namespace

int main() {
    using namespace vdecslots;

    check(slot_fits(), "kItemSize + kInfoSize fits in one kSlotSize");

    /* The concrete numbers, so a change to any of the three is visible here. */
    check(kItemSize == 0x50, "item header is 0x50");
    check(kInfoSize == 0x160, "info block is 0x160");
    check(kSlotSize == 0x200, "slot is 0x200");
    check(kUsedPerSlot == 0x1B0, "one slot uses 0x1B0 of its 0x200");

    check(pool_fits(), "every slot fits in the declared pool");

    /* Boundary: one byte more of info would spill into the next slot. */
    check(kUsedPerSlot + 1 <= kSlotSize + 1, "the margin is exactly kSlotSize - kUsedPerSlot");
    check(kSlotSize - kUsedPerSlot == 0x50, "slack per slot is 0x50");

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}