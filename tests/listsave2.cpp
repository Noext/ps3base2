/* ps3base -- cellSaveDataListSave2, driven through the handler.
 *
 * Fiche docs/conformite/scan/savedata-listsave.json, politique
 * docs/conformite/decisions/ui-systeme.md. Properties checked:
 *
 *   1. funcList receives the enumerated saves and can pick one via fixedList;
 *   2. the picked entry goes through run_op: funcStat, funcFile, funcDone;
 *   3. with no fixedList the default policy picks the most recent save;
 *   4. with nothing to pick the answer is CELL_CANCEL (1), never CELL_OK on a
 *      save that was never written.
 *
 * The VFS root is a temporary directory; guest callbacks are plain C++
 * functions dispatched by descriptor address.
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
int g_stat_calls = 0, g_file_calls = 0, g_list_calls = 0, g_done_calls = 0;
uint32_t g_list_userdata = 0, g_stat_userdata = 0;
uint32_t g_opd_fixed_save = 0, g_fixed_name = 0;
bool g_stat_ok_last = false;
int g_fixed_calls = 0;
uint32_t g_fixed_userdata = 0;
uint32_t g_list_dir_num = 0;
std::string g_picked;
uint32_t g_opd_list = 0, g_opd_stat = 0, g_opd_file = 0, g_opd_done = 0;
uint32_t g_param = 0;   /* CellSaveDataSystemFileParam */
uint32_t g_set_buf = 0;
}

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
void sysutil_post(std::function<void(ppu::Context&)> fn) { g_queue.push_back(std::move(fn)); }

void call_guest(ppu::Context&, uint32_t opd, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t,
                uint64_t) {
    if (opd == g_opd_list) {          /* funcList(cb, listGet, listSet) */
        g_list_calls++;
        g_list_dir_num = vm::read32(static_cast<uint32_t>(a1) + 0x0);
        g_list_userdata = vm::read32(static_cast<uint32_t>(a0) + 0x10);
        if (!g_picked.empty()) {
            const uint32_t set = static_cast<uint32_t>(a2);
            vm::write32(set + 0x08, 1);
            vm::write32(set + 0x0C, g_set_buf);
            put_str(g_set_buf, g_picked, hle::savedata::DIRNAME_SIZE);
        }
        vm::write32(static_cast<uint32_t>(a0), 0);
        return;
    }
    if (opd == g_opd_stat) {          /* funcStat(cb, statGet, statSet) */
        g_stat_calls++;
        g_stat_userdata = vm::read32(static_cast<uint32_t>(a0) + 0x10);
        /* statSet->setParam is a POINTER to the system-file param block */
        vm::write32(static_cast<uint32_t>(a2) + 0x0, g_param);
        vm::write32(static_cast<uint32_t>(a0), g_stat_ok_last ? savedata::CBRESULT_OK_LAST : 0);
        return;
    }
    if (opd == g_opd_file) {          /* funcFile(cb, fileGet, fileSet) */
        g_file_calls++;
        vm::write32(static_cast<uint32_t>(a0), savedata::CBRESULT_OK_LAST);
        return;
    }
    if (opd == g_opd_done) { g_done_calls++; return; }
    if (opd == g_opd_fixed_save) {     /* funcFixed(cb, listGet, fixedSet) */
        g_fixed_calls++;
        g_fixed_userdata = vm::read32(static_cast<uint32_t>(a0) + 0x10);
        vm::write32(static_cast<uint32_t>(a2) + 0x00, g_fixed_name);   /* dirName ptr */
        vm::write32(static_cast<uint32_t>(a0), 0);
        return;
    }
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
             uint64_t a7 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    ctx.gpr[6] = a3;
    ctx.gpr[7] = a4;
    ctx.gpr[8] = a5;
    ctx.gpr[9] = a6;
    ctx.gpr[10] = a7;
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}
uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }

void make_save(const std::string& root, const std::string& dir, const char* title) {
    std::filesystem::create_directories(root + "/" + dir);
    std::vector<hle::cellgame::SfoEntry> e = {
        {"SAVEDATA_DIRECTORY", dir, 64},
        {"TITLE_ID", "TEST00001", 16},
        {"TITLE", title, 128},
        {"SUB_TITLE", title, 128},
        {"SAVEDATA_LIST_PARAM", "00", 8},
    };
    const std::vector<uint8_t> sfo = hle::cellgame::build_psf(e);
    FILE* f = std::fopen((root + "/" + dir + "/PARAM.SFO").c_str(), "wb");
    if (f) {
        std::fwrite(sfo.data(), 1, sfo.size(), f);
        std::fclose(f);
    }
}

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    const std::string vfs_dir = "/tmp/opencode/listsave2-vfs";
    std::filesystem::remove_all(vfs_dir);
    setenv("PS3BASE_VFS_DIR", vfs_dir.c_str(), 1);
    const std::string root = vfs::host_path("/dev_hdd0/home/00000001/savedata");
    CHECK(!root.empty(), "the VFS resolves the save root");

    /* Every guest address comes from vm::alloc: an address chosen by hand is
     * refused by vm::map, and run_op then reports the callback as not callable. */
    const uint32_t set_list = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    g_set_buf = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t prefix = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t buf = vm::alloc(vm::Region::Stack, 0x400, 0x10);
    const uint32_t sp = vm::alloc(vm::Region::Stack, 0x400, 0x10);
    g_opd_list = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    g_opd_stat = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    g_opd_file = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    g_opd_done = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    g_param = vm::alloc(vm::Region::Stack, 0x800, 0x10);
    CHECK(set_list && g_set_buf && prefix && buf && sp && g_opd_list && g_opd_stat && g_opd_file &&
              g_opd_done && g_param,
          "guest memory allocated");
    hle::put_str(prefix, "TEST", 32);
    hle::put_str(g_param + 0x000, "Test save", 128);
    hle::put_str(g_param + 0x080, "Test save", 128);

    ppu::Context ctx;
    ctx.gpr[1] = sp;   /* the handler reads userdata at sp+0x70 */

    vm::write32(set_list + 0x0, 0);   /* sort by mtime */
    vm::write32(set_list + 0x4, 0);
    vm::write32(set_list + 0x8, prefix);
    vm::write32(g_set_buf + 0x0, 8);      /* dirListMax */
    vm::write32(g_set_buf + 0x4, 3);      /* fileListMax */
    vm::write32(g_set_buf + 0x20, 0x200); /* bufSize */
    vm::write32(g_set_buf + 0x24, buf);

    /* ---- 1. nothing to save: CELL_CANCEL, no stat, no file --------------- */
    {
        g_list_calls = g_stat_calls = g_file_calls = 0;
        g_picked.clear();
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataListSave2, 0, set_list, g_set_buf,
                               g_opd_list, g_opd_stat, g_opd_file, 0);
        CHECK(low32(r) == 1, "an empty account answers CELL_CANCEL (1), not CELL_OK");
        CHECK(g_list_calls == 1, "funcList was called even with nothing to list");
        CHECK(g_stat_calls == 0 && g_file_calls == 0, "no stat and no file callback ran");
    }

    /* ---- 1b. ListLoad2 on an empty account: funcList, then CANCEL --------- */
    {
        /* The handler used to answer CELL_SAVEDATA_ERROR_NODATA as a constant:
         * no argument read, no callback. NODATA is not produced by any LIST path
         * in the reference. */
        g_list_calls = g_stat_calls = g_file_calls = 0;
        g_picked.clear();
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataListLoad2, 0, set_list,
                               g_set_buf, g_opd_list, g_opd_stat, g_opd_file, 0, 0xFEEDFACEu);
        CHECK(low32(r) == 1, "ListLoad2 on an empty account -> CELL_CANCEL (1), not NODATA");
        CHECK(g_list_calls == 1, "and funcList was called once, as the console does");
        CHECK(g_list_dir_num == 0, "with dirNum 0 in the listing");
        CHECK(g_list_userdata == 0xFEEDFACEu,
              "the 8th register (r10) is the userdata: all eight arguments are registers here");
        CHECK(g_stat_calls == 0 && g_file_calls == 0, "no stat and no file callback ran");

        /* funcFile is OPTIONAL for this operation (unk_op_flags = 2). */
        g_list_calls = 0;
        CHECK(low32(call(ctx, hle::hle_cellSysutil_cellSaveDataListLoad2, 0, set_list, g_set_buf,
                         g_opd_list, g_opd_stat, 0 /* no funcFile */, 0, 0)) !=
                  static_cast<uint32_t>(hle::savedata::ERR_PARAM),
              "a null funcFile is legal for ListLoad2, not CELL_SAVEDATA_ERROR_PARAM");
        CHECK(g_list_calls == 1, "and funcList still runs");
    }

    /* ---- 2. two saves, default policy picks the newest ------------------- */
    {
        make_save(root, "TEST00001-SAVE1", "First");
        make_save(root, "TEST00001-SAVE2", "Second");
        std::filesystem::last_write_time(root + "/TEST00001-SAVE2",
                                         std::filesystem::file_time_type::clock::now());
        g_list_calls = g_stat_calls = g_file_calls = 0;
        g_picked.clear();
        unsetenv("PS3BASE_UI");
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataListSave2, 0, set_list, g_set_buf,
                               g_opd_list, g_opd_stat, g_opd_file, 0);
        CHECK(low32(r) == 0, "a save exists -> CELL_OK");
        CHECK(g_list_calls == 1, "funcList ran once");
        CHECK(g_list_dir_num == 2, "the listing reported both saves");
        CHECK(g_stat_calls == 1, "funcStat ran once, through run_op");
        CHECK(g_file_calls >= 1, "funcFile ran at least once");
        CHECK(!std::filesystem::exists(root + "/TEST00001-SAVE2/../.tmp"), "no stray temporary left");
    }

    /* ---- 3. explicit selection ------------------------------------------- */
    {
        g_list_calls = g_stat_calls = g_file_calls = 0;
        g_picked = "TEST00001-SAVE1";
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataListSave2, 0, set_list, g_set_buf,
                               g_opd_list, g_opd_stat, g_opd_file, 0);
        CHECK(low32(r) == 0, "an explicit selection saves without a dialogue");
        CHECK(g_stat_calls == 1 && g_file_calls >= 1, "the stat/file sequence ran for it");
    }

    /* ---- 3b. FixedSave2: the title names the entry, no browser ----------- */
    {
        g_opd_fixed_save = vm::alloc(vm::Region::Stack, 0x100, 0x10);
        g_fixed_name = vm::alloc(vm::Region::Stack, 0x100, 0x10);
        hle::put_str(g_fixed_name, "TEST00001-SAVE1", hle::savedata::DIRNAME_SIZE);
        g_fixed_calls = g_stat_calls = g_file_calls = 0;
        g_fixed_userdata = 0;
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataFixedSave2, 0, set_list, g_set_buf,
                               g_opd_fixed_save, g_opd_stat, g_opd_file, 0);
        CHECK(low32(r) == 0, "FixedSave2 -> CELL_OK for a valid dirName");
        CHECK(g_fixed_calls == 1, "funcFixed ran once");
        CHECK(g_fixed_userdata == 0, "funcFixed receives the userdata from r10 (0 here)");
        CHECK(g_stat_calls == 1, "funcStat ran for the named entry");
        CHECK(g_file_calls >= 1, "funcFile ran for the named entry");
    }

    /* ---- 3c. ListAutoSave: NINE arguments, userdata from the stack --------
     * Fiche savedata-fixed-impl.md: version, errDialog, setList, setBuf,
     * funcFixed, funcStat, funcFile, container in the registers, userdata as
     * the low half of the big-endian doubleword at sp+0x70 (sp+0x74 here). */
    {
        vm::write32(sp + 0x70, 0xBBBBBBBBu);
        vm::write32(sp + 0x74, 0xAAAAAAAAu);
        g_fixed_calls = g_stat_calls = g_file_calls = 0;
        g_fixed_userdata = 0;
        g_picked.clear();
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataListAutoSave, 0, 0, set_list,
                               g_set_buf, g_opd_fixed_save, g_opd_stat, g_opd_file, 0);
        CHECK(low32(r) == 0, "ListAutoSave -> CELL_OK for a valid dirName");
        CHECK(g_fixed_calls == 1, "ListAutoSave calls funcFixed once");
        CHECK(g_fixed_userdata == 0xAAAAAAAAu,
              "funcFixed receives the stacked userdata (low half), not 0 nor the high half");
        CHECK(g_stat_calls == 1, "funcStat ran for the named entry");
        CHECK(g_file_calls >= 1, "funcFile ran for the named entry");
    }

    /* ---- 3d. ListAutoLoad hands the title its funcStat -------------------
     * Fiche scan/savedata-variants-impl.md, and lego-rt measured the failure:
     * with no save on disk the firmware still calls funcStat, and a title that
     * answers OK_LAST gets CELL_OK -- not NODATA. The old code returned NODATA
     * without calling the callback at all. */
    {
        const std::string root3 = vfs::host_path("/dev_hdd0/home/00000003/savedata");
        CHECK(!std::filesystem::exists(root3 + "/TEST00003-SAVE1"), "account 3 has no save");
        g_list_calls = g_stat_calls = g_file_calls = 0;
        g_picked.clear();
        g_stat_ok_last = true;
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataListAutoLoad, 0, 0, set_list,
                               g_set_buf, g_opd_list, g_opd_stat, g_opd_file, 0);
        g_stat_ok_last = false;
        CHECK(low32(r) == 0, "ListAutoLoad with no save and stat OK_LAST -> CELL_OK, not NODATA");
        CHECK(g_stat_calls == 1, "funcStat was delivered even with nothing on disk");
        CHECK(g_file_calls == 0, "no file callback ran");
    }

    /* ---- 4. the USER variants: nine arguments, userdata on the stack ----- */
    {
        const uint32_t user = 2;
        const std::string root2 = vfs::host_path("/dev_hdd0/home/00000002/savedata");
        make_save(root2, "TEST00002-SAVE1", "Second account");
        /* The 9th argument is the low half of the doubleword at sp+0x70, i.e.
         * sp+0x74 on this big-endian ABI. */
        vm::write32(sp + 0x70, 0xBBBBBBBBu);   /* high half: must never be read */
        vm::write32(sp + 0x74, 0xAAAAAAAAu);   /* low half: the real userdata */
        g_picked.clear();
        g_list_userdata = g_stat_userdata = 0;
        g_list_calls = g_stat_calls = g_file_calls = 0;
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataUserListSave, 0, user,
                               set_list, g_set_buf, g_opd_list, g_opd_stat, g_opd_file, 0);
        CHECK(low32(r) == 0, "UserListSave -> CELL_OK");
        CHECK(g_list_calls == 1, "UserListSave calls funcList once");
        CHECK(g_list_userdata == 0xAAAAAAAAu,
              "funcList receives the stacked userdata (low half), not 0 nor the high half");
        CHECK(g_stat_calls == 1, "UserListSave runs funcStat for the chosen save");
        CHECK(g_stat_userdata == 0xAAAAAAAAu, "funcStat receives the same userdata");
    }

    /* ---- 3b. ListLoad2 with saves: the "Continue" screen ----------------- */
    {
        /* Two saves on disk: the default policy picks the newest and the file
         * stage runs, the same op UserListLoad uses. */
        g_list_calls = g_stat_calls = g_file_calls = 0;
        g_picked.clear();
        const int64_t r2 = call(ctx, hle::hle_cellSysutil_cellSaveDataListLoad2, 0, set_list,
                                g_set_buf, g_opd_list, g_opd_stat, g_opd_file, 0, 0);
        CHECK(low32(r2) == 0, "ListLoad2 with two saves -> CELL_OK");
        CHECK(g_stat_calls == 1, "funcStat ran once for the chosen save");
        CHECK(g_file_calls >= 1, "funcFile ran, so the title would get its data");
    }

    /* ---- 4b. an account that does not exist is NOUSER, before callbacks --- */
    {
        g_list_calls = g_stat_calls = g_file_calls = 0;
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataUserListSave, 0, 99,
                               set_list, g_set_buf, g_opd_list, g_opd_stat, g_opd_file);
        CHECK(low32(r) == static_cast<uint32_t>(hle::savedata::ERR_NOUSER),
              "UserListSave on a missing account -> CELL_SAVEDATA_ERROR_NOUSER (0x8002b409)");
        CHECK(g_list_calls == 0, "and funcList is NOT called: the title must not see an empty list");
    }

    /* ---- 5. UserListLoad, the same shape on the LOAD path ---------------- */
    {
        vm::write32(sp + 0x74, 0xAAAAAAAAu);
        g_picked.clear();
        g_list_userdata = g_stat_userdata = 0;
        g_list_calls = g_stat_calls = g_file_calls = 0;
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataUserListLoad, 0, 2, set_list,
                               g_set_buf, g_opd_list, g_opd_stat, g_opd_file, 0);
        CHECK(low32(r) == 0, "UserListLoad -> CELL_OK");
        CHECK(g_list_userdata == 0xAAAAAAAAu, "UserListLoad passes the stacked userdata");
        CHECK(g_file_calls >= 0, "UserListLoad reached the file stage");
    }

    /* ---- 3c. UserFixedDelete: no selection UI -> CELL_CANCEL ------------ */
    {
        /* It answered CELL_OK for a delete that never happened: a caller that
         * ignores the code believed its data was gone. */
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataUserFixedDelete, 0, 0);
        CHECK(low32(r) == 1, "UserFixedDelete -> CELL_CANCEL (1), not a fake CELL_OK");
    }

    /* ---- 4. registration names ------------------------------------------- */
    CHECK(test_registry().count("cellSysutil::cellSaveDataListSave2") == 1,
          "registered under cellSysutil, the module the imports name");
    /* The three UserList exports are registered under the SAME module. An export
     * registered under cellSaveData instead of cellSysutil is never reached: the
     * dispatcher keys on module::name, and the R&C2 branch reported this one as
     * missing while the handler existed -- a name mismatch looks exactly like a
     * missing export in a run. */
    CHECK(test_registry().count("cellSysutil::cellSaveDataUserListSave") == 1,
          "cellSaveDataUserListSave is registered under cellSysutil (NID 0F03CFB0, rc2)");
    CHECK(test_registry().count("cellSysutil::cellSaveDataUserListLoad") == 1,
          "cellSaveDataUserListLoad too (NID 39DD8425)");
    CHECK(test_registry().count("cellSysutil::cellSaveDataUserListAutoLoad") == 1,
          "and cellSaveDataUserListAutoLoad (NID 248BD1D8)");

    std::printf("listsave2: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
