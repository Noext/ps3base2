/* fs4 -- the four open sys_fs gaps, one CHECK per contract.
 *
 * The specification is refs/rpcs3/rpcs3/Emu/Cell/lv2/sys_fs.cpp; each check
 * names the line range it pins. The handlers are static in the module, so this
 * includes it and calls them -- with a real ppu::Context and a real guest
 * region -- exactly as the dispatcher would. That is the shape tests/
 * mmapper_conformance.cpp uses, and it is the only shape that cannot pass while
 * the handler is broken: there is no second copy of the logic in this file.
 *
 *   A1  sys_fs_utime       applies actime AND modtime   (sys_fs.cpp:3568-3630)
 *   A2  sys_fs_chmod       CELL_OK, does not chmod      (sys_fs.cpp:3420-3478)
 *   A3  sys_fs_fsync       EBADF unless writable, then fsync(2)
 *                                                     (sys_fs.cpp:3176-3220)
 *   A4  821/822            answer from the mount table  (sys_fs.cpp:3222-3301)
 */
#include "runtime/memory.h"
#include "runtime/log.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utime.h>

/* The real file, so the checks run the code that ships. */
#include "lv2/fs.cpp"

/* lv2::SyscallReg's constructor lives in ppu_runtime.cpp and registers into the
 * dispatch table; this test calls the handlers directly and links none of that,
 * so the constructor is a no-op here. Same shape as tests/mmapper_conformance.cpp
 * and tests/spurs.cpp. */
namespace lv2 {
SyscallReg::SyscallReg(uint32_t, const char*, SyscallFn) {}
}

/* Declared by fs.cpp, defined by the crash reporter. Only the GOWA_OPEN_STACK
 * path calls it, but the symbol has to resolve. */
namespace crash {
void log_here(const char*) {}
}

/* Declared in ../crypto/edat.h. Only sys_fs_open uses it, and these checks open
 * through the handler for the fsync/block-size cases; a title's EDAT is not
 * involved, so the identity function is the honest stub. */
extern "C" const char* edat_resolve(const char* host_path, char*, size_t) { return host_path; }

/* Declared in ../hle/savedata_sfo.h; sys_fs_read asks it whether a save is
 * console-encrypted. Nothing here reads a save. */
namespace hle {
namespace savedata {
bool looks_encrypted(const std::string&) { return false; }
}
}

static int checks = 0;
static int fails = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

#define CHECK_EQ(a, b, msg) do { \
    checks++; \
    long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { fails++; std::fprintf(stderr, "[FAIL] %s (0x%llx != 0x%llx)\n", msg, _a, _b); } \
} while (0)

namespace {

/* Guest scratch: one page for strings and out-parameters, one for data. */
constexpr uint32_t kScratch = 0x10000;
constexpr uint32_t kData = 0x20000;

std::string g_root;     /* host side of the sandbox */
std::string g_hdd0;     /* host side of /dev_hdd0 */
std::string g_disc;     /* host side of /dev_bdvd */

uint32_t put_str(uint32_t addr, const std::string& s) {
    std::memcpy(vm::ptr(addr), s.c_str(), s.size() + 1);
    return addr;
}

int64_t call(int64_t (*fn)(ppu::Context&, uint8_t*), std::vector<uint64_t> args) {
    ppu::Context c{};
    for (size_t i = 0; i < args.size(); i++) c.gpr[3 + i] = args[i];
    return fn(c, nullptr);
}

std::string host_of(const std::string& guest) { return vfs::host_path(guest); }

}  // namespace

int main() {
    /* The sandbox the vfs will report as /dev_hdd0 and /dev_bdvd. Everything the
     * checks touch lives under it, so a failure cannot be blamed on a real
     * profile. FS4_ROOT overrides the location for a run that must keep its
     * files. */
    {
        const char* root = std::getenv("FS4_ROOT");
        g_root = root && *root ? root
                               : (std::filesystem::temp_directory_path() / "ps3base_fs4").string();
    }
    std::filesystem::remove_all(g_root);
    g_hdd0 = g_root + "/dev_hdd0";
    g_disc = g_root + "/disc";
    std::filesystem::create_directories(g_hdd0 + "/tmp");
    std::filesystem::create_directories(g_disc + "/PS3_GAME");

    setenv("GOWA_HDD0_DIR", g_hdd0.c_str(), 1);
    setenv("GOWA_HDD1_DIR", (g_root + "/dev_hdd1").c_str(), 1);
    setenv("GOWA_FLASH_DIR", (g_root + "/dev_flash").c_str(), 1);
    setenv("PS3BASE_VFS_DIR", g_root.c_str(), 1);
    setenv("PS3BASE_DISC_DIR", g_disc.c_str(), 1);
    setenv("PS3BASE_TITLE_ID", "", 1);
    setenv("PS3BASE_PATCH_DIR", (g_root + "/patch").c_str(), 1);

    if (!vm::init()) { std::fprintf(stderr, "vm::init failed\n"); return 1; }
    if (!vm::map(kScratch, 0x20000)) { std::fprintf(stderr, "vm::map failed\n"); return 1; }
    std::memset(vm::ptr(kScratch), 0, 0x20000);

    /* Warm the mount table now, so the forked child below inherits it instead of
     * racing std::call_once. */
    CHECK(!host_of("/dev_hdd0/tmp").empty(), "vfs resolves /dev_hdd0 before the checks");

    /* ------------------------------------------------------------------ A1
     * sys_fs_utime applies BOTH fields. refs/.../sys_fs.cpp:3595 calls
     * fs::utime(local_path, actime, modtime); Utilities/File.cpp:1886-1893
     * fills utimbuf with both and calls utime(2).
     *
     * The old code set the mtime through last_write_time() and threw actime
     * away ((void)actime), so the assertion on st_atime is the one that would
     * have failed. */
    {
        const std::string guest = "/dev_hdd0/tmp/utime.bin";
        const std::string host = host_of(guest);
        std::FILE* f = std::fopen(host.c_str(), "wb");
        CHECK(f != nullptr, "utime: the test file can be created");
        if (f) { std::fputs("x", f); std::fclose(f); }

        const int64_t old_time = 100000000;   /* 1973 */
        const int64_t new_atime = 1000000000; /* 2001-09-09 */
        const int64_t new_mtime = 1200000000; /* 2008-01-10 */
        struct utimbuf before;
        before.actime = old_time;
        before.modtime = old_time;
        ::utime(host.c_str(), &before);

        const uint32_t buf = kScratch;
        vm::write64(buf + 0, static_cast<uint64_t>(new_atime));
        vm::write64(buf + 8, static_cast<uint64_t>(new_mtime));
        const int64_t rc = call(lv2::sys_fs_utime, {put_str(kScratch + 0x100, guest), buf});
        CHECK_EQ(rc, lv2::CELL_OK, "utime: CELL_OK on an existing file");

        struct stat st{};
        CHECK(::stat(host.c_str(), &st) == 0, "utime: the host file can be stat'ed");
        CHECK_EQ(st.st_atime, new_atime, "utime: actime is applied (was dropped before)");
        CHECK_EQ(st.st_mtime, new_mtime, "utime: modtime is applied");

        /* The two fields are independent: a call that moves only the mtime must
         * leave the atime alone, which is what proves the first field is read
         * at +0 and not, say, at +8. */
        vm::write64(buf + 0, static_cast<uint64_t>(new_atime + 1));
        vm::write64(buf + 8, static_cast<uint64_t>(new_mtime + 1));
        const int64_t rc2 = call(lv2::sys_fs_utime, {put_str(kScratch + 0x100, guest), buf});
        CHECK_EQ(rc2, lv2::CELL_OK, "utime: second call is CELL_OK");
        ::stat(host.c_str(), &st);
        CHECK_EQ(st.st_atime, new_atime + 1, "utime: actime follows its own field");
        CHECK_EQ(st.st_mtime, new_mtime + 1, "utime: modtime follows its own field");

        const int64_t missing = call(lv2::sys_fs_utime,
                                     {put_str(kScratch + 0x100, "/dev_hdd0/tmp/nope.bin"), buf});
        CHECK_EQ(missing, lv2::CELL_ENOENT, "utime: ENOENT on a missing file");
    }

    /* ------------------------------------------------------------------ A2
     * sys_fs_chmod returns CELL_OK and does NOT chmod. refs/.../sys_fs.cpp:
     * 3420-3478 validates the path, the mount, a read-only mount (EROFS) and
     * the target (ENOTDIR/ENOENT), then returns CELL_OK; there is no chmod
     * call in the body.
     *
     * Two checks, because "CELL_OK where the host refuses" needs a refusal the
     * host really produces:
     *   (a) the mode of the host file does not move, which is the contract;
     *   (b) in a child that dropped to an unprivileged uid, the plain host
     *       chmod(2) fails with EPERM on this very file -- the host refuses --
     *       and the handler still answers CELL_OK. */
    {
        const std::string guest = "/dev_hdd0/tmp/chmod.bin";
        const std::string host = host_of(guest);
        std::FILE* f = std::fopen(host.c_str(), "wb");
        CHECK(f != nullptr, "chmod: the test file can be created");
        if (f) { std::fputs("x", f); std::fclose(f); }
        ::chmod(host.c_str(), 0600);

        const int64_t rc = call(lv2::sys_fs_chmod, {put_str(kScratch + 0x100, guest), 0777});
        CHECK_EQ(rc, lv2::CELL_OK, "chmod: CELL_OK, like the console");

        struct stat st{};
        ::stat(host.c_str(), &st);
        CHECK_EQ(st.st_mode & 07777, 0600, "chmod: the host mode is untouched");

        const int64_t missing = call(lv2::sys_fs_chmod,
                                     {put_str(kScratch + 0x100, "/dev_hdd0/tmp/nope.bin"), 0777});
        CHECK_EQ(missing, lv2::CELL_ENOENT, "chmod: ENOENT on a missing file");

        if (::geteuid() == 0) {
            int pipefd[2];
            CHECK(::pipe(pipefd) == 0, "chmod: pipe for the unprivileged child");
            const pid_t pid = ::fork();
            if (pid == 0) {
                ::close(pipefd[0]);
                if (::setgid(65534) != 0 || ::setuid(65534) != 0) _exit(90);
                /* The refusal this test is about, proven on this file first. */
                const int direct = ::chmod(host.c_str(), 0777);
                const int direct_errno = errno;
                ppu::Context c{};
                c.gpr[3] = put_str(kScratch + 0x100, guest);
                c.gpr[4] = 0777;
                const int64_t rc_child = lv2::sys_fs_chmod(c, nullptr);
                const int payload[2] = {direct == 0 ? 0 : direct_errno,
                                        static_cast<int>(rc_child)};
                const ssize_t n = ::write(pipefd[1], payload, sizeof payload);
                _exit(n == (ssize_t)sizeof payload ? 0 : 91);
            }
            int payload[2] = {0, 0};
            const ssize_t n = ::read(pipefd[0], payload, sizeof payload);
            int status = 0;
            ::waitpid(pid, &status, 0);
            ::close(pipefd[0]);
            ::close(pipefd[1]);
            CHECK(n == (ssize_t)sizeof payload, "chmod: the child reported back");
            /* EPERM is what a non-owner chmod gets; EACCES is possible on some
             * configurations. Either way the host refused. */
            CHECK(payload[0] == EPERM || payload[0] == EACCES,
                  "chmod: the host really refuses this mode for that uid");
            CHECK_EQ(payload[1], lv2::CELL_OK, "chmod: CELL_OK where the host refuses");
        } else {
            std::printf("[skip] chmod: not root, cannot prove a host refusal\n");
        }
    }

    /* ------------------------------------------------------------------ A3
     * sys_fs_fsync / sys_fs_fdatasync. refs/.../sys_fs.cpp:3176-3220:
     * EBADF when the fd is not open for writing, else file.sync() -- fsync(2),
     * Utilities/File.cpp:766-769 -- then CELL_OK.
     *
     * The old body did fflush() and returned CELL_OK unconditionally, so the
     * read-only case below answered CELL_OK where the console answers EBADF.
     * The fsync(2) itself is proven by the strace count in the report; here the
     * data is checked to be on the host after the call. */
    {
        const std::string wguest = "/dev_hdd0/tmp/sync.bin";
        const std::string host = host_of(wguest);
        std::filesystem::remove(host);

        const uint32_t fd_out = kScratch + 0x200;
        const int64_t ro = call(lv2::sys_fs_open, {put_str(kScratch + 0x100, wguest),
                                                  0100 | 01000 | 1 /*O_CREAT|O_TRUNC|O_WRONLY*/,
                                                  fd_out});
        CHECK_EQ(ro, lv2::CELL_OK, "fsync: the file opens for writing");
        const uint32_t fd = vm::read32(fd_out);
        CHECK(fd != 0, "fsync: a descriptor came back");

        vm::write64(kData, 0);
        std::vector<uint8_t> pattern(4096);
        for (size_t i = 0; i < pattern.size(); i++) pattern[i] = static_cast<uint8_t>(i);
        std::memcpy(vm::ptr(kData), pattern.data(), pattern.size());
        const int64_t wr = call(lv2::sys_fs_write, {fd, kData, pattern.size(), kScratch + 0x210});
        CHECK_EQ(wr, lv2::CELL_OK, "fsync: the write is accepted");
        CHECK_EQ(vm::read64(kScratch + 0x210), pattern.size(), "fsync: every byte was written");

        const int64_t sync_rc = call(lv2::sys_fs_fsync, {fd});
        CHECK_EQ(sync_rc, lv2::CELL_OK, "fsync: CELL_OK on a writable fd");

        struct stat st{};
        CHECK(::stat(host.c_str(), &st) == 0, "fsync: the host file exists");
        CHECK_EQ(st.st_size, (long long)pattern.size(), "fsync: the bytes are on the host");
        CHECK_EQ(call(lv2::sys_fs_fdatasync, {fd}), lv2::CELL_OK, "fdatasync: CELL_OK on a writable fd");

        /* The one the old code got wrong: a read-only descriptor is not
         * "synced", it is EBADF. */
        const uint32_t ro_out = kScratch + 0x220;
        const int64_t opened_ro = call(lv2::sys_fs_open,
                                       {put_str(kScratch + 0x100, wguest), 0 /*O_RDONLY*/, ro_out});
        CHECK_EQ(opened_ro, lv2::CELL_OK, "fsync: the same file opens read-only");
        const uint32_t fd_ro = vm::read32(ro_out);
        CHECK_EQ(call(lv2::sys_fs_fsync, {fd_ro}), lv2::CELL_EBADF,
                 "fsync: EBADF on a read-only fd (was CELL_OK)");
        CHECK_EQ(call(lv2::sys_fs_fdatasync, {fd_ro}), lv2::CELL_EBADF,
                 "fdatasync: EBADF on a read-only fd (was CELL_OK)");

        CHECK_EQ(call(lv2::sys_fs_fsync, {250}), lv2::CELL_EBADF, "fsync: EBADF on an unknown fd");
        CHECK_EQ(call(lv2::sys_fs_fsync, {fd}), lv2::CELL_OK, "fsync: still CELL_OK afterwards");

        call(lv2::sys_fs_close, {fd_ro});
        call(lv2::sys_fs_close, {fd});
    }

    /* ------------------------------------------------------------------ A4
     * sys_fs_fget_block_size (821) and sys_fs_get_block_size (822).
     * refs/.../sys_fs.cpp:3222-3250 / 3246-3301: sector_size and arg4 get the
     * mount's sector size, block_size gets the mount's block size, out_flags
     * gets the open flags of the fd. The mount table is sys_fs.cpp:20-33:
     * /dev_hdd0 512/4096, /dev_bdvd 2048/2048, /dev_flash 512/8192.
     *
     * Both numbers used to be absent from the handler table, so the dispatcher
     * answered ENOSYS.
     *
     * FS4_OLD_CONTROL compiles this block out so the same file can also be run
     * against the pre-fix fs.cpp, where 821/822 do not exist at all and the
     * names would not compile. The absence is exactly the A4 finding; the guard
     * exists only to produce the before/after count in the report. */
#ifndef FS4_OLD_CONTROL
    {
        const std::string hdd0_guest = "/dev_hdd0/tmp/bs.bin";
        const std::string hdd0_host = host_of(hdd0_guest);
        std::FILE* f = std::fopen(hdd0_host.c_str(), "wb");
        if (f) { std::fputs("x", f); std::fclose(f); }
        const char* disc_file = "/dev_bdvd/PS3_GAME/PARAM.SFO";
        std::FILE* d = std::fopen(host_of(disc_file).c_str(), "wb");
        if (d) { std::fputs("x", d); std::fclose(d); }

        const uint32_t fd_out = kScratch + 0x300;
        const int64_t opened = call(lv2::sys_fs_open,
                                    {put_str(kScratch + 0x100, hdd0_guest), 0, fd_out});
        CHECK_EQ(opened, lv2::CELL_OK, "block_size: the file opens");
        const uint32_t fd = vm::read32(fd_out);

        const uint32_t sector = kScratch + 0x310;
        const uint32_t block = kScratch + 0x318;
        const uint32_t arg4 = kScratch + 0x320;
        const uint32_t flags = kScratch + 0x328;
        vm::write64(sector, 0xDEAD);
        vm::write64(block, 0xDEAD);
        vm::write64(arg4, 0xDEAD);
        vm::write32(flags, 0xDEAD);

        const int64_t fg = call(lv2::sys_fs_fget_block_size, {fd, sector, block, arg4, flags});
        CHECK_EQ(fg, lv2::CELL_OK, "821: CELL_OK (was ENOSYS)");
        CHECK_EQ(vm::read64(sector), 512, "821: /dev_hdd0 sector size");
        CHECK_EQ(vm::read64(block), 4096, "821: /dev_hdd0 block size");
        CHECK_EQ(vm::read64(arg4), 512, "821: arg4 is the sector size");
        CHECK_EQ(vm::read32(flags), 0 /*O_RDONLY*/, "821: out_flags is the open mode");
        CHECK(vm::read64(block) > 0, "821: block size is positive");

        const uint32_t psector = kScratch + 0x330;
        const uint32_t pblock = kScratch + 0x338;
        const uint32_t parg4 = kScratch + 0x340;
        const int64_t gs = call(lv2::sys_fs_get_block_size,
                                {put_str(kScratch + 0x100, hdd0_guest), psector, pblock, parg4});
        CHECK_EQ(gs, lv2::CELL_OK, "822: CELL_OK on /dev_hdd0 (was ENOSYS)");
        CHECK_EQ(vm::read64(psector), 512, "822: /dev_hdd0 sector size");
        CHECK_EQ(vm::read64(pblock), 4096, "822: /dev_hdd0 block size");
        CHECK_EQ(vm::read64(parg4), 512, "822: arg4 is the sector size");
        CHECK(vm::read64(pblock) > 0, "822: block size is positive");

        /* The disc mount: 2048 bytes per sector, 2048 per block. This is the
         * check that a hard-coded 512 would fail. */
        const int64_t gd = call(lv2::sys_fs_get_block_size,
                                {put_str(kScratch + 0x100, disc_file), psector, pblock, parg4});
        CHECK_EQ(gd, lv2::CELL_OK, "822: CELL_OK on /dev_bdvd");
        CHECK_EQ(vm::read64(psector), 2048, "822: /dev_bdvd sector size");
        CHECK_EQ(vm::read64(pblock), 2048, "822: /dev_bdvd block size");

        CHECK_EQ(call(lv2::sys_fs_get_block_size,
                      {put_str(kScratch + 0x100, "/dev_flash/nope.bin"),
                       psector, pblock, parg4}),
                 lv2::CELL_ENOENT, "822: ENOENT on a missing path outside /dev_hdd0");
        /* sys_fs.cpp:3274 exempts /dev_hdd0 from the existence check: the
         * console answers a block size for a path that is not there. */
        CHECK_EQ(call(lv2::sys_fs_get_block_size,
                      {put_str(kScratch + 0x100, "/dev_hdd0/tmp/nope.bin"),
                       psector, pblock, parg4}),
                 lv2::CELL_OK, "822: a missing path under /dev_hdd0 still answers");
        CHECK_EQ(call(lv2::sys_fs_get_block_size,
                      {put_str(kScratch + 0x100, "/"), psector, pblock, parg4}),
                 lv2::CELL_EISDIR, "822: EISDIR on the root of the tree");
        CHECK_EQ(call(lv2::sys_fs_get_block_size,
                      {put_str(kScratch + 0x100, "/dev_hdd0"), psector, pblock, parg4}),
                 lv2::CELL_OK, "822: /dev_hdd0 itself is exempt from the existence check");
        CHECK_EQ(call(lv2::sys_fs_fget_block_size, {250, sector, block, arg4, flags}),
                 lv2::CELL_EBADF, "821: EBADF on an unknown fd");

        call(lv2::sys_fs_close, {fd});
    }
#endif  /* FS4_OLD_CONTROL */

    std::printf("%d checks, %d failures\n", checks, fails);
    return fails == 0 ? 0 : 1;
}
