/* ps3base -- the PARAM.SFO cellSaveData writes, driven from plain values.
 *
 * write_param reads six fields of CellSaveDataSystemFileParam through vm::read32, so it needs
 * guest memory, so it needs ps3base_runtime, which pulls the GPU and Vulkan and does not link
 * into a test. savedata_sfo.cpp was split out for exactly this reason: write_psf and
 * build_param_sfo touch no guest memory, so this test links against that one file.
 *
 * What this proves: the seven keys, their formats, their maximums, and that the values reach
 * the file. What it cannot prove: that write_param reads the right offsets out of the guest --
 * that needs a guest. savedata_guards covers the presence of that read's guard.
 */
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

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

}  // namespace

int main() {
    const fsys::path dir = fsys::temp_directory_path() / "savedata_sfo_test";
    fsys::remove_all(dir);
    fsys::create_directories(dir);

    const auto e = hle::savedata::build_param_sfo("Grove Test", "Sub", "A detail string",
                                                  0, 0, "BLES02219TEST", "01");
    check(e.size() == 8, "build_param_sfo did not return eight keys");
    check(e.count("TITLE") == 1, "TITLE is missing");
    check(e.at("TITLE").str == "Grove Test", "TITLE carries the wrong value");
    check(e.at("TITLE").max == 128, "TITLE's maximum is not 128");
    check(e.at("DETAIL").max == 1024, "DETAIL's maximum is not 1024");
    check(e.at("CATEGORY").str == "SD", "CATEGORY is not SD");
    check(e.at("ATTRIBUTE").fmt == 0x0404, "ATTRIBUTE is not the numeric format");
    check(e.at("ATTRIBUTE").num == 0, "ATTRIBUTE carries the wrong value");
    check(e.at("SAVEDATA_DIRECTORY").max == 64, "SAVEDATA_DIRECTORY's maximum is not 64");

    const fsys::path sfo = dir / "PARAM.SFO";
    hle::savedata::write_psf(sfo.string(), e);
    check(fsys::exists(sfo), "PARAM.SFO was not written");

    if (fsys::exists(sfo)) {
        std::ifstream in(sfo, std::ios::binary);
        const std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        check(body.size() > 20, "PARAM.SFO has no header");
        check(body.compare(0, 4, std::string("\0PSF", 4)) == 0, "PARAM.SFO has no magic");
        for (const char* key : {"CATEGORY", "TITLE", "SUB_TITLE", "DETAIL", "ATTRIBUTE",
                                 "SAVEDATA_DIRECTORY", "SAVEDATA_LIST_PARAM",
                                 "PARENTAL_LEVEL"}) {
            if (body.find(key) == std::string::npos) {
                std::printf("FAIL: key %s is missing from the file\n", key);
                ++g_fail;
            }
        }
        check(body.find("Grove Test") != std::string::npos, "TITLE did not reach the file");
        check(body.find("BLES02219TEST") != std::string::npos,
              "SAVEDATA_DIRECTORY did not reach the file");
    }

    fsys::remove_all(dir);

    if (g_fail) {
        std::printf("%d check(s) failed\n", g_fail);
        return 1;
    }
    std::printf("ok: seven keys, formats, maximums and values\n");
    return 0;
}