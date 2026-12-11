/* ps3base -- cellSaveDataListSave2, driven through the handler.
 *
 * Fiche docs/conformite/scan/savedata-listsave.json, politique
 * docs/conformite/decisions/ui-systeme.md. The properties:
 *
 *   1. funcList receives the enumerated saves (dirNum/dirListNum/buf) and can
 *      pick one through fixedList;
 *   2. the picked entry then goes through run_op's sequence: funcStat first,
 *      funcFile per file, funcDone last;
 *   3. with no fixedList the default choice picks the most recent save;
 *   4. with nothing to pick the answer is CELL_CANCEL (1), the console's
 *      answer when no dialogue exists -- not CELL_OK on a save that was never
 *      written.
 *
 * ETAT : WIP. Le test compile, se linke et s'execute dans le sandbox, mais 5 de
 * ses 14 verifications echouent encore : l'enumeration ne voit pas les deux
 * sauvegardes que la fixture ecrit (prefixe ou PARAM.SFO construit par la
 * fixture, a trancher), donc funcStat/funcFile ne partent pas. Il n'est PAS
 * enregistre dans CMakeLists.txt tant qu'il n'est pas vert, pour ne pas casser
 * la suite. Ne pas le lire comme une preuve que ListSave2 fonctionne.
 *
 * No game, no GPU, no threads. The VFS root is a temporary directory created by
 * the test; the guest callbacks are plain C++ functions dispatched by address.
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
int g_stat_calls = 0;
int g_file_calls = 0;
int g_list_calls = 0;
std::string g_picked;      /* what the fake funcList puts in fixedList */
uint32_t g_opd_list = 0, g_opd_stat = 0, g_opd_file = 0;   /* allocated guest descriptors */
uint32_t g_list_dir_num = 0;
}

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
void sysutil_post(std::function<void(ppu::Context&)> fn) { g_queue.push_back(std::move(fn)); }

/* The guest trampoline, dispatched by the descriptor address the handler was
 * given. funcList writes OK_NEXT and a fixedList naming g_picked; funcStat
 * agrees and asks for a PARAM.SFO; funcFile returns OK_LAST so the loop ends
 * after one file. */
void call_guest(ppu::Context&, uint32_t opd, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t,
                uint64_t) {
    if (opd == g_opd_list) {   /* funcList(cbResult, listGet, listSet) */
        g_list_calls++;
        g_list_dir_num = vm::read32(static_cast<uint32_t>(a1) + 0x0);
        if (!g_picked.empty()) {
            const uint32_t set = static_cast<uint32_t>(a2);
            vm::write32(set + 0x08, 1);
            vm::write32(set + 0x0C, set + 0x100);
            put_str(set + 0x100, g_picked, savedata::DIRNAME_SIZE);
        }
        vm::write32(static_cast<uint32_t>(a0), 0);
        return;
    }
    if (opd == g_opd_stat) {   /* funcStat(cbResult, statGet, statSet) */
        g_stat_calls++;
        vm::write32(static_cast<uint32_t>(a2) + 0x0, 1);   /* setParam: write the SFO */
        vm::write32(static_cast<uint32_t>(a0), 0);
        return;
    }
    if (opd == g_opd_file) {   /* funcFile(cbResult, fileGet, fileSet) */
        g_file_calls++;
        vm::write32(static_cast<uint32_t>(a0), savedata::CBRESULT_OK_LAST);
        return;
    }
}
}

namespace cbwatch {
void note_register(const char*, uint32_t, uint32_t) {}
void note_call(const char*, uint32_t, uint64_t) {}
}

/* The services the handler reaches for outside guest memory. */
namespace hle {
namespace msgdialog {
int32_t open(uint32_t, const char*, uint32_t, uint32_t) { return 0; }
bool is_open() { return false; }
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

int64_t call(ppu::Context& ctx, void (*fn)(ppu::Context&, uint8_t*), uint64_t a0 = 0, uint64_t a1 = 0,
             uint64_t a2 = 0, uint64_t a3 = 0, uint64_t a4 = 0, uint64_t a5 = 0, uint64_t a6 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    ctx.gpr[6] = a3;
    ctx.gpr[7] = a4;
    ctx.gpr[8] = a5;
    ctx.gpr[9] = a6;
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}

uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }

/* A save directory the way the console stores one: a readable PARAM.SFO whose
 * SAVEDATA_DIRECTORY names the guest-visible directory. */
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
    /* A private VFS root, so the handler's save_root() lands somewhere we
     * control and nothing outside it is touched. */
    const std::string vfs_dir = "/tmp/opencode/listsave2-vfs";
    std::filesystem::remove_all(vfs_dir);
    setenv("PS3BASE_VFS_DIR", vfs_dir.c_str(), 1);
    const std::string root = vfs::host_path("/dev_hdd0/home/00000001/savedata");
    CHECK(!root.empty(), "the VFS resolves the save root");

    const uint32_t set_list = 0x20000000u, set_buf = 0x20001000u;
    const uint32_t prefix = 0x20002000u, buf = 0x20003000u;
    CHECK(vm::map(set_list, 0x1000) && vm::map(set_buf, 0x1000) && vm::map(prefix, 0x1000) &&
              vm::map(buf, 0x1000),
          "guest memory for the arguments");
    put_str(prefix, "TEST", 32);

    ppu::Context ctx;

    /* ---- 1. nothing to save: CELL_CANCEL, and nothing written ------------- */
    {
        vm::write32(set_list + 0x0, 0);   /* sort by mtime */
        vm::write32(set_list + 0x4, 0);
        vm::write32(set_list + 0x8, prefix);
        vm::write32(set_buf + 0x0, 8);      /* dirListMax */
        vm::write32(set_buf + 0x4, 3);      /* fileListMax */
        vm::write32(set_buf + 0x20, 0x200); /* bufSize */
        vm::write32(set_buf + 0x24, buf);
        g_list_calls = g_stat_calls = g_file_calls = 0;
        g_picked.clear();
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataListSave2, 0, set_list, set_buf,
                               g_opd_list, g_opd_stat, g_opd_file, 0);
        CHECK(low32(r) == 1, "an empty account answers CELL_CANCEL (1), not CELL_OK");
        CHECK(g_list_calls == 1, "funcList was called even with nothing to list");
        CHECK(g_stat_calls == 0 && g_file_calls == 0, "no stat and no file callback ran");
    }

    /* ---- 2. one save, chosen by the default policy ------------------------ */
    {
        make_save(root, "TEST00001-SAVE1", "First");
        make_save(root, "TEST00001-SAVE2", "Second");
        /* Make SAVE2 strictly newer, so "the most recent" is unambiguous. */
        std::filesystem::last_write_time(root + "/TEST00001-SAVE2",
                                         std::filesystem::file_time_type::clock::now());
        g_list_calls = g_stat_calls = g_file_calls = 0;
        g_picked.clear();
        unsetenv("PS3BASE_UI");   /* default policy */
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataListSave2, 0, set_list, set_buf,
                               g_opd_list, g_opd_stat, g_opd_file, 0);
        CHECK(low32(r) == 0, "a save exists -> CELL_OK");
        CHECK(g_list_calls == 1, "funcList ran once");
        CHECK(g_list_dir_num == 2, "the listing reported both saves");
        CHECK(g_stat_calls == 1, "funcStat ran once, through run_op");
        CHECK(g_file_calls >= 1, "funcFile ran at least once");
    }

    /* ---- 3. the title's own fixedList wins -------------------------------- */
    {
        g_list_calls = g_stat_calls = g_file_calls = 0;
        g_picked = "TEST00001-SAVE1";   /* funcList selects SAVE1 explicitly */
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataListSave2, 0, set_list, set_buf,
                               g_opd_list, g_opd_stat, g_opd_file, 0);
        CHECK(low32(r) == 0, "an explicit selection saves without a dialogue");
        CHECK(g_stat_calls == 1 && g_file_calls >= 1, "the stat/file sequence ran for it");
    }

    /* ---- 4. registration name -------------------------------------------- */
    {
        const auto& reg = test_registry();
        CHECK(reg.count("cellSysutil::cellSaveDataListSave2") == 1,
              "registered under cellSysutil, the module the imports name");
    }

    std::printf("listsave2: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
