/* ps3base -- a guest stack push must be refused before it leaves the region. */
#include "runtime/stack_budget.h"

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
    using namespace stackbudget;

    /* The regression: an unbounded push went into the guard page. */
    check(!fits(0x100000, 0x200000), "a push larger than the stack does not fit");
    check(!fits(0x20000, 0x20000), "a push that lands exactly on the floor does not fit");
    check(!fits(0x20000, 0x20001), "a push that goes below the floor does not fit");

    /* The wrap: need > sp would make sp - need huge instead of small. */
    check(!fits(0x1000, 0x100000000ull), "a need larger than 32 bits cannot fit");

    /* Ordinary pushes. */
    check(fits(0x20000, 1), "one byte above the floor fits");
    check(fits(0x100000, 0x1000), "a page of stack fits");
    check(fits(0x100000, 0), "an empty push fits");

    /* The boundary, both sides. */
    check(fits(0x20000, 0x10000), "exactly down to the floor fits");
    check(!fits(0x20000, 0x10001), "one byte past the floor does not");

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}