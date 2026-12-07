/* ps3base -- looks_encrypted, the check that refuses a console save.
 *
 * The function decides whether a file is a save a real console encrypted. Getting it wrong is
 * expensive in both directions: a false positive refuses a save the port wrote itself, a false
 * negative hands the title noise it will dereference -- measured as signal 11 on the auto_load
 * thread, 3 ms after the first read.
 *
 * The first version counted printable bytes and never fired, because random bytes are ~37 %
 * printable. This test pins the entropy version against both kinds of file.
 */
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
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

void write_bytes(const fsys::path& p, const std::string& body) {
    std::ofstream out(p, std::ios::binary);
    out.write(body.data(), static_cast<std::streamsize>(body.size()));
}

}  // namespace

int main() {
    const fsys::path dir = fsys::temp_directory_path() / "savedata_enc_test";
    fsys::remove_all(dir);
    fsys::create_directories(dir);

    /* 1. Random bytes: what an encrypted SYS-DATA looks like. */
    std::mt19937 rng(1234);
    std::string noise(4096, '\0');
    for (char& c : noise) c = static_cast<char>(rng() & 0xFF);
    const fsys::path enc = dir / "SYS-DATA";
    write_bytes(enc, noise);
    check(hle::savedata::looks_encrypted(enc.string()), "random bytes were not seen as encrypted");

    /* 2. A text-bearing file: what a save this port wrote looks like. */
    const fsys::path plain = dir / "PLAIN";
    write_bytes(plain, std::string(4096, 'A'));
    check(!hle::savedata::looks_encrypted(plain.string()), "a constant byte was seen as encrypted");

    /* 3. A real PARAM.SFO from the builder: structured, must not be refused. */
    const fsys::path sfo = dir / "PARAM.SFO";
    hle::savedata::write_psf(
        sfo.string(), hle::savedata::build_param_sfo("Grove", "Sub", "Details", 0, 0, "BLES02219TEST", "01"));
    check(!hle::savedata::looks_encrypted(sfo.string()), "a PARAM.SFO was seen as encrypted");

    /* 4. A missing file is not encrypted: it is missing, and the caller says so. */
    check(!hle::savedata::looks_encrypted((dir / "ABSENT").string()),
          "a missing file was reported as encrypted");

    fsys::remove_all(dir);

    if (g_fail) {
        std::printf("%d check(s) failed\n", g_fail);
        return 1;
    }
    std::printf("ok: entropy separates a console save from a written one\n");
    return 0;
}