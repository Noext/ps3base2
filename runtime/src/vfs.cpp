#include "runtime/vfs.h"
#include "runtime/log.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <vector>

namespace vfs {

namespace {

struct Mount {
    std::string guest;
    std::string host;
};

std::vector<Mount> g_mounts;
std::string g_disc;
std::string g_patch;
Psf g_disc_sfo;
Psf g_patch_sfo;
std::once_flag g_once;

std::string env_or(const char* name, const char* def) {
    const char* v = std::getenv(name);
    return v && *v ? v : def;
}

std::string lower(std::string s) {
    for (auto& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

#ifndef _WIN32
std::string fold_case(const std::string& root, const std::string& rest) {
    std::error_code ec;
    std::string path = root + rest;
    if (rest.empty() || std::filesystem::exists(path, ec)) return path;
    std::string cur = root;
    size_t pos = 0;
    while (pos < rest.size()) {
        size_t start = rest.find_first_not_of('/', pos);
        if (start == std::string::npos) break;
        size_t end = rest.find('/', start);
        if (end == std::string::npos) end = rest.size();
        std::string part = rest.substr(start, end - start);
        std::string next = cur + "/" + part;
        if (!std::filesystem::exists(next, ec)) {
            std::string want = lower(part);
            for (const auto& e : std::filesystem::directory_iterator(cur, ec)) {
                if (lower(e.path().filename().string()) == want) {
                    next = cur + "/" + e.path().filename().string();
                    break;
                }
            }
        }
        cur = next;
        pos = end;
    }
    return cur;
}
#endif

}

void init() {
    std::call_once(g_once, [] {
#ifdef _WIN32
        std::string rpcs3 = env_or("PS3BASE_RPCS3_DIR", "rpcs3");
#else
        std::string rpcs3 = env_or("PS3BASE_RPCS3_DIR", (env_or("HOME", ".") + "/.config/rpcs3").c_str());
#endif
        std::string local = env_or("PS3BASE_VFS_DIR", "vfs");
        /* The disc folder is looked up by the title id the caller supplies, or
         * by scanning the games directory. A hardcoded id here would make the
         * runtime find one specific disc and silently fail on every other. */
        const char* want = std::getenv("PS3BASE_TITLE_ID");
        std::string disc = env_or("PS3BASE_DISC_DIR", "");
        if (disc.empty() && want && *want)
            disc = rpcs3 + "/games/" + want;
        g_disc = disc;
        std::string rpcs3_hdd0 = rpcs3 + "/dev_hdd0";
        std::string hdd0 = env_or("GOWA_HDD0_DIR", (local + "/dev_hdd0").c_str());
        std::string hdd1 = env_or("GOWA_HDD1_DIR", (local + "/dev_hdd1").c_str());
        std::string usb = local + "/dev_usb000";
        std::string flash = env_or("GOWA_FLASH_DIR", (rpcs3 + "/dev_flash").c_str());
        for (const std::string& d : {hdd0 + "/game", hdd0 + "/home/00000001/savedata", hdd0 + "/home/00000001/trophy", hdd1, usb}) {
            std::error_code ec;
            std::filesystem::create_directories(d, ec);
        }
        /* Same rule as the disc folder: the update is found by the title id,
         * never by a baked-in one. */
        const char* want_patch = std::getenv("PS3BASE_TITLE_ID");
        std::string patch = env_or("PS3BASE_PATCH_DIR", "");
        if (patch.empty() && want_patch && *want_patch)
            patch = rpcs3_hdd0 + "/game/" + want_patch;
        g_patch = patch;
        /* The patch/installed game dir is mounted under the id the package
         * declares, never under a literal: a title id in the source is a game
         * condition the runtime must not have. */
        const std::string patch_mount =
            std::string("/dev_hdd0/game/") + (want_patch && *want_patch ? want_patch : "UNKNOWN");
        g_mounts = {
            {"/dev_bdvd", g_disc},
            {patch_mount, g_patch},
            {"/dev_hdd0", hdd0},
            {"/dev_hdd1", hdd1},
            {"/dev_flash", flash},
            {"/dev_usb000", usb},
            {"/app_home", g_disc + "/PS3_GAME/USRDIR"},
            {"/host_root", "."},
        };
        g_disc_sfo.load(g_disc + "/PS3_GAME/PARAM.SFO");
        g_patch_sfo.load(g_patch + "/PARAM.SFO");
        LOG_INFO("vfs", "disc %s (%s %s), patch %s (%s)", g_disc.c_str(), g_disc_sfo.str("TITLE_ID").c_str(), g_disc_sfo.str("APP_VER").c_str(), g_patch.c_str(), g_patch_sfo.str("APP_VER").c_str());
    });
}

std::string host_path(const std::string& guest) {
    init();
    std::string g = guest;
    while (g.find("//") != std::string::npos) g.replace(g.find("//"), 2, "/");
    for (const auto& m : g_mounts) {
        if (lower(g.substr(0, m.guest.size())) == m.guest && (g.size() == m.guest.size() || g[m.guest.size()] == '/')) {
#ifdef _WIN32
            return m.host + g.substr(m.guest.size());
#else
            return fold_case(m.host, g.substr(m.guest.size()));
#endif
        }
    }
    return {};
}

void remount(const std::string& guest_prefix, const std::string& host_dir) {
    init();
    for (auto& m : g_mounts) {
        if (m.guest == guest_prefix) { m.host = host_dir; break; }
    }
}

std::string disc_root() { init(); return g_disc; }
std::string patch_root() { init(); return g_patch; }
const Psf& disc_sfo() { init(); return g_disc_sfo; }
const Psf& patch_sfo() { init(); return g_patch_sfo; }

bool Psf::load(const std::string& host_file) {
    FILE* f = std::fopen(host_file.c_str(), "rb");
    if (!f) return false;
    std::vector<uint8_t> d;
    std::fseek(f, 0, SEEK_END);
    d.resize(static_cast<size_t>(std::ftell(f)));
    std::fseek(f, 0, SEEK_SET);
    size_t got = std::fread(d.data(), 1, d.size(), f);
    std::fclose(f);
    if (got < 20 || std::memcmp(d.data(), "\0PSF", 4) != 0) return false;
    auto le32 = [&](size_t o) { uint32_t v; std::memcpy(&v, &d[o], 4); return v; };
    auto le16 = [&](size_t o) { uint16_t v; std::memcpy(&v, &d[o], 2); return v; };
    uint32_t kt = le32(8), dt = le32(12), n = le32(16);
    for (uint32_t i = 0; i < n; i++) {
        size_t e = 20 + i * 16;
        std::string key = reinterpret_cast<const char*>(&d[kt + le16(e)]);
        uint16_t fmt = le16(e + 2);
        uint32_t len = le32(e + 4);
        uint32_t off = le32(e + 12);
        if (fmt == 0x0404) ints[key] = le32(dt + off);
        else strings[key] = std::string(reinterpret_cast<const char*>(&d[dt + off]), strnlen(reinterpret_cast<const char*>(&d[dt + off]), len));
    }
    return true;
}

std::string Psf::str(const std::string& key) const {
    auto it = strings.find(key);
    return it == strings.end() ? std::string() : it->second;
}

uint32_t Psf::num(const std::string& key, uint32_t def) const {
    auto it = ints.find(key);
    return it == ints.end() ? def : it->second;
}

}
