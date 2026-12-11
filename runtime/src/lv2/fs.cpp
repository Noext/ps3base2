#include "runtime/fs_access.h"
#include "../gpu/overlay.h"
#include "object.h"
#include "runtime/pgwrite.h"
#include "runtime/vfs.h"
#include "../crypto/edat.h"
#include "../hle/savedata_sfo.h"
#include "runtime/trace.h"
#include "runtime/hostsleep.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <vector>

#ifdef _WIN32
#include <io.h>
#include <sys/utime.h>
#else
#include <utime.h>
#endif
#include "runtime/compat.h"
#include <sys/stat.h>
#include <chrono>

namespace crash {
void log_here(const char* tag);
}

namespace lv2 {

namespace {

namespace fsys = std::filesystem;

struct DirEntry {
    std::string name;
    bool dir;
    uint64_t size;
    int64_t mtime;
};

struct Fd {
    std::mutex io;
    uint32_t path_id = 0;
    uint32_t number = 0;
    FILE* f = nullptr;
    std::string guest;
    std::string host;
    int32_t flags = 0;
    bool readonly_mount = false;
    bool is_dir = false;
    std::vector<DirEntry> entries;
    size_t dir_pos = 0;
    /* A save written by a real console is encrypted and this port cannot decrypt it. The
     * check runs once per open file, not per read: a save is read in several pieces and
     * the answer cannot change while the descriptor is open. */
    bool checked_encryption = false;
};

std::mutex g_lock;
std::map<uint32_t, std::shared_ptr<Fd>> g_fds;

constexpr int32_t O_ACCMODE = 3, O_WRONLY = 1, O_RDWR = 2, O_CREAT = 0100, O_EXCL = 0200, O_TRUNC = 01000, O_APPEND = 02000;
/* Read from refs/rpcs3/rpcs3/Emu/Cell/ErrorCodes.h, not from memory. The first
 * draft had 0x80010036 for CELL_EROFS (:141 says 0x80010026) and 0x80010032 for
 * CELL_ENAMETOOLONG (:155 says 0x80010034). Both literals exist in the table and
 * belong to another error: 0x80010036 is CELL_ENOTEMPTY (:157) and 0x80010032 is
 * CELL_EINPROGRESS (:153). A write to /dev_bdvd therefore answered "not empty"
 * and an over-long path answered "in progress", and neither was distinguishable
 * from the real thing in the log. */
constexpr int64_t CELL_EROFS = static_cast<int32_t>(0x80010026);
constexpr int64_t CELL_ENOTMOUNTED = static_cast<int32_t>(0x8001003A);
constexpr int64_t CELL_ENAMETOOLONG = static_cast<int32_t>(0x80010034);
constexpr uint32_t CELL_ENOTSUP_CODE = 0x80010037;

bool is_ro(const std::string& guest) {
    std::string g = guest;
    for (auto& ch : g) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    /* The installed-game mount is read-only for the title that owns it. The id
     * comes from the environment the package sets, not from a literal. */
    if (const char* id = std::getenv("PS3BASE_TITLE_ID"); id && *id) {
        std::string p = "/dev_hdd0/game/";
        for (const char* c = id; *c; ++c) p += static_cast<char>(std::tolower(static_cast<unsigned char>(*c)));
        if (g == p || g.rfind(p + "/", 0) == 0) return true;
    }
    return g.rfind("/dev_bdvd", 0) == 0 || g.rfind("/dev_ps2disc", 0) == 0;
}

uint32_t block_size(const std::string& guest) {
    if (guest.rfind("/dev_hdd0", 0) == 0) return 4096;
    if (guest.rfind("/dev_hdd1", 0) == 0) return 32768;
    if (guest.rfind("/dev_bdvd", 0) == 0) return 2048;
    if (guest.rfind("/dev_flash", 0) == 0) return 8192;
    if (guest.rfind("/dev_usb", 0) == 0) return 4096;
    return 512;
}

/* The mount table's sector size. refs/.../lv2/sys_fs.cpp:20-33: the two disc
 * mounts are 2048, every other mount point is 512. sys_fs_get_block_size and
 * sys_fs_fget_block_size report this field, and cellFsGetFreeSize asks for the
 * block size before it asks for the space. */
uint64_t sector_size(const std::string& guest) {
    if (guest.rfind("/dev_bdvd", 0) == 0) return 2048;
    if (guest.rfind("/dev_ps2disc", 0) == 0) return 2048;
    return 512;
}

bool no_uid(const std::string& guest) { return guest.rfind("/dev_hdd0", 0) != 0; }

int64_t read_path(uint32_t addr, std::string& out) {
    if (!addr) return CELL_EFAULT;
    const char* p = reinterpret_cast<const char*>(vm::ptr(addr));
    size_t n = strnlen(p, 1025);
    if (n > 1024) return CELL_ENAMETOOLONG;
    out.assign(p, n);
    if (out.empty() || out[0] != '/') return CELL_ENOENT;
    return CELL_OK;
}

int64_t resolve(uint32_t addr, std::string& guest, std::string& host) {
    if (int64_t e = read_path(addr, guest)) return e;
    host = vfs::host_path(guest);
    if (host.empty()) return CELL_ENOTMOUNTED;
    return CELL_OK;
}

uint32_t alloc_fd(std::shared_ptr<Fd> fd) {
    std::lock_guard lk(g_lock);
    for (uint32_t i = 3; i < 255; i++) {
        if (!g_fds.count(i)) {
            g_fds[i] = std::move(fd);
            return i;
        }
    }
    return 0;
}

std::shared_ptr<Fd> get_fd(uint32_t fd) {
    std::lock_guard lk(g_lock);
    auto it = g_fds.find(fd);
    return it == g_fds.end() ? nullptr : it->second;
}

void write_stat(uint32_t sb, bool dir, uint64_t size, int64_t atime, int64_t mtime, int64_t ctime, const std::string& guest) {
    bool ro = is_ro(guest);
    uint32_t mode = dir ? (0040000 | 0777) : (0100000 | 0666);
    if (ro) mode &= ~0222u;
    int32_t id = no_uid(guest) ? -1 : 0;
    vm::write32(sb, mode);
    vm::write32(sb + 4, static_cast<uint32_t>(id));
    vm::write32(sb + 8, static_cast<uint32_t>(id));
    vm::write64(sb + 0xC, static_cast<uint64_t>(atime));
    vm::write64(sb + 0x14, static_cast<uint64_t>(mtime));
    vm::write64(sb + 0x1C, static_cast<uint64_t>(ctime));
    vm::write64(sb + 0x24, dir ? block_size(guest) : size);
    vm::write64(sb + 0x2C, block_size(guest));
}

int64_t host_stat(const std::string& host, struct _stat64& st) {
    if (_stat64(host.c_str(), &st) != 0) return CELL_ENOENT;
    return CELL_OK;
}

void fill_dirent(uint32_t d, const DirEntry& e) {
    pgw::write8(d + (0), static_cast<uint8_t>(e.dir ? 1 : 2));
    size_t n = std::min<size_t>(e.name.size(), 255);
    pgw::write8(d + (1), static_cast<uint8_t>(static_cast<uint8_t>(n)));
    pgw::write(d + 2, e.name.data(), n);
    pgw::write8(d + 2 + (n), static_cast<uint8_t>(0));
}

int64_t do_read(Fd& fd, uint32_t buf, uint64_t n, uint64_t& got) {
    got = 0;
    if (fd.is_dir || !fd.f) return CELL_EBADF;
    if ((fd.flags & O_ACCMODE) == O_WRONLY) return CELL_EBADF;
    int64_t pos = trace::on(trace::FS) ? _ftelli64(fd.f) : 0;
    vm::host_write(buf, n);
    got = std::fread(vm::ptr(buf), 1, n, fd.f);
    if (trace::on(trace::FS)) {
        if (!fd.path_id) fd.path_id = trace::intern(fd.guest);
        trace::emit(trace::T_FS_READ, fd.path_id, static_cast<uint64_t>(pos), n, buf, got, fd.number);
    }
    return CELL_OK;
}

int64_t do_write(Fd& fd, uint32_t buf, uint64_t n, uint64_t& put) {
    put = 0;
    if (fd.is_dir || !fd.f) return CELL_EBADF;
    if ((fd.flags & O_ACCMODE) == 0) return CELL_EBADF;
    if (trace::on(trace::FS)) {
        if (!fd.path_id) fd.path_id = trace::intern(fd.guest);
        trace::emit(trace::T_FS_WRITE, fd.path_id, static_cast<uint64_t>(_ftelli64(fd.f)), n, buf, 0, fd.number);
    }
    if (fd.readonly_mount) return CELL_EROFS;
    if (fd.flags & O_APPEND) _fseeki64(fd.f, 0, SEEK_END);
    put = std::fwrite(vm::ptr(buf), 1, n, fd.f);
    return CELL_OK;
}

}

LV2_SYSCALL(801, sys_fs_open) {
    if (const char* k = std::getenv("GOWA_OPEN_STACK")) {
        std::string g;
        if (!read_path(u32arg(ctx, 0), g) && g.find(k) != std::string::npos) crash::log_here(g.c_str());
    }
    std::string guest, host;
    if (int64_t e = resolve(u32arg(ctx, 0), guest, host)) {
        /* A path that does not resolve is the single most common reason a title
         * finds none of its own files, and returning the error silently sends
         * the hunt to the wrong subsystem. */
        LOG_WARN("fs", "open: cannot resolve '%.*s' -> 0x%llx",
                 static_cast<int>(strnlen(reinterpret_cast<const char*>(vm::ptr(u32arg(ctx, 0))), 512)),
                 reinterpret_cast<const char*>(vm::ptr(u32arg(ctx, 0))),
                 static_cast<unsigned long long>(e));
        return e;
    }
    int32_t flags = s32arg(ctx, 1);
    uint32_t out = u32arg(ctx, 2);
    bool ro = is_ro(guest);
    std::error_code ec;

    /* Transparent NPDRM: a file whose first four bytes are "NPD\0" is an
     * encrypted SDATA/EDATA container. Red Dead Redemption ships its whole game
     * archive that way (rdr2_installed.sdat), so the title was parsing ciphertext
     * as if it were an RPF6 archive, failing, and never starting its renderer.
     *
     * edat_resolve() decrypts once into "<name>.dec" beside the source and returns
     * that path; afterwards every syscall -- read, lseek, fstat, size -- operates on
     * the plaintext file, so nothing else in the FS layer needs to know. The cache
     * is reused while it is newer than the source, so the decrypt cost is paid once
     * per title, not once per run (539 MB at startup would otherwise be a 40 s
     * stall every time).
     *
     * Decryption failing is not fatal: the original path is returned and the guest
     * gets its own error from the data it reads, which is a better signal than an
     * open() the caller cannot attribute. PS3_EDAT=0 disables the whole path. */
    {
        static char dec_buf[4096];
        const char* dec = edat_resolve(host.c_str(), dec_buf, sizeof dec_buf);
        if (dec && dec != host.c_str() && std::strcmp(dec, host.c_str()) != 0) {
            LOG_INFO("fs", "open '%s' -> decrypted '%s'", guest.c_str(), dec);
            host = dec;
        }
    }

    if (fsys::is_directory(host, ec)) {
        LOG_WARN("fs", "open '%s' -> EISDIR (%s)", guest.c_str(), host.c_str());
        return CELL_EISDIR;
    }
    bool exists = fsys::exists(host, ec);
    int32_t acc = flags & O_ACCMODE;
    if (ro && (acc != 0 || (flags & (O_TRUNC | O_CREAT)))) {
        if (!exists) return CELL_ENOENT;
        flags &= ~(O_ACCMODE | O_TRUNC | O_CREAT | O_APPEND);
        acc = 0;
    }
    if (exists && (flags & O_CREAT) && (flags & O_EXCL)) return CELL_EEXIST;
    if (!exists && !(flags & O_CREAT)) {
        LOG_WARN("fs", "open '%s' -> ENOENT (host '%s')", guest.c_str(), host.c_str());
        return CELL_ENOENT;
    }
    const char* mode = "rb";
    if (acc == 0) mode = "rb";
    else if (!exists || (flags & O_TRUNC)) mode = acc == O_WRONLY ? "wb" : "w+b";
    else mode = "r+b";
    FILE* f = std::fopen(host.c_str(), mode);
    if (!f) {
        LOG_WARN("fs", "open '%s' -> %s (host '%s', mode %s)", guest.c_str(),
                 exists ? "EIO" : "ENOENT", host.c_str(), mode);
        return exists ? CELL_EIO : CELL_ENOENT;
    }
    auto fd = std::make_shared<Fd>();
    fd->f = f;
    fd->guest = guest;
    fd->host = host;
    fd->flags = flags;
    fd->readonly_mount = ro;
    uint32_t id = alloc_fd(fd);
    if (!id) {
        std::fclose(f);
        return CELL_EMFILE;
    }
    vm::write32(out, id);
    fd->number = id;
    if (trace::on(trace::FS)) {
        fd->path_id = trace::intern(guest);
        trace::emit(trace::T_FS_OPEN, fd->path_id, static_cast<uint32_t>(flags), id);
    }
    LOG_INFO("fs", "open '%s' flags 0%o -> %u", guest.c_str(), flags, id);
    return CELL_OK;
}

LV2_SYSCALL(802, sys_fs_read) {
    auto fd = get_fd(u32arg(ctx, 0));
    /* Refuse a console-encrypted file here rather than hand the title noise it will
     * dereference: measured as signal 11 on the auto_load thread, 3 ms after the first
     * read of SYS-DATA. The check in cellSaveData never fired on a real save, which is
     * why it moved here -- this is the path the title actually takes.
     *
     * SAVE TREE ONLY. The test is an entropy heuristic, and a compressed game archive
     * scores just as high as an encrypted save: LEGO Avengers' GAME.DAT measures 7.64
     * bits/byte against a 7.5 threshold, so the guard refused the title's main archive
     * on the first read (m_readThread, 1 ms after open) with CELL_EACCES. The reader
     * parked on its event flag, the decode threads never got work, and the game sat in
     * a poll loop on a black frame for the whole run. Save data lives under
     * /dev_hdd0/home/<user>/savedata; a title's own files never do. */
    if (fd && !fd->checked_encryption) {
        fd->checked_encryption = true;
        static const bool all_files = std::getenv("PS3BASE_ENCRYPTION_GUARD_ALL") != nullptr;
        const bool save_tree = fd->guest.find("/dev_hdd0/home/") == 0;
        if ((all_files || save_tree) && ::hle::savedata::looks_encrypted(fd->host)) {
            LOG_WARN("fs", "%s is encrypted (a console save); this port cannot decrypt it",
                     fd->guest.c_str());
            return CELL_EACCES;
        }
    }
    uint32_t buf = u32arg(ctx, 1);
    uint64_t n = u64arg(ctx, 2);
    uint32_t nread = u32arg(ctx, 3);
    if (!nread) return CELL_EFAULT;
    if (!fd) return CELL_EBADF;
    uint64_t got = 0;
    int64_t r;
    {
        std::lock_guard io(fd->io);
        /* Timed, because a load hitch of 0.3-2.3 s was measured on the console
         * with PS3Data(Main).obb opens clustered just before it, and the log had
         * no read duration at all -- "the file was opened" and "the read took
         * 2 s" were indistinguishable. Only reads above a threshold print, so a
         * normal run costs a qpc() pair and a compare. */
        const auto t0 = std::chrono::steady_clock::now();
        r = n ? do_read(*fd, buf, n, got) : CELL_OK;
        const auto t1 = std::chrono::steady_clock::now();
        static const double slow_ms = [] {
            const char* e = std::getenv("PS3BASE_FS_SLOW_MS");
            return e ? std::atof(e) : 8.0;
        }();
        const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        gpu::overlay::stats::file_read(got, ms);
        if (ms >= slow_ms) {
            static std::atomic<uint32_t> nslow{0};
            if (nslow.fetch_add(1, std::memory_order_relaxed) < 128)
                LOG_WARN("fs", "SLOWREAD '%s' %llu B in %.1f ms",
                         fd->guest.c_str(), static_cast<unsigned long long>(got), ms);
        }
    }
    static const double us_per_kb = std::getenv("GOWA_FS_US_PER_KB") ? std::atof(std::getenv("GOWA_FS_US_PER_KB")) : 0.0;
    if (us_per_kb > 0.0 && got) host::sleep_us(static_cast<uint64_t>(us_per_kb * double(got) / 1024.0));
    /* PS3BASE_FS_LOG=1: requested against returned, per read. A short read is
     * silent corruption further down -- the title parses a truncated archive and
     * reports a missing entry, which looks like a mount problem and is not. */
    static const bool fs_log = std::getenv("PS3BASE_FS_LOG") != nullptr;
    if (fs_log) {
        /* The file and the offset belong in this line. "read fd 4 req 10460 got
         * 10460 -> 0x0" answers whether a read succeeded but not WHICH archive
         * region it covered, which is the question a load that leaves a buffer
         * untouched actually asks: the gap is visible only when the reads are
         * laid out by file and offset and the hole between two of them shows.
         *
         * fd->guest is the guest path the fd was opened with, and the offset is
         * the position BEFORE the read, which is what a caller's "I asked for
         * bytes [x, x+n)" means. */
        const int64_t pos = _ftelli64(fd->f) - static_cast<int64_t>(got);
        LOG_INFO("fs", "read fd %u '%s' off 0x%llx req %llu got %llu -> 0x%llx",
                 u32arg(ctx, 0), fd->guest.c_str(),
                 static_cast<unsigned long long>(pos),
                 static_cast<unsigned long long>(n),
                 static_cast<unsigned long long>(got),
                 static_cast<unsigned long long>(r));
    }
    vm::write64(nread, got);
    return r;
}

LV2_SYSCALL(803, sys_fs_write) {
    auto fd = get_fd(u32arg(ctx, 0));
    uint32_t nwrite = u32arg(ctx, 3);
    if (!nwrite) return CELL_EFAULT;
    if (!fd) return CELL_EBADF;
    uint64_t put = 0;
    int64_t r;
    {
        std::lock_guard io(fd->io);
        r = do_write(*fd, u32arg(ctx, 1), u64arg(ctx, 2), put);
    }
    vm::write64(nwrite, put);
    return r;
}

LV2_SYSCALL(804, sys_fs_close) {
    std::shared_ptr<Fd> fd;
    {
        std::lock_guard lk(g_lock);
        auto it = g_fds.find(u32arg(ctx, 0));
        if (it == g_fds.end() || it->second->is_dir) return CELL_EBADF;
        fd = it->second;
        g_fds.erase(it);
    }
    if (fd->f) std::fclose(fd->f);
    if (trace::on(trace::FS)) trace::emit(trace::T_FS_CLOSE, fd->path_id, fd->number);
    return CELL_OK;
}

LV2_SYSCALL(805, sys_fs_opendir) {
    std::string guest, host;
    if (int64_t e = resolve(u32arg(ctx, 0), guest, host)) {
        LOG_INFO("fsdir", "opendir unresolved -> 0x%llx arg0=0x%x", (unsigned long long)e, u32arg(ctx, 0));
        return e;
    }
    std::error_code ec;
    if (!fsys::exists(host, ec)) {
        LOG_INFO("fsdir", "opendir '%s' -> ENOENT (host '%s')", guest.c_str(), host.c_str());
        return CELL_ENOENT;
    }
    if (!fsys::is_directory(host, ec)) {
        LOG_INFO("fsdir", "opendir '%s' -> ENOTDIR (host '%s')", guest.c_str(), host.c_str());
        return CELL_ENOTDIR;
    }
    auto fd = std::make_shared<Fd>();
    fd->is_dir = true;
    fd->guest = guest;
    fd->host = host;
    fd->entries.push_back({".", true, 0, 0});
    fd->entries.push_back({"..", true, 0, 0});
    std::vector<DirEntry> list;
    for (auto& e : fsys::directory_iterator(host, ec)) {
        DirEntry d;
        d.name = e.path().filename().string();
        d.dir = e.is_directory(ec);
        d.size = d.dir ? 0 : e.file_size(ec);
        d.mtime = 0;
        list.push_back(d);
    }
    std::sort(list.begin(), list.end(), [](const DirEntry& a, const DirEntry& b) { return a.name < b.name; });
    fd->entries.insert(fd->entries.end(), list.begin(), list.end());
    uint32_t id = alloc_fd(fd);
    if (!id) return CELL_EMFILE;
    vm::write32(u32arg(ctx, 1), id);
    {
        /* Bounded probe for the SSX cache copier: name the directory and
         * its first entries so an empty/wrong listing is visible at once. */
        std::string names;
        for (size_t i = 0; i < list.size() && i < 12; i++) {
            if (i) names += ",";
            names += list[i].name;
            names += list[i].dir ? "/" : "";
        }
        LOG_INFO("fsdir", "opendir '%s' -> fd %u entries=%zu [%s%s]", guest.c_str(), id, list.size(), names.c_str(), list.size() > 12 ? ",..." : "");
    }
    return CELL_OK;
}

LV2_SYSCALL(806, sys_fs_readdir) {
    auto fd = get_fd(u32arg(ctx, 0));
    uint32_t dir = u32arg(ctx, 1), nread = u32arg(ctx, 2);
    if (!dir || !nread) return CELL_EFAULT;
    if (!fd || !fd->is_dir) return CELL_EBADF;
    if (fd->dir_pos >= fd->entries.size()) {
        pgw::fill(dir, 0, 3);
        vm::write64(nread, 0);
        LOG_INFO("fsdir", "readdir fd %u '%s' -> EOF pos=%zu total=%zu", u32arg(ctx, 0), fd->guest.c_str(), fd->dir_pos, fd->entries.size());
        return CELL_OK;
    }
    const DirEntry& ent = fd->entries[fd->dir_pos++];
    fill_dirent(dir, ent);
    vm::write64(nread, 0x102);
    LOG_INFO("fsdir", "readdir fd %u '%s' -> '%s'%s size=%llu", u32arg(ctx, 0), fd->guest.c_str(), ent.name.c_str(), ent.dir ? "/" : "", (unsigned long long)ent.size);
    return CELL_OK;
}

LV2_SYSCALL(807, sys_fs_closedir) {
    std::lock_guard lk(g_lock);
    auto it = g_fds.find(u32arg(ctx, 0));
    if (it == g_fds.end() || !it->second->is_dir) return CELL_EBADF;
    g_fds.erase(it);
    return CELL_OK;
}

LV2_SYSCALL(808, sys_fs_stat) {
    std::string guest, host;
    if (int64_t e = resolve(u32arg(ctx, 0), guest, host)) return e;
    struct _stat64 st;
    if (host_stat(host, st)) {
#if defined(PS3BASE_FS_PROBE) && PS3BASE_FS_PROBE
        /* The boot freezes at a sys_fs_stat call site; LOG_DEBUG is invisible in the
         * wasm run, so name the path that is failing. */
        {
            static std::atomic<uint64_t> miss_n{0};
            const uint64_t miss = miss_n.fetch_add(1) + 1;
            if ((miss & 0x3FF) == 0) LOG_INFO("fsratio", "stat miss=%llu", miss);
        }
        static std::atomic<int> n{0};
        if (n.fetch_add(1) < 25)
            LOG_WARN("fsprobe", "stat '%s' -> ENOENT (host '%s')", guest.c_str(), host.c_str());
#endif
        LOG_INFO("fsstat", "stat '%s' -> ENOENT (host '%s')", guest.c_str(), host.c_str());
        return CELL_ENOENT;
    }
    write_stat(u32arg(ctx, 1), (st.st_mode & _S_IFDIR) != 0, static_cast<uint64_t>(st.st_size), st.st_atime, st.st_mtime, st.st_ctime, guest);
    LOG_INFO("fsstat", "stat '%s' -> %s size=%llu", guest.c_str(), (st.st_mode & _S_IFDIR) ? "dir" : "file", (unsigned long long)st.st_size);
    return CELL_OK;
}

/* cellFsChmod / sys_fs_chmod (834). refs/.../sys_fs.cpp:3420-3478 is the
 * contract, and it does NOT call chmod: the guest mode is not the host's mode,
 * the console accepts any value and returns CELL_OK after checking the path,
 * the mount, a read-only mount (EROFS) and the target's existence
 * (ENOTDIR/ENOENT). That is not a fake success -- it is what the console
 * answers, which is exactly the case AGENTS.md names.
 *
 * This handler used to call std::filesystem::permissions() and report EACCES
 * when the host refused a mode it does not like. That refusal is not the
 * console's, and it is the same shape of bug that made libnet fail after
 * sys_fs_chmod and sys_fs_utime answered against the host instead of the
 * console.
 *
 * Red Dead Redemption calls it through libfs at 0x34004964 right after creating
 * its install file; the ENOSYS return there stopped the installation with no
 * error and no progress. */
/* cellFsUtime / sys_fs_utime (815), refs/.../sys_fs.cpp:3568-3630. The two
 * CellFsUtimbuf fields are 64-bit seconds (actime, modtime) and BOTH are
 * applied, the way fs::utime(local_path, actime, modtime) does
 * (Utilities/File.cpp:1886-1893): utimbuf is handed to utime(2) whole.
 *
 * Setting only the mtime with last_write_time() left the atime at whatever the
 * host had, so a title that read back the atime it had just written read the
 * old one.
 *
 * Reached in Red Dead Redemption from libfs at 0x34005db0, immediately after
 * sys_fs_chmod: fixing one took the title straight to the next missing syscall. */
LV2_SYSCALL(815, sys_fs_utime) {
    std::string guest, host;
    if (int64_t e = resolve(u32arg(ctx, 0), guest, host)) return e;
    const uint32_t buf = u32arg(ctx, 1);
    if (!buf) return CELL_EFAULT;
    /* CellFsUtimbuf is two 64-bit seconds: actime then modtime. */
    const int64_t actime = static_cast<int64_t>(vm::read64(buf));
    const int64_t modtime = static_cast<int64_t>(vm::read64(buf + 8));
    std::error_code ec;
    if (!std::filesystem::exists(host, ec)) return CELL_ENOENT;
#ifdef _WIN32
    struct _utimbuf tb;
    tb.actime = static_cast<time_t>(actime);
    tb.modtime = static_cast<time_t>(modtime);
    const int utime_rc = ::_utime(host.c_str(), &tb);
#else
    struct utimbuf tb;
    tb.actime = static_cast<time_t>(actime);
    tb.modtime = static_cast<time_t>(modtime);
    const int utime_rc = ::utime(host.c_str(), &tb);
#endif
    if (utime_rc != 0) {
        LOG_WARN("fs", "utime %s refused: %s", guest.c_str(), std::strerror(errno));
        return CELL_EIO;
    }
    LOG_DEBUG("fs", "utime %s -> atime %lld, mtime %lld", guest.c_str(),
              static_cast<long long>(actime), static_cast<long long>(modtime));
    return CELL_OK;
}

LV2_SYSCALL(834, sys_fs_chmod) {
    std::string guest, host;
    if (int64_t e = resolve(u32arg(ctx, 0), guest, host)) return e;
    const uint32_t mode = u32arg(ctx, 1);
    /* The mount's read-only flag (sys_fs.cpp:3439). /dev_bdvd is the mount this
     * tree also flags read-only. The patch directory is_ro() refuses is our own
     * write policy, not a console mount flag, so it is deliberately not
     * consulted: Red Dead Redemption chmods a file in it right after creating
     * it, and the console answers CELL_OK. */
    if (guest.rfind("/dev_bdvd", 0) == 0 || guest.rfind("/dev_ps2disc", 0) == 0) return CELL_EROFS;
    std::error_code ec;
    if (!std::filesystem::exists(host, ec)) return CELL_ENOENT;
    LOG_DEBUG("fs", "chmod %s 0%o -> ok (the mode is not applied on the host)", guest.c_str(), mode & 0777);
    return CELL_OK;
}

LV2_SYSCALL(809, sys_fs_fstat) {
    auto fd = get_fd(u32arg(ctx, 0));
    if (!fd) return CELL_EBADF;
    struct _stat64 st;
    if (host_stat(fd->host, st)) return CELL_EIO;
    if (fd->f) {
        int64_t pos = _ftelli64(fd->f);
        _fseeki64(fd->f, 0, SEEK_END);
        st.st_size = _ftelli64(fd->f);
        _fseeki64(fd->f, pos, SEEK_SET);
    }
    write_stat(u32arg(ctx, 1), fd->is_dir, static_cast<uint64_t>(st.st_size), st.st_atime, st.st_mtime, st.st_ctime, fd->guest);
    return CELL_OK;
}

LV2_SYSCALL(811, sys_fs_mkdir) {
    std::string guest, host;
    if (int64_t e = resolve(u32arg(ctx, 0), guest, host)) return e;
    if (is_ro(guest)) return CELL_EROFS;
    std::error_code ec;
    if (fsys::exists(host, ec)) return CELL_EEXIST;
    if (!fsys::exists(fsys::path(host).parent_path(), ec)) return CELL_ENOENT;
    fsys::create_directory(host, ec);
    return ec ? CELL_EIO : CELL_OK;
}

LV2_SYSCALL(812, sys_fs_rename) {
    std::string g1, h1, g2, h2;
    if (int64_t e = resolve(u32arg(ctx, 0), g1, h1)) return e;
    if (int64_t e = resolve(u32arg(ctx, 1), g2, h2)) return e;
    if (is_ro(g1) || is_ro(g2)) return CELL_EROFS;
    std::error_code ec;
    if (!fsys::exists(h1, ec)) return CELL_ENOENT;
    if (fsys::exists(h2, ec)) return CELL_EEXIST;
    fsys::rename(h1, h2, ec);
    return ec ? CELL_EIO : CELL_OK;
}

LV2_SYSCALL(813, sys_fs_rmdir) {
    std::string guest, host;
    if (int64_t e = resolve(u32arg(ctx, 0), guest, host)) return e;
    if (is_ro(guest)) return CELL_EROFS;
    std::error_code ec;
    if (!fsys::exists(host, ec)) return CELL_ENOENT;
    if (!fsys::is_directory(host, ec)) return CELL_ENOTDIR;
    if (!fsys::is_empty(host, ec)) return CELL_ENOTEMPTY;
    fsys::remove(host, ec);
    return ec ? CELL_EIO : CELL_OK;
}

LV2_SYSCALL(814, sys_fs_unlink) {
    std::string guest, host;
    if (int64_t e = resolve(u32arg(ctx, 0), guest, host)) return e;
    if (is_ro(guest)) return CELL_EROFS;
    std::error_code ec;
    if (!fsys::exists(host, ec)) return CELL_ENOENT;
    if (fsys::is_directory(host, ec)) return CELL_EISDIR;
    fsys::remove(host, ec);
    return ec ? CELL_EIO : CELL_OK;
}

LV2_SYSCALL(816, sys_fs_access) {
    /* cellFsAccess(path, mode): does the caller have the requested access to
     * this path? This used to return CELL_OK unconditionally, which tells a
     * caller that a file it cannot see exists and is readable -- exactly the
     * 'never a fake success' case: the failure then surfaces later, when the
     * open the probe was guarding fails instead.
     *
     * The access bits are POSIX R_OK|W_OK|X_OK|F_OK, which on the guest side are
     * the same values. Only existence is answered for real: this port serves
     * files read-only from the VFS, so W_OK on an existing path is refused
     * rather than promised, and F_OK is existence. */
    std::string guest, host;
    if (int64_t e = resolve(u32arg(ctx, 0), guest, host)) {
        /* ssx 27261d2e, observation only: name the node that did not resolve.
         * The SSX cache copier probes paths this port never had, and the log
         * carried only the raw guest EA. The return code is unchanged. */
        LOG_INFO("fsdir", "access arg0=0x%x unresolved -> 0x%llx", u32arg(ctx, 0), (unsigned long long)e);
        return e;
    }
    const int32_t mode = s32arg(ctx, 1);
    std::error_code ec;
    /* The decision lives in runtime/fs_access.h with a test: a missing file is ENOENT, and a
     * write bit on an existing path is EACCES because the VFS is read-only. */
    const bool exists = fsys::exists(host, ec);
    if (!exists) LOG_INFO("fs", "access '%s' -> ENOENT (host '%s')", guest.c_str(), host.c_str());
    else if (fsaccess::wants_write(mode))
        LOG_INFO("fs", "access '%s' -> EACCES (write requested, VFS is read-only)", guest.c_str());
    return fsaccess::answer(exists, mode);
}

LV2_SYSCALL(818, sys_fs_lseek) {
    auto fd = get_fd(u32arg(ctx, 0));
    if (!fd || fd->is_dir || !fd->f) return CELL_EBADF;
    int64_t off = static_cast<int64_t>(u64arg(ctx, 1));
    int32_t whence = s32arg(ctx, 2);
    if (whence < 0 || whence > 2) return CELL_EINVAL;
    std::lock_guard io(fd->io);
    int64_t base_pos = whence == 0 ? 0 : whence == 1 ? _ftelli64(fd->f) : (_fseeki64(fd->f, 0, SEEK_END), _ftelli64(fd->f));
    int64_t np = base_pos + off;
    if (np < 0) return CELL_EINVAL;
    _fseeki64(fd->f, np, SEEK_SET);
    if (uint32_t pos = u32arg(ctx, 3)) vm::write64(pos, static_cast<uint64_t>(np));
    return CELL_OK;
}

/* sys_fs_fsync / sys_fs_fdatasync (819/820). refs/.../sys_fs.cpp:3176-3220 is
 * the contract: EBADF when the fd does not exist or was not opened for writing
 * (`!(flags & CELL_FS_O_ACCMODE)`), then file.sync() -- fsync(2) on the host,
 * Utilities/File.cpp:766-769 -- and CELL_OK.
 *
 * This used to fflush() and return CELL_OK without looking at the result. A
 * failed flush is exactly the case a title's "my bytes are on the medium" is
 * built on, and a read-only fd was told it had synced where the console says
 * EBADF. */
static int64_t fs_sync(const char* what, uint32_t fdn) {
    auto fd = get_fd(fdn);
    if (!fd) return CELL_EBADF;
    if ((fd->flags & O_ACCMODE) == 0 || !fd->f) return CELL_EBADF;
    std::lock_guard io(fd->io);
    if (std::fflush(fd->f) != 0) {
        LOG_WARN("fs", "%s fd %u '%s': flush failed: %s", what, fdn, fd->guest.c_str(), std::strerror(errno));
        return CELL_EIO;
    }
#ifdef _WIN32
    const int rc = _commit(_fileno(fd->f));
#else
    const int rc = ::fsync(_fileno(fd->f));
#endif
    if (rc != 0) {
        LOG_WARN("fs", "%s fd %u '%s': sync failed: %s", what, fdn, fd->guest.c_str(), std::strerror(errno));
        return CELL_EIO;
    }
    return CELL_OK;
}

LV2_SYSCALL(819, sys_fs_fdatasync) {
    return fs_sync("fdatasync", u32arg(ctx, 0));
}

LV2_SYSCALL(820, sys_fs_fsync) {
    return fs_sync("fsync", u32arg(ctx, 0));
}

/* sys_fs_fget_block_size (821) / sys_fs_get_block_size (822).
 * refs/.../lv2/sys_fs.cpp:3222-3250 and 3246-3301: both answer from the mount
 * table, not from the file. sector_size and arg4 receive the mount's sector
 * size, block_size the mount's block size, and the fd form also writes the
 * open flags to out_flags.
 *
 * Both numbers were absent, so the dispatcher answered ENOSYS. cellFsGetFreeSize
 * asks for the block size before it asks for the space, so the refusal landed
 * where the console answers. */
LV2_SYSCALL(821, sys_fs_fget_block_size) {
    auto fd = get_fd(u32arg(ctx, 0));
    if (!fd) return CELL_EBADF;
    const uint64_t sector = sector_size(fd->guest);
    vm::write64(u32arg(ctx, 1), sector);
    vm::write64(u32arg(ctx, 2), block_size(fd->guest));
    vm::write64(u32arg(ctx, 3), sector);
    vm::write32(u32arg(ctx, 4), static_cast<uint32_t>(fd->flags));
    return CELL_OK;
}

LV2_SYSCALL(822, sys_fs_get_block_size) {
    /* sys_fs.cpp:3259: the path is translated first, then a path made only of
     * slashes is the root of the tree and answers EISDIR -- before the mount
     * lookup, which is why it must not be folded into resolve(). */
    std::string guest;
    if (int64_t e = read_path(u32arg(ctx, 0), guest)) return e;
    if (guest.find_first_not_of('/') == std::string::npos) return CELL_EISDIR;
    const std::string host = vfs::host_path(guest);
    if (host.empty()) return CELL_ENOTMOUNTED;
    /* sys_fs.cpp:3274: /dev_hdd0 is exempt from the existence check. */
    const bool hdd0 = guest.compare(0, 9, "/dev_hdd0") == 0 && (guest.size() == 9 || guest[9] == '/');
    if (!hdd0) {
        std::error_code ec;
        if (!std::filesystem::exists(host, ec)) return CELL_ENOENT;
        /* The console only asks "is it a file?" on the strict mounts (/,
         * /app_home, /host_root); this tree does not carry that per-mount flag,
         * so a directory is reported as EISDIR here in every case. */
        if (std::filesystem::is_directory(host, ec)) return CELL_EISDIR;
    }
    const uint64_t sector = sector_size(guest);
    vm::write64(u32arg(ctx, 1), sector);
    vm::write64(u32arg(ctx, 2), block_size(guest));
    vm::write64(u32arg(ctx, 3), sector);
    return CELL_OK;
}

LV2_SYSCALL(831, sys_fs_truncate) {
    std::string guest, host;
    if (int64_t e = resolve(u32arg(ctx, 0), guest, host)) return e;
    if (is_ro(guest)) return CELL_EROFS;
    std::error_code ec;
    if (!fsys::exists(host, ec)) return CELL_ENOENT;
    fsys::resize_file(host, u64arg(ctx, 1), ec);
    return ec ? CELL_EIO : CELL_OK;
}

LV2_SYSCALL(832, sys_fs_ftruncate) {
    auto fd = get_fd(u32arg(ctx, 0));
    if (!fd || !fd->f) return CELL_EBADF;
    if (fd->readonly_mount) return CELL_EROFS;
    std::fflush(fd->f);
    return _chsize_s(_fileno(fd->f), static_cast<int64_t>(u64arg(ctx, 1))) == 0 ? CELL_OK : CELL_EIO;
}

LV2_SYSCALL(840, sys_fs_disk_free) {
    std::string guest;
    uint32_t p = u32arg(ctx, 0);
    if (!p) return CELL_EFAULT;
    guest = reinterpret_cast<const char*>(vm::ptr(p));
    uint64_t avail = is_ro(guest) ? 0 : (40ull << 30) - 512;
    if (uint32_t t = u32arg(ctx, 1)) vm::write64(t, avail);
    if (uint32_t a = u32arg(ctx, 2)) vm::write64(a, avail);
    /* The free-space answer is the one a title turns into "not enough space"
     * and a termination dialog, so the value and the mount it was asked for
     * are logged where they are produced. Capped: a boot can ask in a loop. */
    static int shown = 0;
    if (shown++ < 8)
        LOG_INFO("fs", "sys_fs_disk_free('%s') -> avail %llu KiB%s (lr 0x%08x)", guest.c_str(),
                 (unsigned long long)(avail >> 10), is_ro(guest) ? " read-only" : "",
                 static_cast<uint32_t>(ctx.lr));
    return CELL_OK;
}

LV2_SYSCALL(817, sys_fs_fcntl) {
    uint32_t fdn = u32arg(ctx, 0);
    uint32_t op = u32arg(ctx, 1);
    uint32_t arg = u32arg(ctx, 2);
    uint32_t size = u32arg(ctx, 3);
#if defined(PS3BASE_FS_PROBE) && PS3BASE_FS_PROBE
    {
        /* Which fcntl operation does the boot keep issuing, and does it succeed? */
        static std::atomic<uint64_t> hist[8];
        static std::atomic<int> n{0};
        const int slot = op == 0x80000004 ? 0 : op == 0x8000000A ? 1 : op == 0x8000000B ? 2
                       : op == 0x80000009 ? 3 : 4;
        hist[slot].fetch_add(1);
        if (n.fetch_add(1) % 100 == 99)
            LOG_INFO("fcntlprobe", "op 0x%08x fdn %u size %u (slots 04:%llu 0A:%llu 0B:%llu 09:%llu other:%llu)",
                     op, fdn, size,
                     (unsigned long long)hist[0].load(), (unsigned long long)hist[1].load(),
                     (unsigned long long)hist[2].load(), (unsigned long long)hist[3].load(),
                     (unsigned long long)hist[4].load());
    }
#endif
    switch (op) {
    case 0x80000004:
        if (size > 4) return CELL_EINVAL;
        vm::write32(arg, 0);
        return CELL_OK;
    case 0x8000000A:
    case 0x8000000B: {
        if (size < 0x38) return CELL_EINVAL;
        auto fd = get_fd(vm::read32(arg + 0x10));
        if (!fd || !fd->f) return CELL_EBADF;
        std::lock_guard io(fd->io);
        int64_t old = _ftelli64(fd->f);
        _fseeki64(fd->f, static_cast<int64_t>(vm::read64(arg + 0x18)), SEEK_SET);
        uint64_t done = 0;
        int64_t r = op == 0x8000000A ? do_read(*fd, vm::read32(arg + 0x14), vm::read64(arg + 0x20), done)
                                     : do_write(*fd, vm::read32(arg + 0x14), vm::read64(arg + 0x20), done);
        _fseeki64(fd->f, old, SEEK_SET);
        if (r) return r;
        vm::write32(arg + 0x28, 0);
        vm::write64(arg + 0x30, done);
        return CELL_OK;
    }
    case 0xC0000002: {
        /* refs/.../lv2/sys_fs.cpp:2646-2655 answers from the /dev_hdd0 mount,
         * whose block_size is 4096 (sys_fs.h:150-157, g_mp_sys_dev_hdd0 at
         * sys_fs.cpp:27), with (40 GiB - 1) / block_size blocks. cellFsGetFreeSize
         * multiplies the two, so the product is what a title calls free space. */
        const uint64_t blocks = ((40ull << 30) - 1) / 4096;
        vm::write32(arg + 0x18, 0);
        vm::write32(arg + 0x1C, 4096);
        vm::write64(arg + 0x20, blocks);
        static int shown = 0;
        if (shown++ < 8)
            LOG_INFO("fs", "sys_fs_fcntl(0xC0000002 free size) -> block 4096 x %llu = %llu KiB (lr 0x%08x)",
                     (unsigned long long)blocks, (unsigned long long)((blocks * 4096) >> 10),
                     static_cast<uint32_t>(ctx.lr));
        return CELL_OK;
    }
    /* cellFsArcadeHddSerialNumber, despite the struct comment in RPCS3 calling it
     * "Unknown". refs/.../lv2/sys_fs.cpp:2667 is the authority and its body is
     * unambiguous: validate the lv2_file_c0000006 header (size 0x20, _x4 0x10,
     * _x8 0x18), then set out_code = CELL_ENOTSUP and out_id = 0. The commented-out
     * block in RPCS3 mentions /dev_hdd1, /dev_usb000 and /dev_flash as possible
     * future special cases; none is implemented there either.
     *
     * So ENOTSUP here is not a shortcut and not a runtime opinion -- it is what the
     * console is emulated to answer, and answering a capacity instead is what broke
     * Minecraft's boot (assets stopped loading, 0 MediaPS3/pngdec events against
     * 125). The earlier note in this file said the op was "unresolved"; it is not. */
    case 0xC0000006:
        if (size == 0x20 && vm::read32(arg) == 0x20 && vm::read32(arg + 4) == 0x10 && vm::read32(arg + 8) == 0x18) {
            vm::write32(arg + 0x18, CELL_ENOTSUP_CODE);
            vm::write32(arg + 0x1C, 0);
        }
        return CELL_OK;
    case 0xC0000008:
        vm::write32(arg + 0x20, 0);
        return CELL_OK;
    /* cellFsAllocateFileAreaWithoutZeroFill. refs/.../lv2/sys_fs.cpp:3029.
     *
     * The title asks the filesystem to reserve space for a cache file without
     * zero-filling it, then writes into it. RPCS3's body is exactly this: validate
     * the argument header and call sys_fs_truncate with the requested size.
     *
     * Measured on Red Dead Redemption: this op returned CELL_ENOSYS, so its 1.87 GiB
     * DiskCache file was never created. The title printed "Allocate file area
     * failed, code 80010003" and fell into its own "simulating infinite retry"
     * path -- an unconditional one-second sleep, forever, with the renderer never
     * starting. That single missing case was the whole of the idle loop.
     *
     * Layout is lv2_file_e0000017 (refs/.../lv2/sys_fs.h:612), CHECK_SIZE 0x28:
     * LAYOUT, from lv2_file_e0000017 (refs/.../sys_fs.h:612, CHECK_SIZE 0x28) with
     * lv2_file_op as an EMPTY base class, so the first field is at offset 0:
     *
     *   +0x00 u32 size       declared size, equal to 0x28
     *   +0x04 u32 _x4        must be 0x10
     *   +0x08 u32 _x8        must be 0x20
     *   +0x0C u32 reserved
     *   +0x10 u32 file_path  guest pointer
     *   +0x18 u64 file_size  (0x14 is padding for the u64 alignment)
     *   +0x20 u32 out_code
     *
     * 0x10 and 0x20 are FIELD OFFSETS the header validates, not addresses to read.
     * Reading them as offsets into the structure (as this code did) made every
     * call fail its own validation, so the guest got EINVAL, the cache file was
     * never created, and the title reported "Allocate file area failed, code
     * 80010002" -- 0x80010002 being exactly CELL_EINVAL. That is the measured
     * symptom this fixes. */
    case 0xE0000017: {
        const uint32_t declared = vm::read32(arg + 0x00);
        const uint32_t x4 = vm::read32(arg + 0x04);
        const uint32_t x8 = vm::read32(arg + 0x08);
        if (size < declared || x4 != 0x10 || x8 != 0x20) return CELL_EINVAL;
        const uint32_t path_ea = vm::read32(arg + 0x10);
        const uint64_t want = vm::read64(arg + 0x18);
        std::string g, h;
        const int64_t e = resolve(path_ea, g, h);
        if (e) {
            vm::write32(arg + 0x20, static_cast<uint32_t>(e));
            LOG_WARN("fs", "AllocateFileArea: cannot resolve the path -> 0x%llx",
                     static_cast<unsigned long long>(e));
            return CELL_OK;
        }
        if (is_ro(g)) {
            vm::write32(arg + 0x20, static_cast<uint32_t>(CELL_EROFS));
            return CELL_OK;
        }
        std::error_code ec;
        /* Truncate to the requested size: this creates the file when absent.
         * Zero-fill is explicitly NOT wanted (that is the point of the call), and
         * the host does not write the blocks until they are used either way. */
        std::filesystem::resize_file(h, static_cast<std::uintmax_t>(want), ec);
        if (ec) {
            /* Not there yet: create it empty and size it. */
            { std::FILE* f = std::fopen(h.c_str(), "wb"); if (f) std::fclose(f); }
            std::filesystem::resize_file(h, static_cast<std::uintmax_t>(want), ec);
        }
        const int32_t rc = ec ? CELL_EIO : CELL_OK;
        vm::write32(arg + 0x20, static_cast<uint32_t>(rc));
        LOG_INFO("fs", "AllocateFileAreaWithoutZeroFill '%s' size 0x%llx -> %s", g.c_str(),
                 static_cast<unsigned long long>(want), ec ? "EIO" : "OK");
        return CELL_OK;
    }

    case 0xE0000012: {
        if (size < 0x10) return CELL_EINVAL;
        auto fd = get_fd(fdn);
        if (!fd || !fd->is_dir) return CELL_EBADF;
        uint32_t ptr = vm::read32(arg + 8);
        uint32_t max = vm::read32(arg + 0xC);
        uint32_t n = 0;
        if (max && fd->dir_pos < fd->entries.size()) {
            const DirEntry& e = fd->entries[fd->dir_pos++];
            std::string guest = fd->guest + "/" + e.name;
            struct _stat64 st{};
            host_stat(fd->host + "/" + e.name, st);
            write_stat(ptr, e.dir, e.size, st.st_atime, st.st_mtime, st.st_ctime, guest);
            fill_dirent(ptr + 0x34, e);
            n = 1;
        }
        if (max > n) pgw::fill(ptr + n * 0x138, 0, (max - n) * 0x138);
        vm::write32(arg + 4, n);
        vm::write32(arg, 0);
        return CELL_OK;
    }
    default:
        LOG_DEBUG("fs", "fcntl op 0x%x on fd %u ignored", op, fdn);
        return CELL_OK;
    }
}

}
