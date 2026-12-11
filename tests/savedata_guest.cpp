/* ps3base -- write_param reading CellSaveDataSystemFileParam out of guest memory.
 *
 * This is the piece savedata_sfo.cpp could not reach: it checks that the construction is right,
 * this checks that the offsets write_param reads are right. It needs guest memory, so it links
 * ps3base_ppu_ops -- memory.cpp, regions.cpp, log.cpp, host.cpp -- which carries vm::alloc and
 * vm::read32 without the GPU.
 *
 * Offsets come from refs/.../cellSaveData.h:228-236: title 0x000, subTitle 0x080,
 * detail 0x100, attribute 0x500, parental_level 0x504, listParam 0x508, 0x610 total.
 */
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <runtime/memory.h>
#include "hle/savedata_sfo.h"

namespace fsys = std::filesystem;

namespace {

int g_fail = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++g_fail;
    }
}

std::string read_all(const fsys::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

}  // namespace

int main(int argc, char** argv) {
    if (!vm::init()) {
        std::printf("FAIL: vm::init() failed, the guest memory could not be reserved\n");
        return 1;
    }
    const uint32_t param = vm::alloc(vm::Region::Main, 0x610, 16);
    if (!param) {
        std::printf("FAIL: cannot allocate 0x610 guest bytes\n");
        return 1;
    }
    std::memset(vm::ptr(param), 0, 0x610);
    std::memcpy(vm::ptr(param + 0x000), "Grove Title", 12);
    std::memcpy(vm::ptr(param + 0x080), "Sub", 4);
    std::memcpy(vm::ptr(param + 0x100), "Details here", 13);
    vm::write32(param + 0x500, 0);
    vm::write32(param + 0x504, 5);
    std::memcpy(vm::ptr(param + 0x508), "07", 3);

    /* With a path argument, write a correct PARAM.SFO there and stop: this is how the
     * VFS copy used for the in-game check is produced, without a second program. */
    if (argc > 1) {
        fsys::create_directories(argv[1]);
        hle::savedata::write_param(argv[1], "BLES02219SETTINGS", param);
        vm::dealloc(param);
        std::printf("ok: wrote %s/PARAM.SFO\n", argv[1]);
        return 0;
    }
    const fsys::path dir = fsys::temp_directory_path() / "savedata_guest_test";
    fsys::remove_all(dir);
    fsys::create_directories(dir);

    hle::savedata::write_param(dir.string(), "BLES02219TEST", param);

    const fsys::path sfo = dir / "PARAM.SFO";
    check(fsys::exists(sfo), "PARAM.SFO was not written from guest memory");
    if (fsys::exists(sfo)) {
        const std::string body = read_all(sfo);
        check(body.find("Grove Title") != std::string::npos, "TITLE was read at the wrong offset");
        check(body.find("Sub") != std::string::npos, "SUB_TITLE was read at the wrong offset");
        check(body.find("Details here") != std::string::npos, "DETAIL was read at the wrong offset");
        check(body.find("BLES02219TEST") != std::string::npos, "dir_name did not reach the file");
        check(body.find("PARENTAL_LEVEL") != std::string::npos, "PARENTAL_LEVEL is missing");
        /* The VFS list writes the value as a single byte in a field of eight. */
        check(body.find("07") != std::string::npos, "SAVEDATA_LIST_PARAM was read at the wrong offset");
    }

    /* An unmapped pointer must be refused before anything is written. */
    const fsys::path dir2 = fsys::temp_directory_path() / "savedata_guest_test2";
    fsys::remove_all(dir2);
    fsys::create_directories(dir2);
    hle::savedata::write_param(dir2.string(), "BLES02219BAD", 0xFFFFFF00u);
    check(!fsys::exists(dir2 / "PARAM.SFO"), "an unmapped param still produced a PARAM.SFO");

    fsys::remove_all(dir);
    fsys::remove_all(dir2);
    vm::dealloc(param);

    if (g_fail) {
        std::printf("%d check(s) failed\n", g_fail);
        return 1;
    }
    std::printf("ok: guest offsets read correctly, unmapped pointer refused\n");
    return 0;
}