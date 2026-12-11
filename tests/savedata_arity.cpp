/* ps3base -- the stack arguments of cellSaveData.
 *
 * Fiche docs/conformite/scan/savedata-variants-impl.md §1.2. The PPU ABI puts
 * the 9th argument onward on the caller's stack, as a big-endian doubleword at
 * sp+0x70 (9th), sp+0x78 (10th). Three handlers read the wrong half or the
 * wrong slot, and no test could see it because listsave2.cpp only fills
 * gpr[3]..gpr[9]. This one writes a real stack slot whose two halves differ:
 *
 *   low  half = 0xAAAAAAAA   (the real 9th argument)
 *   high half = 0xBBBBBBBB   (must never reach a callback)
 *
 * and checks what the callbacks actually receive.
 */
#include "runtime/memory.h"
#include "runtime/vfs.h"
#include "hle/cellgame_hle.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../runtime/src/hle/cellSaveData.cpp"

namespace {
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
std::vector<std::function<void(ppu::Context&)>> g_queue;
uint32_t g_opd_stat = 0, g_opd_file = 0, g_opd_fixed = 0, g_opd_done = 0;
uint32_t g_stat_userdata = 0, g_file_userdata = 0, g_fixed_userdata = 0, g_done_userdata = 0;
uint32_t g_param = 0;
}

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
void sysutil_post(std::function<void(ppu::Context&)> fn) { g_queue.push_back(std::move(fn)); }
void call_guest(ppu::Context&, uint32_t opd, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t,
                uint64_t) {
    const uint32_t cb = static_cast<uint32_t>(a0);
    const uint32_t userdata = vm::range_mapped(cb, 0x20) ? vm::read32(cb + 0x10) : 0;
    if (opd == g_opd_stat) {
        g_stat_userdata = userdata;
        vm::write32(static_cast<uint32_t>(a2) + 0x0, g_param);
        vm::write32(cb, 0);
        return;
    }
    if (opd == g_opd_file) {
        g_file_userdata = userdata;
        vm::write32(cb, savedata::CBRESULT_OK_LAST);
        return;
    }
    if (opd == g_opd_fixed) {
        g_fixed_userdata = userdata;
        vm::write32(cb, savedata::CBRESULT_OK_LAST);   /* end the listing */
        return;
    }
    if (opd == g_opd_done) g_done_userdata = userdata;
}
}

namespace hle {
namespace msgdialog {
int32_t open(uint32_t, const char*, uint32_t, uint32_t) { return 0; }
bool is_open() { return false; }
}
}

namespace force {
void notify_save_done() {}
}

namespace cbwatch {
void note_register(const char*, uint32_t, uint32_t) {}
void note_call(const char*, uint32_t, uint64_t) {}
}

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {

int64_t call(ppu::Context& ctx, void (*fn)(ppu::Context&, uint8_t*), uint64_t a0 = 0, uint64_t a1 = 0,
             uint64_t a2 = 0, uint64_t a3 = 0, uint64_t a4 = 0, uint64_t a5 = 0, uint64_t a6 = 0,
             uint64_t a7 = 0, uint64_t a8 = 0, uint64_t a9 = 0, uint64_t a10 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    ctx.gpr[6] = a3;
    ctx.gpr[7] = a4;
    ctx.gpr[8] = a5;
    ctx.gpr[9] = a6;
    ctx.gpr[10] = a7;
    ctx.gpr[11] = a8;
    (void)a9;
    (void)a10;
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}
uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t LOW = 0xAAAAAAAAu;    /* the real 9th argument */
constexpr uint32_t HIGH = 0xBBBBBBBBu;   /* its high half: must never appear */

/* One stack slot whose halves differ, written the way the title writes it. */
void put_stack_slot(uint32_t sp, uint32_t low, uint32_t high) {
    vm::write32(sp + 0x70, high);
    vm::write32(sp + 0x74, low);
}

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    const std::string vfs_dir = "/tmp/opencode/savedata-arity-vfs";
    std::filesystem::remove_all(vfs_dir);
    setenv("PS3BASE_VFS_DIR", vfs_dir.c_str(), 1);
    const std::string root = vfs::host_path("/dev_hdd0/home/00000001/savedata");
    CHECK(!root.empty(), "the VFS resolves the save root");
    std::filesystem::create_directories(root + "/TEST00001-SAVE1");
    {
        std::vector<hle::cellgame::SfoEntry> e = {
            {"SAVEDATA_DIRECTORY", "TEST00001-SAVE1", 64},
            {"TITLE_ID", "TEST00001", 16},
            {"TITLE", "Save", 128},
        };
        const std::vector<uint8_t> sfo = hle::cellgame::build_psf(e);
        FILE* f = std::fopen((root + "/TEST00001-SAVE1/PARAM.SFO").c_str(), "wb");
        if (f) {
            std::fwrite(sfo.data(), 1, sfo.size(), f);
            std::fclose(f);
        }
    }

    const uint32_t set_buf = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t dirname = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t sp = vm::alloc(vm::Region::Stack, 0x400, 0x10);
    g_opd_stat = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    g_opd_file = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    g_opd_fixed = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    g_opd_done = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    g_param = vm::alloc(vm::Region::Stack, 0x800, 0x10);
    CHECK(set_buf && dirname && sp && g_opd_stat && g_opd_file && g_opd_fixed && g_opd_done && g_param,
          "guest memory allocated");
    hle::put_str(dirname, "TEST00001-SAVE1", 32);
    hle::put_str(g_param, "Save", 128);
    vm::write32(set_buf + 0x0, 8);
    vm::write32(set_buf + 0x4, 3);
    vm::write32(set_buf + 0x20, 0x200);
    vm::write32(set_buf + 0x24, vm::alloc(vm::Region::Stack, 0x400, 0x10));

    ppu::Context ctx;
    ctx.gpr[1] = sp;
    put_stack_slot(sp, LOW, HIGH);

    /* ---- UserAutoSave: 9 arguments, userdata from the LOW half ----------- */
    {
        g_stat_userdata = g_file_userdata = g_done_userdata = 0;
        g_fixed_userdata = 0;
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataUserAutoSave, 0, 1, dirname, 0,
                               set_buf, g_opd_stat, g_opd_file, 0, 0);
        CHECK(low32(r) == 0, "UserAutoSave -> CELL_OK");
        CHECK(g_stat_userdata == LOW,
              "funcStat receives the stack userdata (low half), not 0 and not the high half");
        CHECK(g_file_userdata == LOW, "funcFile receives the same userdata");
    }

    /* ---- UserListAutoLoad: 10 arguments, container then userdata --------- */
    {
        g_fixed_userdata = 0;
        put_stack_slot(sp, LOW, HIGH);
        /* the 10th argument is the LOW half of the doubleword at sp+0x78,
         * i.e. sp+0x7c on this big-endian ABI */
        vm::write32(sp + 0x7C, 0xCCCCCCCCu);
        const uint32_t set_list = vm::alloc(vm::Region::Stack, 0x100, 0x10);
        const uint32_t prefix = vm::alloc(vm::Region::Stack, 0x100, 0x10);
        hle::put_str(prefix, "TEST", 32);
        vm::write32(set_list + 0x0, 0);
        vm::write32(set_list + 0x4, 0);
        vm::write32(set_list + 0x8, prefix);
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataUserListAutoLoad, 0, 1, 0,
                               set_list, set_buf, g_opd_fixed, 0, 0, 0, 0);
        CHECK(low32(r) == 0, "UserListAutoLoad -> CELL_OK");
        CHECK(g_fixed_userdata == 0xCCCCCCCCu,
              "funcFixed receives the TENTH argument (sp+0x78), not the ninth");
    }

    std::printf("savedata_arity: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
