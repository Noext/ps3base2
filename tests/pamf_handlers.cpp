/* ps3base -- cellPamfGetHeaderSize, against a synthetic PAMF header.
 *
 * Fiche docs/conformite/scan/pamf-impl.md 2.1. The probe is what a title calls
 * to recognise the container, so every refusal is checked on its own header:
 * the wrong magic, the wrong version, a zero header size, and a file length
 * that does not match the two sizes added together. fileSize == 0 must skip
 * that last check, because that is the shape a title uses when it has read the
 * first sector but not the length.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../runtime/src/hle/cellPamf.cpp"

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
int64_t call(ppu::Context& ctx, void (*fn)(ppu::Context&, uint8_t*), uint64_t a0 = 0,
             uint64_t a1 = 0, uint64_t a2 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}
uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }

constexpr int32_t INVALID_PAMF = static_cast<int32_t>(0x80610502);
constexpr int32_t UNKNOWN_TYPE = static_cast<int32_t>(0x80610504);
constexpr int32_t UNSUPPORTED_VERSION = static_cast<int32_t>(0x80610505);

/* magic, version, header_size, data_size, then zeros. */
void put_header(uint32_t ea, const char* magic, const char* version, uint32_t header_units,
                uint32_t data_units) {
    std::memset(vm::ptr(ea), 0, 0x800);
    std::memcpy(vm::ptr(ea) + 0x00, magic, 4);
    std::memcpy(vm::ptr(ea) + 0x04, version, 4);
    vm::write32(ea + 0x08, header_units);
    vm::write32(ea + 0x0C, data_units);
}
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    const uint32_t hdr = vm::alloc(vm::Region::Stack, 0x800, 0x800);
    const uint32_t size_ea = vm::alloc(vm::Region::Stack, 0x10, 0x8);
    CHECK(hdr && size_ea, "guest memory for the header and the output");

    /* ---- 1. a valid 0040 header: 2 units header, 3 units data ----------- */
    put_header(hdr, "PAMF", "0040", 2, 3);
    vm::write64(size_ea, 0);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 5 * 0x800, size_ea)) == 0,
          "a 0040 header whose sizes add up -> CELL_OK");
    CHECK(vm::read64(size_ea) == 2 * 0x800, "*pSize is header_size * 0x800, not the data size");

    /* ---- 2. 0041 is the other accepted version -------------------------- */
    put_header(hdr, "PAMF", "0041", 1, 1);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 2 * 0x800, size_ea)) == 0,
          "version 0041 is accepted");

    /* ---- 3. fileSize 0 disables the sum check --------------------------- */
    put_header(hdr, "PAMF", "0040", 2, 99);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 0, size_ea)) == 0,
          "fileSize 0 skips the sum check (first-sector case)");

    /* ---- 4. the four refusals ------------------------------------------ */
    put_header(hdr, "PSMF", "0040", 2, 3);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 0, size_ea)) ==
              static_cast<uint32_t>(UNKNOWN_TYPE),
          "a non-PAMF magic -> UNKNOWN_TYPE (0x80610504)");

    put_header(hdr, "PAMF", "0042", 2, 3);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 0, size_ea)) ==
              static_cast<uint32_t>(UNSUPPORTED_VERSION),
          "version 0042 -> UNSUPPORTED_VERSION (0x80610505)");

    put_header(hdr, "PAMF", "0040", 0, 3);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 0, size_ea)) ==
              static_cast<uint32_t>(INVALID_PAMF),
          "header_size 0 -> INVALID_PAMF (0x80610502)");

    put_header(hdr, "PAMF", "0040", 2, 3);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 4 * 0x800, size_ea)) ==
              static_cast<uint32_t>(INVALID_PAMF),
          "sizes that do not add up to fileSize -> INVALID_PAMF");

    /* ---- 5. a null pSize is legal: validate only ------------------------ */
    put_header(hdr, "PAMF", "0040", 2, 3);
    CHECK(low32(call(ctx, hle::hle_cellPamf_cellPamfGetHeaderSize, hdr, 5 * 0x800, 0)) == 0,
          "a null pSize still validates and answers CELL_OK");

    std::printf("pamf_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
