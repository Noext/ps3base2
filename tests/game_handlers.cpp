/* ps3base -- cellGameGetSizeKB, the two rules that were wrong.
 *
 * audit/sizekb-review.md:
 *   - the size sums each file ROUNDED UP to a whole KiB, then divides once
 *     (cellGame.cpp:1680, File.cpp:2870): a hundred 1-byte files are 100 KB, not
 *     0 KB;
 *   - the lock it tests is perm.init (cellGame.cpp:1649), not the current mode,
 *     and ContentPermit resets the mode -- so GetSizeKB right after a
 *     Check -> Permit answers CELL_OK, where a mode test answered FAILURE.
 *
 * No game data, no GPU: a temporary VFS root, a synthetic PARAM.SFO and 100
 * one-byte files.
 */
#include "runtime/memory.h"
#include "runtime/vfs.h"
#include "hle/cellgame_hle.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>

#include "../runtime/src/hle/cellGame.cpp"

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
namespace msgdialog {
int32_t open(uint32_t, const char*, uint32_t, uint32_t) { return 0; }
bool is_open() { return false; }
void on_pad(const uint16_t*) {}
}
}

namespace force {
void notify_save_done() {}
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
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    const std::string vfs_dir = "/tmp/opencode/game_handlers-vfs";
    std::filesystem::remove_all(vfs_dir);
    setenv("PS3BASE_VFS_DIR", vfs_dir.c_str(), 1);

    const std::string game_dir = vfs::host_path("/dev_hdd0/game/TEST00001");
    std::filesystem::create_directories(game_dir);
    {
        std::vector<hle::cellgame::SfoEntry> e = {
            {"CATEGORY", "HG", 4},
            {"TITLE_ID", "TEST00001", 16},
            {"TITLE", "Handler test", 128},
        };
        const std::vector<uint8_t> sfo = hle::cellgame::build_psf(e);
        FILE* f = std::fopen((game_dir + "/PARAM.SFO").c_str(), "wb");
        if (f) {
            std::fwrite(sfo.data(), 1, sfo.size(), f);
            std::fclose(f);
        }
    }
    /* A hundred files of ONE byte: on the console each rounds up to a KiB. */
    for (int i = 0; i < 100; i++) {
        FILE* f = std::fopen((game_dir + "/f" + std::to_string(i)).c_str(), "wb");
        if (f) {
            std::fputc('x', f);
            std::fclose(f);
        }
    }

    const uint32_t dirname = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t size_ea = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t info = vm::alloc(vm::Region::Stack, 0x400, 0x10);
    const uint32_t usrdir = vm::alloc(vm::Region::Stack, 0x400, 0x10);
    CHECK(dirname && size_ea && info && usrdir, "guest memory allocated");
    hle::put_str(dirname, "TEST00001", hle::cellgame::DIRNAME_SIZE);

    ppu::Context ctx;

    /* ---- 1. Check (HDD game) establishes the permission ------------------ */
    CHECK(low32(call(ctx, hle::hle_cellGame_cellGameDataCheck, 2 /* GAMETYPE_HDD */, dirname, size_ea)) == 0,
          "cellGameDataCheck(HDD, TEST00001) -> CELL_OK");

    /* ---- 2. GetSizeKB: 100 one-byte files are 100 KB --------------------- */
    {
        vm::write32(size_ea, 0xDEADBEEF);
        const int64_t r = call(ctx, hle::hle_cellGame_cellGameGetSizeKB, size_ea);
        CHECK(low32(r) == 0, "GetSizeKB after a Check -> CELL_OK");
        /* 100 one-byte files plus the PARAM.SFO itself: each is a file and each
         * rounds up to a whole KiB, so the answer is 101 KB. Summing raw bytes
         * first gave 0. */
        CHECK(vm::read32(size_ea) == 101,
              "100 files of 1 byte + PARAM.SFO are 101 KB: each file rounds UP to a KiB (was 0)");
    }

    /* ---- 3. ContentPermit, then GetSizeKB again: still CELL_OK ----------- */
    {
        pgw::fill(info, 0, 0x100);
        pgw::fill(usrdir, 0, 0x100);
        const int64_t p = call(ctx, hle::hle_cellGame_cellGameContentPermit, info, usrdir);
        CHECK(low32(p) == 0, "cellGameContentPermit -> CELL_OK");
        vm::write32(size_ea, 0xDEADBEEF);
        const int64_t r = call(ctx, hle::hle_cellGame_cellGameGetSizeKB, size_ea);
        CHECK(low32(r) == 0,
              "GetSizeKB after Check -> Permit is CELL_OK (perm.init survives reset, not the mode)");
        CHECK(vm::read32(size_ea) != 0xDEADBEEFu, "the caller's word was written, not left stale");
    }

    /* cellGameGetDiscContentInfoUpdatePath: gta imports it, and the two
     * integrations disagreed on the answer. The branch that was kept says
     * NOTSUPPORTED and writes nothing (cellGame's own "this console has no
     * disc-content update" code, which a title branching on cellGame codes
     * understands where an unhandled import's ENOSYS is not a member of that
     * enum). The buffer stays the caller's. */
    {
        const uint32_t path = vm::alloc(vm::Region::Stack, 0x40, 0x10);
        std::memset(vm::ptr(path), 0x41, 0x40);
        CHECK(low32(call(ctx, hle::hle_cellGame_cellGameGetDiscContentInfoUpdatePath, path)) ==
                  0x8002cb21u,
              "GetDiscContentInfoUpdatePath -> CELL_GAME_ERROR_NOTSUPPORTED (0x8002cb21)");
        CHECK(vm::ptr(path)[0] == 0x41, "it writes nothing, the caller's bytes are intact");
        CHECK(low32(call(ctx, hle::hle_cellGame_cellGameGetDiscContentInfoUpdatePath, 0)) ==
                  0x8002cb07u,
              "a null pointer -> CELL_GAME_ERROR_PARAM (0x8002cb07), not a fake CELL_OK");
        /* DeleteGameData has no body yet; it must SAY so rather than answer
         * CELL_OK without deleting anything. */
        const uint32_t name = vm::alloc(vm::Region::Stack, 0x20, 0x8);
        std::strcpy(reinterpret_cast<char*>(vm::ptr(name)), "BLES00680");
        CHECK(low32(call(ctx, hle::hle_cellGame_cellGameDeleteGameData, name)) == 0x80010003u,
              "DeleteGameData -> CELL_ENOSYS by name, not a fake CELL_OK");
        CHECK(std::strcmp(reinterpret_cast<char*>(vm::ptr(name)), "BLES00680") == 0,
              "the caller's dirName is not touched");
    }

    std::printf("game_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
