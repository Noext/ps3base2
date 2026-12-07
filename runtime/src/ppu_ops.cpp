#include <immintrin.h>
#include "ppu/ops.h"
#include "runtime/codewatch.h"
#include "runtime/image.h"
#include "runtime/log.h"
#include "runtime/memory.h"
#include "runtime/reservation.h"
#include "runtime/thread.h"

#include <atomic>
#include <cmath>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "runtime/host.h"

namespace ppu {

void trap(Context& ctx, uint8_t* base, uint32_t pc) {
    std::fprintf(stderr, "[ppu] trap at 0x%08x\n", pc);
    std::abort();
}

void unimplemented(Context& ctx, uint8_t* base, uint32_t pc, uint32_t word) {
    std::fprintf(stderr, "[ppu] unimplemented instruction 0x%08x at 0x%08x\n", word, pc);
    std::abort();
}

namespace {

uint64_t host_ticks() {
    static const double scale = [] {
        return 80000000.0 / static_cast<double>(host::qpf());
    }();
    return static_cast<uint64_t>(static_cast<double>(host::qpc()) * scale);
}

struct Turbo {
    double factor = 1.0;
    uint64_t start = 0;
    uint64_t until = 0;
};

const Turbo& turbo() {
    static const Turbo t = [] {
        Turbo t;
        t.start = host_ticks();
        if (const char* e = std::getenv("GOWA_TURBO")) {
            t.factor = std::atof(e);
            const char* at = std::strchr(e, '@');
            t.until = static_cast<uint64_t>((at ? std::atof(at + 1) : 1e6) * 80000000.0);
            if (t.factor < 1.0) t.factor = 1.0;
        }
        return t;
    }();
    return t;
}

}

uint64_t timebase() {
    const Turbo& t = turbo();
    uint64_t raw = host_ticks();
    if (t.factor == 1.0) return raw;
    uint64_t rel = raw - t.start;
    if (rel < t.until) return t.start + static_cast<uint64_t>(rel * t.factor);
    return t.start + static_cast<uint64_t>(t.until * t.factor) + (rel - t.until);
}

double time_scale() {
    const Turbo& t = turbo();
    if (t.factor == 1.0) return 1.0;
    return host_ticks() - t.start < t.until ? t.factor : 1.0;
}

namespace {

/* A reservation is the whole 128-byte line, as on Cell: lwarx at line+0x10
 * reserves line+0x00..line+0x7f, and ANY agent that writes the line in between
 * cancels it -- a PPU store, an SPU put, or a host write straight into the
 * mapping.
 *
 * The version counter alone cannot see the last of those: 81 sites in this tree
 * write vm::ptr directly (runtime/src/loader.cpp:80, the HLE handlers, the RSX
 * uploader) and never reach rsv::, so no version bump happens. The snapshot is
 * therefore the full line and commit_if compares it byte for byte against what
 * the line holds now, which is what makes a bypass write visible. RPCS3 does the
 * same thing in ppu_store_reservation: it rejects the store when
 * \`old_data != data\` OR the version moved. */
void reserve(Context& ctx, uint8_t* base, uint32_t line) {
    auto& ver = rsv::version(line);
    for (;;) {
        uint64_t v1 = ver.load(std::memory_order_acquire);
        if (v1 & 64) {
            _mm_pause();
            continue;
        }
        std::memcpy(ctx.rdata, base + line, 128);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (ver.load(std::memory_order_acquire) == v1) {
            ctx.rtime = v1;
            return;
        }
    }
}

}

uint32_t lwarx(Context& ctx, uint8_t* base, uint32_t ea) {
    reserve(ctx, base, ea & ~127u);
    ctx.raddr = ea | 1;
    uint32_t v;
    std::memcpy(&v, ctx.rdata + (ea & 127u), 4);
    return __builtin_bswap32(v);
}

uint64_t ldarx(Context& ctx, uint8_t* base, uint32_t ea) {
    reserve(ctx, base, ea & ~127u);
    ctx.raddr = ea | 1;
    uint64_t v;
    std::memcpy(&v, ctx.rdata + (ea & 127u), 8);
    return __builtin_bswap64(v);
}

namespace {

bool store_conditional(Context& ctx, uint8_t* base, uint32_t ea, const void* bytes, uint32_t size) {
    /* The store may target any word of the reserved line, but it must not cross
     * the line and it must land inside the line that was reserved. */
    const uint32_t line = ea & ~127u;
    const uint32_t off = ea & 127u;
    if (!(ctx.raddr & 1) || ((ctx.raddr & ~127u) != line) || off + size > 128) {
        ctx.raddr = 0;
        return false;
    }
    ctx.raddr = 0;
    uint8_t data[128];
    std::memcpy(data, ctx.rdata, 128);
    std::memcpy(data + off, bytes, size);
    /* expected is the full line as it was at lwarx; commit_if fails if anything
     * wrote any byte of it since, including a write that never touched rsv::. */
    const bool committed = rsv::commit_if(line, ctx.rtime, ctx.rdata, data, 0, 128, false,
                                      size == 8 ? "stdcx" : "stwcx", off, size);
    /* GOWA_STWCX_STATS=1: how often a conditional store loses its reservation. The main loop
     * runs three lwarx/stwcx pairs back to back (docs/perf/0096); if they retry often the cost
     * is contention rather than the fences, and that changes what to fix. Counts only. */
    static const bool stwcx_stats = std::getenv("GOWA_STWCX_STATS") != nullptr;
    if (stwcx_stats) {
        static std::atomic<uint64_t> c_ok{0}, c_fail{0};
        (committed ? c_ok : c_fail).fetch_add(1, std::memory_order_relaxed);
        const uint64_t n = c_ok.load() + c_fail.load();
        if ((n % 200000) == 0)
            LOG_INFO("stwcx", "%llu ok, %llu retried",
                     (unsigned long long)c_ok.load(), (unsigned long long)c_fail.load());
    }
    return committed;
}

}

bool stwcx(Context& ctx, uint8_t* base, uint32_t ea, uint32_t value) {
    uint32_t be = __builtin_bswap32(value);
    return store_conditional(ctx, base, ea, &be, 4);
}

bool stdcx(Context& ctx, uint8_t* base, uint32_t ea, uint64_t value) {
    uint64_t be = __builtin_bswap64(value);
    return store_conditional(ctx, base, ea, &be, 8);
}

/* dcbz zero-fills 128 bytes, so it can erase a node but cannot place a text
 * word. It is reported anyway: a dcbz on the watched line explains a field
 * that went to zero, and the cost is one atomic load. */
std::atomic<uint64_t> g_dcbz_on_line{0};
void notify_store(uint8_t* base, uint32_t ea, uint32_t size) {
    (void)base;
    if (cw::g_block_on.load(std::memory_order_relaxed)) {
        static const uint8_t zero[128] = {};
        cw::block_store(ea, size, zero, "ppu::dcbz");
    }
    if (!cw::g_on.load(std::memory_order_relaxed)) return;
    const uint32_t line = cw::g_line.load(std::memory_order_relaxed);
    if (line != 0xFFFFFFFFu && ((ea & ~127u) == line || ((ea + size - 1) & ~127u) == line)) {
        cw::Context c{};
        if (cw::current_context) c = cw::current_context();
        g_dcbz_on_line.fetch_add(1);
        LOG_WARN("codewatch", "dcbz (zero fill) of 0x%08x..0x%08x reached the watched line (guest lr 0x%08x) thread %s",
                 ea, ea + size - 1, c.lr, c.thread ? c.thread : host::thread_name().c_str());
    }
}

/* hook_flags is generated per image by recomp/ppu/codegen.py into table.cpp. */
uint8_t* hook_flag_for(uint32_t addr) {
    for (uint32_t i = 0; i < image::image_count; i++) {
        const image::ImageEntry& im = image::images[i];
        if (addr >= im.text_lo && addr < im.text_hi) {
            const uint32_t idx = (addr - im.text_lo) >> 2;
            if (idx >= (im.text_hi - im.text_lo + 3) / 4) {
                /* Diagnose the out-of-range index once rather than aborting blind. */
                static int n = 0;
                if (n++ < 3)
                    std::fprintf(stderr, "[flagrange] addr=0x%08x image=%s idx=0x%x size=0x%x\n", addr,
                                 im.name, idx, (im.text_hi - im.text_lo + 3) / 4);
                return nullptr;
            }
            return &hook_flags[i][idx];
        }
    }
    return nullptr;
}
void (*hook_impl)(Context& ctx, uint8_t* base, uint32_t addr, BodyFn fn) = nullptr;
bool (*hook_inline_impl)(Context& ctx, uint8_t* base, uint32_t addr) = nullptr;

void hook_call(Context& ctx, uint8_t* base, uint32_t addr, BodyFn fn) {
    if (hook_impl) hook_impl(ctx, base, addr, fn);
    else fn(ctx, base);
}

bool hook_inline(Context& ctx, uint8_t* base, uint32_t addr) {
    if (!hook_inline_impl) {
        /* The lifted code tests the flag first, so reaching this points at an armed
         * site whose dispatch pointer was never installed. Returning false silently is
         * what kept four game patches dead for whole rounds: the flag was set, the call
         * was swallowed, and no log named it. Say it once, loudly. */
        static int n = 0;
        if (n++ < 3)
            std::fprintf(stderr,
                         "[hookinline] armed site 0x%08x called but hook_inline_impl is null "
                         "-- call swallowed (dispatch pointer never installed)\n",
                         addr);
        return false;
    }
    return hook_inline_impl(ctx, base, addr);
}

double fres(double x) {
    if (std::isnan(x)) return u2f(f2u(x) | 0x0008000000000000ull);
    return static_cast<double>(static_cast<float>(1.0 / x));
}

double frsqrte(double x) {
    if (std::isnan(x)) return u2f(f2u(x) | 0x0008000000000000ull);
    if (x == 0.0) return std::signbit(x) ? -HUGE_VAL : HUGE_VAL;
    if (x < 0.0) return u2f(0x7FF8000000000000ull);
    return 1.0 / std::sqrt(x);
}
float vrefp(float x) { return 1.0f / x; }

uint32_t vlogefp(uint32_t x, bool nj) {
    uint32_t e = (x >> 23) & 0xFF, m = x & 0x7FFFFF;
    if (e == 0xFF) return m ? x | 0x400000 : (x >> 31) ? 0x7FC00000u : x;
    if (e == 0 && (nj || m == 0)) return 0xFF800000u;
    if (x >> 31) return 0x7FC00000u;
    float r = std::log2(std::bit_cast<float>(x));
    return std::bit_cast<uint32_t>(r);
}

uint32_t vexptefp(uint32_t x, bool nj) {
    uint32_t e = (x >> 23) & 0xFF, m = x & 0x7FFFFF;
    if (e == 0xFF) return m ? x | 0x400000 : (x >> 31) ? 0u : x;
    float v = std::bit_cast<float>(x);
    if (nj && e == 0) v = 0.0f;
    float r = std::exp2(v);
    uint32_t b = std::bit_cast<uint32_t>(r);
    if (nj && ((b >> 23) & 0xFF) == 0) b &= 0x80000000u;
    return b;
}
float vrsqrtefp(float x) { return 1.0f / std::sqrt(x); }

}
