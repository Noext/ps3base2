/* ps3base -- cellVdec's codec contract, driven through the handlers themselves.
 *
 * Two defects are pinned here, both from docs/conformite/01-ecarts.md (O2 and O3):
 *
 *   O2  this runtime decodes MPEG-2 only, but the handler answered
 *       CELL_VDEC_ERROR_ARG -- the module's own "your argument is wrong" -- for AVC,
 *       MPEG-4, VC-1, DivX, JVT, DivX3.11, MVC and MVC2, after writing attr[0] = 0.
 *       A title passing a legal codec was told it had passed an illegal one, and it
 *       was handed a half-written CellVdecAttr. The honest answer for a codec the
 *       console accepts and we do not is CELL_ENOSYS, with the codec named in the log
 *       and the caller's structure untouched.
 *
 *   O3  libsmvd2.sprx was forced to HLE (g_smvd2_override) while no `libsmvd2` export
 *       is registered anywhere in the tree, so loading the PRX was suppressed and every
 *       import resolved to the unresolved branch and r3 = 0x8001003F.
 *
 * The test includes the handler file rather than restating its arithmetic: an earlier
 * version of another vdec test restated the code and passed with the bug reintroduced.
 * What it stubs is the dispatcher (the Reg/ModuleOverride maps, as refusal_handlers.cpp
 * does) and the guest-thread spawn, which this file must never reach -- both abort
 * loudly if they are called, so a test that drifts into the decoding path fails instead
 * of passing on a stub.
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../runtime/src/hle/cellVdec.cpp"

namespace {
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
std::map<std::string, bool (*)()>& test_overrides() {
    static std::map<std::string, bool (*)()> m;
    return m;
}
/* The dump taps (GOWA_VDEC_DUMP) are a debug facility registered in this file; they are
 * never called by the handlers under test, so the registry is a stand-in here. */
std::map<std::string, hle::Tap>& test_taps() {
    static std::map<std::string, hle::Tap> m;
    return m;
}
}  // namespace

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
TapReg::TapReg(const char* module, const char* name, Tap tap) {
    test_taps()[std::string(module) + "::" + name] = tap;
}
ModuleOverride::ModuleOverride(const char* file, bool (*active)()) { test_overrides()[file] = active; }
bool module_overridden(const std::string& file) {
    auto it = test_overrides().find(file);
    return it != test_overrides().end() && it->second();
}
void call_guest(ppu::Context&, uint32_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t) {
    std::fprintf(stderr, "[FAIL] call_guest reached: this test drives no decoding path\n");
    std::abort();
}
}  // namespace hle

namespace guest {
std::shared_ptr<Thread> spawn_host(const std::string&, int32_t, uint32_t, uint32_t, std::function<void(Thread&)>) {
    std::fprintf(stderr, "[FAIL] spawn_host reached: this test drives no decoding path\n");
    std::abort();
}
void join_host(const std::shared_ptr<Thread>&) {
    std::fprintf(stderr, "[FAIL] join_host reached: this test drives no decoding path\n");
    std::abort();
}
}  // namespace guest

namespace {

int g_checks = 0;
int g_fails = 0;

void check(bool ok, const char* what) {
    g_checks++;
    if (!ok) {
        g_fails++;
        std::fprintf(stderr, "[FAIL] %s\n", what);
    }
}

constexpr uint32_t kEnosys = 0x80010003u;
constexpr uint32_t kErrorArg = 0x80610101u;

/* The 16 bytes cellVdecQueryAttr must hand back for MPEG-2, from vdec_codec.h. */
void expected_attr(uint8_t* e) {
    vdec_codec::write_attr(e);
}

uint32_t be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

struct Guest {
    uint32_t type = 0;    /* CellVdecType: codecType, profileLevel (both be32) */
    uint32_t type_ex = 0; /* CellVdecTypeEx: + codecSpecificInfo */
    uint32_t attr = 0;
    uint32_t res = 0;
    uint32_t cb = 0;
    uint32_t handle = 0;
};

void put32(uint32_t ea, uint32_t v) {
    uint8_t* p = vm::ptr(ea);
    p[0] = uint8_t(v >> 24);
    p[1] = uint8_t(v >> 16);
    p[2] = uint8_t(v >> 8);
    p[3] = uint8_t(v);
}

void set_type(const Guest& g, uint32_t codec, uint32_t level) {
    put32(g.type, codec);
    put32(g.type + 4, level);
    put32(g.type_ex, codec);
    put32(g.type_ex + 4, level);
    put32(g.type_ex + 8, 0);
}

uint32_t call(const char* name, ppu::Context& ctx, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    auto it = test_registry().find(std::string("libvdec::") + name);
    if (it == test_registry().end()) return 0xFFFFFFFFu;
    ctx.gpr[3] = a0;
    ctx.gpr[4] = a1;
    ctx.gpr[5] = a2;
    ctx.gpr[6] = a3;
    it->second(ctx, nullptr);
    return static_cast<uint32_t>(ctx.gpr[3]);
}

bool untouched(uint32_t ea, uint32_t n) {
    const uint8_t* p = vm::ptr(ea);
    for (uint32_t i = 0; i < n; i++)
        if (p[i] != 0xEE) return false;
    return true;
}

void poison(uint32_t ea, uint32_t n) { std::memset(vm::ptr(ea), 0xEE, n); }

/* Every codec type the console accepts and this runtime does not decode. The values
 * are CellVdecCodecType (cellVdec.h:16-28); 4, 6, 8, 10 and 12 are deliberately absent
 * from that enum and belong in the invalid list below. */
struct Refused {
    uint32_t codec;
    const char* name;
};
const Refused kRefused[] = {
    {vdec_codec::AVC, "avc"},
    {vdec_codec::MPEG4, "mpeg4"},
    {vdec_codec::VC1, "vc1"},
    {vdec_codec::DIVX, "divx"},
    {vdec_codec::JVT, "jvt"},
    {vdec_codec::DIVX3_11, "divx3.11"},
    {vdec_codec::MVC, "mvc"},
    {vdec_codec::MVC2, "mvc2"},
};

/* Type values the console itself rejects: check_codec_type (RPCS3 cellVdec.cpp:1214)
 * accepts <= 2, or an odd value below 14. */
const uint32_t kInvalid[] = {4, 6, 8, 10, 12, 14, 15, 0xFFFFFFFFu};

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }
    ppu::Context ctx;
    Guest g;
    g.type = vm::alloc(vm::Region::Stack, 0x10, 0x10);
    g.type_ex = vm::alloc(vm::Region::Stack, 0x10, 0x10);
    g.attr = vm::alloc(vm::Region::Stack, 0x20, 0x10);
    g.res = vm::alloc(vm::Region::Stack, 0x20, 0x10);
    g.cb = vm::alloc(vm::Region::Stack, 0x10, 0x10);
    g.handle = vm::alloc(vm::Region::Stack, 0x10, 0x10);
    check(g.type && g.type_ex && g.attr && g.res && g.cb && g.handle, "guest memory allocated");

    uint8_t want[vdec_codec::kAttrBytes];
    expected_attr(want);
    /* Literals, not only the function under test: with expected_attr alone,
     * changing kCmdDepth from 4 to 8 passed 79/79 (audit/mutations-tests.md). */
    /* cmdDepth is a u8 at 4, the two version words are be32 at 8 and 12. */
    check(want[4] == 4 && want[5] == 0 && want[6] == 0 && want[7] == 0,
          "CellVdecAttr.cmdDepth is the u8 4 at offset 4, zero-padded");
    check(be32(want + 0x08) == 0x04890000u, "CellVdecAttr.decoderVerUpper is 0x04890000");
    check(be32(want + 0x0C) == 0x00020000u, "CellVdecAttr.decoderVerLower is 0x00020000");

    /* --- MPEG-2: the four levels the console accepts, the whole attribute written --- */
    for (uint32_t level = vdec_codec::MP_LL; level <= vdec_codec::MP_HL; level++) {
        set_type(g, vdec_codec::MPEG2, level);
        poison(g.attr, 0x20);
        const uint32_t r = call("cellVdecQueryAttr", ctx, g.type, g.attr, 0, 0);
        check(r == 0, "MPEG-2 level LL..HL answers CELL_OK");
        check(std::memcmp(vm::ptr(g.attr), want, sizeof want) == 0,
              "MPEG-2 writes all 16 bytes of CellVdecAttr");
    }

    /* The four levels are distinct objects: level 4 is one past MP_HL and the console
     * refuses it (get_internal_profile_level<mpeg2>, RPCS3 cellVdec.cpp:826-848). */
    {
        set_type(g, vdec_codec::MPEG2, 4);
        poison(g.attr, 0x20);
        const uint32_t r = call("cellVdecQueryAttr", ctx, g.type, g.attr, 0, 0);
        check(r == kErrorArg, "MPEG-2 level 4 is CELL_VDEC_ERROR_ARG");
        check(be32(vm::ptr(g.attr)) == 0, "and the reference's memSize = 0 came first");
        check(untouched(g.attr + 4, 12), "with the rest of the attribute left alone");
    }
    {
        set_type(g, vdec_codec::MPEG2, 0xFFFFFFFFu);
        poison(g.attr, 0x20);
        check(call("cellVdecQueryAttr", ctx, g.type, g.attr, 0, 0) == kErrorArg,
              "MPEG-2 level 0xFFFFFFFF is CELL_VDEC_ERROR_ARG");
        check(be32(vm::ptr(g.attr)) == 0, "memSize = 0 on that refusal too");
    }

    /* --- the codecs this runtime does not decode: CELL_ENOSYS, nothing written ------- */
    for (const Refused& c : kRefused) {
        set_type(g, c.codec, 0);
        poison(g.attr, 0x20);
        const uint32_t r = call("cellVdecQueryAttr", ctx, g.type, g.attr, 0, 0);
        g_checks++;
        if (r != kEnosys) {
            g_fails++;
            std::fprintf(stderr, "[FAIL] codec %u (%s) answered 0x%08x, not CELL_ENOSYS\n", c.codec,
                         c.name, r);
        }
        check(untouched(g.attr, 0x20), "and writes nothing into the caller's CellVdecAttr");
        check(std::strcmp(vdec_codec::name(c.codec), "unknown") != 0,
              "the refusal names the codec");
    }

    /* --- type values the console rejects: the reference's ARG, memSize = 0 ---------- */
    for (uint32_t codec : kInvalid) {
        set_type(g, codec, 0);
        poison(g.attr, 0x20);
        const uint32_t r = call("cellVdecQueryAttr", ctx, g.type, g.attr, 0, 0);
        check(r == kErrorArg, "a type value outside check_codec_type is CELL_VDEC_ERROR_ARG");
        check(be32(vm::ptr(g.attr)) == 0, "and only memSize = 0 was written");
        check(untouched(g.attr + 4, 12), "the tail of the attribute is untouched");
    }

    /* --- the Ex variant answers the same way --------------------------------------- */
    {
        set_type(g, vdec_codec::AVC, 30);
        poison(g.attr, 0x20);
        check(call("cellVdecQueryAttrEx", ctx, g.type_ex, g.attr, 0, 0) == kEnosys,
              "cellVdecQueryAttrEx refuses AVC by name as well");
        check(untouched(g.attr, 0x20), "and leaves the attribute alone");
        set_type(g, vdec_codec::MPEG2, 0);
        poison(g.attr, 0x20);
        check(call("cellVdecQueryAttrEx", ctx, g.type_ex, g.attr, 0, 0) == 0,
              "cellVdecQueryAttrEx still answers CELL_OK for MPEG-2");
        check(std::memcmp(vm::ptr(g.attr), want, sizeof want) == 0,
              "and writes the same 16 bytes");
    }

    /* --- null arguments keep the reference's order -------------------------------- */
    check(call("cellVdecQueryAttr", ctx, 0, g.attr, 0, 0) == kErrorArg, "null type -> ARG");
    set_type(g, vdec_codec::MPEG2, 0);
    check(call("cellVdecQueryAttr", ctx, g.type, 0, 0, 0) == kErrorArg, "null attr -> ARG");
    set_type(g, vdec_codec::AVC, 0);
    check(call("cellVdecQueryAttr", ctx, g.type, 0, 0, 0) == kErrorArg,
          "null attr comes before the codec: even AVC is ARG there");

    /* --- Open: a legal codec we do not decode must not hand out a handle ----------- */
    {
        const uint32_t before = static_cast<uint32_t>(hle::g_decoders.size());
        poison(g.res, 0x20);
        put32(g.res, 0x40000000u); /* memAddr */
        put32(g.res + 4, vdec_codec::kMemSize);
        put32(g.res + 8, 0x400); /* priority, inside the console's range */
        put32(g.cb, 0);          /* cbFunc: not reached -- the codec is refused first */
        put32(g.cb + 4, 0);
        poison(g.handle, 0x10);

        set_type(g, vdec_codec::AVC, 30);
        const uint32_t r = call("cellVdecOpen", ctx, g.type, g.res, g.cb, g.handle);
        check(r == kEnosys, "cellVdecOpen refuses AVC with CELL_ENOSYS");
        check(untouched(g.handle, 4), "and writes no handle");
        check(hle::g_decoders.size() == before, "and creates no decoder context");

        set_type(g, vdec_codec::MPEG2, 0);
        check(call("cellVdecOpen", ctx, g.type, 0, g.cb, g.handle) == kErrorArg,
              "a null res is still CELL_VDEC_ERROR_ARG");

        set_type(g, 4, 0);
        const uint32_t r2 = call("cellVdecOpen", ctx, g.type, g.res, g.cb, g.handle);
        check(r2 == kErrorArg, "an illegal type value is CELL_VDEC_ERROR_ARG on Open");
        check(untouched(g.handle, 4), "with no handle written either");
        check(hle::g_decoders.size() == before, "and still no context");
    }

    /* --- O3: libsmvd2 is not forced to HLE, and there is no libsmvd2 HLE to justify it.
     * The override was neutralised once (d59122e4's predecessor) and is now DELETED:
     * an object whose predicate always answers false is dead code. The property this
     * check pins is therefore the absence of the key, which is stronger than the
     * identity test that was needed while the object existed. */
    const auto& ovs = test_overrides();
    const auto smvd2 = ovs.find("libsmvd2.sprx");
    check(ovs.count("libvdec.sprx") == 1,
          "libvdec.sprx still is forced to HLE: this file does implement it");
    /* The object is gone entirely (NOT neutralised): an override whose predicate is
     * always false is dead code, so the key must be ABSENT. That is a stronger
     * property than the identity check the previous commit needed. */
    check(smvd2 == ovs.end() && !hle::module_overridden("libsmvd2.sprx"),
          "libsmvd2.sprx has no override at all: the lifted PRX serves it");
    {
        int smvd2_hle = 0;
        for (const auto& kv : test_registry())
            if (kv.first.rfind("libsmvd2::", 0) == 0) smvd2_hle++;
        check(smvd2_hle == 0, "and no libsmvd2 export is registered, which is why the override must answer false");
    }

    if (g_fails) {
        std::printf("FAILED %d of %d checks\n", g_fails, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}
