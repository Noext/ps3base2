/* ps3base -- cellMouse, the five exports ssx imports.
 *
 * Fiche docs/conformite/scan/mouse-impl.md, option (A): a console with no mouse.
 * Init answers CELL_OK, GetInfo writes 648 zeroed bytes with now_connect 0 and
 * max_connect capped at 7, and the buffer calls answer NO_DEVICE (0x80121207)
 * BEFORE touching the caller's buffer -- a title that seeded its buffer keeps
 * every byte of it.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../runtime/src/hle/cellMouse.cpp"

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
             uint64_t a1 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}
uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t NO_DEVICE = 0x80121207u;
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    const uint32_t info = vm::alloc(vm::Region::Stack, 0x400, 0x10);
    const uint32_t list = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    CHECK(info && list, "guest memory allocated");

    CHECK(low32(call(ctx, hle::hle_sys_io_cellMouseInit, 1)) == 0, "cellMouseInit -> CELL_OK");
    CHECK(low32(call(ctx, hle::hle_sys_io_cellMouseEnd)) == 0, "cellMouseEnd -> CELL_OK");

    /* GetInfo: 648 bytes zeroed, max_connect capped at 7, now_connect 0. */
    std::memset(vm::ptr(info), 0xEE, 0x400);
    CHECK(low32(call(ctx, hle::hle_sys_io_cellMouseGetInfo, info)) == 0,
          "cellMouseGetInfo -> CELL_OK with no device");
    CHECK(vm::read32(info + 0x000) == 7, "max_connect is capped at 7");
    CHECK(vm::read32(info + 0x004) == 0, "now_connect is 0: no mouse connected");
    CHECK(vm::read32(info + 0x208) == 0, "every status is DISCONNECTED (zeroed)");
    CHECK(vm::read32(info + 644) == 0, "the tail of the 648 bytes is zeroed, not the seed");

    /* The buffer calls: NO_DEVICE, and the caller's buffer is NOT touched. */
    std::memset(vm::ptr(list), 0xEE, 0x100);
    CHECK(low32(call(ctx, hle::hle_sys_io_cellMouseGetDataList, 0, list)) == NO_DEVICE,
          "cellMouseGetDataList -> NO_DEVICE (0x80121207)");
    CHECK(vm::read32(list) == 0xEEEEEEEEu,
          "the caller's buffer keeps its bytes: NO_DEVICE comes before any memset");
    CHECK(low32(call(ctx, hle::hle_sys_io_cellMouseClearBuf, 0)) == NO_DEVICE,
          "cellMouseClearBuf -> NO_DEVICE");

    /* Registration names: the module is sys_io, the one the imports name. */
    CHECK(test_registry().count("sys_io::cellMouseGetInfo") == 1, "GetInfo is registered under sys_io");
    CHECK(test_registry().count("sys_io::cellMouseGetDataList") == 1, "GetDataList too");

    std::printf("mouse_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
