/* ps3base -- the ref patcher a variable import runs, driven directly.
 *
 * audit/revue-5-lots.md: link_variable_imports (111 lines in ppu_runtime.cpp)
 * was exercised by no test, so "every corrected service has its test" was not
 * true for the variable-import chain. The loader half cannot be linked alone
 * (ppu_runtime.cpp is one TU with the dispatch table), so the WRITE half lives
 * in runtime/src/var_link.cpp and this test drives it with real guest memory.
 *
 * What each check pins, and the failure it prevents:
 *
 *   type 1 writes 4 bytes big-endian  the measured form: all 59 refs of the
 *                                     142 decrypted modules are type 1. A
 *                                     little-endian word here would hand the
 *                                     importer a byte-swapped address, which
 *                                     becomes a call into nothing.
 *   4 / 6 write the two halves        the format's 16-bit forms; unmeasured on
 *                                     this machine, so only the arithmetic is
 *                                     pinned (low half, high half).
 *   57 keeps the field's low 2 bits   a 14-bit TOC displacement cannot carry
 *                                     them, and clobbering them would flip the
 *                                     instruction's AA/LK bits.
 *   unknown type refused              not written "best effort": a wrong half
 *                                     corrupts an immediate silently.
 *   unmapped refused                  the ref address comes from the file; a
 *                                     write there must not fault the process.
 *   neighbours untouched              each write is exactly its own width.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>

#include "runtime/var_link.h"

static int fails = 0;
static int checks = 0;
static void check(bool cond, const char* msg) {
    checks++;
    if (!cond) {
        fails++;
        std::fprintf(stderr, "[FAIL] %s\n", msg);
    }
}

namespace {
uint32_t read_be32(uint32_t a) { return vm::read32(a); }
uint16_t read_be16(uint32_t a) { return vm::read16(a); }
void seed(uint32_t a, uint32_t n) { std::memset(vm::ptr(a), 0xEE, n); }
bool untouched(uint32_t a, uint32_t n) {
    for (uint32_t i = 0; i < n; i++)
        if (vm::ptr(a)[i] != 0xEE) return false;
    return true;
}
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    const uint32_t ref = vm::alloc(vm::Region::Stack, 0x40, 0x10);
    check(ref != 0, "guest memory for the refs");
    if (!ref) return 1;

    /* ---- type 1: a 32-bit big-endian word ------------------------------- */
    seed(ref, 0x40);
    {
        const uint32_t value = 0x4500b8d8u;   /* a provider data address */
        const var_link::Result r = var_link::apply(1, ref, value, 0);
        check(r.outcome == var_link::Outcome::Written && r.bytes == 4,
              "type 1 is a 32-bit write");
        check(read_be32(ref) == value, "and the address lands big-endian");
        check(untouched(ref + 4, 0x3C), "nothing past the 4 bytes is touched");
    }

    /* ---- type 4 and 6: the two halves ---------------------------------- */
    seed(ref, 0x40);
    {
        const uint32_t value = 0x4500b8d8u;
        check(var_link::apply(4, ref, value, 0).bytes == 2, "type 4 is a 16-bit write");
        check(read_be16(ref) == 0xb8d8u, "type 4 writes the LOW half");
        seed(ref, 0x40);
        check(var_link::apply(6, ref, value, 0).bytes == 2, "type 6 is a 16-bit write");
        check(read_be16(ref) == 0x4500u, "type 6 writes the HIGH half");
        check(untouched(ref + 2, 0x3E), "and neither half writes past 2 bytes");
    }

    /* ---- type 57: TOC-relative, the field's low bits kept --------------- */
    seed(ref, 0x40);
    {
        const uint32_t toc = 0x6001c620u;
        const uint32_t value = toc + 0x1234u;
        vm::write16(ref, 0x0003);   /* the field's own two low bits: AA/LK set */
        const var_link::Result r = var_link::apply(57, ref, value, toc);
        check(r.outcome == var_link::Outcome::Written && r.bytes == 2,
              "type 57 is a 16-bit write");
        check((read_be16(ref) & 0x3u) == 0x3u,
              "type 57 keeps the instruction's two low bits");
        check((read_be16(ref) >> 2) == (0x1234u & 0x3FFFu),
              "and stores the displacement shifted right by two");
    }

    /* ---- refusals ------------------------------------------------------- */
    seed(ref, 0x40);
    check(var_link::apply(2, ref, 0x1000, 0).outcome == var_link::Outcome::RefusedType,
          "an unknown ref type is refused, not written best-effort");
    check(untouched(ref, 0x40), "and the refusal writes nothing");
    check(var_link::apply(99, ref, 0x1000, 0).outcome == var_link::Outcome::RefusedType,
          "so is any other type outside the format");
    check(var_link::apply(1, 0x20000000u, 0x1000, 0).outcome ==
              var_link::Outcome::RefusedUnmapped,
          "an unmapped ref address is refused rather than faulting");
    check(var_link::apply(4, 0x20000000u, 0x1000, 0).outcome ==
              var_link::Outcome::RefusedUnmapped,
          "and so is the 16-bit form");

    std::printf("var_link: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
