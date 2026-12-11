/* ps3base -- the PARAM.SFO builder. See savedata_sfo.h for why it is its own file. */

#include "savedata_sfo.h"

#include "common.h"
#include <runtime/memory.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace hle {
namespace savedata {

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

std::map<std::string, PsfEntry> build_param_sfo(const std::string& title,
                                               const std::string& subtitle,
                                               const std::string& detail,
                                               uint32_t attribute,
                                               uint32_t parental_level,
                                               const std::string& dir_name,
                                               const std::string& list_param) {
    std::map<std::string, PsfEntry> e;
    e["CATEGORY"] = {0x0204, 4, "SD", 0};
    e["TITLE"] = {0x0204, 128, title, 0};
    e["SUB_TITLE"] = {0x0204, 128, subtitle, 0};
    e["DETAIL"] = {0x0204, 1024, detail, 0};
    e["ATTRIBUTE"] = {0x0404, 4, "", attribute};
    /* PARENTAL_LEVEL sits between attribute and listParam in CellSaveDataSystemFileParam
     * (refs/.../cellSaveData.h:235). The reference writes it and this builder did not, which
     * left the file the game reads short a key. */
    e["PARENTAL_LEVEL"] = {0x0404, 4, "", parental_level};
    e["SAVEDATA_DIRECTORY"] = {0x0204, 64, dir_name, 0};
    e["SAVEDATA_LIST_PARAM"] = {0x0004, 8, list_param, 0};
    return e;
}


/* write_param lives here rather than in cellSaveData.cpp so it can be linked into a test:
 * it needs vm::read32 and vm::range_mapped, which ps3base_ppu_ops provides without the GPU.
 * In cellSaveData.cpp it was reachable only through ps3base_runtime, which pulls Vulkan. */
constexpr uint32_t P_TITLE = 0x0;
constexpr uint32_t P_SUBTITLE = 0x80;
constexpr uint32_t P_DETAIL = 0x100;
constexpr uint32_t P_ATTRIBUTE = 0x500;
constexpr uint32_t P_PARENTAL = 0x504;
constexpr uint32_t P_LIST_PARAM = 0x508;

void write_param(const std::string& dir, const std::string& dir_name, uint32_t param) {
    /* A guard in the function that reads cannot be forgotten by a new caller. Six fields are
     * read from CellSaveDataSystemFileParam (0x610 bytes) before anything writes. */
    if (!vm::range_mapped(param, 0x610)) return;
    write_psf(dir + "/PARAM.SFO",
              build_param_sfo(gstr(param + P_TITLE, 128), gstr(param + P_SUBTITLE, 128),
                              gstr(param + P_DETAIL, 1024), vm::read32(param + P_ATTRIBUTE),
                              vm::read32(param + P_PARENTAL),
                              dir_name, gstr(param + P_LIST_PARAM, 8)));
}
bool looks_encrypted(const std::string& path) {
    /* A save written by a real console is encrypted: the console decrypts on the way in
     * and out, so the title never sees those bytes. This port has no console key, so
     * handing the raw file over makes the title read noise, and it then dereferences a
     * pointer built from noise -- measured as signal 11 on auto_load, about 3 ms after
     * it first reads SYS-DATA.
     *
     * Entropy, not printable-byte counting: random bytes are ~37 % printable, so a
     * printable threshold never fires. A real save measures 7.96 bits per byte; text
     * and structured data sit well below 7. */
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    uint8_t head[4096];
    const size_t got = std::fread(head, 1, sizeof(head), f);
    std::fclose(f);
    if (got < 512) return false;
    double hist[256] = {};
    for (size_t i = 0; i < got; i++) hist[head[i]] += 1.0;
    double h = 0.0;
    for (int i = 0; i < 256; i++) {
        if (hist[i] == 0.0) continue;
        const double p = hist[i] / static_cast<double>(got);
        h -= p * std::log2(p);
    }
    return h > 7.5;
}
}  // namespace savedata
}  // namespace hle