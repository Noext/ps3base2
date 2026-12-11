#include "common.h"
#include "runtime/pgwrite.h"
#include "savedata_hle.h"
#include "savedata_sfo.h"   /* gta: savedata::looks_encrypted */

#include "runtime/cbwatch.h"
#include "runtime/force.h"
#include "runtime/msgdialog.h"
#include "runtime/vfs.h"
#include "runtime/compat.h"

#include <sys/stat.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fsys = std::filesystem;

namespace hle {

namespace {

constexpr int32_t ERR_CBRESULT = static_cast<int32_t>(0x8002b401);
constexpr int32_t ERR_ACCESS = static_cast<int32_t>(0x8002b402);
constexpr int32_t ERR_PARAM = static_cast<int32_t>(0x8002b404);
constexpr int32_t ERR_NODATA = static_cast<int32_t>(0x8002b40b);

constexpr int32_t CB_OK_LAST = 1;
constexpr int32_t CB_OK_NEXT = 0;
constexpr int32_t CB_OK_LAST_NOCONFIRM = 2;

constexpr uint32_t OP_READ = 0;
constexpr uint32_t OP_WRITE = 1;
constexpr uint32_t OP_DELETE = 2;
constexpr uint32_t OP_WRITE_NOTRUNC = 3;

constexpr uint32_t CB_RESULT = 0x0;
constexpr uint32_t STAT_GET = 0x100;
constexpr uint32_t STAT_SET = 0x800;
constexpr uint32_t FILE_GET = 0x900;
constexpr uint32_t FILE_SET = 0xA00;
constexpr uint32_t DONE_GET = 0xC00;
constexpr uint32_t SCRATCH_SIZE = 0x1000;

/* gta-xbox-runtime: anything below the first mapped guest address is not a
 * function. range_mapped accepts 0x4ad -- it is inside the 8 GiB mapping -- and
 * call_guest then jumps to a pointer that is not an OPD at all. */
constexpr uint32_t kLowestCallable = 0x10000u;

/* CellSaveDataDoneGet, refs/.../cellSaveData.h:320-327:
 *   be s32 excResult; char dirName[32]; be s32 sizeKB; be s32 hddFreeSizeKB;
 *   char reserved[64]; */
constexpr uint32_t DG_EXC = 0x00;
constexpr uint32_t DG_DIR = 0x04;
constexpr uint32_t DG_SIZE_KB = 0x24;
constexpr uint32_t DG_FREE_KB = 0x28;
constexpr uint32_t DG_SIZE = 0x6C;

constexpr uint32_t SG_FREE_KB = 0x0;
constexpr uint32_t SG_IS_NEW = 0x4;
constexpr uint32_t SG_DIR = 0x8;
constexpr uint32_t SG_PARAM = 0x40;
constexpr uint32_t SG_BIND = 0x650;
constexpr uint32_t SG_SIZE_KB = 0x654;
constexpr uint32_t SG_SYS_SIZE_KB = 0x658;
constexpr uint32_t SG_FILE_NUM = 0x65C;
constexpr uint32_t SG_FILE_LIST_NUM = 0x660;
constexpr uint32_t SG_FILE_LIST = 0x664;
constexpr uint32_t SG_SIZE = 0x6A8;

constexpr uint32_t P_TITLE = 0x0;
constexpr uint32_t P_SUBTITLE = 0x80;
constexpr uint32_t P_DETAIL = 0x100;
constexpr uint32_t P_ATTRIBUTE = 0x500;
constexpr uint32_t P_LIST_PARAM = 0x508;

std::mutex g_lock;
uint32_t g_scratch = 0;

const char* content_name(uint32_t type) {
    switch (type) {
    case 2: return "ICON0.PNG";
    case 3: return "ICON1.PAM";
    case 4: return "PIC1.PNG";
    case 5: return "SND0.AT3";
    default: return nullptr;
    }
}

uint32_t content_type(const std::string& name) {
    if (name == "ICON0.PNG") return 2;
    if (name == "ICON1.PAM") return 3;
    if (name == "PIC1.PNG") return 4;
    if (name == "SND0.AT3") return 5;
    return 1;
}

struct PsfEntry {
    uint16_t fmt;
    uint32_t max;
    std::string str;
    uint32_t num;
};

void write_psf(const std::string& path, const std::map<std::string, PsfEntry>& entries) {
    std::string keys;
    std::vector<uint8_t> data;
    std::vector<uint8_t> index;
    auto put16 = [](std::vector<uint8_t>& v, uint16_t x) { v.push_back(uint8_t(x)); v.push_back(uint8_t(x >> 8)); };
    auto put32 = [](std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; i++) v.push_back(uint8_t(x >> (8 * i))); };
    for (const auto& [key, e] : entries) {
        put16(index, static_cast<uint16_t>(keys.size()));
        put16(index, e.fmt);
        uint32_t len = e.fmt == 0x0404 ? 4 : static_cast<uint32_t>(std::min<size_t>(e.str.size() + (e.fmt == 0x0204 ? 1 : 0), e.max));
        put32(index, len);
        put32(index, e.max);
        put32(index, static_cast<uint32_t>(data.size()));
        keys += key;
        keys.push_back('\0');
        size_t at = data.size();
        data.resize(at + e.max, 0);
        if (e.fmt == 0x0404) {
            for (int i = 0; i < 4; i++) data[at + i] = uint8_t(e.num >> (8 * i));
        } else {
            std::memcpy(&data[at], e.str.data(), std::min<size_t>(e.str.size(), e.max));
        }
    }
    while (keys.size() % 4) keys.push_back('\0');
    std::vector<uint8_t> out = {0, 'P', 'S', 'F'};
    put32(out, 0x101);
    put32(out, static_cast<uint32_t>(20 + index.size()));
    put32(out, static_cast<uint32_t>(20 + index.size() + keys.size()));
    put32(out, static_cast<uint32_t>(entries.size()));
    out.insert(out.end(), index.begin(), index.end());
    out.insert(out.end(), keys.begin(), keys.end());
    out.insert(out.end(), data.begin(), data.end());
    if (FILE* f = std::fopen(path.c_str(), "wb")) {
        std::fwrite(out.data(), 1, out.size(), f);
        std::fclose(f);
    }
}

void write_param(const std::string& dir, const std::string& dir_name, uint32_t param) {
    /* gta-xbox-runtime: CellSaveDataSystemFileParam is 0x610 bytes and every read
     * below goes through this pointer. The guard is here, in the function that
     * reads, and tests/savedata_guards.cpp requires this line. */
    if (!vm::range_mapped(param, 0x610)) return;
    std::map<std::string, PsfEntry> e;
    e["CATEGORY"] = {0x0204, 4, "SD", 0};
    e["TITLE"] = {0x0204, 128, gstr(param + P_TITLE, 128), 0};
    e["SUB_TITLE"] = {0x0204, 128, gstr(param + P_SUBTITLE, 128), 0};
    e["DETAIL"] = {0x0204, 1024, gstr(param + P_DETAIL, 1024), 0};
    e["ATTRIBUTE"] = {0x0404, 4, "", vm::read32(param + P_ATTRIBUTE)};
    e["SAVEDATA_DIRECTORY"] = {0x0204, 64, dir_name, 0};
    e["SAVEDATA_LIST_PARAM"] = {0x0004, 8, gstr(param + P_LIST_PARAM, 8), 0};
    write_psf(dir + "/PARAM.SFO", e);
}

void fill_param(uint32_t param, const vfs::Psf& sfo) {
    /* gta-xbox-runtime: same 0x610-byte structure, guarded in the writer rather
     * than at the callers -- two of the three callers had it and a third would
     * have reintroduced the bug (tests/savedata_guards.cpp checks this line). */
    if (!vm::range_mapped(param, 0x610)) return;
    pgw::fill(param, 0, 0x610);
    put_str(param + P_TITLE, sfo.str("TITLE"), 128);
    put_str(param + P_SUBTITLE, sfo.str("SUB_TITLE"), 128);
    put_str(param + P_DETAIL, sfo.str("DETAIL"), 1024);
    vm::write32(param + P_ATTRIBUTE, sfo.num("ATTRIBUTE"));
    std::string lp = sfo.str("SAVEDATA_LIST_PARAM");
    pgw::write(param + P_LIST_PARAM, lp.data(), std::min<size_t>(lp.size(), 8));
}

std::string save_root() { return vfs::host_path("/dev_hdd0/home/00000001/savedata"); }

/* The account directory for a guest user id, as the 8-digit decimal the console
 * uses (home/00000001). Two accounts must not share one save slot. */
std::string user_dir(uint32_t user) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "%08u", user ? user : 1u);
    return buf;
}

int64_t file_time(const std::string& path, int which) {
    struct _stat64 st{};
    if (_stat64(path.c_str(), &st)) return 0;
    return which == 0 ? st.st_atime : which == 1 ? st.st_mtime : st.st_ctime;
}

using Clock = std::chrono::steady_clock;

uint64_t elapsed_us(Clock::time_point start) {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count());
}

/* Spend what is left of a lower bound the console measures from the start of
 * the operation. The reference sleeps with lv2_sleep_until(deadline), never for
 * a fixed duration after the work (cellSaveData.cpp:1690, :2288). */
void wait_until_elapsed(Clock::time_point start, uint64_t budget_us) {
    if (const uint64_t left = savedata::delay_remaining_us(budget_us, elapsed_us(start)))
        std::this_thread::sleep_for(std::chrono::microseconds(left));
}

struct Op {
    ppu::Context& ctx;
    std::string dir_name;
    std::string dir;
    uint32_t set_buf;
    uint32_t func_stat;
    uint32_t func_file;
    uint32_t userdata;
    bool save;
    /* cellSaveData's errDialog argument: 0 NONE, 1 ALWAYS, 2 NOREPEAT
     * (refs/.../cellSaveData.h:126-128). Read since forever, acted on now. */
    uint32_t err_dialog = 0;
    /* funcDone, when the operation has one. The AUTO variants pass null on the
     * console itself (cellSaveData.cpp:2477-2490 hands vm::null to savedata_op),
     * so zero here is the faithful value, not an omission; the LIST variants
     * carry one and it is delivered by call_done(). */
    uint32_t func_done = 0;
    /* SAVEDATA_OP_AUTO_SAVE / SAVEDATA_OP_AUTO_LOAD: the two operations the
     * console times from the CALL with the 200/80 ms and 630 ms lower bounds
     * (refs/.../cellSaveData.cpp:1687-1690, :1930-1934 test
     * `operation <= SAVEDATA_OP_AUTO_LOAD`). The LIST and FIXED variants share
     * this code with a different delay rule -- 100/500 ms from the end of
     * funcFile, :1938 -- which is why this is a flag and not a property of
     * run_op. */
    bool is_auto = false;
};

/* Defined below run_op; declared here so the error paths can report through it. */
int32_t report_cbresult(const Op& op, int32_t cbresult);

void fill_stat(const Op& op, uint32_t sg, bool exists) {
    /* gta-xbox-runtime: this writes SG_SIZE (0x6A8) bytes and reads three fields
     * through op.set_buf, whose only caller-side check is "not zero". */
    if (!vm::range_mapped(sg, SG_SIZE)) {
        LOG_WARN("savedata", "stat buffer 0x%08x is not %u mapped bytes", sg, unsigned(SG_SIZE));
        return;
    }
    if (!vm::range_mapped(op.set_buf, 0x28)) {
        LOG_WARN("savedata", "set buffer 0x%08x is not 0x28 mapped bytes", op.set_buf);
        return;
    }
    pgw::fill(sg, 0, SG_SIZE);
    /* 40 GiB - 256 KiB, the same number DoneGet carries
     * (refs/.../cellSaveData.cpp:1561 and :1210). */
    vm::write32(sg + SG_FREE_KB, static_cast<uint32_t>(savedata::HDD_FREE_SIZE_KB));
    vm::write32(sg + SG_IS_NEW, exists ? 0 : 1);
    put_str(sg + SG_DIR + 0x18, op.dir_name, 32);
    uint32_t list_max = vm::read32(op.set_buf + 4);
    uint32_t buf = vm::read32(op.set_buf + 0x24);
    uint32_t buf_size = vm::read32(op.set_buf + 0x20);
    /* gta-xbox-runtime: buf is an address the TITLE put in its own CellSaveDataSetBuf
     * and it goes back into the stat the title then walks. A non-zero but unmapped
     * value makes the title follow a pointer that is not there -- measured as signal
     * 11 on the auto_load thread 1.5 ms after a stat that reported success. */
    if (buf && buf_size && !vm::range_mapped(buf, buf_size)) {
        LOG_WARN("savedata", "file list 0x%08x+0x%x is not readable", buf, buf_size);
        return;
    }
    vm::write32(sg + SG_FILE_LIST, buf);
    if (!exists) return;
    vm::write64(sg + SG_DIR + 0x0, file_time(op.dir, 0));
    vm::write64(sg + SG_DIR + 0x8, file_time(op.dir, 1));
    vm::write64(sg + SG_DIR + 0x10, file_time(op.dir, 2));
    vfs::Psf sfo;
    sfo.load(op.dir + "/PARAM.SFO");
    fill_param(sg + SG_PARAM, sfo);
    /* The file list is sorted by name, exactly as firmware does it
     * (refs/.../cellSaveData.cpp:1613: alphabetical, or the PARAM.SFO
     * RPCS3_BLIST order for new saves). Our previous raw directory_iterator
     * order made the truncated list -- fileListMax is only 3 for this title --
     * keep a *different* subset of files every run, so the title could not
     * count on which entries it would see and abandoned the load.
     * The size added to sizeKB is rounded up per file (align(entry.size, 1024),
     * cellSaveData.cpp:1639), not summed then rounded once. */
    struct FileEnt {
        std::string name;
        std::string host;
        uint64_t size;
    };
    std::vector<FileEnt> files;
    uint64_t total = 0;
    std::error_code ec;
    for (const auto& de : fsys::directory_iterator(op.dir, ec)) {
        if (!de.is_regular_file()) continue;
        const std::string name = de.path().filename().string();
        /* The two system files firmware hides from the list, and only those
         * (refs/.../cellSaveData.cpp:1603 calls check_filename(name, false,
         * false), whose PARAM.SFO/PARAM.PFD test is the only exclusion).
         * Excluding the title's own METADATA was tried and MEASURED to change
         * nothing: fileNum went 4 -> 3 to match the count in METADATA's own
         * header, and the title's file callback still returned -2. */
        if (name == "PARAM.SFO" || name == "PARAM.PFD") continue;
        if (name.size() >= 13) continue;   /* CELL_SAVEDATA_FILENAME_SIZE */
        files.push_back({name, de.path().string(), de.file_size()});
    }
    std::sort(files.begin(), files.end(),
              [](const FileEnt& a, const FileEnt& b) { return a.name < b.name; });

    uint32_t n = 0, listed = 0;
    for (const FileEnt& f : files) {
        total += (f.size + 1023) & ~uint64_t(1023);
        n++;
        const uint32_t e = buf + listed * 0x38;
        if (listed < list_max && buf && (listed + 1) * 0x38 <= buf_size) {
            pgw::fill(e, 0, 0x38);
            /* CellSaveDataFileStat.fileType: SECUREFILE is 0, NORMALFILE is 1
             * (refs/.../cellSaveData.h:103). content_type() returns 1 for an
             * ordinary file, and the old code turned that into 0 -- it stamped
             * GAMEDATA, METADATA and THUMB as protected content. */
            vm::write32(e, content_type(f.name));
            vm::write64(e + 0x8, f.size);
            vm::write64(e + 0x10, file_time(f.host, 0));
            vm::write64(e + 0x18, file_time(f.host, 1));
            vm::write64(e + 0x20, file_time(f.host, 2));
            put_str(e + 0x28, f.name, 13);
            listed++;
        }
    }
    vm::write32(sg + SG_SIZE_KB, static_cast<uint32_t>(total / 1024));
    vm::write32(sg + SG_SYS_SIZE_KB, 35);
    vm::write32(sg + SG_FILE_NUM, n);
    vm::write32(sg + SG_FILE_LIST_NUM, listed);
}

int32_t file_op(const Op& op, uint32_t fs, uint32_t fg) {
    if (!fs || !vm::range_mapped(fs, 0x40)) return ERR_ACCESS;
    uint32_t oper = vm::read32(fs + 0x0);
    uint32_t type = vm::read32(fs + 0x8);
    std::string name = content_name(type) ? content_name(type) : gstr(vm::read32(fs + 0x1C), 13);
    if (name.empty()) return ERR_PARAM;
    std::string path = op.dir + "/" + name;
    uint32_t offset = vm::read32(fs + 0x20), size = vm::read32(fs + 0x24), buf_size = vm::read32(fs + 0x28), buf = vm::read32(fs + 0x2C);
    uint32_t done = 0;
    switch (oper) {
    case OP_READ: {
        /* gta-xbox-runtime: refuse a console-encrypted file rather than hand the
         * title noise it will dereference (measured: the auto_load thread dies 3 ms
         * later). looks_encrypted is savedata_sfo.h/savedata_sfo.cpp. */
        if (savedata::looks_encrypted(path)) {
            LOG_WARN("savedata", "%s is encrypted (a console save); this port cannot decrypt it",
                     path.c_str());
            return ERR_ACCESS;
        }
        FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return ERR_NODATA;
        _fseeki64(f, offset, SEEK_SET);
        uint32_t want = size ? std::min(size, buf_size) : buf_size;
        vm::host_write(buf, want);
        done = static_cast<uint32_t>(std::fread(vm::ptr(buf), 1, want, f));
        std::fclose(f);
        break;
    }
    case OP_WRITE:
    case OP_WRITE_NOTRUNC: {
        std::error_code ec;
        fsys::create_directories(op.dir, ec);
        FILE* f = std::fopen(path.c_str(), oper == OP_WRITE || !fsys::exists(path, ec) ? "wb" : "r+b");
        if (!f) return ERR_ACCESS;
        _fseeki64(f, offset, SEEK_SET);
        done = static_cast<uint32_t>(std::fwrite(vm::ptr(buf), 1, std::min(size, buf_size), f));
        std::fclose(f);
        break;
    }
    case OP_DELETE: {
        std::error_code ec;
        fsys::remove(path, ec);
        break;
    }
    default:
        return ERR_PARAM;
    }
    vm::write32(fg, done);
    LOG_INFO("savedata", "%s %s/%s type %u offset 0x%x size 0x%x -> 0x%x", oper == OP_READ ? "read" : oper == OP_DELETE ? "delete" : "write", op.dir_name.c_str(), name.c_str(), type, offset, size, done);
    return 0;
}

/* Deliver funcDone, if the operation has one, with the done structure the
 * console fills: excResult, the directory name, its size in KiB (each file
 * rounded up, savedata_hle.h size_kb_of) and the free space. The callback takes
 * TWO arguments -- cbResult first, doneGet second
 * (refs/.../cellSaveData.h:335) -- and cbResult is cleared except for the
 * caller's userdata (cellSaveData.cpp:1251-1255). */
/* Enumerate the saves this title may see: valid directory name, a readable
 * PARAM.SFO carrying a valid SAVEDATA_DIRECTORY, the prefix filter, then the
 * sort the caller asked for. Shared by LIST_DELETE and LIST_SAVE so the two
 * cannot drift apart. */
void enumerate_saves(const std::string& root, const std::vector<std::string>& prefixes,
                     uint32_t sort_type, uint32_t sort_order, std::vector<savedata::Entry>& entries) {
    std::error_code ec;
    for (const auto& de : fsys::directory_iterator(root, ec)) {
        if (!de.is_directory()) continue;
        const std::string name = de.path().filename().string();
        if (!savedata::is_valid_dir_name(name)) continue;
        if (!savedata::name_matches(name, prefixes)) continue;

        /* RPCS3 reads SAVEDATA_DIRECTORY / SAVEDATA_LIST_PARAM out of the
         * entry's own PARAM.SFO and skips it when the SFO is empty or the
         * directory field is invalid (cellSaveData.cpp:872-899), instead of
         * listing whatever name the directory happens to have. */
        vfs::Psf sfo;
        if (!sfo.load(de.path().string() + "/PARAM.SFO") || sfo.strings.empty()) {
            LOG_WARN("savedata", "list: '%s' has no readable PARAM.SFO, skipped", name.c_str());
            continue;
        }
        const std::string dir_name = sfo.str("SAVEDATA_DIRECTORY");
        if (!savedata::is_valid_dir_name(dir_name)) {
            LOG_WARN("savedata", "list: '%s' has invalid SAVEDATA_DIRECTORY '%s', skipped",
                     name.c_str(), dir_name.c_str());
            continue;
        }
        savedata::Entry e;
        e.dir_name = dir_name;
        e.has_sfo = true;   /* the policy picks only entries a title can load */
        e.escaped = name;
        e.list_param = sfo.str("SAVEDATA_LIST_PARAM");
        e.title = sfo.str("TITLE");
        e.subtitle = sfo.str("SUB_TITLE");
        for (const auto& f : fsys::directory_iterator(de.path(), ec)) {
            if (!f.is_regular_file()) continue;
            if (savedata::is_system_file(f.path().filename().string())) continue;
            e.size += f.file_size(ec);
        }
        /* RPCS3 uses the directory's own mtime for sorting
         * (cellSaveData.cpp:908-910). */
        struct _stat64 st {};
        if (_stat64(de.path().string().c_str(), &st) == 0) e.mtime = static_cast<int64_t>(st.st_mtime);
        entries.push_back(std::move(e));
    }
    savedata::sort_entries(entries, sort_type, sort_order);
}

void call_done(const Op& op, int32_t override_exc = -1, int32_t known_size_kb = -1) {
    if (!op.func_done) return;
    if (!g_scratch || !vm::range_mapped(op.func_done, 4)) {
        LOG_WARN("savedata", "'%s' funcDone 0x%08x is not callable", op.dir_name.c_str(), op.func_done);
        return;
    }
    std::error_code ec;
    const bool had_dir = fsys::exists(op.dir, ec);
    std::vector<uint64_t> sizes;
    if (had_dir) {
        for (const auto& de : fsys::directory_iterator(op.dir, ec)) {
            std::error_code fe;
            if (de.is_regular_file(fe)) sizes.push_back(de.file_size(fe));
        }
    }
    savedata::DoneGet d = savedata::done_of(had_dir, op.dir_name, sizes);
    if (override_exc >= 0) d.exc_result = override_exc;
    /* A caller that removed the directory has already measured it; the scan
     * above would see nothing and report sizeKB 0. */
    if (known_size_kb >= 0) d.size_kb = known_size_kb;

    const uint32_t dg = g_scratch + DONE_GET;
    const uint32_t cb = g_scratch + CB_RESULT;
    pgw::fill(dg, 0, DG_SIZE);
    vm::write32(dg + DG_EXC, static_cast<uint32_t>(d.exc_result));
    put_str(dg + DG_DIR, d.dir_name, 32);
    vm::write32(dg + DG_SIZE_KB, static_cast<uint32_t>(d.size_kb));
    vm::write32(dg + DG_FREE_KB, static_cast<uint32_t>(d.hdd_free_size_kb));
    pgw::fill(cb, 0, 0x20);
    vm::write32(cb + 0x10, op.userdata);
    LOG_INFO("savedata", "'%s' funcDone excResult 0x%x sizeKB %d", op.dir_name.c_str(),
             static_cast<unsigned>(d.exc_result), d.size_kb);
    call_guest(op.ctx, op.func_done, cb, dg);
}

int32_t run_op(Op& op) {
    std::lock_guard lk(g_lock);
    /* The console's delays are lower bounds measured from the CALL, so the
     * start of this function is the point they are due from
     * (refs/.../cellSaveData.cpp:720, :1690, :2288). */
    const Clock::time_point op_start = Clock::now();
    if (!g_scratch) g_scratch = vm::alloc(vm::Region::Stack, SCRATCH_SIZE, 0x100);
    if (!g_scratch) return ERR_ACCESS;
    uint32_t cb = g_scratch + CB_RESULT, sg = g_scratch + STAT_GET, ss = g_scratch + STAT_SET, fg = g_scratch + FILE_GET, fs = g_scratch + FILE_SET;
    std::error_code ec;
    const bool exists = fsys::exists(op.dir + "/PARAM.SFO", ec);
    /* The stat callback runs BEFORE the data is known to exist, and that ordering is
     * the specification: refs/.../cellSaveData.cpp:1694 calls funcStat, and only
     * then does the load path decide it has nothing. RPCS3 also reports the save as
     * "new" through statGet in that case (isNew = !save_entry.isNew at :1685).
     *
     * Returning NODATA first is what stalled Red Dead Redemption: its LoadThread
     * work function is cellSaveDataAutoLoad2, measured returning
     * 0x8002b40b NODATA for BLES00680RDR2OPTIONS_SAV without ever entering the
     * title's own callback, so the title could not tell "no save yet" from "the
     * save system is broken" and retried forever. A title that IS told ON_NEXT with
     * isNew set takes its "create a fresh save" path, which is what a first boot is. */
    fill_stat(op, sg, exists);
    /* gta-xbox-runtime: range_mapped is not enough for a CALLBACK. A guest address
     * like 0x4ad is inside the 8 GiB mapping, so it passes, and call_guest then jumps
     * to a pointer that is not an OPD -- measured as signal 11 on the auto_load thread
     * when a real save is loaded. Guest code lives above the lowest mapped region. */
    if (!vm::range_mapped(op.func_stat, 4) || !vm::range_mapped(op.func_file, 4) ||
        op.func_stat < kLowestCallable || op.func_file < kLowestCallable) {
        LOG_WARN("savedata", "'%s' callback pointers 0x%08x/0x%08x are not callable",
                 op.dir_name.c_str(), op.func_stat, op.func_file);
        return ERR_PARAM;
    }
    /* gta-xbox-runtime, and the firmware rule: cb is cleared over its FIRST FOUR
     * FIELDS ONLY (0x10) and userdata (cb+0x10) is assigned ONCE, here. RPCS3 clears
     * offset32(&CellSaveDataCBResult::userdata) bytes before every callback
     * (cellSaveData.cpp:1684 funcStat, :1917 funcFile) and assigns userdata at :809.
     * Clearing 0x20 and rewriting it before funcFile destroyed the pointer the title
     * stashes at cb+0x10: measured as a fault at 0x4ad in ppu::ld32, from the title's
     * file callback, with the userdata value (5) in the register. */
    pgw::fill(cb, 0, 0x10);
    vm::write32(cb + 0x10, op.userdata);
    pgw::fill(ss, 0, 0x10);
    /* The console's 200/80 ms is a lower bound on the CALL, not on when
     * funcStat fires. Applying it BEFORE the callback is what broke GTA's boot:
     * the title's auto_load thread calls AutoLoad, MainThread waits ~26 ms for
     * the stat result and, when it has not arrived, spawns 'No Space Msg
     * Thread' and raises cellGameContentErrorDialog(102, -41937664, '') at
     * t=2.141 s -- measured on the console. The 0.8.282 build, which plays to
     * 4861 flips, answers the same stat in 2 ms (gowa.log: "load
     * 'BLES02219AUTO' -> no data (after funcStat, result 1)" 2 ms after the
     * thread starts). So the callback runs first and the call is padded before
     * it returns: the total stays the measured 200/80 ms, the guest's event
     * fires at once. */
    call_guest(op.ctx, op.func_stat, cb, sg, ss);
    if (op.is_auto) wait_until_elapsed(op_start, savedata::stat_delay_us(!exists));
    int32_t result = static_cast<int32_t>(vm::read32(cb));
    if (result < 0) {
        LOG_WARN("savedata", "'%s' stat callback result %d", op.dir_name.c_str(), result);
        return ERR_CBRESULT;
    }
    /* OK_LAST (1) and OK_LAST_NOCONFIRM (2) mean the title has finished: the
     * file callback must NOT run. The old body carried on regardless, which is
     * the other half of the LEGO boot discrepancy -- the title said "done" and
     * we called funcFile anyway. Measured on the title: funcStat returns 1. */
    switch (savedata::stat_outcome(result)) {
    case savedata::StatOutcome::Last:
        LOG_INFO("savedata", "'%s' stat callback ended the operation (result %d) -> OK",
                 op.dir_name.c_str(), result);
        call_done(op);
        return 0;
    case savedata::StatOutcome::Error:
        /* 2 is the file callback's OK_LAST_NOCONFIRM, not the stat callback's
         * "last" (cellSaveData.cpp:1697-1707); a negative result is an error.
         * Both must reach the title as CBRESULT, with the errDialog path. */
        LOG_WARN("savedata", "'%s' stat callback result %d is not OK_NEXT/OK_LAST", op.dir_name.c_str(),
                 result);
        report_cbresult(op, ERR_CBRESULT);
        return ERR_CBRESULT;
    case savedata::StatOutcome::Next:
        break;
    }
    /* Now that the title has been consulted, an absent save is the answer
     * refs/.../cellSaveData.cpp:2340 gives too -- but only for a LOAD. */
    if (!op.save && !exists) {
        LOG_INFO("savedata", "load '%s' -> no data (after funcStat, result %d)", op.dir_name.c_str(), result);
        call_done(op);
        return ERR_NODATA;
    }
    uint32_t set_param = vm::read32(ss + 0x0);
    uint32_t recreate = vm::read32(ss + 0x4) & 0xFFFF;
    /* What the 630 ms lower bound depends on: whether the save's content was
     * modified, and how many file operations ran
     * (refs/.../cellSaveData.cpp:1534, :1934, :1961-1962). */
    bool has_modified = false;
    uint64_t file_ops = 0;
    uint64_t secure_file_ops = 0;
    /* Where the non-AUTO delay is measured from: the reference reads the clock
     * when funcFile ends the operation with OK_LAST (refs/.../cellSaveData.cpp
     * :1938), not at the call. */
    Clock::time_point ok_last_at = op_start;
    if (op.save) {
        if (!exists && !set_param) return ERR_PARAM;
        if (exists && (recreate == 2 || recreate == 3)) {
            for (const auto& de : fsys::directory_iterator(op.dir, ec)) fsys::remove(de.path(), ec);
            has_modified = true;   /* cellSaveData.cpp:1817 */
        }
        fsys::create_directories(op.dir, ec);
        if (set_param) {
            write_param(op.dir, op.dir_name, set_param);
            has_modified = true;   /* cellSaveData.cpp:1770, PARAM.SFO rewritten */
        }
    }
    LOG_INFO("savedata", "%s '%s' (%s) stat result %d setParam 0x%x recreate 0x%x indicator 0x%x needKB %d progress %u", op.save ? "save" : "load", op.dir_name.c_str(), exists ? "existing" : "new", result,
             set_param, vm::read32(ss + 0x4), vm::read32(ss + 0x8), static_cast<int32_t>(vm::read32(cb + 0x8)), vm::read32(cb + 0x4));
    pgw::fill(fg, 0, 0x44);
    const bool trace_files = std::getenv("PS3BASE_SAVEDATA_TRACE") != nullptr;
    if (trace_files) {
        LOG_INFO("savedata",
                 "  statGet: freeKB %d isNew %u dirName '%s' title '%s' sub '%s' bind %u "
                 "sizeKB %d sysKB %d fileNum %u fileListNum %u fileList 0x%08x",
                 static_cast<int32_t>(vm::read32(sg + 0x0)), vm::read32(sg + 0x4),
                 gstr(sg + 0x8 + 0x18, 32).c_str(), gstr(sg + 0x40, 128).c_str(),
                 gstr(sg + 0x40 + 0x80, 128).c_str(), vm::read32(sg + 0x650),
                 static_cast<int32_t>(vm::read32(sg + 0x654)),
                 static_cast<int32_t>(vm::read32(sg + 0x658)),
                 vm::read32(sg + 0x65C), vm::read32(sg + 0x660),
                 vm::read32(sg + 0x664));
        LOG_INFO("savedata", "    setBuf: dirListMax %u fileListMax %u bufSize 0x%x buf 0x%08x",
                 vm::read32(op.set_buf + 0x0), vm::read32(op.set_buf + 0x4),
                 vm::read32(op.set_buf + 0x20), vm::read32(op.set_buf + 0x24));
        for (uint32_t i = 0; i < vm::read32(sg + 0x660) && i < 12; i++) {
            const uint32_t e = vm::read32(sg + 0x664) + i * 0x38;
            LOG_INFO("savedata", "    fileList[%u] type %u size %llu name '%s'", i,
                     vm::read32(e), static_cast<unsigned long long>(vm::read64(e + 0x8)),
                     gstr(e + 0x28, 13).c_str());
        }
    }
    /* The title's own load callback (f_002ea6ac, mc_029.cpp:5683) is a state
     * machine driven by a global at 0xbd4a08:
     *   +332  step (0 METADATA, 1 parse+THUMB, 2 verify THUMB, 3 GAMEDATA, ...)
     *   +2312 version read from METADATA[0..4]
     *   +2316 crc32(GAMEDATA) from METADATA[12..16]
     *   +2320 crc32(THUMB)    from METADATA[16..20]
     *   +2324 GAMEDATA buffer   +2328 GAMEDATA size
     *   +2592 THUMB buffer      +2596 THUMB size
     * When it returns -2 it is either a size mismatch against fileGet->excSize,
     * a CRC32 mismatch, or a null GAMEDATA buffer. Logging all of them says
     * which, instead of guessing. */
    auto sd_global = []() -> uint32_t {
        /* f_002ea6ac does gpr31 = ld32(0xbe4a08): the savedata global is a
         * pointer, not a fixed address (mc_029.cpp:5692,5701). */
        if (!vm::range_mapped(0xbe4a08u, 4)) return 0u;
        const uint32_t g = vm::read32(0xbe4a08u);
        return g && vm::range_mapped(g, 4) ? g : 0u;
    };
    auto crc32_of = [](uint32_t addr, uint32_t len) -> uint32_t {
        static uint32_t table[256];
        static bool init = false;
        if (!init) {
            for (uint32_t i = 0; i < 256; i++) {
                uint32_t c = i;
                for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                table[i] = c;
            }
            init = true;
        }
        if (!addr || !len || !vm::range_mapped(addr, len)) return 0u;
        uint32_t c = 0xFFFFFFFFu;
        const uint8_t* p = vm::ptr(addr);
        for (uint32_t i = 0; i < len; i++) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
        return c ^ 0xFFFFFFFFu;
    };
    const bool trace_state = trace_files && !op.save;
    for (int iter = 0; result == CB_OK_NEXT && iter < 4096; iter++) {
        /* 0x10 bytes, not 0x20, and userdata is NOT rewritten: it was assigned
         * once above. See the note there (cellSaveData.cpp:1684/1917, :809). */
        pgw::fill(cb, 0, 0x10);
        pgw::fill(fs, 0, 0x30);
        call_guest(op.ctx, op.func_file, cb, fg, fs);
        result = static_cast<int32_t>(vm::read32(cb));
        if (trace_state) {
            const uint32_t g = sd_global();
            /* gta-xbox-runtime: the block below reads g+332 .. g+2600, so the guard
             * covers that, not the four bytes at g+332. It used to check 4 bytes and
             * then dereference g+2324, g+2592 and g+2596. */
            if (g && vm::range_mapped(g + 332, 0xa2c)) {
                const uint32_t step = vm::read32(g + 332);
                const uint32_t gbuf = vm::read32(g + 2324), gsz = vm::read32(g + 2328);
                const uint32_t tbuf = vm::read32(g + 2592), tsz = vm::read32(g + 2596);
                const uint32_t want_gcrc = vm::read32(g + 2316), want_tcrc = vm::read32(g + 2320);
                const uint32_t exc = vm::read32(fg + 0x0);
                LOG_INFO("savedata",
                         "  state: step %u ver %u gsz 0x%x tsz 0x%x gbuf 0x%08x tbuf 0x%08x "
                         "excSize 0x%x | want crcG %08x crcT %08x | got crcG %08x crcT %08x",
                         step, vm::read32(g + 2312), gsz, tsz, gbuf, tbuf, exc,
                         want_gcrc, want_tcrc,
                         crc32_of(gbuf, gsz), crc32_of(tbuf, tsz));
            } else {
                LOG_INFO("savedata", "  state: global 0x%08x not mapped", g);
            }
        }
        if (trace_files) {
            char hex[3 * 0x40 + 1] = {};
            for (int i = 0; i < 0x40; i++)
                std::snprintf(hex + i * 3, 4, "%02x ", vm::ptr(fs)[i]);
            LOG_INFO("savedata", "  fs bytes: %s", hex);
            LOG_INFO("savedata",
                     "  filecb #%d -> result %d op 0x%x type %u name '%s' off 0x%x size 0x%x bufSize 0x%x fileTypeIn 0x%x",
                     iter, result, vm::read32(fs + 0x0), vm::read32(fs + 0x8),
                     gstr(vm::read32(fs + 0x1C), 13).c_str(), vm::read32(fs + 0x20),
                     vm::read32(fs + 0x24), vm::read32(fs + 0x28), vm::read32(fs + 0x00));
        }
        if (result < 0) {
            LOG_WARN("savedata", "'%s' file callback result %d", op.dir_name.c_str(), result);
            report_cbresult(op, result);
            return ERR_CBRESULT;
        }
        if (result == CB_OK_LAST || result == CB_OK_LAST_NOCONFIRM) {
            ok_last_at = Clock::now();
            break;
        }
        /* Read before file_op consumes the buffer, and behind the same range
         * check it makes: vm::read32 does not guard. RPCS3 counts a file
         * operation for the delay whether it succeeds or not, and marks the
         * save modified only for a write or a delete
         * (cellSaveData.cpp:1959-1963, :2131/2149/2182). */
        const bool fs_readable = vm::range_mapped(fs, 0x40);
        const uint32_t f_oper = fs_readable ? vm::read32(fs + 0x0) : OP_READ;
        const uint32_t f_type = fs_readable ? vm::read32(fs + 0x8) : 1u;
        if (int32_t r = file_op(op, fs, fg)) return r;
        if (f_oper != OP_DELETE) {
            file_ops++;
            secure_file_ops += (f_type == 0);   /* CELL_SAVEDATA_FILETYPE_SECUREFILE */
        }
        if (f_oper != OP_READ) has_modified = true;
    }
    call_done(op);
    /* Both delay rules of refs/.../cellSaveData.cpp:1930-1938, spent before the
     * return as the reference does at :2288, and armed only for the two results
     * that end the operation:
     *   - AutoSave/AutoLoad: a lower bound from the CALL -- 630 ms, +550 ms when
     *     data was modified, +50 ms per file read or written, +280 ms more per
     *     secure file. Jak II measures it (:1930-1934).
     *   - every other variant (LIST_*, FIXED_*, LIST_AUTO_*): 500 ms when data
     *     was modified, 100 ms otherwise, from the moment funcFile ended (:1938).
     * The LIST and FIXED variants used to take no delay at all, so a title that
     * timed a ListSave returned to its own code an order of magnitude faster
     * than the console. */
    if (result == CB_OK_LAST || result == CB_OK_LAST_NOCONFIRM) {
        if (op.is_auto)
            wait_until_elapsed(op_start, savedata::save_delay_us(has_modified, file_ops, secure_file_ops));
        else
            wait_until_elapsed(ok_last_at, savedata::list_delay_us(has_modified));
    }
    return 0;
}

int32_t auto_op(ppu::Context& ctx, bool save) {
    std::string name = gstr(a32(ctx, 1), 64);
    /* cellSaveDataAutoSave2/AutoLoad2 take no errDialog argument: there is no
     * error dialog on the AUTO variants (refs/.../cellSaveData.cpp:2468-2490
     * passes CELL_SAVEDATA_ERRDIALOG_ALWAYS internally for the USER variants
     * only). Leave it NONE here. */
    Op op{ctx, name, save_root() + "/" + name, a32(ctx, 3), a32(ctx, 4), a32(ctx, 5), a32(ctx, 7), save, 0};
    /* SAVEDATA_OP_AUTO_SAVE / SAVEDATA_OP_AUTO_LOAD: the two operations whose
     * funcStat is due 200/80 ms after the call (refs/.../cellSaveData.cpp
     * :1687-1690 tests `operation <= SAVEDATA_OP_AUTO_LOAD`). The LIST and FIXED
     * variants reach run_op without this flag: they have no stat bound, and they
     * take the other delay rule, 100/500 ms before the return (:1938). */
    op.is_auto = true;
    if (name.empty() || !op.set_buf || !op.func_stat || !op.func_file) return ERR_PARAM;
    return run_op(op);
}

/* --- the errDialog path, which was read and thrown away -------------------
 *
 * cellSaveData's errDialog argument decides whether a failure in the title's
 * stat/file callback is reported to the user through a system dialog
 * (refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSaveData.cpp:408-453,
 * display_callback_result_error_message). Values, from
 * refs/.../cellSaveData.h:126-128:
 *   CELL_SAVEDATA_ERRDIALOG_NONE = 0, ALWAYS = 1, NOREPEAT = 2.
 * RPCS3 opens a blocking BUTTON_TYPE_OK dialogue for ALWAYS, and for NOREPEAT
 * only when the same result was not the last one shown. We were reading the
 * argument and doing nothing with it, which is why a failing save could look
 * like a silent no-op.
 *
 * This does NOT explain the title's own autosave box: measured, that box is on
 * screen while no cellSaveData call has failed (no "file callback result" line
 * exists in any run log). It is implemented because it is the documented
 * behaviour of the import and because it makes a real failure visible. */
std::atomic<uint32_t>& last_error_dialog_result() {
    static std::atomic<uint32_t> last{0xFFFFFFFFu};
    return last;
}

/* Return the CBRESULT error after optionally raising the dialog. The caller
 * keeps its own return value: RPCS3 returns CELL_SAVEDATA_ERROR_CBRESULT
 * whether or not the dialog was shown. */
int32_t report_cbresult(const Op& op, int32_t cbresult) {
    const uint32_t err_dialog = op.err_dialog;
    if (cbresult >= 0) return cbresult;
    if (err_dialog == 0) return cbresult;   /* ERRDIALOG_NONE */
    if (err_dialog == 2 && last_error_dialog_result().load() == static_cast<uint32_t>(cbresult)) {
        return cbresult;                    /* ERRDIALOG_NOREPEAT, already shown */
    }
    last_error_dialog_result().store(static_cast<uint32_t>(cbresult));
    char buf[128];
    std::snprintf(buf, sizeof buf, "Saved data could not be saved or loaded. (%d)", cbresult);
    LOG_WARN("savedata", "'%s' cbresult %d errDialog %u -> system dialog",
             op.dir_name.c_str(), cbresult, err_dialog);
    msgdialog::open(2u << 4 /* BUTTON_TYPE_OK */, buf, 0, 0);
    return cbresult;
}

}

HLE_FUNC(cellSysutil, cellSaveDataAutoLoad2) { ret(ctx, auto_op(ctx, false)); }

HLE_FUNC(cellSysutil, cellSaveDataAutoSave2) { ret(ctx, auto_op(ctx, true)); }

/* cellSaveDataUserAutoLoad has the same shape as AutoLoad2 but keys the file by
 * user id. Without it the title's save check falls through to the unresolved
 * handler, reports failure, and shows a modal error -- which is what stopped the
 * run before the world could load. The user is folded into the directory name so
 * each account keeps its own slot. */
/* cellSaveDataUserListAutoLoad(version, userId, errDialog, setList, setBuf,
 * funcFixed, funcStat, funcFile, container, userdata): enumerate the account's
 * saves rather than loading one.
 *
 * For the LIST variants RPCS3 calls funcFixed with (result, listGet, fixedSet)
 * BEFORE anything else, and the title decides what to do from that. Skipping it
 * left the title waiting on an empty screen -- the Start Game panel with
 * placeholder icons. With no save on disk the list is empty and the fixed
 * callback says "no data", which is the answer that leads to "create a world".
 * Reference: refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSaveData.cpp, the funcFixed
 * call site in savedata_op. */

/* cellSaveDataListAutoLoad and cellSaveDataUserListAutoLoad are the same
 * operation (SAVEDATA_OP_LIST_AUTO_LOAD) on two account roots
 * (refs/.../cellSaveData.cpp:2512-2518 and :2598-2604 both end in savedata_op,
 * differing only in the userId). The enumeration, the funcFixed delivery and the
 * return value therefore live once, here, so the two imports cannot drift.
 *
 * For the LIST variants RPCS3 calls funcFixed with (result, listGet, fixedSet)
 * BEFORE anything else, and the title decides what to do from that
 * (refs/.../cellSaveData.cpp:1359-1385). Skipping it left the title waiting on
 * an empty screen -- the Start Game panel with placeholder icons -- and is the
 * "callback registered, never delivered" shape the depot names.
 *
 * Layout (refs/.../cellSaveData.h):
 *   CellSaveDataListGet { u32 dirNum; u32 dirListNum; ptr dirList; char reserved[64]; }
 *   CellSaveDataDirList { char dirName[32]; char listParam[8]; char reserved[8]; }
 *   CellSaveDataSetBuf { u32 dirListMax; u32 fileListMax; u32 reserved[6];
 *                        u32 bufSize; ptr buf; }
 *   CellSaveDataSetList { u32 sortType; u32 sortOrder; ptr dirNamePrefix; ptr reserved; }
 */
int32_t list_auto_load_op(ppu::Context& ctx, const std::string& root, uint32_t set_list,
                          uint32_t set_buf, uint32_t func_fixed, uint32_t func_stat,
                          uint32_t func_file, uint32_t stack_userdata) {
    const uint32_t dir_list_max = vm::read32(set_buf + 0x0);
    const uint32_t buf_size = vm::read32(set_buf + 0x20);
    const uint32_t buf = vm::read32(set_buf + 0x24);
    const uint32_t prefix_ea = vm::read32(set_list + 0x8);
    const std::string prefix = prefix_ea ? gstr(prefix_ea, 64) : std::string();

    std::lock_guard lk(g_lock);
    if (!g_scratch) g_scratch = vm::alloc(vm::Region::Stack, SCRATCH_SIZE, 0x100);
    if (!g_scratch) return ERR_ACCESS;
    const uint32_t cb = g_scratch + CB_RESULT;
    const uint32_t list_get = g_scratch + CB_RESULT + 0x40;
    const uint32_t fixed_set = list_get + 0x60;
    pgw::fill(list_get, 0, 0x60);
    pgw::fill(fixed_set, 0, 0x10);
    pgw::fill(cb, 0, 0x20);
    vm::write32(cb + 0x10, stack_userdata);
    vm::write32(list_get + 8, buf);   /* dirList points at the caller's buffer */

    /* A title asks for the saves that belong to it by filling dirNamePrefix;
     * an empty prefix means "everything on the account". The match is a plain
     * prefix test, exactly as the firmware does it. */
    std::error_code ec;
    std::vector<std::string> names;
    for (const auto& de : fsys::directory_iterator(root, ec)) {
        if (!de.is_directory()) continue;
        const std::string name = de.path().filename().string();
        if (name.size() > 32) continue;
        if (!prefix.empty() && name.compare(0, prefix.size(), prefix) != 0) continue;
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());

    /* buf and buf_size are the TITLE's dirList buffer and its size, read out of
     * a CellSaveDataSetBuf whose 0x28 bytes the entry point checked -- the value
     * inside it is an address nothing has checked. fill_stat tests exactly this
     * pair before writing (cellSaveData.cpp:265) and returns rather than fault.
     * The buffer is written only when there is at least one match (the firmware
     * clears it on the first hit), so the test is made only in that case: an
     * empty account still answers as before and touches nothing. */
    if (!names.empty() && buf && buf_size && !vm::range_mapped(buf, buf_size)) {
        LOG_WARN("savedata", "dirList 0x%08x+0x%x is not writable", buf, buf_size);
        return ERR_PARAM;
    }

    /* dirNum is the total number of matches; dirListNum is how many of them
     * fit in the caller's buffer. Filling more than dirListMax would overrun
     * it, and filling more than bufSize allows would overrun the buffer. */
    uint32_t listed = 0;
    uint32_t clear_at = 0;
    for (const std::string& name : names) {
        if (buf && buf_size && clear_at == 0) {
            /* The firmware clears the caller's buffer only when the first
             * match is found, so an empty account leaves it untouched. */
            pgw::fill(buf, 0, buf_size);
        }
        clear_at++;
        if (listed >= dir_list_max) continue;
        const uint64_t need = (uint64_t(listed) + 1) * 0x30;
        if (!buf || need > buf_size) continue;
        const uint32_t e = buf + listed * 0x30;
        pgw::fill(e, 0, 0x30);
        pgw::write(e, name.data(), std::min<size_t>(name.size(), 31));
        /* SAVEDATA_LIST_PARAM comes from the entry's own PARAM.SFO; the list
         * shows the sort order from it, and garbage there reorders or drops
         * entries in the title's own view. */
        vfs::Psf sfo;
        sfo.load(root + "/" + name + "/PARAM.SFO");
        std::string lp = sfo.str("SAVEDATA_LIST_PARAM");
        if (!lp.empty()) pgw::write(e + 0x20, lp.data(), std::min<size_t>(lp.size(), 8));
        listed++;
    }
    vm::write32(list_get + 0, static_cast<uint32_t>(names.size()));
    vm::write32(list_get + 4, listed);
    LOG_INFO("savedata",
             "ListAutoLoad: %zu savedata match prefix '%s' (dirListMax %u bufSize 0x%x buf 0x%08x), listing %u",
             names.size(), prefix.c_str(), dir_list_max, buf_size, buf, listed);

    call_guest(ctx, func_fixed, cb, list_get, fixed_set);
    const int32_t fixed_result = static_cast<int32_t>(vm::read32(cb));
    LOG_INFO("savedata", "ListAutoLoad: funcFixed returned %d with %zu savedata", fixed_result,
             names.size());
    /* funcFixed returning OK_NEXT plus a chosen dirName means "the user picked
     * one"; with no saves there is nothing to pick and the firmware reports
     * NODATA. */
    std::string chosen_name;
    if (fixed_result == CB_OK_NEXT) {
        const uint32_t chosen = vm::read32(fixed_set + 0x0);
        chosen_name = chosen ? gstr(chosen, 32) : std::string();
    }
    LOG_INFO("savedata", "ListAutoLoad: funcFixed returned %d with %zu savedata, chose '%s'",
             fixed_result, names.size(), chosen_name.c_str());

    /* The stat callback belongs to this operation exactly as it does to the
     * single-save load (refs/.../cellSaveData.cpp:1694): with no save on disk the
     * firmware still hands the title a statGet marked isNew, and a title that
     * answers OK_LAST means "nothing to load, done" -- the call then returns
     * CELL_OK, not NODATA. Fiche scan/savedata-variants-impl.md.
     *
     * Measured on LEGO Marvel's Avengers (lego-rt, commit 22e4f768): skipping
     * this callback sent the title down the NODATA path and, one frame later, it
     * used a transition registry its own UI init had never created -- SIGSEGV at
     * guest 0x8. The behaviour is the console's, not that title's. */
    const uint32_t sg = g_scratch + STAT_GET;
    const uint32_t ss = g_scratch + STAT_SET;
    Op stat_op{ctx, chosen_name.empty() ? prefix : chosen_name, std::string(), set_buf, func_stat,
               func_file, stack_userdata, false, 0};
    stat_op.dir = root + "/" + stat_op.dir_name;
    const bool exists = !stat_op.dir_name.empty() && fsys::exists(stat_op.dir + "/PARAM.SFO", ec);
    /* gta-xbox-runtime: this path calls funcStat unconditionally, and the pointer
     * is the title's: a value like 0x4ad passes range_mapped and is not code. The
     * clear also stops at 0x10 and userdata is not rewritten (assigned once before
     * funcFixed); see the note in run_op. */
    int32_t stat_result = CB_OK_NEXT;
    if (!vm::range_mapped(func_stat, 4) || func_stat < kLowestCallable) {
        LOG_WARN("savedata", "ListAutoLoad: funcStat 0x%08x is not callable, not delivered",
                 func_stat);
    } else {
        fill_stat(stat_op, sg, exists);
        pgw::fill(cb, 0, 0x10);
        pgw::fill(ss, 0, 0x10);
        call_guest(ctx, func_stat, cb, sg, ss);
        stat_result = static_cast<int32_t>(vm::read32(cb));
    }
    LOG_INFO("savedata", "ListAutoLoad: funcStat returned %d", stat_result);
    if (stat_result == CB_OK_LAST) return 0;
    if (stat_result < 0) return ERR_CBRESULT;
    if (!chosen_name.empty()) return ERR_NODATA;   /* the listing call does not load */
    if (names.empty()) return ERR_NODATA;
    return 0;
}


/* cellSaveDataListAutoLoad(version, errDialog, setList, setBuf, funcFixed,
 * funcStat, funcFile, container, userdata): the LIST variant for the CURRENT
 * account. refs/.../cellSaveData.cpp:2512-2518 hands it to
 * savedata_op(SAVEDATA_OP_LIST_AUTO_LOAD, ...), which enumerates the saves and
 * calls funcFixed (refs/.../cellSaveData.cpp:1359-1385).
 *
 * The previous body returned CELL_SAVEDATA_ERROR_NODATA without ever calling
 * funcFixed. That is the "callback registered, never delivered" shape the depot
 * names as the direct cause of a stall: a title whose list callback never fires
 * never learns whether its saves exist, and waits on the panel with placeholder
 * icons. With no save on disk the answer is still NODATA -- but it now arrives
 * AFTER the callback, which is what firmware does and what the title acts on.
 *
 * Argument 9 is on the stack, per the note in cellSaveDataUserListAutoLoad.
 */
HLE_FUNC(cellSysutil, cellSaveDataListAutoLoad) {
    const uint32_t version = a32(ctx, 0);
    const uint32_t err_dialog = a32(ctx, 1);
    const uint32_t set_list = a32(ctx, 2);
    const uint32_t set_buf = a32(ctx, 3);
    const uint32_t func_fixed = a32(ctx, 4);
    const uint32_t func_stat = a32(ctx, 5);
    const uint32_t func_file = a32(ctx, 6);
    const uint32_t container = a32(ctx, 7);
    (void)err_dialog;
    (void)container;
    const uint32_t sp_now = static_cast<uint32_t>(ctx.gpr[1]);
    const uint32_t stack_userdata =
        static_cast<uint32_t>(vm::read64(sp_now + 0x70) & 0xffffffffu);
    LOG_INFO("savedata",
             "ListAutoLoad version 0x%x errDialog 0x%x setList 0x%08x setBuf 0x%08x "
             "funcFixed 0x%08x funcStat 0x%08x funcFile 0x%08x userdata 0x%x",
             version, err_dialog, set_list, set_buf, func_fixed, func_stat, func_file, stack_userdata);
    if (!set_list || !set_buf || !func_fixed) return ret(ctx, static_cast<int32_t>(ERR_PARAM));
    /* gta-xbox-runtime: set_list is read at +0x8 (0x10 bytes) and set_buf at
     * +0x0, +0x4, +0x20 and +0x24 (0x28 bytes). cellSaveDataListDelete guards
     * exactly that; these two entry points did not, so a set_buf near the top of
     * the address space was read across the boundary. */
    if (!vm::range_mapped(set_list, savedata::SET_LIST_SIZE) ||
        !vm::range_mapped(set_buf, 0x28)) {
        LOG_WARN("savedata", "cellSaveData*AutoLoad -> PARAM (setList/setBuf not readable)");
        return ret(ctx, static_cast<int32_t>(ERR_PARAM));
    }
    ret(ctx, list_auto_load_op(ctx, save_root(), set_list, set_buf, func_fixed, func_stat, func_file,
                               stack_userdata));
}
HLE_FUNC(cellSysutil, cellSaveDataUserListAutoLoad) {
    const uint32_t version = a32(ctx, 0);
    const uint32_t user = a32(ctx, 1);
    const uint32_t err_dialog = a32(ctx, 2);
    const uint32_t set_list = a32(ctx, 3);
    const uint32_t set_buf = a32(ctx, 4);
    const uint32_t func_fixed = a32(ctx, 5);
    const uint32_t func_stat = a32(ctx, 6);
    const uint32_t func_file = a32(ctx, 7);
    /* TEN arguments: container is the 9th (stack sp+0x70) and userdata the
     * 10th (sp+0x78), both as big-endian doublewords. a32(ctx,8) is r11, which
     * is not an argument at all (scan/savedata-variants-impl.md:100). */
    const uint32_t sp_now = static_cast<uint32_t>(ctx.gpr[1]);
    const uint32_t container = static_cast<uint32_t>(vm::read64(sp_now + 0x70) & 0xffffffffu);
    (void)err_dialog;
    (void)container;
    /* The tenth argument is a STACK argument under the PPU ABI, not a register
     * (refs/rpcs3/.../PPUThread.cpp:3251 get_stack_arg: gpr[1] + 0x30 + 8*(i-1),
     * i.e. sp+0x70 for the ninth). Reading a32(ctx, 8) picked up r11, which is
     * not an argument at all, and reading 32 bits at slot+0 returns the HIGH
     * half of the doubleword the title stores on big-endian POWER. RPCS3 reads
     * the whole be_t<u64> and keeps the low bits. */
    const uint32_t stack_userdata =
        static_cast<uint32_t>(vm::read64(sp_now + 0x78) & 0xffffffffu);
    LOG_INFO("savedata",
             "UserListAutoLoad version 0x%x user %u errDialog 0x%x setList 0x%08x setBuf 0x%08x "
             "funcFixed 0x%08x funcStat 0x%08x funcFile 0x%08x userdata 0x%x",
             version, user, err_dialog, set_list, set_buf, func_fixed, func_stat, func_file,
             stack_userdata);
    if (!set_list || !set_buf || !func_fixed) return ret(ctx, static_cast<int32_t>(ERR_PARAM));
    /* gta-xbox-runtime: set_list is read at +0x8 (0x10 bytes) and set_buf at
     * +0x0, +0x4, +0x20 and +0x24 (0x28 bytes). cellSaveDataListDelete guards
     * exactly that; these two entry points did not, so a set_buf near the top of
     * the address space was read across the boundary. */
    if (!vm::range_mapped(set_list, savedata::SET_LIST_SIZE) ||
        !vm::range_mapped(set_buf, 0x28)) {
        LOG_WARN("savedata", "cellSaveData*AutoLoad -> PARAM (setList/setBuf not readable)");
        return ret(ctx, static_cast<int32_t>(ERR_PARAM));
    }
    ret(ctx, list_auto_load_op(ctx, save_root(), set_list, set_buf, func_fixed, func_stat, func_file,
                               stack_userdata));
}

/* cellSaveDataUserAutoSave(version, userId, dirName, errDialog, setBuf,
 * funcStat, funcFile, container, userdata). This is what "Create New World"
 * reaches: the title writes the world's save once it has generated it. The
 * user id is folded into the directory name, as for UserAutoLoad. */
/* cellSaveDataUserAutoSave(version, userId, dirName, errDialog, setBuf,
 * funcStat, funcFile, container, userdata).
 *
 * Nine arguments: the ninth is the first stack argument under the PPU ABI, not
 * r3+9. Reading it as a register was how container (the eighth, 0xffffffff in
 * the title's call) ended up mistaken for funcFile.
 * Reference: refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSaveData.cpp:2574. */
HLE_FUNC(cellSysutil, cellSaveDataUserAutoSave) {
    const uint32_t version = a32(ctx, 0);
    const uint32_t user = a32(ctx, 1);
    const uint32_t dir_name_ea = a32(ctx, 2);
    const uint32_t err_dialog = a32(ctx, 3);
    const uint32_t set_buf = a32(ctx, 4);
    const uint32_t func_stat = a32(ctx, 5);
    const uint32_t func_file = a32(ctx, 6);
    const uint32_t container = a32(ctx, 7);
    /* 9th argument (userdata) is on the stack at sp+0x70, and the title stores
     * it as a big-endian doubleword: read32(sp+0x70) took the HIGH half (always
     * 0), so funcList/funcStat/funcDone received a null userdata
     * (scan/savedata-variants-impl.md:99). Read the doubleword, keep the low. */
    const uint32_t userdata =
        static_cast<uint32_t>(vm::read64(static_cast<uint32_t>(ctx.gpr[1]) + 0x70) & 0xffffffffu);

    std::string name = gstr(dir_name_ea, 32);
    LOG_INFO("savedata",
             "UserAutoSave v 0x%x user %u errDialog 0x%x setBuf 0x%08x stat 0x%08x "
             "file 0x%08x container 0x%x userdata 0x%08x dirName 0x%08x '%s'",
             version, user, err_dialog, set_buf, func_stat, func_file, container,
             userdata, dir_name_ea, name.c_str());
    if (name.empty() || !set_buf || !func_stat || !func_file) {
        return ret(ctx, static_cast<int32_t>(ERR_PARAM));
    }
    const std::string folded = name;  /* verbatim: RPCS3 path is savedata/<dirName> */
    Op op{ctx, folded, save_root() + "/" + folded, set_buf, func_stat, func_file,
          userdata, true, err_dialog};
    op.is_auto = true;   /* SAVEDATA_OP_AUTO_SAVE with a userId: cellSaveData.cpp:2574 */
    {
        const int32_t rc = run_op(op);
        force::notify_save_done();
        ret(ctx, rc);
    }
}

/* cellSaveDataGetListItem(dirName, dir, sysFileParam, bind, sizeKB): read
 * one entry's metadata back.
 *
 * The title walks the dirList we fill in cellSaveDataUserListAutoLoad and calls
 * this once per entry, passing the dirName field of the CellSaveDataDirList it
 * was given (measured: r3 equals the first entry's dirName address, r4 the
 * caller's CellSaveDataDirStat). It was not implemented, so the generic handler
 * returned 0 with every out-parameter untouched: the enumeration count was
 * right, the rows rendered blank, and pressing Load found no entry to load.
 *
 * Layouts (refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSaveData.h:197-247, 229-238):
 *   CellSaveDataDirStat          { s64 atime, mtime, ctime; char dirName[32]; }
 *   CellSaveDataSystemFileParam  { char title[128]; char subTitle[128];
 *                                  char detail[1024]; u32 attribute;
 *                                  u32 parental_level; char listParam[8];
 *                                  char reserved[256]; }        (0x610)
 * Reference: cellSaveData.cpp:2293 savedata_get_list_item. */
HLE_FUNC(cellSaveData, cellSaveDataGetListItem) {
    const uint32_t dir_name_ea = a32(ctx, 0);
    const uint32_t dir = a32(ctx, 1);
    const uint32_t sys_file_param = a32(ctx, 2);
    const uint32_t bind = a32(ctx, 3);
    const uint32_t size_kb = a32(ctx, 4);

    const std::string name = gstr(dir_name_ea, 32);
    if (name.empty()) return ret(ctx, static_cast<int32_t>(ERR_PARAM));

    const std::string path = save_root() + "/" + name;
    std::error_code ec;
    if (!fsys::is_directory(path, ec)) {
        LOG_WARN("savedata", "GetListItem '%s' -> no data", name.c_str());
        return ret(ctx, static_cast<int32_t>(ERR_NODATA));
    }

    /* Every pointer below is the caller's. A null one is skipped, as before; one
     * that is not mapped for the structure it names is the same caller mistake
     * as the empty directory name above and gets PARAM. Sizes are
     * CellSaveDataDirStat (0x38), CellSaveDataSystemFileParam (0x610) and the
     * two u32 out-parameters (cellSaveData.h:197-247). */
    if (dir && !vm::range_mapped(dir, 0x38)) return ret(ctx, static_cast<int32_t>(ERR_PARAM));
    if (sys_file_param && !vm::range_mapped(sys_file_param, 0x610))
        return ret(ctx, static_cast<int32_t>(ERR_PARAM));
    if (bind && !vm::range_mapped(bind, 4)) return ret(ctx, static_cast<int32_t>(ERR_PARAM));
    if (size_kb && !vm::range_mapped(size_kb, 4)) return ret(ctx, static_cast<int32_t>(ERR_PARAM));

    if (dir) {
        pgw::fill(dir, 0, 0x38);
        vm::write64(dir + 0x0, file_time(path, 0));
        vm::write64(dir + 0x8, file_time(path, 1));
        vm::write64(dir + 0x10, file_time(path, 2));
        put_str(dir + 0x18, name, 32);
    }

    if (sys_file_param) {
        vfs::Psf sfo;
        sfo.load(path + "/PARAM.SFO");
        fill_param(sys_file_param, sfo);
        /* fill_param covers title/subTitle/detail/attribute/listParam;
         * parental_level sits at 0x504 (refs/.../cellSaveData.h:235). */
        vm::write32(sys_file_param + 0x504, sfo.num("PARENTAL_LEVEL"));
    }

    if (bind) vm::write32(bind, 0);

    uint32_t kbytes = 0;
    for (const auto& de : fsys::directory_iterator(path, ec)) {
        if (!de.is_regular_file()) continue;
        kbytes += static_cast<uint32_t>((de.file_size() + 1023) / 1024);
    }
    if (size_kb) vm::write32(size_kb, kbytes + 35);

    LOG_INFO("savedata", "GetListItem '%s' -> title '%s' size %u kB", name.c_str(),
             gstr(sys_file_param, 128).c_str(), kbytes + 35);
    ret(ctx, 0);
}

/* cellSaveDataEnableOverlay(enable): the autosave indicator flag. There is no
 * indicator to draw here, but the value is what cellSaveDataGetEnableOverlay
 * answers, so discarding it made the getter unable to tell the truth. The
 * setter's answer is CELL_OK with nothing to write back
 * (refs/.../cellSaveData.cpp:2626-2631 stores it and returns void). */
HLE_FUNC(cellSysutil, cellSaveDataEnableOverlay) {
    const uint32_t enable = a32(ctx, 0);
    savedata::overlay_enabled() = enable != 0;
    LOG_INFO("savedata", "EnableOverlay(%u) -> overlay %s", enable,
             savedata::overlay_enabled() ? "enabled" : "disabled");
    ret(ctx, 0);
}

/* cellSaveDataGetEnableOverlay(): takes no output pointer, so the flag is the
 * return value -- 0 disabled, 1 enabled. RPCS3's handler is an unfinished TODO
 * that answers CELL_OK whatever the setter stored
 * (refs/.../cellSaveData.cpp:2614-2624); docs/conformite/audit/save.md:118 asks
 * for the stored flag, and 0 is what both answer until a title enables it. */
HLE_FUNC(cellSysutil, cellSaveDataGetEnableOverlay) {
    const int32_t on = savedata::overlay_enabled() ? 1 : 0;
    LOG_INFO("savedata", "GetEnableOverlay -> %d", on);
    ret(ctx, on);
}

/* cellSaveDataDelete2 and cellSaveDataFixedDelete used to be registered here
 * AND in runtime/src/hle/cellSysutil.cpp, both returning CELL_OK. Two
 * registrations of one import mean the handler that runs depends on static
 * initialisation order across translation units -- the kind of "it works
 * sometimes" that has no attributable cause. They live in cellSysutil.cpp now,
 * where the answer follows the reference's select_and_delete path
 * (refs/.../cellSaveData.cpp:295-340, :2527-2532).
 *
 * cellSaveDataUserFixedDelete stays here: same SAVEDATA_OP_FIXED_DELETE path
 * (refs/.../cellSaveData.cpp:2606-2612), and it is not imported by any title
 * this tree runs yet. */
/* This one used to answer CELL_OK for a delete that goes through the SAME
 * select_and_delete path as cellSaveDataDelete2 and FixedDelete above -- a fake
 * success, and the comment here said so while nothing changed. None of our four
 * games imports it (Minecraft does), so the safe, consistent answer is the one
 * its two siblings already give: CELL_CANCEL (1) with nothing deleted, because
 * this runtime has no save-data selection UI. A title that ignores the code still
 * finds its data intact, which is the truth. */
HLE_FUNC(cellSysutil, cellSaveDataUserFixedDelete) {
    LOG_INFO("savedata",
             "UserFixedDelete: no save-data selection UI -> CELL_CANCEL, nothing deleted");
    ret(ctx, 1);
}

/* Same nine-argument shape as UserAutoSave, loading instead of saving. */
HLE_FUNC(cellSysutil, cellSaveDataUserAutoLoad) {
    const uint32_t version = a32(ctx, 0);
    const uint32_t user = a32(ctx, 1);
    const uint32_t dir_name_ea = a32(ctx, 2);
    const uint32_t err_dialog = a32(ctx, 3);
    const uint32_t set_buf = a32(ctx, 4);
    const uint32_t func_stat = a32(ctx, 5);
    const uint32_t func_file = a32(ctx, 6);
    const uint32_t container = a32(ctx, 7);
    const uint32_t sp = static_cast<uint32_t>(ctx.gpr[1]);
    /* PPU64 ABI: r3-r10 carry arguments 1-8; arguments 9 onward live in the
     * caller's parameter area beginning at sp+0x70 (0x30 is the 8-dword
     * parameter save area reserved for r3-r10, not a stack argument). This
     * function's 9th argument is userdata, so it is at sp+0x70. Reading
     * sp+0x60 picked up a slot inside the save area and always yielded 0.
     * Cross-check: refs/rpcs3 .../PPUThread.cpp:3251 get_stack_arg(i) returns
     * gpr[1] + 0x30 + 8*(i-1), and the title stores it at gpr[1]+112 in
     * thread_autoload (out/ppu/mc_029.cpp:4201). */
    /* The slot is a doubleword and big-endian: the value is right-justified,
     * so its low 32 bits are at slot+4, not slot+0. See the long note in
     * cellSaveDataUserListAutoLoad below; this is the same read. */
    const uint64_t slot64 = vm::read64(sp + 0x70);
    const uint32_t userdata = static_cast<uint32_t>(slot64 & 0xffffffffu);
    LOG_INFO("savedata", "UserAutoLoad stack arg9: slot64 0x%llx hi 0x%08x lo 0x%08x -> userdata 0x%x",
             (unsigned long long)slot64, vm::read32(sp + 0x70), vm::read32(sp + 0x74), userdata);
    (void)version; (void)err_dialog; (void)container;

    /* The title gates GAMEDATA allocation on result->userdata == 1 (see
     * f_002ea6ac, mc_029.cpp:5813: cr_set(0, gpr30, 1) then bc 4,2 -> L_2ea8f0,
     * the THUMB-only path). So when we pass userdata 0, the title never asks
     * for GAMEDATA at all and returns -2 from its own null-buffer branch at
     * L_2eaa04. Dump the stack window once so the real value is known rather
     * than assumed: the PPU ABI puts the 9th+ arguments at sp+0x50 upward, and
     * the exact offset depends on the caller's frame. */
    if (std::getenv("PS3BASE_SAVEDATA_STACK")) {
        LOG_INFO("savedata", "UserAutoLoad stack: sp=0x%08x", sp);
        for (uint32_t off = 0x40; off <= 0x90; off += 4)
            LOG_INFO("savedata", "  sp+0x%02x = 0x%08x", off, vm::read32(sp + off));
    }

    std::string name = gstr(dir_name_ea, 32);
    if (name.empty() || !set_buf || !func_stat || !func_file) {
        return ret(ctx, static_cast<int32_t>(ERR_PARAM));
    }
    const std::string folded = name;  /* verbatim: RPCS3 path is savedata/<dirName> */
    Op op{ctx, folded, save_root() + "/" + folded, set_buf, func_stat, func_file,
          userdata, false, err_dialog};
    op.is_auto = true;   /* SAVEDATA_OP_AUTO_LOAD with a userId: cellSaveData.cpp:2580 */
    const int32_t r = run_op(op);
    LOG_INFO("savedata", "UserAutoLoad user %u '%s' userdata=0x%x errDialog %u -> %d", user, folded.c_str(), userdata, err_dialog, r);
    ret(ctx, r);
}

/* --- cellSaveDataListDelete ---------------------------------------------
 *
 * This milestone's brief says RPCS3 implements this as a no-op returning
 * CELL_OK. It does not. refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSaveData.cpp:
 * 2634-2639 hands the call straight to
 *   savedata_op(ppu, SAVEDATA_OP_LIST_DELETE, 0, vm::null, 0, setList, setBuf,
 *               funcList, vm::null, vm::null, vm::null, container, 0x40,
 *               userdata, 0, funcDone)
 * and 1206-1258 is the delete_save lambda that removes a directory. So there
 * is real behaviour to implement, and it was missing here entirely.
 *
 * What this does, in RPCS3's order:
 *   1. argument checks with RPCS3's numbered reasons (savedata_check_args,
 *      cellSaveData.cpp:479-714). A delete list must carry fileListMax == 0
 *      (:648-653) and must have funcDone (:682-687).
 *   2. enumerate the account's savedata: directories with a valid name whose
 *      name starts with one of the '|'-separated prefixes; for a delete list a
 *      lone "*" becomes the title id (:830-836). Only entries with a readable
 *      PARAM.SFO whose SAVEDATA_DIRECTORY is a valid dir name are listed
 *      (:872-899). Count every match; list what fits under dirListMax and
 *      inside bufSize (:862-885).
 *   3. sort by mtime or subtitle, ascending or descending (:937-985).
 *   4. call the title's funcList so it can fill fixedList and pick a focus
 *      (:963-1010), and handle its non-OK return exactly as RPCS3 does.
 *   5. a selection then needs the system's save-data browser, which this
 *      runtime does not have. RPCS3 gets -2 from its dialog when none is
 *      available and returns CELL_CANCEL (:1283-1286). That is what happens
 *      here -- CELL_CANCEL, named in the log, never CELL_OK, because no
 *      directory was removed. */
/* cellSaveDataListSave2(version, setList, setBuf, funcList, funcStat,
 *                       funcFile, container, userdata)
 * Fiche docs/conformite/scan/savedata-listsave.json et
 * scan/savedata-variants.json.
 *
 * The console shows the list, asks which entry to overwrite, confirms, then runs
 * the stat/file callbacks. This runtime has no browser, so it takes the default
 * choice of docs/conformite/decisions/ui-systeme.md: the entry the title put in
 * fixedList, otherwise the most recent usable save. With no save at all the
 * console would offer "new save" (listSet->newData); that path needs the newData
 * layout, so it answers CELL_CANCEL (1) -- the console's own answer with no
 * dialogue -- instead of inventing a directory name.
 *
 * The stat/file sequence is run_op's, unchanged: funcStat first (it may refuse),
 * then funcFile per file, then funcDone. */
int32_t list_save_load_op(ppu::Context& ctx, const std::string& root, uint32_t set_list,
                          uint32_t set_buf, uint32_t func_choice, uint32_t func_stat,
                          uint32_t func_file, uint32_t userdata, bool save,
                          bool func_file_optional = false) {
    const uint32_t func_list = func_choice;


    /* LIST_LOAD (cellSaveDataListLoad2) runs with unk_op_flags = 2, which makes
     * funcFile OPTIONAL (scan/listload2-impl.md); every other operation needs it. */
    if (!set_list || !set_buf || !func_list || !func_stat) return ERR_PARAM;
    if (!func_file && !func_file_optional) return ERR_PARAM;
    if (!vm::range_mapped(set_list, savedata::SET_LIST_SIZE) || !vm::range_mapped(set_buf, 0x28))
        return ERR_PARAM;

    std::unique_lock<std::mutex> lk(g_lock);
    if (!g_scratch) g_scratch = vm::alloc(vm::Region::Stack, SCRATCH_SIZE, 0x100);
    if (!g_scratch) return ERR_ACCESS;

    const std::string title_id = vfs::disc_sfo().str("TITLE_ID");
    const uint32_t sort_type = vm::read32(set_list + 0x0);
    const uint32_t sort_order = vm::read32(set_list + 0x4);
    const uint32_t prefix_ea = vm::read32(set_list + 0x8);
    const std::string raw_prefix = prefix_ea ? gstr(prefix_ea, savedata::PREFIX_SIZE) : std::string();
    const std::vector<std::string> prefixes =
        savedata::effective_prefixes(raw_prefix, false /* the asterisk rule is LIST_DELETE only */,
                                     title_id);

    std::vector<savedata::Entry> entries;
    enumerate_saves(root, prefixes, sort_type, sort_order, entries);

    const uint32_t dir_list_max = vm::read32(set_buf + 0x0);
    const uint32_t buf_size = vm::read32(set_buf + 0x20);
    const uint32_t buf = vm::read32(set_buf + 0x24);
    const savedata::Listing listing = savedata::count_listing(entries, dir_list_max);
    if (listing.clear_buffer && buf && buf_size) {
        /* buf is the title's dirList and the address inside its set_buf is what
         * nothing checked; the test is the one list_auto_load_op makes. The fill
         * happens only when a match was found, so a caller whose buffer is never
         * used keeps its answer. */
        if (!vm::range_mapped(buf, buf_size)) {
            LOG_WARN("savedata", "dirList 0x%08x+0x%x is not writable", buf, buf_size);
            return ERR_PARAM;
        }
        pgw::fill(buf, 0, buf_size);
    }
    for (uint32_t i = 0; i < listing.dir_list_num; i++) {
        const uint32_t at = buf + i * savedata::DIR_LIST_SIZE;
        if (!vm::range_mapped(at, savedata::DIR_LIST_SIZE)) break;
        pgw::fill(at, 0, savedata::DIR_LIST_SIZE);
        put_str(at + 0x00, entries[i].dir_name, savedata::DIRNAME_SIZE);
        pgw::write(at + 0x20, entries[i].list_param.data(),
                   std::min<size_t>(entries[i].list_param.size(), 8));
    }

    const uint32_t cb = g_scratch + CB_RESULT;
    const uint32_t list_get = cb + 0x40;
    const uint32_t list_set = list_get + 0x60;
    pgw::fill(list_get, 0, 0x60);
    pgw::fill(list_set, 0, 0x18);
    vm::write32(list_get + 0x0, listing.dir_num);
    vm::write32(list_get + 0x4, listing.dir_list_num);
    vm::write32(list_get + 0x8, buf);
    vm::write32(list_set + 0x0, 0);   /* focusPosition: first row */
    pgw::fill(cb, 0, 0x20);
    vm::write32(cb + 0x10, userdata);
    call_guest(ctx, func_list, cb, list_get, list_set);
    const int32_t list_result = static_cast<int32_t>(vm::read32(cb));
    LOG_INFO("savedata", "list %s: funcList returned %d, %u listed", save ? "save2" : "load2",
             list_result, listing.dir_list_num);
    if (list_result != savedata::CBRESULT_OK_NEXT) {
        if (list_result == savedata::CBRESULT_OK_LAST ||
            list_result == savedata::CBRESULT_OK_LAST_NOCONFIRM)
            return 0;
        return ERR_CBRESULT;
    }

    /* The title's selection, else the default choice. */
    std::string dir_name;
    const uint32_t fixed_num = vm::read32(list_set + 0x08);
    const uint32_t fixed_list = vm::read32(list_set + 0x0C);
    if (fixed_num > 0 && fixed_list && vm::range_mapped(fixed_list, savedata::DIR_LIST_SIZE)) {
        const std::string n = gstr(fixed_list, savedata::DIRNAME_SIZE);
        if (savedata::is_valid_dir_name(n)) dir_name = n;
    }
    const char* ui = std::getenv("PS3BASE_UI");
    const bool cancel_ui = ui && std::string(ui) == "cancel";
    if (dir_name.empty() && savedata::ui_policy_from(cancel_ui) == savedata::UiPolicy::Default) {
        const int pick = savedata::newest_usable(entries);
        if (pick >= 0) {
            dir_name = entries[pick].dir_name;
            LOG_INFO("savedata", "cellSaveDataListSave2: UI default -> newest '%s' (mtime %lld)",
                     dir_name.c_str(), static_cast<long long>(entries[pick].mtime));
        }
    }
    if (dir_name.empty()) {
        LOG_INFO("savedata",
                 "list %s: no selection and no usable save -> CELL_CANCEL (1)", save ? "save2" : "load2");
        return 1;
    }

    Op op{ctx, dir_name, root + "/" + dir_name, set_buf, func_stat, func_file, userdata, save, 0};
    lk.unlock();   /* run_op takes the same lock */
    const int32_t rc = run_op(op);
    LOG_INFO("savedata", "list %s '%s' -> 0x%08x", save ? "save" : "load", dir_name.c_str(),
             static_cast<uint32_t>(rc));
    return rc;
}

/* FIXED / AUTO save: the title's funcFixed names the entry itself, so there is
 * no browser and no default pick -- the console writes it straight.
 * Fiche docs/conformite/scan/savedata-fixed-impl.md:
 *   funcFixed(cbResult, CellSaveDataListGet*, CellSaveDataFixedSet*)
 *   FixedSet: dirName 0x00 (pointer, the TITLE writes it), newIcon 0x04,
 *             option 0x08, size 0x0C.
 * dirName NULL -> PARAM 26, empty -> 28, invalid characters or a leading '_' ->
 * 27. A valid name that is not on disk is CREATED (isNewData comes from the SFO,
 * not from the listing). */
int32_t fixed_save_op(ppu::Context& ctx, const std::string& root, uint32_t set_list,
                      uint32_t set_buf, uint32_t func_fixed, uint32_t func_stat,
                      uint32_t func_file, uint32_t userdata) {
    if (!set_list || !set_buf || !func_fixed || !func_stat || !func_file) return ERR_PARAM;
    if (!vm::range_mapped(set_list, savedata::SET_LIST_SIZE) || !vm::range_mapped(set_buf, 0x28))
        return ERR_PARAM;

    std::unique_lock<std::mutex> lk(g_lock);
    if (!g_scratch) g_scratch = vm::alloc(vm::Region::Stack, SCRATCH_SIZE, 0x100);
    if (!g_scratch) return ERR_ACCESS;

    const std::string title_id = vfs::disc_sfo().str("TITLE_ID");
    const uint32_t sort_type = vm::read32(set_list + 0x0);
    const uint32_t sort_order = vm::read32(set_list + 0x4);
    const uint32_t prefix_ea = vm::read32(set_list + 0x8);
    const std::string raw_prefix = prefix_ea ? gstr(prefix_ea, savedata::PREFIX_SIZE) : std::string();
    const std::vector<std::string> prefixes =
        savedata::effective_prefixes(raw_prefix, false, title_id);
    std::vector<savedata::Entry> entries;
    enumerate_saves(root, prefixes, sort_type, sort_order, entries);

    const uint32_t dir_list_max = vm::read32(set_buf + 0x0);
    const uint32_t buf_size = vm::read32(set_buf + 0x20);
    const uint32_t buf = vm::read32(set_buf + 0x24);
    const savedata::Listing listing = savedata::count_listing(entries, dir_list_max);
    if (listing.clear_buffer && buf && buf_size) {
        /* Same test as list_auto_load_op above, and only when the buffer is
         * about to be written. */
        if (!vm::range_mapped(buf, buf_size)) {
            LOG_WARN("savedata", "dirList 0x%08x+0x%x is not writable", buf, buf_size);
            return ERR_PARAM;
        }
        pgw::fill(buf, 0, buf_size);
    }
    for (uint32_t i = 0; i < listing.dir_list_num; i++) {
        const uint32_t at = buf + i * savedata::DIR_LIST_SIZE;
        if (!vm::range_mapped(at, savedata::DIR_LIST_SIZE)) break;
        pgw::fill(at, 0, savedata::DIR_LIST_SIZE);
        put_str(at + 0x00, entries[i].dir_name, savedata::DIRNAME_SIZE);
    }

    const uint32_t cb = g_scratch + CB_RESULT;
    const uint32_t list_get = cb + 0x40;
    const uint32_t fixed_set = list_get + 0x60;
    pgw::fill(list_get, 0, 0x60);
    pgw::fill(fixed_set, 0, 0x0C);
    vm::write32(list_get + 0x0, listing.dir_num);
    vm::write32(list_get + 0x4, listing.dir_list_num);
    vm::write32(list_get + 0x8, buf);
    pgw::fill(cb, 0, 0x20);
    vm::write32(cb + 0x10, userdata);
    call_guest(ctx, func_fixed, cb, list_get, fixed_set);
    const int32_t fixed_result = static_cast<int32_t>(vm::read32(cb));
    if (fixed_result != savedata::CBRESULT_OK_NEXT) {
        if (fixed_result == savedata::CBRESULT_OK_LAST ||
            fixed_result == savedata::CBRESULT_OK_LAST_NOCONFIRM)
            return 0;
        return ERR_CBRESULT;
    }

    const uint32_t name_ea = vm::read32(fixed_set + 0x00);
    if (!name_ea) {
        LOG_WARN("savedata", "fixed: funcFixed wrote no dirName -> PARAM 26");
        return ERR_PARAM;
    }
    const std::string name = gstr(name_ea, savedata::DIRNAME_SIZE);
    if (name.empty()) {
        LOG_WARN("savedata", "fixed: funcFixed wrote an empty dirName -> PARAM 28");
        return ERR_PARAM;
    }
    if (!savedata::is_valid_dir_name(name)) {
        LOG_WARN("savedata", "fixed: '%s' is not a valid dir name -> PARAM 27", name.c_str());
        return ERR_PARAM;
    }

    Op op{ctx, name, root + "/" + name, set_buf, func_stat, func_file, userdata, true, 0};
    lk.unlock();
    const int32_t rc = run_op(op);
    LOG_INFO("savedata", "fixed save '%s' -> 0x%08x", name.c_str(), static_cast<uint32_t>(rc));
    return rc;
}

/* cellSaveDataFixedSave2: EIGHT arguments, userdata in r10. */
HLE_FUNC(cellSysutil, cellSaveDataFixedSave2) {
    if (a32(ctx, 0) > 1) return ret(ctx, ERR_PARAM);
    ret(ctx, fixed_save_op(ctx, save_root(), a32(ctx, 1), a32(ctx, 2), a32(ctx, 3), a32(ctx, 4),
                           a32(ctx, 5), a32(ctx, 7)));
}

/* cellSaveDataListAutoSave(version, errDialog, setList, setBuf, funcFixed,
 *                          funcStat, funcFile, container, userdata): NINE
 * arguments, userdata is the low half of the doubleword at sp+0x70. */
HLE_FUNC(cellSysutil, cellSaveDataListAutoSave) {
    if (a32(ctx, 0) > 1) return ret(ctx, ERR_PARAM);
    const uint32_t userdata =
        static_cast<uint32_t>(vm::read64(static_cast<uint32_t>(ctx.gpr[1]) + 0x70) & 0xffffffffu);
    ret(ctx, fixed_save_op(ctx, save_root(), a32(ctx, 2), a32(ctx, 3), a32(ctx, 4), a32(ctx, 5),
                           a32(ctx, 6), userdata));
}

/* cellSaveDataListSave2(version, setList, setBuf, funcList, funcStat, funcFile,
 *                       container, userdata): EIGHT arguments, userdata in r10. */
HLE_FUNC(cellSysutil, cellSaveDataListSave2) {
    if (a32(ctx, 0) > 1) return ret(ctx, ERR_PARAM);
    ret(ctx, list_save_load_op(ctx, save_root(), a32(ctx, 1), a32(ctx, 2), a32(ctx, 3),
                               a32(ctx, 4), a32(ctx, 5), a32(ctx, 7), true));
}

/* cellSaveDataListLoad2(version, setList, setBuf, funcList, funcStat, funcFile,
 *                       container, userdata) -- cellSaveData.cpp:2405-2411. EIGHT
 * arguments, ALL in registers (userdata is r10), unlike UserListLoad whose
 * userdata is stacked. It is SAVEDATA_OP_LIST_LOAD with errDialog = ALWAYS and
 * unk_op_flags = 2, and that flag is why funcFile may be null here.
 *
 * This used to answer CELL_SAVEDATA_ERROR_NODATA (0x8002b40b) as a constant: no
 * argument read, no callback, one log line at most. NODATA is not produced by any
 * LIST path in the reference -- it belongs to GetListItem and to the delete
 * completion. With no save on disk the console calls funcList with an empty
 * listing and then answers CELL_CANCEL (1), which is what the shared operation
 * already does. gta, lego and ssx import this; it is their "Continue" screen. */
HLE_FUNC(cellSysutil, cellSaveDataListLoad2) {
    const uint32_t version = a32(ctx, 0);
    if (version > 1) return ret(ctx, ERR_PARAM);
    const uint32_t userdata = a32(ctx, 7);   /* r10: the eighth register */
    ret(ctx, list_save_load_op(ctx, save_root(), a32(ctx, 1), a32(ctx, 2), a32(ctx, 3),
                               a32(ctx, 4), a32(ctx, 5), userdata, false,
                               true /* funcFile optional */));
}

/* cellSaveDataUserListSave(version, userId, errDialog, setList, setBuf, funcList,
 *                          funcStat, funcFile, userdata): NINE arguments. userId in
 * r4, so every later argument shifts by one, and userdata is the 9th -- the low
 * half of the big-endian doubleword at sp+0x70 (scan/savedata-variants-impl.md). */
HLE_FUNC(cellSysutil, cellSaveDataUserListSave) {
    if (a32(ctx, 0) > 1) return ret(ctx, ERR_PARAM);
    const uint32_t userdata =
        static_cast<uint32_t>(vm::read64(static_cast<uint32_t>(ctx.gpr[1]) + 0x70) & 0xffffffffu);
    const uint32_t user = a32(ctx, 1);
    const std::string guest_home = std::string("/dev_hdd0/home/") + user_dir(user);
    /* A non-zero user id names an account that must EXIST: the console answers
     * NOUSER before any callback (audit/userlist-review.md, RPCS3 :836-839).
     * With no account directory we used to call funcList with an empty list and
     * then CELL_CANCEL, which a title reads as "the player cancelled". */
    if (user != 0) {
        std::error_code ec;
        if (!fsys::exists(vfs::host_path(guest_home), ec)) {
            LOG_WARN("savedata", "UserListSave: user 0x%x has no account -> NOUSER", user);
            return ret(ctx, savedata::ERR_NOUSER);
        }
    }
    ret(ctx, list_save_load_op(ctx, vfs::host_path(guest_home + "/savedata"), a32(ctx, 2), a32(ctx, 3),
                               a32(ctx, 4), a32(ctx, 5), a32(ctx, 6), userdata, true));
}

/* cellSaveDataUserListLoad: same shape, the LOAD path. */
HLE_FUNC(cellSysutil, cellSaveDataUserListLoad) {
    if (a32(ctx, 0) > 1) return ret(ctx, ERR_PARAM);
    const uint32_t userdata =
        static_cast<uint32_t>(vm::read64(static_cast<uint32_t>(ctx.gpr[1]) + 0x70) & 0xffffffffu);
    const uint32_t user = a32(ctx, 1);
    const std::string guest_home = std::string("/dev_hdd0/home/") + user_dir(user);
    if (user != 0) {
        std::error_code ec;
        if (!fsys::exists(vfs::host_path(guest_home), ec)) {
            LOG_WARN("savedata", "UserListLoad: user 0x%x has no account -> NOUSER", user);
            return ret(ctx, savedata::ERR_NOUSER);
        }
    }
    ret(ctx, list_save_load_op(ctx, vfs::host_path(guest_home + "/savedata"), a32(ctx, 2), a32(ctx, 3),
                               a32(ctx, 4), a32(ctx, 5), a32(ctx, 6), userdata, false));
}

HLE_FUNC(cellSaveData, cellSaveDataListDelete) {
    const uint32_t set_list = a32(ctx, 0);
    const uint32_t set_buf = a32(ctx, 1);
    const uint32_t func_list = a32(ctx, 2);
    const uint32_t func_done = a32(ctx, 3);
    const uint32_t container = a32(ctx, 4);
    /* SIX arguments: userdata is r9 (a32 index 5). Reading sp+0x70 here took the
     * seventh, which belongs to the caller (scan/savedata-variants-impl.md). */
    const uint32_t userdata = a32(ctx, 5);

    LOG_INFO("savedata",
             "cellSaveDataListDelete(setList 0x%08x setBuf 0x%08x funcList 0x%08x "
             "funcDone 0x%08x container 0x%x userdata 0x%08x)",
             set_list, set_buf, func_list, func_done, container, userdata);

    if (!set_list || !set_buf) {
        LOG_WARN("savedata", "cellSaveDataListDelete -> PARAM (setList/setBuf NULL)");
        return ret(ctx, ERR_PARAM);
    }
    if (!vm::range_mapped(set_list, savedata::SET_LIST_SIZE) || !vm::range_mapped(set_buf, 0x28)) {
        LOG_WARN("savedata", "cellSaveDataListDelete -> PARAM (setList/setBuf not readable)");
        return ret(ctx, ERR_PARAM);
    }

    const uint32_t sort_type = vm::read32(set_list + 0x0);
    const uint32_t sort_order = vm::read32(set_list + 0x4);
    const uint32_t prefix_ea = vm::read32(set_list + 0x8);
    const std::string raw_prefix = prefix_ea ? gstr(prefix_ea, savedata::PREFIX_SIZE) : std::string();
    const uint32_t dir_list_max = vm::read32(set_buf + 0x0);
    const uint32_t file_list_max = vm::read32(set_buf + 0x4);
    const uint32_t buf_size = vm::read32(set_buf + 0x20);
    const uint32_t buf = vm::read32(set_buf + 0x24);

    savedata::ListArgs a;
    a.version = 0;   /* cellSaveDataListDelete passes version 0 (cellSaveData.cpp:2638) */
    a.has_set_list = true;
    a.sort_type = sort_type;
    a.sort_order = sort_order;
    a.has_prefix = prefix_ea != 0;
    a.prefix_terminated = a.has_prefix && std::memchr(vm::ptr(prefix_ea), 0, savedata::PREFIX_SIZE) != nullptr;
    a.prefix_length_ok = true;
    a.dir_list_max = dir_list_max;
    a.buf_size = buf_size;
    a.has_buf = buf != 0;
    a.file_list_max = file_list_max;
    a.has_func_list = func_list != 0;
    a.has_func_done = func_done != 0;

    if (const uint32_t why = savedata::check_list_args(a, savedata::Op::ListDelete)) {
        LOG_WARN("savedata", "cellSaveDataListDelete -> PARAM (sysutil savedata parameter error : %u)", why);
        return ret(ctx, ERR_PARAM);
    }

    std::unique_lock<std::mutex> lk(g_lock);
    if (!g_scratch) g_scratch = vm::alloc(vm::Region::Stack, SCRATCH_SIZE, 0x100);
    if (!g_scratch) {
        LOG_ERROR("savedata", "cellSaveDataListDelete -> ACCESS (no scratch memory)");
        return ret(ctx, ERR_ACCESS);
    }

    const std::string root = save_root();
    const std::string title_id = vfs::disc_sfo().str("TITLE_ID");
    const std::vector<std::string> prefixes =
        savedata::effective_prefixes(raw_prefix, true /* asterisk rule: LIST_DELETE only */, title_id);

    std::vector<savedata::Entry> entries;
    enumerate_saves(root, prefixes, sort_type, sort_order, entries);


    const savedata::Listing listing = savedata::count_listing(entries, dir_list_max);
    LOG_INFO("savedata",
             "cellSaveDataListDelete: %u savedata match prefix '%s' (dirListMax %u bufSize 0x%x), listing %u",
             listing.dir_num, raw_prefix.c_str(), dir_list_max, buf_size, listing.dir_list_num);

    const uint32_t cb = g_scratch + CB_RESULT;
    const uint32_t list_get = cb + 0x40;
    const uint32_t list_set = list_get + 0x60;
    pgw::fill(list_get, 0, 0x60);
    pgw::fill(list_set, 0, 0x18);

    /* The buffer is cleared exactly once, and only when a match was found
     * (cellSaveData.cpp:863-868). */
    if (listing.clear_buffer && buf && buf_size) {
        /* Same test as list_auto_load_op above, and only when the buffer is
         * about to be written. */
        if (!vm::range_mapped(buf, buf_size)) {
            LOG_WARN("savedata", "dirList 0x%08x+0x%x is not writable", buf, buf_size);
            return ret(ctx, ERR_PARAM);
        }
        pgw::fill(buf, 0, buf_size);
    }

    vm::write32(list_get + 0x0, listing.dir_num);
    vm::write32(list_get + 0x4, listing.dir_list_num);
    vm::write32(list_get + 0x8, buf);
    for (uint32_t i = 0; i < listing.dir_list_num; i++) {
        const uint32_t at = buf + i * savedata::DIR_LIST_SIZE;
        if (!vm::range_mapped(at, savedata::DIR_LIST_SIZE)) break;
        pgw::fill(at, 0, savedata::DIR_LIST_SIZE);
        put_str(at + 0x00, entries[i].dir_name, savedata::DIRNAME_SIZE);
        pgw::write(at + 0x20, entries[i].list_param.data(), std::min<size_t>(entries[i].list_param.size(), 8));
    }

    /* focusPosition starts at DIRNAME (= 0) for a delete list
     * (cellSaveData.cpp:965, refs/.../cellSaveData.h:127). */
    vm::write32(list_set + 0x0, 0);
    pgw::fill(cb, 0, 0x20);
    vm::write32(cb + 0x10, userdata);
    call_guest(ctx, func_list, cb, list_get, list_set);
    const int32_t list_result = static_cast<int32_t>(vm::read32(cb));
    const uint32_t fixed_list_num = vm::read32(list_set + 0x8);
    LOG_INFO("savedata", "cellSaveDataListDelete: funcList returned %d, fixedListNum %u",
             list_result, fixed_list_num);

    if (fixed_list_num > savedata::LISTITEM_MAX) {
        LOG_WARN("savedata", "cellSaveDataListDelete -> PARAM (fixedListNum %u > %u)", fixed_list_num,
                 savedata::LISTITEM_MAX);
        return ret(ctx, ERR_PARAM);
    }
    if (list_result != savedata::CBRESULT_OK_NEXT) {
        if (list_result == savedata::CBRESULT_OK_LAST ||
            list_result == savedata::CBRESULT_OK_LAST_NOCONFIRM) {
            LOG_INFO("savedata", "cellSaveDataListDelete: funcList ended the operation -> CELL_OK");
            return ret(ctx, 0);
        }
        LOG_WARN("savedata", "cellSaveDataListDelete: funcList reported %d -> CBRESULT", list_result);
        return ret(ctx, ERR_CBRESULT);
    }

    /* The title's own selection, when it made one. fixedListNum is how many
     * entries it wrote into fixedList, and each is a CellSaveDataDirList whose
     * first 32 bytes are the directory name (cellSaveData.h:197-202,
     * :212-220). RPCS3 runs delete_save for each and delivers funcDone per
     * entry (cellSaveData.cpp:1230-1257). A title that put a fixed list here
     * expects the deletion; answering CELL_CANCEL is the "no browser" answer
     * and is only correct when nothing was selected. */
    uint32_t fixed_list = vm::read32(list_set + 0x0C);
    uint32_t fixed_num = fixed_list_num;
    /* The default choice, when nothing was preselected. Kept OUT of the
     * caller's dirList buffer: that buffer is the listing the title may read
     * again, and overwriting entry 0 with a selection would change what it
     * sees. */
    std::string pick_name;
    if (savedata::delete_selection(fixed_list_num) == savedata::DeleteSelection::Cancel) {
        /* No explicit selection and no window: take the default choice, the
         * most recent usable save (decision
         * docs/conformite/decisions/ui-systeme.md). PS3BASE_UI=cancel restores
         * the console's headless CELL_CANCEL. */
        const char* ui = std::getenv("PS3BASE_UI");
        const bool cancel_ui = ui && std::string(ui) == "cancel";
        if (savedata::ui_policy_from(cancel_ui) == savedata::UiPolicy::Cancel) {
            LOG_INFO("savedata", "cellSaveDataListDelete: PS3BASE_UI=cancel -> CELL_CANCEL (1)");
            return ret(ctx, 1);
        }
        const int pick = savedata::newest_usable(entries);
        if (pick < 0) {
            LOG_INFO("savedata",
                     "cellSaveDataListDelete: no selection and no usable save -> CELL_CANCEL (1)");
            return ret(ctx, 1);
        }
        LOG_INFO("savedata",
                 "cellSaveDataListDelete: UI default -> newest '%s' (mtime %lld)",
                 entries[pick].dir_name.c_str(), static_cast<long long>(entries[pick].mtime));
        pick_name = entries[pick].dir_name;
        fixed_num = 1;
    }
    if (pick_name.empty() &&
        (!fixed_list || !vm::range_mapped(fixed_list, fixed_num * savedata::DIR_LIST_SIZE))) {
        LOG_WARN("savedata", "cellSaveDataListDelete -> PARAM (fixedList 0x%08x not readable for %u entries)",
                 fixed_list, fixed_num);
        return ret(ctx, ERR_PARAM);
    }

    /* fixedList is a PRESELECTION, not a deletion order: the console filters
     * the list with it, then shows the browser, then asks for confirmation
     * (cellSaveData.cpp:1230-1257 -- delete_save runs after the dialog, not
     * before). This runtime has no browser and no modal confirm, so deleting
     * here would destroy saves nobody agreed to delete, and answering CELL_OK
     * for it would be the fake success the depot forbids. The default answer is
     * therefore the same as with no selection: CELL_CANCEL, nothing removed.
     * PS3BASE_SAVEDATA_DELETE=1 turns the actual deletion on for a measurement;
     * it is off unless a human asks for it. */
    static const bool delete_enabled = std::getenv("PS3BASE_SAVEDATA_DELETE") != nullptr;
    const char* delete_only_env = std::getenv("PS3BASE_SAVEDATA_DELETE_ONLY");
    const std::string delete_only = delete_only_env ? delete_only_env : std::string();
    if (!delete_enabled) {
        LOG_WARN("savedata",
                 "cellSaveDataListDelete: %u preselected save(s), no confirmation dialog in this runtime, "
                 "nothing deleted -> CELL_CANCEL (1). Set PS3BASE_SAVEDATA_DELETE=1 to delete them.",
                 fixed_list_num);
        return ret(ctx, 1);
    }

    uint32_t deleted = 0;
    for (uint32_t i = 0; i < fixed_num; i++) {
        const std::string dir_name =
            pick_name.empty() ? gstr(fixed_list + i * savedata::DIR_LIST_SIZE, savedata::DIRNAME_SIZE)
                              : pick_name;
        /* The name comes from guest memory and is about to be appended to a
         * path, so it is validated with the same rule the listing uses: A-Z,
         * 0-9, '-' and '_', 1..31 characters, not starting with '_'
         * (savedata_hle.h is_valid_dir_name). Without this, ".." or "A/B"
         * would let a title delete outside its own save directory. */
        if (!savedata::is_valid_dir_name(dir_name)) {
            LOG_WARN("savedata", "cellSaveDataListDelete: fixedList entry %u '%s' is not a valid dir name",
                     i, dir_name.c_str());
            continue;
        }
        /* A deletion is never implied: the name must be the one the operator
         * named in PS3BASE_SAVEDATA_DELETE_ONLY, AND one this call enumerated
         * under its own prefix and title id. */
        const bool enumerated = std::any_of(entries.begin(), entries.end(),
                                            [&](const savedata::Entry& e) { return e.dir_name == dir_name; });
        if (!savedata::delete_allowed(delete_enabled, delete_only, dir_name)) {
            LOG_INFO("savedata",
                     "cellSaveDataListDelete: '%s' not deleted -- PS3BASE_SAVEDATA_DELETE_ONLY names '%s'",
                     dir_name.c_str(), delete_only.c_str());
            continue;
        }
        if (!enumerated) {
            LOG_WARN("savedata", "cellSaveDataListDelete: '%s' was not in this list, refused", dir_name.c_str());
            continue;
        }
        const std::string dir = root + "/" + dir_name;
        std::error_code dec;
        const bool present = fsys::exists(dir, dec);

        /* The done structure reports the size of what was deleted, so it is
         * measured BEFORE remove_all -- read after it, done_of sees no
         * directory and reports NODATA with sizeKB 0. */
        std::vector<uint64_t> sizes;
        if (present) {
            for (const auto& de : fsys::directory_iterator(dir, dec)) {
                std::error_code fe;
                if (de.is_regular_file(fe)) sizes.push_back(de.file_size(fe));
            }
        }
        const int32_t size_kb = savedata::size_kb_of(sizes);
        Op dop{ctx, dir_name, dir, 0, 0, 0, userdata, false, 0};
        dop.func_done = func_done;
        if (present) fsys::remove_all(dir, dec);
        if (!present) {
            call_done(dop, ERR_NODATA);
        } else if (dec) {
            LOG_WARN("savedata", "cellSaveDataListDelete: '%s' could not be removed: %s", dir_name.c_str(),
                     dec.message().c_str());
            call_done(dop, ERR_CBRESULT, size_kb);
        } else {
            call_done(dop, 0, size_kb);
            deleted++;
        }
        LOG_INFO("savedata", "cellSaveDataListDelete: '%s' %s", dir_name.c_str(),
                 present ? (dec ? "delete FAILED" : "deleted") : "was already gone");
    }
    LOG_INFO("savedata", "cellSaveDataListDelete: %u of %u selected save(s) deleted -> CELL_OK", deleted,
             fixed_num);
    ret(ctx, 0);
}

}
