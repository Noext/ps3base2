/* var_import -- an export's kind decides what its `opd` field means.
 *
 * The bug this guards (docs/conformite/audit/data-import-lifter.md, R7): a
 * function export is an OPD and the linker reads its first word to reach the
 * code; a variable export's `opd` IS the address of the object. Running the
 * function path on a variable is not a crash -- measured on libdmuxpamf, the
 * object's first word is another valid OPD -- it silently calls the wrong
 * function. So the classification has to be explicit, and an unclassified
 * entry has to be refused by name.
 *
 * What is checked:
 *   1. kExportFunction gives the code word found at opd (unchanged behaviour,
 *      including the implicit kind of every table written before the field);
 *   2. kExportVariable gives `opd` itself and NOT the first word of the data;
 *   3. kExportUnknown and kExportTls return CELL_ENOSYS and the log line names
 *      the export.
 *
 * No generated table is needed: the entries are built here, and the guest
 * memory is the same host buffer ppu::ld32 reads.
 */
#include "runtime/export_link.h"

#include <cstdio>
#include <cstring>

namespace {

int fails = 0;
int checks = 0;

void check(bool cond, const char* msg) {
    checks++;
    if (!cond) {
        fails++;
        std::fprintf(stderr, "[FAIL] %s\n", msg);
    }
}

void put32(uint8_t* base, uint32_t at, uint32_t value) {
    base[at + 0] = static_cast<uint8_t>(value >> 24);
    base[at + 1] = static_cast<uint8_t>(value >> 16);
    base[at + 2] = static_cast<uint8_t>(value >> 8);
    base[at + 3] = static_cast<uint8_t>(value);
}

bool file_contains(const char* path, const char* needle) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    char buf[8192];
    const size_t n = std::fread(buf, 1, sizeof buf - 1, f);
    std::fclose(f);
    buf[n] = '\0';
    return std::strstr(buf, needle) != nullptr;
}

}  // namespace

int main() {
    const char* log = "var_import_test.log";
    logging::mirror_to(log);

    uint8_t base[0x100] = {};
    /* A descriptor for the function export at 0x20: {code, toc}. */
    put32(base, 0x20, 0x1234ABCDu);
    put32(base, 0x24, 0x60000000u);
    /* A decoy first word for the variable at 0x40 -- deliberately a valid
     * would-be code address, which is exactly what made the old path "work". */
    put32(base, 0x40, 0xDEADBEEFu);

    const image::ExportEntry fn{"libdemo", 0x11111111u, "demo_func", 0, 0x20, image::kExportFunction};
    const image::ExportEntry var{"libdemo", 0x22222222u, "g_demo_data", 0, 0x40, image::kExportVariable};
    const image::ExportEntry unknown{"libdemo", 0x33333333u, "demo_unknown", 0, 0x60, image::kExportUnknown};
    const image::ExportEntry tls{"libdemo", 0x44444444u, "demo_tls", 0, 0x70, image::kExportTls};
    /* A table generated before ExportKind existed: five initialisers, so the
     * trailing kind is zero-initialised and the entry is a function. */
    const image::ExportEntry legacy{"libdemo", 0x55555555u, "demo_legacy", 0, 0x20};

    ppu::ExportLink link = ppu::link_export(fn, base);
    check(link.callable, "a function export is callable");
    check(link.status == lv2::CELL_OK, "a function export links");
    check(link.value == 0x1234ABCDu, "a function export gives the code word, not the OPD address");

    link = ppu::link_export(var, base);
    check(!link.callable, "a variable export is not callable");
    check(link.status == lv2::CELL_OK, "a variable export has a link value");
    check(link.value == 0x40u, "a variable export gives the data address (image base + offset)");
    check(link.value != ppu::ld32(base, var.opd), "a variable export does NOT give its first word");

    link = ppu::link_export(legacy, base);
    check(link.callable && link.value == 0x1234ABCDu,
          "an entry with no kind field keeps the old function behaviour");

    link = ppu::link_export(unknown, base);
    check(link.status == lv2::CELL_ENOSYS, "an unknown kind returns CELL_ENOSYS");
    check(!link.callable && link.value == 0, "an unknown kind has no link value");
    check(file_contains(log, "demo_unknown"), "the unknown kind is named in the log");
    check(file_contains(log, "CELL_ENOSYS"), "the log states CELL_ENOSYS");
    check(file_contains(log, "unknown"), "the log names the kind");

    link = ppu::link_export(tls, base);
    check(link.status == lv2::CELL_ENOSYS, "a TLS export has no fixed address -> CELL_ENOSYS");
    check(file_contains(log, "demo_tls"), "the TLS refusal is named in the log");

    std::remove(log);

    std::printf("var_import: %d checks, %d failed\n", checks, fails);
    if (fails) {
        std::fprintf(stderr, "var_import: %d of %d FAILED\n", fails, checks);
        return 1;
    }
    return 0;
}
