/* ps3base -- cellUserInfo must not write past the caller buffer.
 *
 * Two constants here were far larger than the console values: USERNAME_SIZE was
 * 128 against the real 64, and USER_MAX was 64 against the real 16. That made
 * write_userstat memset 128 bytes into a 64-byte name field, and the list loop
 * write 256 bytes into a 64-byte array -- 64 and 192 bytes past what the caller
 * allocated.
 *
 * cellUserInfo is cited zero times in the lifted tree, so neither overflow could
 * ever have been seen at runtime. This test is the only thing that will notice.
 *
 * It pins the sizes the console documents (RPCS3 cellUserInfo.h, read-only
 * reference): CELL_USERINFO_USER_MAX = 16, CELL_USERINFO_USERNAME_SIZE = 64.
 */
#include "runtime/hle.h"

/* The registry is fifteen lines in ppu_runtime.cpp, and linking that TU drags
 * in the dispatch table and everything it references. Define it here instead
 * (cellfiber_contract does the same) and include the handler source directly,
 * so this test exercises the real handler rather than a copy of it. */
#include <map>
#include <string>
namespace hle {
namespace {
std::map<std::string, Fn>& registry() { static std::map<std::string, Fn> r; return r; }
}
Reg::Reg(const char* module, const char* name, Fn fn) {
    registry()[std::string(module) + "::" + name] = fn;
}
Fn find(const char* module, const char* name) {
    auto it = registry().find(std::string(module) + "::" + name);
    return it == registry().end() ? nullptr : it->second;
}
}

#include "hle/cellUserInfo.cpp"
#include "runtime/memory.h"
#include "ppu/ops.h"

#include <cstdio>
#include <cstring>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool ok, const char* what) {
    g_checks++;
    if (!ok) {
        std::fputs("FAIL: ", stderr);
        std::fputs(what, stderr);
        std::fputc(0x0a, stderr);
        g_failures++;
    }
}

/* The console sizes, written out rather than taken from the handler: a test that
 * reads the constant it is checking cannot catch the constant being wrong. */
constexpr uint32_t USER_MAX = 16;
constexpr uint32_t USERNAME_SIZE = 64;
constexpr uint32_t STAT_SIZE = 4 + USERNAME_SIZE;      /* u32 id + char name[] */
constexpr uint32_t LIST_SIZE = USER_MAX * 4;           /* u32 userId[]        */

/* A canary region: the handler gets exactly the documented size, and everything
 * after it must stay untouched. */
constexpr uint32_t CANARY = 0x5a;
constexpr uint32_t GUARD = 256;
uint32_t g_next = 0x1000;

struct Buf {
    uint32_t ea;
    uint32_t size;
};

Buf alloc(uint32_t size) {
    /* Guest memory is a flat mapping; take a scratch address well clear of the
     * images and fill the tail with the canary. */
    const uint32_t ea = g_next;
    g_next += (size + GUARD + 0xf) & ~0xf;
    for (uint32_t i = 0; i < size + GUARD; i++) vm::ptr(ea + i)[0] = 0;
    for (uint32_t i = size; i < size + GUARD; i++) vm::ptr(ea + i)[0] = static_cast<uint8_t>(CANARY);
    return {ea, size};
}

bool canary_intact(const Buf& b) {
    for (uint32_t i = b.size; i < b.size + GUARD; i++)
        if (vm::ptr(b.ea + i)[0] != CANARY) return false;
    return true;
}

}  // namespace

int main() {
    /* The handlers range-guard their writes with vm::range_mapped, and
     * range_mapped consults g_pagemap, not g_base: a buffer that is only
     * written through g_base is unmapped as far as the guard can tell, so the
     * handler refuses it and the test fails on a check the guard was right to
     * make. vm::init + vm::map commit the range AND mark its pages mapped --
     * the same path the loader uses for the title's segments, and the same one
     * lwmutex_hle.cpp uses for the same reason. */
    if (!vm::init()) { std::fputs("FAIL: vm::init\n", stderr); return 1; }
    if (!vm::map(0x1000, 0x100000)) { std::fputs("FAIL: vm::map\n", stderr); return 1; }
    uint8_t* base = vm::g_base;
    check(base != nullptr, "guest memory reserved");
    uint32_t next = 0x1000;
    /* 1. The list buffer: the handler writes USER_MAX ids, no more. */
    {
        Buf list = alloc(LIST_SIZE);
        Buf num = alloc(4);
        Buf cur = alloc(4);
        vm::write32(num.ea, 0);
        ppu::Context ctx{};
        ctx.gpr[3] = num.ea;
        ctx.gpr[4] = list.ea;
        ctx.gpr[5] = cur.ea;
        auto fn = hle::find("cellUserInfo", "cellUserInfoGetList");
        check(fn != nullptr, "cellUserInfoGetList is registered");
        if (fn) {
            fn(ctx, base);
            check(canary_intact(list), "GetList writes no more than USER_MAX ids (64 bytes)");
            check(vm::read32(num.ea) == 1, "GetList reports one user");
        }
    }

    /* 2. The stat buffer: u32 id + 64-byte name, no more. */
    {
        Buf stat = alloc(STAT_SIZE);
        ppu::Context ctx{};
        ctx.gpr[3] = 1;
        ctx.gpr[4] = stat.ea;
        auto fn = hle::find("cellUserInfo", "cellUserInfoGetStat");
        check(fn != nullptr, "cellUserInfoGetStat is registered");
        if (fn) {
            fn(ctx, base);
            check(canary_intact(stat), "GetStat writes no more than 68 bytes");
            check(vm::read32(stat.ea) == 1, "GetStat writes the id");
        }
    }

    /* 3. An id past USER_MAX is refused, not silently accepted. */
    {
        Buf stat = alloc(STAT_SIZE);
        ppu::Context ctx{};
        ctx.gpr[3] = USER_MAX + 1;
        ctx.gpr[4] = stat.ea;
        auto fn = hle::find("cellUserInfo", "cellUserInfoGetStat");
        if (fn) {
            fn(ctx, base);
            check(static_cast<uint32_t>(ctx.gpr[3]) != 0, "GetStat refuses an id past USER_MAX");
        }
    }

    /* 4. A non-null but UNMAPPED pointer must be refused, not written through.
     *
     * Both of these faulted before the fix: `current` was only null-checked on
     * the early path, and `list_num` was never range-checked at all. The address
     * is deliberately far outside the guest window, so range_mapped says no. */
    const uint32_t unmapped = 0xFFFFFFF0u;
    check(!vm::range_mapped(unmapped, 4), "the test's unmapped address is really unmapped");
    {
        ppu::Context ctx{};
        ctx.gpr[3] = 0;              /* list_num == 0: the early path */
        ctx.gpr[4] = 0;
        ctx.gpr[5] = unmapped;       /* current: non-null, unmapped */
        auto fn = hle::find("cellUserInfo", "cellUserInfoGetList");
        if (fn) {
            fn(ctx, base);
            check(static_cast<uint32_t>(ctx.gpr[3]) != 0, "GetList refuses an unmapped `current` on the early path");
        }
    }
    {
        Buf num = alloc(4);
        Buf list = alloc(LIST_SIZE);
        ppu::Context ctx{};
        ctx.gpr[3] = unmapped;       /* list_num: non-null, unmapped */
        ctx.gpr[4] = list.ea;
        ctx.gpr[5] = num.ea;
        auto fn = hle::find("cellUserInfo", "cellUserInfoGetList");
        if (fn) {
            fn(ctx, base);
            check(static_cast<uint32_t>(ctx.gpr[3]) != 0, "GetList refuses an unmapped `list_num`");
        }
    }

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}