/* ps3base -- the TROPHY.TRP parser, driven through the header the handler uses.
 *
 * sceNpTrophyGetRequiredDiskSpace is imported by this title and caused a real
 * bug once: with no TROPHY.TRP in USRDIR, the handler answered
 * SCE_NP_TROPHY_ERROR_CONF_DOES_NOT_EXIST, the title never received a size, and
 * it opened cellGameContentErrorDialog(102, -41937664) -- the "Not enough free
 * space" dialogue. The fix was in the VFS (TROPDIR copied), not here.
 *
 * What this test pins is the parser underneath: what load() accepts, and what
 * required_space() returns for it.
 *
 * It also records a LIMIT, on purpose. required_space() is
 *
 *     trp_file_size - sizeof(TrpHeader) - files_count * trp_element_size
 *
 * with no guard, and trp_element_size comes from the file unvalidated. A file
 * with a valid magic and an absurd element size makes that subtraction wrap and
 * returns an enormous u64. That is NOT a port defect: refs/rpcs3 .../Loader/
 * TRP.cpp:186-192 does exactly the same subtraction, and its Load() does not
 * validate trp_element_size either. The test asserts the wrap so nobody
 * "fixes" it by accident and changes the behaviour away from the firmware --
 * and so that whoever does decide to fix it has to delete this assertion and
 * say why.
 */
#include "hle/nptrophy_hle.h"

#include <cstdio>
#include <cstring>
#include <vector>

static int fails = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    ++checks;
    if (!ok) { std::printf("FAIL: %s\n", what); ++fails; }
}

static void put32(std::vector<uint8_t>& d, size_t at, uint32_t v) {
    d[at + 0] = static_cast<uint8_t>(v >> 24);
    d[at + 1] = static_cast<uint8_t>(v >> 16);
    d[at + 2] = static_cast<uint8_t>(v >> 8);
    d[at + 3] = static_cast<uint8_t>(v);
}

static void put64(std::vector<uint8_t>& d, size_t at, uint64_t v) {
    put32(d, at, static_cast<uint32_t>(v >> 32));
    put32(d, at + 4, static_cast<uint32_t>(v));
}

/* A version-1 header, which skips the sha1 check, plus enough entries. */
static std::vector<uint8_t> make_trp(uint64_t file_size, uint32_t count, uint32_t element_size) {
    const size_t total = sizeof(hle::trophy::TrpHeader) + size_t(count) * sizeof(hle::trophy::TrpEntry);
    std::vector<uint8_t> d(total, 0);
    put32(d, 0x00, 0xDCA24D00u);
    put32(d, 0x04, 1);
    put64(d, 0x08, file_size);
    put32(d, 0x10, count);
    put32(d, 0x14, element_size);
    put32(d, 0x18, 0);
    return d;
}

int main() {
    /* 1. Too small to hold a header. */
    {
        hle::trophy::Trp t;
        std::vector<uint8_t> d(0x20, 0);
        check(!t.load(d), "load() accepted a buffer smaller than the header");
    }

    /* 2. Wrong magic. */
    {
        hle::trophy::Trp t;
        auto d = make_trp(0x1000, 2, 0x40);
        put32(d, 0x00, 0xDEADBEEF);
        check(!t.load(d), "load() accepted a wrong magic");
    }

    /* 3. A well formed header loads, and required_space() subtracts the header
     *    and the entry table from the declared file size. */
    {
        hle::trophy::Trp t;
        auto d = make_trp(0x1000, 2, 0x40);
        check(t.load(d), "load() refused a well formed header");
        const uint64_t want = 0x1000 - sizeof(hle::trophy::TrpHeader) - 2 * sizeof(hle::trophy::TrpEntry);
        check(t.required_space() == want, "required_space() != file_size - header - entries");
    }

    /* 4. A file size of exactly the overhead leaves nothing to write. */
    {
        hle::trophy::Trp t;
        auto d = make_trp(sizeof(hle::trophy::TrpHeader) + sizeof(hle::trophy::TrpEntry), 1, 0x40);
        check(t.load(d), "load() refused a minimal file");
        check(t.required_space() == 0, "required_space() != 0 when file is exactly the overhead");
    }

    /* 5. THE LIMIT: an unvalidated element size wraps the subtraction. This
     *    asserts the current (firmware-faithful) behaviour, not a desirable one.
     *    See the header comment before changing it. */
    {
        hle::trophy::Trp t;
        auto d = make_trp(0x1000, 1, 0xFFFFFFFFu);
        check(t.load(d), "load() refused a header with an absurd element size");
        const uint64_t space = t.required_space();
        check(space > 0x1000, "required_space() did not wrap: behaviour changed, see the header comment");
    }

    if (fails) { std::printf("%d/%d check(s) failed\n", fails, checks); return 1; }
    std::printf("ok: %d checks on the TROPHY.TRP parser\n", checks);
    return 0;
}