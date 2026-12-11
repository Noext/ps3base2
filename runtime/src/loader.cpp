#include "ppu/ops.h"
#include "runtime/loader.h"
#include "runtime/pgwrite.h"
#include "runtime/image.h"
#include "runtime/files.h"
#include "runtime/log.h"
#include "runtime/memory.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

namespace loader {

ProcessInfo g_process;
std::string g_root = ".";

namespace {

std::mutex g_lock;
std::vector<bool> g_loaded;

uint64_t be64(const uint8_t* p) { uint64_t v; std::memcpy(&v, p, 8); return __builtin_bswap64(v); }
uint32_t be32(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return __builtin_bswap32(v); }
uint16_t be16(const uint8_t* p) { uint16_t v; std::memcpy(&v, p, 2); return __builtin_bswap16(v); }

std::vector<uint8_t> read_file(const std::string& path) {
    /* files::read tries the installed provider first, then the filesystem. That is
     * what lets a browser serve the executable and the disc over the network
     * without changing this call site. */
    return files::read(path);
}

}

std::string host_path(const std::string& relative) { return g_root + "/" + relative; }

int find_image(const char* name) {
    for (uint32_t i = 0; i < image::image_count; i++) {
        if (std::strcmp(image::images[i].name, name) == 0) return static_cast<int>(i);
    }
    return -1;
}

int find_image_by_path(const std::string& path) {
    std::string file = path.substr(path.find_last_of('/') + 1);
    std::string stem = file.substr(0, file.find('.'));
    return find_image(stem.c_str());
}

bool image_loaded(int index) {
    std::lock_guard lk(g_lock);
    return index >= 0 && static_cast<size_t>(index) < g_loaded.size() && g_loaded[index];
}

bool load_image(int index) {
    std::lock_guard lk(g_lock);
    if (g_loaded.size() < image::image_count) g_loaded.resize(image::image_count);
    if (g_loaded[index]) return true;
    const image::ImageEntry& im = image::images[index];
    auto data = read_file(host_path(im.file));
    if (data.size() < 64 || std::memcmp(data.data(), "\x7f" "ELF", 4) != 0) {
        LOG_ERROR("loader", "cannot read %s", host_path(im.file).c_str());
        return false;
    }
    uint64_t phoff = be64(&data[0x20]);
    uint16_t phes = be16(&data[0x36]);
    uint16_t phn = be16(&data[0x38]);
    /* The header table and every segment are read out of `data` with offsets that come
     * from the file itself. Nothing checked them: a truncated or malformed ELF walked
     * &data[phoff + i * phes] past the end of the vector, and a segment whose off+filesz
     * exceeded the file handed pgw::write a host pointer with a length to match. The
     * arithmetic is 64-bit on purpose -- phoff and phes are attacker-shaped and a 32-bit
     * product wraps to something small enough to pass. */
    if (phes < 0x20 || uint64_t(phn) * phes > data.size() || phoff > data.size() - uint64_t(phn) * phes) {
        LOG_ERROR("loader", "program header table is out of the file (phoff 0x%llx, phn %u, phes %u, file %zu)",
                  static_cast<unsigned long long>(phoff), unsigned(phn), unsigned(phes), data.size());
        return false;
    }
    for (uint16_t i = 0; i < phn; i++) {
        const uint8_t* ph = &data[phoff + uint64_t(i) * phes];
        uint32_t type = be32(ph);
        uint64_t off = be64(ph + 8);
        uint64_t vaddr = be64(ph + 16);
        uint64_t filesz = be64(ph + 32);
        uint64_t memsz = be64(ph + 40);
        /* Every branch below indexes data with off, and one of them computes
         * data.size() - off, which wraps when off is past the end. Checked once,
         * here, rather than in the branch that happened to be written first: the
         * PT_PROC_PARAM branch was reading &data[off] with no check at all. */
        if (off > data.size()) {
            LOG_ERROR("loader", "segment %u starts past the end of its file (off 0x%llx, file %zu)",
                      unsigned(i), static_cast<unsigned long long>(off), data.size());
            return false;
        }
        if (type == 1 && memsz) {
            /* filesz > memsz would make memsz - filesz wrap, and off + filesz past the
             * end would hand pgw::write a length the buffer does not have. */
            if (filesz > memsz || filesz > data.size() - off) {
                LOG_ERROR("loader", "segment %u does not fit its file (off 0x%llx filesz 0x%llx memsz 0x%llx, file %zu)",
                          unsigned(i), static_cast<unsigned long long>(off),
                          static_cast<unsigned long long>(filesz), static_cast<unsigned long long>(memsz), data.size());
                return false;
            }

            if (!vm::map(static_cast<uint32_t>(vaddr), static_cast<uint32_t>(memsz))) {
                LOG_ERROR("loader", "map failed 0x%llx+0x%llx", static_cast<unsigned long long>(vaddr), static_cast<unsigned long long>(memsz));
                return false;
            }
            pgw::write(static_cast<uint32_t>(vaddr), &data[off], filesz);
            if (!(be32(ph + 4) & 2) && filesz == memsz) vm::mark_immutable(static_cast<uint32_t>(vaddr), static_cast<uint32_t>(filesz));
            pgw::fill(static_cast<uint32_t>(vaddr + filesz), 0, memsz - filesz);
        } else if (type == 7 && !im.prx) {
            g_process.tls_vaddr = static_cast<uint32_t>(vaddr);
            g_process.tls_filesz = static_cast<uint32_t>(filesz);
            g_process.tls_memsz = static_cast<uint32_t>(memsz);
        } else if (type == 0x60000001 && !im.prx) {
            /* The section is a flat big-endian structure, and its layout is
             * refs/rpcs3/.../PPUModule.cpp:2185-2192, not a guess. Before this
             * the prio was read at +16 with no magic check and no range check;
             * the main thread's priority is what the start gate compares every
             * child against, so a misparse there silently changes scheduling
             * for the whole title. */
            ProcParam pp;
            if (decode_proc_param(&data[off], static_cast<size_t>(std::min<uint64_t>(filesz, data.size() - off)), pp))
                apply_proc_param(pp, g_process);
            else
                LOG_ERROR("loader", "PT_PROC_PARAM at 0x%llx is %llu bytes, too short to read a size from", static_cast<unsigned long long>(vaddr),
                          static_cast<unsigned long long>(filesz));
        }
    }
    if (!im.prx) g_process.entry_opd = im.entry;
    g_loaded[index] = true;
    LOG_INFO("loader", "loaded %s (%s) text 0x%08x-0x%08x toc 0x%08x entry 0x%08x", im.name, im.file, im.text_lo, im.text_hi, im.toc, im.entry);
    /* This is the one funnel every image passes through, including the title,
     * so a data import whose provider just became loaded is patched here. An
     * import may also arrive before its provider; the next load_image pass
     * picks it up, which is why the pass is idempotent. */
    ppu::link_variable_imports();
    return true;
}

}
