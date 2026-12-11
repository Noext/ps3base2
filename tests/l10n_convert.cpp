/* ps3base -- cellL10n::L10nConvertStr, the converter rc2 actually imports.
 *
 * The module registered l10n_convert_str (NID A298CAD2) but rc2 imports
 * L10nConvertStr (NID 931FF25A): nothing was ever reached. This test drives the
 * new handler through the six-argument signature and pins the part that is easy
 * to get wrong -- *dst_len is a BYTE count, in and out, and the result is a
 * CONVERSION code (0..3), not a CELL error.
 *
 * Fiche docs/conformite/scan/l10n-convert-impl.md; cellL10n.h:6-12 for the codes,
 * :28-31 for the code pages, cellL10n.cpp:267-273 for the length handling.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../runtime/src/hle/cellL10n.cpp"

namespace {
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
}

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
}

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {
constexpr uint32_t UTF8 = 0;
constexpr uint32_t UTF16 = 1;

int64_t call(ppu::Context& ctx, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
             uint64_t a5) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    ctx.gpr[6] = a3;
    ctx.gpr[7] = a4;
    ctx.gpr[8] = a5;
    hle::hle_cellL10n_L10nConvertStr(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    const uint32_t src = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t dst = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t src_len_ea = vm::alloc(vm::Region::Stack, 0x10, 0x8);
    const uint32_t dst_len_ea = vm::alloc(vm::Region::Stack, 0x10, 0x8);
    CHECK(src && dst && src_len_ea && dst_len_ea, "guest memory allocated");
    if (!(src && dst && src_len_ea && dst_len_ea)) return 1;

    /* "Hi" in UTF-16BE: 0x0048 0x0069 -> 8 bytes -> "Hi" = 2 bytes of UTF-8. */
    vm::write16(src + 0, 0x0048);
    vm::write16(src + 2, 0x0069);
    vm::write32(src_len_ea, 4);   /* BYTES of UTF-16 */
    vm::write32(dst_len_ea, 0x100);
    std::memset(vm::ptr(dst), 0xEE, 0x100);

    CHECK(call(ctx, UTF16, src, src_len_ea, UTF8, dst, dst_len_ea) == 0,
          "UTF-16 -> UTF-8 -> ConversionOK (0)");
    CHECK(vm::read32(dst_len_ea) == 2, "*dst_len is 2 BYTES written, not 2 characters");
    CHECK(vm::ptr(dst)[0] == 'H' && vm::ptr(dst + 1)[0] == 'i', "the bytes are 'H' 'i'");
    CHECK(vm::ptr(dst + 2)[0] == 0xEE, "nothing was written past the 2 bytes");

    /* A non-ASCII code point: 0x00E9 'é' -> two UTF-8 bytes. */
    vm::write16(src + 0, 0x00E9);
    vm::write32(src_len_ea, 2);
    vm::write32(dst_len_ea, 0x100);
    CHECK(call(ctx, UTF16, src, src_len_ea, UTF8, dst, dst_len_ea) == 0,
          "a Latin-1 range code point -> ConversionOK");
    CHECK(vm::read32(dst_len_ea) == 2 && (vm::ptr(dst)[0] & 0xE0) == 0xC0,
          "0x00E9 becomes a two-byte UTF-8 sequence");

    /* A surrogate pair: U+1F600 -> 4 UTF-8 bytes. */
    vm::write16(src + 0, 0xD83D);
    vm::write16(src + 2, 0xDE00);
    vm::write32(src_len_ea, 4);
    vm::write32(dst_len_ea, 0x100);
    CHECK(call(ctx, UTF16, src, src_len_ea, UTF8, dst, dst_len_ea) == 0,
          "a surrogate pair -> ConversionOK");
    CHECK(vm::read32(dst_len_ea) == 4 && vm::ptr(dst)[0] == 0xF0,
          "U+1F600 is four bytes starting with 0xF0");

    /* dst == nullptr counts the required size and writes nothing. */
    vm::write16(src + 0, 0x0041);   /* 'A' */
    vm::write16(src + 2, 0x00E9);   /* 'é' */
    vm::write32(src_len_ea, 4);
    vm::write32(dst_len_ea, 0);
    CHECK(call(ctx, UTF16, src, src_len_ea, UTF8, 0, dst_len_ea) == 0,
          "a null destination -> ConversionOK (a size query)");
    CHECK(vm::read32(dst_len_ea) == 3, "it reports the 3 bytes the caller would need");

    /* A destination too small -> DSTExhausted (2), with the bytes written so far. */
    vm::write32(src_len_ea, 4);
    vm::write32(dst_len_ea, 2);
    CHECK(call(ctx, UTF16, src, src_len_ea, UTF8, dst, dst_len_ea) == 2,
          "a 2-byte destination for 3 bytes -> DSTExhausted (2)");
    /* 'A' is one byte and fits; 'é' needs two and does not, so the answer is the
     * one byte that was written -- iconv reports the same after E2BIG. */
    CHECK(vm::read32(dst_len_ea) == 1, "*dst_len reports the 1 byte that did fit");

    /* The reverse direction. */
    vm::ptr(src)[0] = 'H';
    vm::ptr(src)[1] = 'i';
    vm::write32(src_len_ea, 2);
    vm::write32(dst_len_ea, 0x100);
    std::memset(vm::ptr(dst), 0xEE, 0x100);
    CHECK(call(ctx, UTF8, src, src_len_ea, UTF16, dst, dst_len_ea) == 0,
          "UTF-8 -> UTF-16 -> ConversionOK");
    CHECK(vm::read32(dst_len_ea) == 4, "*dst_len is 4 BYTES (two units)");
    CHECK(vm::read16(dst) == 0x0048 && vm::read16(dst + 2) == 0x0069,
          "the units are big-endian 0x0048 and 0x0069");

    /* A malformed UTF-8 sequence is SRCIllegal (1), not a truncation. */
    vm::ptr(src)[0] = static_cast<uint8_t>(0xE2);   /* a 3-byte lead with nothing after */
    vm::write32(src_len_ea, 1);
    vm::write32(dst_len_ea, 0x100);
    CHECK(call(ctx, UTF8, src, src_len_ea, UTF16, dst, dst_len_ea) == 1,
          "a truncated UTF-8 sequence -> SRCIllegal (1)");

    /* Same page both sides: a bounded copy. */
    vm::ptr(src)[0] = 'x';
    vm::ptr(src)[1] = 'y';
    vm::write32(src_len_ea, 2);
    vm::write32(dst_len_ea, 0x100);
    CHECK(call(ctx, UTF8, src, src_len_ea, UTF8, dst, dst_len_ea) == 0,
          "UTF-8 -> UTF-8 -> ConversionOK (a copy)");
    CHECK(vm::read32(dst_len_ea) == 2 && vm::ptr(dst)[0] == 'x' && vm::ptr(dst + 1)[0] == 'y',
          "the two bytes were copied");

    /* An unknown pair answers 3 and writes nothing. */
    vm::write32(src_len_ea, 2);
    vm::write32(dst_len_ea, 0x100);
    std::memset(vm::ptr(dst), 0xEE, 0x100);
    CHECK(call(ctx, 2 /* UTF-32 */, src, src_len_ea, UTF8, dst, dst_len_ea) == 3,
          "a pair this runtime does not convert -> ConverterUnknown (3)");
    CHECK(vm::ptr(dst)[0] == 0xEE, "and nothing was written");

    /* An unmapped length pointer is refused, not dereferenced. */
    CHECK(call(ctx, UTF16, src, 0, UTF8, dst, dst_len_ea) == 3,
          "a null src_len -> ConverterUnknown, not a fault");

    /* The module name is the one the import carries. */
    CHECK(test_registry().count("cellL10n::L10nConvertStr") == 1,
          "L10nConvertStr is registered under cellL10n");

    std::printf("l10n_convert: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
