/* ps3base -- the three cellSaveData gaps of section 1 that
 * fiches/correspondance-finale.md still listed as OUVERT: 1.8, 1.9, 1.10.
 *
 * 1.8  NOSPACE / SIZEOVER / NOTSUPPORTED are declared and never answered. The
 *      decision not to answer them is the reference's own behaviour
 *      (refs/.../cellSaveData.cpp:45, :50, :52 are STR_CASE only, :415 is the
 *      dialog text for a CBRESULT the TITLE returned). The header was one
 *      declaration short, so an audit of "what can this import answer" read one
 *      short; NOTSUPPORTED 0x8002b40c is now declared, as in
 *      refs/.../cellSaveData.h:22, and nothing returns it.
 *
 * 1.9  hddFreeSizeKB is 40 GiB - 256 KiB in BOTH structures the title reads
 *      (refs/.../cellSaveData.cpp:1561 StatGet, :1210 DoneGet). Measured below
 *      through the handler that fills CellSaveDataStatGet, not read off the
 *      source: funcStat sees the value the title would see.
 *
 * 1.10 The delays. 200 ms (80 ms for a new save) from the AutoSave/AutoLoad call
 *      to funcStat, 630 ms (+550 modified, +50 per file, +280 per secure file)
 *      to the return (:1687-1690, :1930-1934) -- and the half that was still
 *      missing, 500 ms when modified / 100 ms otherwise for every NON-AUTO
 *      variant (:1938). The four timed checks below measure a real clock; they
 *      are lower bounds, so a slow host cannot make them pass by accident and
 *      the unpatched code (which answered in ~1 ms) fails them.
 *
 * The harness is tests/listsave2.cpp's: the handler bodies are linked in, the
 * guest callbacks are plain C++ dispatched by descriptor address.
 */
#include "runtime/memory.h"
#include "runtime/vfs.h"
#include "hle/cellgame_hle.h"
#include "hle/savedata_hle.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../runtime/src/hle/cellSaveData.cpp"

namespace {
using Clock = std::chrono::steady_clock;

std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
std::vector<std::function<void(ppu::Context&)>> g_queue;

/* Timings, in microseconds from the start of the call being measured. */
Clock::time_point g_start;
uint64_t g_stat_us = 0;
uint64_t g_file_us = 0;

int g_list_calls = 0, g_stat_calls = 0, g_file_calls = 0, g_done_calls = 0;
uint32_t g_opd_list = 0, g_opd_stat = 0, g_opd_file = 0, g_opd_done = 0;
std::string g_picked;

/* What the title sees: statGet->hddFreeSizeKB is the first word. */
int32_t g_stat_free_kb = 0;
/* statSet->setParam: a POINTER to the system-file param block. Non-zero is what
 * a save path requires, and its presence is what makes a save "modified". */
uint32_t g_param_ptr = 0;

/* One OP_WRITE before the OK_LAST, to make has_modified true the way a real
 * save does it. */
bool g_file_writes = false;
uint32_t g_write_name = 0;
uint32_t g_write_buf = 0;
}  // namespace

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
void sysutil_post(std::function<void(ppu::Context&)> fn) { g_queue.push_back(std::move(fn)); }

void call_guest(ppu::Context&, uint32_t opd, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t,
                uint64_t) {
    const uint32_t cb = static_cast<uint32_t>(a0);
    if (opd == g_opd_list) {              /* funcList(cb, listGet, listSet) */
        g_list_calls++;
        if (!g_picked.empty()) {
            const uint32_t set = static_cast<uint32_t>(a2);
            vm::write32(set + 0x08, 1);   /* fixedList */
            vm::write32(set + 0x0C, 0);   /* userdata the title passes through */
        }
        vm::write32(cb, 0);
        return;
    }
    if (opd == g_opd_stat) {              /* funcStat(cb, statGet, statSet) */
        g_stat_calls++;
        g_stat_us = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - g_start).count());
        const uint32_t sg = static_cast<uint32_t>(a1);
        g_stat_free_kb = static_cast<int32_t>(vm::read32(sg + 0x0));
        /* statSet->setParam is a POINTER to the system-file param block. */
        vm::write32(static_cast<uint32_t>(a2) + 0x0, g_param_ptr);
        vm::write32(cb, 0);
        return;
    }
    if (opd == g_opd_file) {              /* funcFile(cb, fileGet, fileSet) */
        g_file_calls++;
        g_file_us = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - g_start).count());
        const uint32_t fs = static_cast<uint32_t>(a2);
        if (g_file_writes && g_file_calls == 1) {
            /* CellSaveDataFileSet: fileOperation 0x0, fileType 0x8,
             * fileName 0x1C, fileOffset 0x20, fileSize 0x24, fileBufSize 0x28,
             * fileBuf 0x2C (runtime/src/hle/cellSaveData.cpp file_op). */
            vm::write32(fs + 0x00, 1);            /* CELL_SAVEDATA_FILEOP_WRITE */
            vm::write32(fs + 0x08, 1);            /* FILETYPE_NORMALFILE */
            vm::write32(fs + 0x1C, g_write_name);
            vm::write32(fs + 0x20, 0);
            vm::write32(fs + 0x24, 8);
            vm::write32(fs + 0x28, 8);
            vm::write32(fs + 0x2C, g_write_buf);
            vm::write32(cb, 0);                   /* OK_NEXT: one more callback */
            return;
        }
        vm::write32(cb, hle::savedata::CBRESULT_OK_LAST);
        return;
    }
    if (opd == g_opd_done) {
        g_done_calls++;
        return;
    }
}
}  // namespace hle

namespace hle {
namespace msgdialog {
int32_t open(uint32_t, const char*, uint32_t, uint32_t) { return 0; }
bool is_open() { return false; }
}  // namespace msgdialog
}  // namespace hle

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

int64_t call(ppu::Context& ctx, void (*fn)(ppu::Context&, uint8_t*), uint64_t a0 = 0,
             uint64_t a1 = 0, uint64_t a2 = 0, uint64_t a3 = 0, uint64_t a4 = 0, uint64_t a5 = 0,
             uint64_t a6 = 0, uint64_t a7 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    ctx.gpr[6] = a3;
    ctx.gpr[7] = a4;
    ctx.gpr[8] = a5;
    ctx.gpr[9] = a6;
    ctx.gpr[10] = a7;
    g_start = Clock::now();
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}
uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }

uint64_t since_ms() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - g_start).count());
}
uint64_t us_since_start() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - g_start).count());
}

void make_save(const std::string& root, const std::string& dir, const char* title) {
    std::filesystem::create_directories(root + "/" + dir);
    std::vector<hle::cellgame::SfoEntry> e = {
        {"SAVEDATA_DIRECTORY", dir, 64},
        {"TITLE_ID", "SD1900001", 16},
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

std::string read_file(const std::string& path) {
    std::string out;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return out;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) != 0) out.append(buf, n);
    std::fclose(f);
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string root_arg = (argc > 1) ? argv[1] : "..";
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    const std::string vfs_dir = "/tmp/opencode/sd19-vfs";
    std::filesystem::remove_all(vfs_dir);
    setenv("PS3BASE_VFS_DIR", vfs_dir.c_str(), 1);
    const std::string root = vfs::host_path("/dev_hdd0/home/00000001/savedata");
    CHECK(!root.empty(), "the VFS resolves the save root");

    const uint32_t set_list = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t set_buf = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t prefix = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t buf = vm::alloc(vm::Region::Stack, 0x400, 0x10);
    const uint32_t sp = vm::alloc(vm::Region::Stack, 0x400, 0x10);
    const uint32_t name_existing = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t name_new = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    const uint32_t param = vm::alloc(vm::Region::Stack, 0x800, 0x10);
    const uint32_t data = vm::alloc(vm::Region::Stack, 0x40, 0x10);
    g_write_name = vm::alloc(vm::Region::Stack, 0x40, 0x10);
    g_opd_list = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    g_opd_stat = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    g_opd_file = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    g_opd_done = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    CHECK(set_list && set_buf && prefix && buf && sp && name_existing && name_new && param &&
              data && g_write_name && g_opd_list && g_opd_stat && g_opd_file && g_opd_done,
          "guest memory allocated");

    g_param_ptr = param;
    g_write_buf = data;

    hle::put_str(prefix, "SD19", 32);
    hle::put_str(name_existing, "SD1900001-SLOT1", hle::savedata::DIRNAME_SIZE);
    hle::put_str(name_new, "SD1900001-FRESH", hle::savedata::DIRNAME_SIZE);
    hle::put_str(g_write_name, "GAMEDATA", 13);
    hle::put_str(param + 0x000, "Slot 1", 128);
    hle::put_str(param + 0x080, "Slot 1", 128);
    std::memcpy(vm::ptr(data), "sd19data", 8);

    vm::write32(set_list + 0x0, 0);   /* sort by mtime */
    vm::write32(set_list + 0x4, 0);
    vm::write32(set_list + 0x8, prefix);
    vm::write32(set_buf + 0x0, 8);       /* dirListMax */
    vm::write32(set_buf + 0x4, 3);       /* fileListMax */
    vm::write32(set_buf + 0x20, 0x200);  /* bufSize */
    vm::write32(set_buf + 0x24, buf);

    ppu::Context ctx;
    ctx.gpr[1] = sp;   /* the 9-argument variants read userdata at sp+0x70 */

    make_save(root, "SD1900001-SLOT1", "Slot 1");

    /* --- 1.8: the error table is complete, and still answers none of them --- */

    /* refs/.../cellSaveData.h:15, :20, :22. A transposed digit here is the
     * failure mode this project keeps repeating, so the four values around it
     * are pinned too. */
    CHECK(hle::savedata::ERR_NOSPACE == static_cast<int32_t>(0x8002b405),
          "NOSPACE is 0x8002b405 (cellSaveData.h:15)");
    CHECK(hle::savedata::ERR_SIZEOVER == static_cast<int32_t>(0x8002b40a),
          "SIZEOVER is 0x8002b40a (cellSaveData.h:20)");
    CHECK(hle::savedata::ERR_NODATA == static_cast<int32_t>(0x8002b40b),
          "NODATA is 0x8002b40b (cellSaveData.h:21)");
    CHECK(hle::savedata::ERR_NOTSUPPORTED == static_cast<int32_t>(0x8002b40c),
          "NOTSUPPORTED is 0x8002b40c (cellSaveData.h:22) and is now declared here");
    CHECK(hle::savedata::ERR_NOTSUPPORTED != hle::savedata::ERR_NODATA,
          "NOTSUPPORTED is not NODATA with a different name");
    {
        /* The reference answers none of the three on any reachable path, so the
         * handler must not either: a body that starts returning one is the
         * invented behaviour the fiche asks us not to add. */
        const std::string src = read_file(root_arg + "/runtime/src/hle/cellSaveData.cpp");
        CHECK(!src.empty(), "cellSaveData.cpp is readable");
        int users = 0;
        for (const char* token : {"ERR_NOSPACE", "ERR_SIZEOVER", "ERR_NOTSUPPORTED"}) {
            size_t at = 0;
            while ((at = src.find(token, at)) != std::string::npos) {
                users++;
                at += std::strlen(token);
            }
        }
        CHECK(users == 0, "no path in cellSaveData.cpp answers NOSPACE/SIZEOVER/NOTSUPPORTED");
    }

    /* --- 1.9: hddFreeSizeKB, in the structure the title actually reads ------ */

    CHECK(hle::savedata::HDD_FREE_SIZE_KB == 40 * 1024 * 1024 - 256,
          "40 GiB - 256 KiB, the number the reference writes at :1561 and :1210");
    CHECK(hle::savedata::HDD_FREE_SIZE_KB == 41942784, "which is 41942784 KiB");
    {
        hle::savedata::DoneGet d;
        CHECK(d.hdd_free_size_kb == hle::savedata::HDD_FREE_SIZE_KB,
              "CellSaveDataDoneGet and CellSaveDataStatGet are the same number");
    }
    {
        /* Through the handler: what the title's funcStat finds at
         * CellSaveDataStatGet.hddFreeSizeKB (offset 0). */
        g_stat_calls = 0;
        g_stat_free_kb = 0;
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataAutoLoad2, 0, name_existing,
                              0, set_buf, g_opd_stat, g_opd_file, 0);
        CHECK(low32(r) == 0, "AutoLoad2 on an existing save -> CELL_OK");
        CHECK(g_stat_calls == 1, "funcStat ran, so there is a structure to read");
        CHECK(g_stat_free_kb == hle::savedata::HDD_FREE_SIZE_KB,
              "the title reads 40 GiB - 256 KiB in statGet->hddFreeSizeKB");
    }

    /* --- 1.10: the delays ------------------------------------------------ */

    CHECK(hle::savedata::list_delay_us(false) == 100'000,
          "a non-AUTO operation with nothing modified returns no earlier than 100 ms (:1938)");
    CHECK(hle::savedata::list_delay_us(true) == 500'000,
          "a non-AUTO operation that modified data returns no earlier than 500 ms (:1938)");

    /* The non-AUTO rule, measured: a ListLoad2 that ends with funcFile OK_LAST
     * and modifies nothing. Before this fix it answered in well under a
     * millisecond. */
    uint64_t list_load_ms = 0, list_load_stat_us = 0;
    {
        g_list_calls = g_stat_calls = g_file_calls = 0;
        g_picked.clear();
        g_file_writes = false;
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataListLoad2, 0, set_list,
                               set_buf, g_opd_list, g_opd_stat, g_opd_file, 0);
        list_load_ms = since_ms();
        list_load_stat_us = g_stat_us;
        CHECK(low32(r) == 0, "ListLoad2 with a save -> CELL_OK");
        CHECK(g_file_calls >= 1, "funcFile ran, so the operation reached its end");
        CHECK(list_load_ms >= 100, "ListLoad2 takes at least 100 ms (refs/...:1938)");
        /* Proof the wait is the RETURN bound and not a bound before funcStat: the
         * stat callback had already returned when the remaining ~100 ms began. */
        CHECK(list_load_stat_us + 90'000 <= us_since_start(),
              "the non-AUTO delay is spent after funcStat, not before it");
    }

    /* The same rule with a modification: one OP_WRITE, then OK_LAST. */
    uint64_t list_save_ms = 0;
    {
        g_list_calls = g_stat_calls = g_file_calls = 0;
        g_picked = "SD1900001-SLOT1";
        g_file_writes = true;
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataListSave2, 0, set_list,
                               set_buf, g_opd_list, g_opd_stat, g_opd_file, 0);
        list_save_ms = since_ms();
        g_file_writes = false;
        CHECK(low32(r) == 0, "ListSave2 with a write -> CELL_OK");
        CHECK(g_file_calls == 2, "funcFile ran twice: the write, then OK_LAST");
        CHECK(list_save_ms >= 500,
              "a modified non-AUTO save takes at least 500 ms (:1938), not 100");
    }

    /* The AUTO bound, measured from the call: 200 ms before funcStat on an
     * existing save, then the 630 ms return bound. */
    uint64_t auto_stat_us = 0;
    {
        g_stat_calls = g_file_calls = 0;
        g_file_writes = false;
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataAutoLoad2, 0, name_existing,
                              0, set_buf, g_opd_stat, g_opd_file, 0);
        auto_stat_us = g_stat_us;
        const uint64_t ms = since_ms();
        CHECK(low32(r) == 0, "AutoLoad2 -> CELL_OK");
        CHECK(auto_stat_us >= 200'000,
              "AutoLoad2 does not call funcStat before 200 ms have passed (:1690)");
        CHECK(ms >= 630, "AutoLoad2 does not return before 630 ms (:1934)");
        /* The stat bound is an AUTO property. If it leaked onto the LIST path,
         * ListLoad2's funcStat would arrive as late as this one; it arrived more
         * than 150 ms earlier. Relative, so a slowly loading host cannot fail it
         * as long as its own overhead stays under 50 ms. */
        CHECK(list_load_stat_us + 150'000 <= auto_stat_us,
              "the 200 ms stat bound is NOT on the non-AUTO path");
    }

    /* A new save: 80 ms, not 200. */
    {
        g_stat_calls = g_file_calls = 0;
        g_file_writes = false;
        const int64_t r = call(ctx, hle::hle_cellSysutil_cellSaveDataAutoSave2, 0, name_new, 0,
                               set_buf, g_opd_stat, g_opd_file, 0);
        const uint64_t stat = g_stat_us, ms = since_ms();
        CHECK(low32(r) == 0, "AutoSave2 to a new directory -> CELL_OK");
        CHECK(g_stat_calls == 1 && g_file_calls >= 1, "the stat and file callbacks ran");
        CHECK(stat >= 80'000, "a new save waits 80 ms before funcStat, not 200 (:1690)");
        CHECK(ms >= 630, "and does not return before 630 ms (:1934)");
        CHECK(std::filesystem::exists(root + "/SD1900001-FRESH/PARAM.SFO"),
              "the save it was told about exists on disk");
    }

    std::printf("sd19: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
