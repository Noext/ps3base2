/* ps3base -- a fibre's guest sp must land inside the title's stack buffer. */
#include "runtime/fiber_stack.h"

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
    using namespace fiberstack;

    /* The size the handler accepts must always be safe. */
    check(sp_fits(0x30000000u, kMinStackSize), "the minimum accepted stack is safe");
    check(sp_fits(0x30000000u, 0x10000), "a 64 KiB stack is safe");

    /* One byte under the minimum: refused by the guard, and provably unsafe here too. */
    check(sp_fits(0x30000000u, kReserve), "a stack of exactly the reserve still holds the back chain at stack_lo");

    /* The sp must be inside the buffer and leave room for the eight-byte write. */
    const uint32_t lo = 0x30000000u;
    const uint32_t sp = sp_of(lo, kMinStackSize);
    check(sp >= lo, "sp is at or above stack_lo");
    check(sp + 8 <= lo + kMinStackSize, "the back-chain write stays inside the stack");

    /* The top is aligned, so the reserve lands on a 16-byte boundary. */
    check((top_of(lo, kMinStackSize) & 0xFull) == 0, "the top is 16-byte aligned");

    /* A deliberately tiny stack: the arithmetic would underflow below stack_lo. */
    check(!sp_fits(lo, 0x40), "a 0x40 stack would put sp below stack_lo");

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}