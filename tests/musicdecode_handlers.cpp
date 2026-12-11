/* ps3base -- cellMusicDecodeUtility: the seven ssx imports through the handlers.
 *
 * The six handlers added after Initialize2 are exercised here, including the
 * three things a wrong transcription would hide:
 *   - the argument SLOTS of Read2: reqSize is a u64 in r5, so readSize is r7 and
 *     position r8. A test written with positions r6/r7 would pass against the
 *     bug it is supposed to catch;
 *   - the callback EVENT and the status it carries (SYSTEM events 2, 4, 5);
 *   - that a NO_*_FOUND / NO_LPCM_DATA answer leaves the caller's buffer alone.
 *
 * sysutil_post and call_guest are defined here, so the queued delivery is
 * observed without a guest and without cellSysutil.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "../runtime/src/hle/cellMusicDecode.cpp"

namespace {
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}

struct Delivery {
    uint32_t event;
    uint32_t param;
    uint32_t userdata;
};
std::vector<Delivery> g_delivered;
std::mutex g_delivered_lock;
}  // namespace

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}

/* The queue cellSysutil would drain: captured instead of executed. */
void sysutil_post(std::function<void(ppu::Context&)> fn) {
    ppu::Context c;
    fn(c);
}

/* call_guest(opd, a0=event, a1=param, a2=userData) -- recorded, not entered. */
void call_guest(ppu::Context&, uint32_t opd, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t,
                uint64_t) {
    std::lock_guard lk(g_delivered_lock);
    g_delivered.push_back({static_cast<uint32_t>(a0), static_cast<uint32_t>(a1),
                           static_cast<uint32_t>(a2)});
    (void)opd;
}
}  // namespace hle

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {
int64_t call(ppu::Context& ctx, void (*fn)(ppu::Context&, uint8_t*), uint64_t a0 = 0,
             uint64_t a1 = 0, uint64_t a2 = 0, uint64_t a3 = 0, uint64_t a4 = 0,
             uint64_t a5 = 0, uint64_t a6 = 0) {
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    ctx.gpr[6] = a3;
    ctx.gpr[7] = a4;
    ctx.gpr[8] = a5;
    ctx.gpr[9] = a6;
    fn(ctx, nullptr);
    return static_cast<int64_t>(ctx.gpr[3]);
}
uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t PARAM = 0x8002C102u;
constexpr uint32_t GENERIC = 0x8002C1FFu;
constexpr uint32_t NOT_FOUND = 0x8002C80Au;   /* cellSearch, see find_content_id */
constexpr uint32_t NO_LPCM = 0x8002C10Bu;

size_t deliveries() {
    std::lock_guard lk(g_delivered_lock);
    return g_delivered.size();
}
Delivery last_delivery() {
    std::lock_guard lk(g_delivered_lock);
    return g_delivered.back();
}
}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    const uint32_t status = vm::alloc(vm::Region::Stack, 0x20, 0x8);
    const uint32_t buf = vm::alloc(vm::Region::Stack, 0x40, 0x10);
    const uint32_t start_time = vm::alloc(vm::Region::Stack, 0x20, 0x8);
    const uint32_t read_size = vm::alloc(vm::Region::Stack, 0x20, 0x8);
    const uint32_t position = vm::alloc(vm::Region::Stack, 0x20, 0x8);
    const uint32_t contents_id = vm::alloc(vm::Region::Stack, 0x20, 0x10);
    const uint32_t sel = vm::alloc(vm::Region::Stack, 0x900, 0x10);
    CHECK(status && buf && start_time && read_size && position && contents_id && sel,
          "guest memory allocated");

    /* ---- before Initialize2 ---------------------------------------------- */
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeSetDecodeCommand2,
                     1)) == GENERIC,
          "SetDecodeCommand2 before a registered callback -> GENERIC");
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeFinalize2)) == 0,
          "Finalize2 -> CELL_OK even with no callback registered");
    CHECK(deliveries() == 0, "no callback registered yet, so nothing was delivered");

    /* ---- Initialize2 ----------------------------------------------------- */
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeInitialize2,
                     1 /*mode not NORMAL*/, 0, 0x100, 0x1000, 0, 0, 0)) == PARAM,
          "Initialize2 with a non-NORMAL mode -> PARAM");
    /* spuPriority is valid over 0x10..0xFF, so 0x100 is out and 0x80 is in. */
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeInitialize2, 0, 0,
                     0x100, 0x1000, 0x2000, 2, 448 * 1024)) == PARAM,
          "Initialize2 with spuPriority 0x100 (one past the range) -> PARAM");
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeInitialize2, 0, 0,
                     0x80, 0x1000, 0x2000, 2, 448 * 1024)) == 0,
          "Initialize2(mode 0, priority 0x80, speed 2, 448 KiB) -> CELL_OK");
    CHECK(deliveries() == 1, "Initialize2 queued exactly one delivery");
    {
        const Delivery d = last_delivery();
        CHECK(d.event == 1, "the queued event is INITIALIZE_RESULT (1)");
        CHECK(d.param == 0, "INITIALIZE_RESULT carries CELL_OK");
        CHECK(d.userdata == 0x2000, "the guest userData is carried through");
    }

    /* ---- GetDecodeStatus2 ------------------------------------------------ */
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeGetDecodeStatus2,
                     0)) == PARAM,
          "GetDecodeStatus2(NULL) -> PARAM");
    vm::write32(status, 0xDEADBEEF);
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeGetDecodeStatus2,
                     status)) == 0,
          "GetDecodeStatus2 -> CELL_OK");
    CHECK(vm::read32(status) == 0, "the status starts DORMANT (0)");

    /* ---- SetDecodeCommand2 ----------------------------------------------- */
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeSetDecodeCommand2,
                     9)) == PARAM,
          "SetDecodeCommand2(9) -> PARAM");
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeSetDecodeCommand2,
                     1 /*START*/)) == 0,
          "SetDecodeCommand2(START) -> CELL_OK");
    CHECK(last_delivery().event == 4, "the command result event is 4");
    CHECK(last_delivery().param == 0, "START reports CELL_OK to the guest");
    call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeGetDecodeStatus2, status);
    CHECK(vm::read32(status) == 1, "after START the status is DECODING (1)");

    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeSetDecodeCommand2,
                     2 /*NEXT*/)) == 0,
          "SetDecodeCommand2(NEXT) -> CELL_OK (the failure is reported to the callback)");
    CHECK(last_delivery().param == 0x8002C108u,
          "NEXT with no playlist reports NO_MORE_CONTENT to the guest");
    call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeGetDecodeStatus2, status);
    CHECK(vm::read32(status) == 0, "a failed NEXT returns the status to DORMANT");

    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeSetDecodeCommand2,
                     0 /*STOP*/)) == 0,
          "SetDecodeCommand2(STOP) -> CELL_OK");

    /* ---- Read2: the argument SLOTS and the cleared outputs ---------------- */
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeRead2, 0, start_time,
                     16, read_size, position)) == PARAM,
          "Read2 with a null buf -> PARAM");
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeRead2, buf, start_time,
                     0 /*reqSize 0*/, read_size, position)) == PARAM,
          "Read2 with reqSize 0 -> PARAM");
    pgw::fill(start_time, 0xEE, 8);
    pgw::fill(read_size, 0xEE, 16);   /* 8 written + 8 that must stay */
    pgw::fill(position, 0xEE, 8);
    /* buf=r3, startTime=r4, reqSize=r5, readSize=r7, position=r8 -- note that
     * readSize is passed as the 5th slot, not the 4th. */
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeRead2, buf, start_time,
                     0x20000, 0 /*r6 unused*/, read_size, position)) == NO_LPCM,
          "Read2 with no decoded data -> NO_LPCM_DATA");
    CHECK(vm::read64(read_size) == 0, "readSize (r7) was written to 0");
    CHECK(vm::read32(position) == 0, "position (r8) was written to POSITION_NONE");
    CHECK(vm::read32(start_time) == 0, "startTime was written to 0");
    CHECK(vm::read64(read_size + 8) == 0xEEEEEEEEEEEEEEEEull,
          "the write stopped after the 8 bytes of readSize (the slot mapping is right)");

    /* ---- SetSelectionContext2 / GetContentsId2 --------------------------- */
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeSetSelectionContext2,
                     0)) == PARAM,
          "SetSelectionContext2(NULL) -> PARAM");
    pgw::fill(contents_id, 0x5A, 16);
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeGetContentsId2,
                     0)) == PARAM,
          "GetContentsId2(NULL) -> PARAM");
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeGetContentsId2,
                     contents_id)) == NOT_FOUND,
          "GetContentsId2 with no resolved content -> NOT_FOUND_FOUND");
    CHECK(vm::read32(contents_id) == 0x5A5A5A5Au,
          "the 16-byte id is left untouched: never CELL_OK with an unwritten buffer");

    pgw::fill(sel, 0x11, 0x900);
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeSetSelectionContext2,
                     sel)) == 0,
          "SetSelectionContext2(2048 bytes) -> CELL_OK");
    CHECK(last_delivery().event == 5, "the selection event is SET_SELECTION_CONTEXT_RESULT (5)");
    CHECK(last_delivery().param == 0, "a stored context reports CELL_OK");
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeGetContentsId2,
                     contents_id)) == NOT_FOUND,
          "a stored context with no resolved track is still NOT_FOUND_FOUND");

    /* ---- Finalize2 ------------------------------------------------------- */
    const size_t before_finalize = deliveries();
    CHECK(low32(call(ctx, hle::hle_cellMusicDecodeUtility_cellMusicDecodeFinalize2)) == 0,
          "Finalize2 -> CELL_OK");
    CHECK(deliveries() == before_finalize + 1, "Finalize2 queued a delivery");
    CHECK(last_delivery().event == 2, "the finalize event is FINALIZE_RESULT (2)");
    CHECK(last_delivery().param == 0, "FINALIZE_RESULT carries CELL_OK");

    /* ---- registration names: the module string the imports carry --------- */
    CHECK(test_registry().count("cellMusicDecodeUtility::cellMusicDecodeRead2") == 1,
          "Read2 is registered under cellMusicDecodeUtility");
    CHECK(test_registry().count("cellMusicDecodeUtility::cellMusicDecodeGetContentsId2") == 1,
          "GetContentsId2 too");

    std::printf("musicdecode_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
