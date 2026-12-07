/* ps3base -- the PARAM.SFO builder, in its own translation unit.
 *
 * These three lived in cellSaveData.cpp, which pulls ps3base_runtime, which pulls the GPU,
 * which pulls Vulkan -- so nothing here could be linked into a test. None of them touches
 * guest memory: PsfEntry is a plain value, write_psf uses std::ofstream, build_param_sfo takes
 * strings and an integer. They were only in the wrong file.
 */
#ifndef PS3BASE_HLE_SAVEDATA_SFO_H
#define PS3BASE_HLE_SAVEDATA_SFO_H

#include <cstdint>
#include <map>
#include <string>

namespace hle {
namespace savedata {

struct PsfEntry {
    uint16_t fmt;
    uint32_t max;
    std::string str;
    uint32_t num;
};

/* Writes a PARAM.SFO. No guest memory, no runtime state. */
void write_psf(const std::string& path, const std::map<std::string, PsfEntry>& entries);

/* The seven keys cellSaveData puts in a save's PARAM.SFO. Separated from write_param so the
 * construction can be checked without a ppu::Context. */
std::map<std::string, PsfEntry> build_param_sfo(const std::string& title,
                                               const std::string& subtitle,
                                               const std::string& detail,
                                               uint32_t attribute,
                                               uint32_t parental_level,
                                               const std::string& dir_name,
                                               const std::string& list_param);

/* Reads a CellSaveDataSystemFileParam (0x610 bytes) and writes its PARAM.SFO, or does
 * nothing if the pointer is not mapped. It needs the guest memory helpers, so a test
 * links it against ps3base_ppu_ops, which carries them without the GPU. */
void write_param(const std::string& dir, const std::string& dir_name, uint32_t param);

/* True when the file looks like a save written by a real console: encrypted, so this
 * port cannot decrypt it. Entropy over the first 4 KiB, threshold 7.5 bits per byte. */
bool looks_encrypted(const std::string& path);

}  // namespace savedata
}  // namespace hle

#endif