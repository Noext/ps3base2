/* ps3base -- the ten cellSearchUtility exports, through the handlers.
 *
 * Fiche docs/conformite/scan/search-impl.md: with no media database the console
 * answers "initialised, no results". Start* hands out a CellSearchId and
 * CELL_OK; the Get* calls answer OUT_OF_RANGE / CONTENT_NOT_FOUND, never
 * CELL_OK with an unfilled buffer; End on an unknown id is INVALID_SEARCHID.
 * The module is registered under cellSearchUtility -- the name the imports use.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <map>
#include <string>

#include "../runtime/src/hle/cellSearchUtility.cpp"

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
             uint64_t a1 = 0, uint64_t a2 = 0, uint64_t a3 = 0, uint64_t a4 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    ctx.gpr[6] = a3;
    ctx.gpr[7] = a4;
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}
uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t NOT_INIT = 0x8002C806u;
constexpr uint32_t ALREADY = 0x8002C805u;
constexpr uint32_t INVALID_ID = 0x8002C80Du;
constexpr uint32_t OUT_OF_RANGE = 0x8002C80Cu;
constexpr uint32_t NOT_FOUND = 0x8002C80Au;
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    const uint32_t out_id = vm::alloc(vm::Region::Stack, 0x20, 0x10);
    const uint32_t list_id = vm::alloc(vm::Region::Stack, 0x20, 0x10);
    CHECK(out_id && list_id, "guest memory allocated");

    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchFinalize)) == NOT_INIT,
          "Finalize before Initialize -> NOT_INITIALIZED");
    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchStartContentSearch, 0, 0, 0, out_id)) ==
              NOT_INIT,
          "StartContentSearch before Initialize -> NOT_INITIALIZED");

    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchInitialize, 0, 0, 0, 0)) == 0,
          "Initialize -> CELL_OK");
    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchInitialize, 0, 0, 0, 0)) == ALREADY,
          "a second Initialize -> ALREADY_INITIALIZED");

    vm::write32(out_id, 0);
    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchStartContentSearch, 0, 0, 0, out_id)) == 0,
          "StartContentSearch -> CELL_OK");
    const uint32_t id = vm::read32(out_id);
    CHECK(id != 0, "StartContentSearch wrote a non-zero CellSearchId");

    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchGetContentInfoByOffset, id, 0, 0, 0, 0)) ==
              OUT_OF_RANGE,
          "GetContentInfoByOffset on an empty search -> OUT_OF_RANGE");
    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchGetContentInfoByOffset, 0xDEAD, 0, 0,
                     0, 0)) == INVALID_ID,
          "an unknown searchId -> INVALID_SEARCHID");
    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchGetContentInfoByContentId, 0x1000, 0, 0)) ==
              NOT_FOUND,
          "GetContentInfoByContentId -> CONTENT_NOT_FOUND");
    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchGetOffsetByContentId, id, 0x1000, 0)) ==
              NOT_FOUND,
          "GetOffsetByContentId -> CONTENT_NOT_FOUND");
    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchGetMusicSelectionContext, id, 0x1000, 0,
                     0, 0)) == NOT_FOUND,
          "GetMusicSelectionContext -> CONTENT_NOT_FOUND");

    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchEnd, id)) == 0, "End(id) -> CELL_OK");
    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchEnd, id)) == INVALID_ID,
          "End on the same id twice -> INVALID_SEARCHID");

    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchStartListSearch, 0, 0, out_id)) == 0,
          "StartListSearch -> CELL_OK");
    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchStartContentSearchInList, 0, 0, 0,
                     out_id)) == 0x8002C801u,
          "StartContentSearchInList with a null listId -> PARAM");

    CHECK(low32(call(ctx, hle::hle_cellSearchUtility_cellSearchFinalize)) == 0, "Finalize -> CELL_OK");

    /* registration names: the module string the imports carry */
    CHECK(test_registry().count("cellSearchUtility::cellSearchInitialize") == 1,
          "registered under cellSearchUtility, not cellSearch");

    std::printf("search_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
