#include "runtime/reservation.h"
#include "runtime/codewatch.h"
#include "runtime/host.h"
#include "runtime/memory.h"
#include "runtime/merge_bytes.h"

#include "runtime/log.h"

#include <algorithm>
#include <chrono>
#include <immintrin.h>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <string>
#include <vector>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
/* Windows-only: inside the guard, because an LTO link reads this directive
 * from the bitcode on Linux too and fails on a library that does not exist
 * there (measured with ld.lld: "unable to find library ... Synchronization.lib"). */
#pragma comment(lib, "Synchronization.lib")
#endif

namespace rsv {

/* GOWA_STORE_PROBE=1: count store_range calls, so the cost attributed to this
 * function can be divided by a measured call count instead of extrapolated from
 * stack samples. The doc comment inside store_range says 8 to 27 million calls
 * per second "measured on the in-game run"; this makes that number a reading
 * rather than a recollection.
 *
 * One relaxed fetch_add per store. On x86 that is a lock xadd, roughly 10-20
 * cycles, so at 20 million stores/s it costs 7 to 13 % of a 3 GHz core. The
 * count is therefore a slight under-measurement of the work the probe itself
 * adds on top -- which is the direction that matters: a real store count cannot
 * be higher than what this reports, and the cost per call computed from it
 * (CPU time / calls) is an upper bound on the true cost. */
const bool g_store_probe = [] {
    const char* e = std::getenv("GOWA_STORE_PROBE");
    return e && *e && std::string(e) != "0";
}();
std::atomic<uint64_t> g_store_calls{0};
uint64_t store_calls() { return g_store_calls.load(std::memory_order_relaxed); }

/* storefast: the fast path below takes the 64 mark on a line with a CAS and
 * copies without the group lock, so it saves the lock (35 cycles measured) and
 * the memcmp (18) on every aligned 4/8/16-byte store that stays inside one
 * line. GOWA_RSV_FAST=0 turns it off and restores the previous path exactly.
 *
 * The counters are the instrument that says whether the hypothesis holds: a
 * fast hit only happens when the line is unmarked and the CAS wins, and on this
 * title the SPURS kernels hold reservations on their own pages, so "hits" may
 * well stay near zero. They are reported as one line, at most every three
 * seconds, because a log line per store would cost more than the lock it
 * measures.
 *
 * The bump is a load and a store, not an atomic fetch_add: a lock xadd costs
 * 10-20 cycles by itself (see the note on GOWA_STORE_PROBE above), a third of
 * what this path saves, and a diagnostic counter may lose a bump when two
 * threads store in the same nanosecond -- the reading stays right to within the
 * number of simultaneous writers. */
const bool g_rsv_fast = [] {
    const char* e = std::getenv("GOWA_RSV_FAST");
    return !(e && std::string(e) == "0");
}();

namespace {

std::atomic<uint64_t> g_fast_calls{0}, g_fast_hits{0}, g_fast_bytes{0};
/* storefast2: how often a slow-path mark had to retry because the line was
 * already marked (a lock-free writer in flight) or because the version moved
 * between our load and our CAS. Relaxed load/store, like the counters above. */
std::atomic<uint64_t> g_mark_cas_fail{0};
inline void mark_cas_fail() {
    g_mark_cas_fail.store(g_mark_cas_fail.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
}
std::atomic<int64_t> g_fast_logged_us{0};

inline void fast_count(std::atomic<uint64_t>& c, uint64_t add) {
    c.store(c.load(std::memory_order_relaxed) + add, std::memory_order_relaxed);
}

void fast_report() {
    const int64_t now = std::chrono::duration_cast<std::chrono::microseconds>(
                            std::chrono::steady_clock::now().time_since_epoch())
                            .count();
    if (now - g_fast_logged_us.load(std::memory_order_relaxed) < 3000000) return;
    g_fast_logged_us.store(now, std::memory_order_relaxed);
    const uint64_t hits = g_fast_hits.load(std::memory_order_relaxed);
    const uint64_t calls = g_fast_calls.load(std::memory_order_relaxed);
    LOG_INFO("rsvfast", "rsvfast: hits=%llu slow=%llu mark_cas_fail=%llu bytes=%llu",
             static_cast<unsigned long long>(hits),
             static_cast<unsigned long long>(calls - hits),
             static_cast<unsigned long long>(g_mark_cas_fail.load(std::memory_order_relaxed)),
             static_cast<unsigned long long>(g_fast_bytes.load(std::memory_order_relaxed)));
}

}  // namespace

std::atomic<uint32_t> g_watch_line{0xFFFFFFFFu};
std::atomic<uint32_t> g_watch_word{0};
std::atomic<uint32_t> g_watch_sleepers{0};

void watch_kick() {
    g_watch_word.fetch_add(1, std::memory_order_seq_cst);
    host::wake_all(&g_watch_word);
}

namespace {

constexpr uint32_t PER_GROUP = 7;
constexpr uint32_t GROUPS = 1u << 14;
constexpr uint32_t GROUP_MASK = GROUPS - 1;

struct Entry {
    std::atomic<uint64_t> ver{0};
};

struct alignas(64) Group {
    std::atomic<uint64_t> lock{0};
    Entry e[PER_GROUP];
};
static_assert(sizeof(Group) == 64);

Group g_groups[GROUPS];

Entry& entry(uint32_t addr) {
    uint32_t l = addr >> 7;
    return g_groups[(l / PER_GROUP) & GROUP_MASK].e[l % PER_GROUP];
}

struct Cursor {
    uint32_t g, s;
    explicit Cursor(uint32_t addr) : g((addr >> 7) / PER_GROUP), s((addr >> 7) % PER_GROUP) {}
    Entry& operator*() const { return g_groups[g & GROUP_MASK].e[s]; }
    void next() {
        if (++s == PER_GROUP) {
            s = 0;
            g++;
        }
    }
};

Group& group_of(Entry& e) { return *reinterpret_cast<Group*>(reinterpret_cast<uintptr_t>(&e) & ~uintptr_t(63)); }

thread_local bool t_hard_relax = false;

void spin_wait(uint32_t& n) {
    n++;
    if (n < 256) {
        _mm_pause();
    } else if (!t_hard_relax || n < 1024) {
        if ((n & 7) == 0) host::yield();
        else _mm_pause();
    } else {
        if (n == 1024) g_hard_waits.fetch_add(1, std::memory_order_relaxed);
        host::sleep_ms(1);
    }
}

void lock_group(Group& g) {
    uint32_t spins = 0;
    for (;;) {
        uint64_t z = 0;
        if (g.lock.load(std::memory_order_relaxed) == 0 && g.lock.compare_exchange_weak(z, 1, std::memory_order_acquire, std::memory_order_relaxed)) return;
        if (t_hard_relax) {
            spin_wait(spins);
        } else if (++spins < 2000) {
            _mm_pause();
        } else {
            spins = 0;
            std::this_thread::yield();
        }
    }
}

void unlock_group(Group& g) { g.lock.store(0, std::memory_order_release); }

uint64_t mark_line(Entry& e) {
    /* storefast2: the mark is claimed with a CAS, never test-then-store.
     *
     * storefast-1810 waited for the mark to clear and then did
     * v = load; store(v + 64). Between the load and the store a fast writer
     * could claim the mark itself (CAS v -> v + 64), copy, and publish v + 128;
     * the slow writer's store then landed on top with v + 64, so the mark stayed
     * armed with no writer left to clear it and every reader spun on &64 for
     * ever -- the freeze reported as flips=1. The same window let the fast
     * writer claim the mark under a slow writer that believed it owned the line,
     * i.e. two owners inside the marked section, tearing it.
     *
     * One CAS from an unmarked version closes the window: the mark is taken
     * exactly once or not at all, and nothing is ever stored over a mark we did
     * not claim. A failed CAS leaves the observed value in v; we count it and
     * retry on that value.
     *
     * With GOWA_RSV_FAST=0 there is no lock-free writer, so the mark can only
     * belong to a group-lock holder, which cannot be running here: the
     * historical test-then-store path is kept, unchanged. */
    if (!g_rsv_fast) {
        uint32_t spins = 0;
        while (e.ver.load(std::memory_order_acquire) & 64) spin_wait(spins);
        uint64_t v = e.ver.load(std::memory_order_relaxed);
        e.ver.store(v + 64, std::memory_order_relaxed);
        std::atomic_signal_fence(std::memory_order_seq_cst);
        return v;
    }
    uint32_t spins = 0;
    uint64_t v = e.ver.load(std::memory_order_acquire);
    for (;;) {
        if (!(v & 64) &&
            e.ver.compare_exchange_strong(v, v + 64, std::memory_order_acq_rel,
                                          std::memory_order_acquire)) {
            std::atomic_signal_fence(std::memory_order_seq_cst);
            return v;
        }
        mark_cas_fail();
        spin_wait(spins);
        v = e.ver.load(std::memory_order_acquire);
    }
}

uint64_t lock_line(Entry& e) {
    lock_group(group_of(e));
    return mark_line(e);
}

void unlock_line(Entry& e, uint64_t v, bool wrote) {
    e.ver.store(wrote ? v + 128 : v, std::memory_order_release);
    unlock_group(group_of(e));
}

const bool g_logged = std::getenv("GOWA_RSV_LOG") != nullptr;

}


namespace {
uint32_t trace_line() {
    static const uint32_t v = [] {
        const char* e = std::getenv("PS3BASE_RSV_LINE");
        return e ? static_cast<uint32_t>(std::strtoul(e, nullptr, 0)) : 0xFFFFFFFFu;
    }();
    return v;
}
void rlog(const char* op, uint32_t line, const char* fmt, ...) {
    if (trace_line() != line) return;
    char buf[192];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    LOG_INFO("rsvline", "%-9s line=0x%08x %s", op, line, buf);
}
}  // namespace

std::atomic<uint64_t>& version(uint32_t addr) { return entry(addr).ver; }

std::atomic<uint64_t> g_hard_waits{0};

void set_hard_relax(bool on) { t_hard_relax = on; }

uint64_t snapshot(uint32_t line, uint8_t* out) {
    uint32_t spins = 0;
    Entry& e = entry(line);
    for (;;) {
        uint64_t v1 = e.ver.load(std::memory_order_acquire);
        if (v1 & 64) {
            spin_wait(spins);
            continue;
        }
        std::memcpy(out, vm::ptr(line), 128);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (e.ver.load(std::memory_order_acquire) == v1) return v1;
    }
}

bool watched_line(uint32_t line) {
    static const std::vector<uint32_t> lines = [] {
        std::vector<uint32_t> v;
        if (const char* e = std::getenv("GOWA_RSV_LOG")) {
            std::string s = e;
            size_t pos = 0;
            while (pos < s.size()) {
                size_t end = s.find(',', pos);
                if (end == std::string::npos) end = s.size();
                v.push_back(static_cast<uint32_t>(std::strtoul(s.substr(pos, end - pos).c_str(), nullptr, 16)) & ~127u);
                pos = end + 1;
            }
        }
        return v;
    }();
    static const bool jm = std::getenv("GOWA_RSV_LOG") && std::string(std::getenv("GOWA_RSV_LOG")).rfind("jm", 0) == 0;
    /* line comes from a caller that may not have checked it, and the first read used to be
     * unguarded under a diagnostic flag. The comparison to 0x3001ad00 already tests the
     * address rather than the memory, so only the read needs the guard. */
    if (jm && (line == 0x3001ad00u || (vm::is_mapped(line) && vm::read32(line) == 0x007a7b00u)))
        return true;
    for (uint32_t l : lines) if (l == line) return true;
    return false;
}

void log_change(uint32_t line, uint32_t offset, const uint8_t* data, uint32_t size, const char* how) {
    if (!watched_line(line)) return;
    const uint8_t* cur = vm::ptr(line);
    char buf[512];
    int n = 0;
    for (uint32_t i = 0; i < size && n < 480; i++) {
        uint32_t o = offset + i;
        if (cur[o] != data[i]) n += std::snprintf(buf + n, sizeof buf - n, " [%02x]%02x->%02x", o, cur[o], data[i]);
    }
    if (n) LOG_INFO("rsv", "%s line 0x%08x:%s", how, line, buf);
}

bool commit_if(uint32_t line, uint64_t rtime, const uint8_t* expected, const uint8_t* data, uint32_t offset, uint32_t size, bool data_only, const char* how, uint32_t write_offset, uint32_t write_size) {
    if (write_offset == UINT32_MAX) {
        write_offset = offset;
        write_size = size;
    }
    Entry& e = entry(line);
    static const bool strict = std::getenv("PS3BASE_RSV_STRICT") != nullptr || std::getenv("GOWA_RSV_STRICT") != nullptr;
    if ((strict || !data_only) && e.ver.load(std::memory_order_acquire) != rtime) {
        rlog("commit_stale", line, "rtime=%llu ver=%llu",
             static_cast<unsigned long long>(rtime),
             static_cast<unsigned long long>(e.ver.load()));
        return false;
    }
    uint64_t v0 = lock_line(e);
    if ((strict || !data_only) && v0 != rtime) {
        unlock_line(e, v0, false);
        return false;
    }
    if (std::memcmp(vm::ptr(line + offset), expected, size) != 0) {
        rlog("commit_badsnap", line, "offset=%u size=%u", offset, size);
        unlock_line(e, v0, false);
        return false;
    }
    rlog("commit_ok", line, "offset=%u size=%u rtime=%llu", offset, size,
         static_cast<unsigned long long>(rtime));
    const char* label = how ? how : (size == 128 ? "putllc" : "stcx");
    if (g_logged) log_change(line, offset, data, size, label);
    cw::block_store(line + write_offset, write_size, data + write_offset, label);
    uint8_t* dst = vm::ptr(line + offset);
    /* The merge reads 8 bytes at a time, but `size` is not guaranteed to be a
     * multiple of 8. Every caller in this tree passes 128, so the loop was safe
     * -- but a caller passing 20 would read [20,28) out of both buffers, which
     * is a heap-buffer-overflow under AddressSanitizer (reproduced with the
     * exact loop in isolation). The body stays 8 bytes at a time; the tail is
     * merged byte by byte so nothing is ever read past `size`. */
    rsv::merge_bytes(dst, expected, data, size);
    unlock_line(e, v0, true);
    if (sleepers()) e.ver.notify_all();
    watch_note(line);
    return true;
}

void store_unconditional(uint32_t line, const uint8_t* data) {
    Entry& e = entry(line);
    uint64_t v0 = lock_line(e);
    rlog("putlluc", line, "ver=%llu", static_cast<unsigned long long>(v0));
    static const bool strict = std::getenv("PS3BASE_RSV_STRICT") != nullptr || std::getenv("GOWA_RSV_STRICT") != nullptr;
    const bool diff = strict || std::memcmp(vm::ptr(line), data, 128) != 0;
    if (g_logged) log_change(line, 0, data, 128, "putlluc");
    cw::block_store(line, 128, data, "rsv::store_unconditional");
    cw::check_store(line, 128, data, "rsv::store_unconditional");
    cw::note_hit(line, 128, "rsv::store_unconditional", __builtin_bswap32(*reinterpret_cast<const uint32_t*>(data)));
    if (diff) std::memcpy(vm::ptr(line), data, 128);
    unlock_line(e, v0, diff);
    if (diff && sleepers()) e.ver.notify_all();
    if (diff) watch_note(line);
}

void store_locked(uint32_t addr, const void* data, uint32_t size) {
    Entry& e = entry(addr & ~127u);
    uint64_t v0 = lock_line(e);
    static const bool strict = std::getenv("PS3BASE_RSV_STRICT") != nullptr || std::getenv("GOWA_RSV_STRICT") != nullptr;
    const bool diff = strict || std::memcmp(vm::ptr(addr), data, size) != 0;
    if (g_logged) log_change(addr & ~127u, addr & 127u, static_cast<const uint8_t*>(data), size, "store");
    cw::block_store(addr, size, static_cast<const uint8_t*>(data), "rsv::store_locked");
    cw::check_store(addr, size, static_cast<const uint8_t*>(data), "rsv::store_locked");
    cw::note_hit(addr, size, "rsv::store_locked", size >= 4 ? __builtin_bswap32(*static_cast<const uint32_t*>(data)) : 0);
    if (diff) std::memcpy(vm::ptr(addr), data, size);
    unlock_line(e, v0, diff);
    if (diff && sleepers()) e.ver.notify_all();
    if (diff) watch_note(addr);
}

void store_range(uint32_t addr, const uint8_t* data, uint32_t size) {
    if (!size) return;
    if (g_store_probe) g_store_calls.fetch_add(1, std::memory_order_relaxed);
    if (g_rsv_fast) {
        const uint64_t n = g_fast_calls.load(std::memory_order_relaxed);
        g_fast_calls.store(n + 1, std::memory_order_relaxed);
        if ((n & 0xFFFFF) == 0) fast_report();
        /* storefast, the measured case: an aligned 4, 8 or 16-byte store that
         * stays inside one line (alignment alone proves it: the last aligned
         * 16-byte slot of a line ends at +128). Same operations as the n == 1
         * block below, in the same order, minus the group lock: mark, compare,
         * copy, publish. The mark is claimed by a CAS from an unmarked version,
         * so at most one writer is ever inside the marked section; a store that
         * loses the CAS falls through to the locked path, which waits for the
         * mark to clear (see mark_line).
         *
         * The comparison stays. Dropping it was the plan (it is 18 cycles), but
         * only a store that knows no reservation is armed may skip it: bumping
         * the version of a line that still holds the same bytes fails a PUTLLC
         * carrying matching data forever, which is the defect 945efc1a fixed.
         * Armed reservations are held for a long time by the SPURS kernels (see
         * docs/findings/f-rc2), so a correct "is it armed" test needs a per-page
         * handshake -- that is the second change, not this one. What is left
         * here is exact: identical bytes still restore the version untouched,
         * for 16 bytes through one SSE compare instead of a memcmp call. */
        if ((size == 4 || size == 8 || size == 16) && !(addr & (size - 1))) {
            Entry& fe = entry(addr);
            uint64_t v = fe.ver.load(std::memory_order_acquire);
            if (!(v & 64) && fe.ver.compare_exchange_strong(v, v + 64, std::memory_order_acq_rel,
                                                            std::memory_order_acquire)) {
                cw::block_store(addr, size, data, "rsv::store_range");
                cw::check_store(addr, size, data, "rsv::store_range");
                cw::note_hit(addr, size, "rsv::store_range",
                             size >= 4 ? __builtin_bswap32(*reinterpret_cast<const uint32_t*>(data)) : 0);
                const uint8_t* cur = vm::ptr(addr);
                bool diff;
                switch (size) {
                case 4: { uint32_t a, b; __builtin_memcpy(&a, cur, 4); __builtin_memcpy(&b, data, 4); diff = a != b; } break;
                case 8: { uint64_t a, b; __builtin_memcpy(&a, cur, 8); __builtin_memcpy(&b, data, 8); diff = a != b; } break;
                default: {
                    const __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(cur));
                    const __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(data));
                    diff = _mm_movemask_epi8(_mm_cmpeq_epi8(a, b)) != 0xFFFF;
                } break;
                }
                if (g_logged) log_change(addr & ~127u, addr & 127u, data, size, "store");
                std::memcpy(vm::ptr(addr), data, size);
                fe.ver.store(diff ? v + 128 : v, std::memory_order_release);
                if (diff) {
                    if (sleepers()) fe.ver.notify_all();
                    watch_note(addr);
                }
                fast_count(g_fast_hits, 1);
                fast_count(g_fast_bytes, size);
                return;
            }
        }
    }
    /* The single-line, single-group case, which is what almost every guest
     * store is: measured on the in-game run, 8 to 27 million store_range calls
     * per second, and 63% of the main PPU thread's stack samples land here.
     *
     * The general path below allocates `uint64_t saved[256]` -- 2 KB of stack,
     * touched on every call -- and walks two Cursor loops to handle a store
     * that can span 256 lines. For one line it does the same things the block
     * below does by hand: lock the group, mark the line, copy, unmark, unlock.
     * Same operations in the same order, so this is not a semantic change: it
     * is the n == 1 case written out, and it is taken only when the arithmetic
     * proves n == 1. The group does not need a separate test: for n == 1 the
     * general path's Cursor reads its first entry and never advances, so it
     * locks exactly group_of(entry(addr)) -- which is what this does. An
     * earlier version of this guard also excluded the last slot of each group,
     * which was 1/7 of the stores and bought nothing. */
    if (size <= 128u - (addr & 127u)) {
        cw::block_store(addr, size, data, "rsv::store_range");
        cw::check_store(addr, size, data, "rsv::store_range");
        cw::note_hit(addr, size, "rsv::store_range", size >= 4 ? __builtin_bswap32(*reinterpret_cast<const uint32_t*>(data)) : 0);
        Entry& e = entry(addr);
        Group& gr = group_of(e);
        lock_group(gr);
        const uint64_t saved = mark_line(e);
        if (g_logged) log_change(addr & ~127u, addr & 127u, data, size, "store");
        /* RPCS3 compares contents before invalidating a reservation (cmp_rdata in
         * do_putllc): a store that rewrites identical bytes must not advance the
         * version, or an armed PUTLLC carrying matching data fails forever. This is
         * 945efc1a's rule, applied to the hot path as well -- without it the same
         * store invalidates here and not in the general path below. */
        const uint8_t* cur = vm::ptr(addr);
        bool diff;
        switch (size) {
        case 1: diff = *cur != *data; break;
        case 2: { uint16_t a, b; __builtin_memcpy(&a, cur, 2); __builtin_memcpy(&b, data, 2); diff = a != b; } break;
        case 4: { uint32_t a, b; __builtin_memcpy(&a, cur, 4); __builtin_memcpy(&b, data, 4); diff = a != b; } break;
        case 8: { uint64_t a, b; __builtin_memcpy(&a, cur, 8); __builtin_memcpy(&b, data, 8); diff = a != b; } break;
        default: diff = std::memcmp(cur, data, size) != 0; break;
        }
        std::memcpy(vm::ptr(addr), data, size);
        e.ver.store(diff ? saved + 128 : saved, std::memory_order_release);
        unlock_group(gr);
        if (sleepers()) e.ver.notify_all();
        /* The general path below wakes a parked SPU for every line it changed;
         * this single-line fast path is what most PPU stores take, so leaving
         * it silent parked the SPURS kernel with the workload already written:
         * the version moved, no doorbell rang, and the kernel only woke on its
         * 2 ms timeout. */
        if (diff) watch_note(addr);
        return;
    }

    cw::block_store(addr, size, data, "rsv::store_range");
    cw::check_store(addr, size, data, "rsv::store_range");
    cw::note_hit(addr, size, "rsv::store_range", size >= 4 ? __builtin_bswap32(*reinterpret_cast<const uint32_t*>(data)) : 0);
    const uint32_t first = addr >> 7;
    const uint32_t n = ((addr + size - 1) >> 7) - first + 1;
    if (n > 256) {
        uint32_t done = 0;
        while (done < size) {
            uint32_t chunk = (std::min)(size - done, 0x8000u - ((addr + done) & 0x7FFFu));
            store_range(addr + done, data + done, chunk);
            done += chunk;
        }
        return;
    }
    const uint32_t g0 = first / PER_GROUP;
    const uint32_t ng = (first + n - 1) / PER_GROUP - g0 + 1;
    const uint32_t gi0 = g0 & GROUP_MASK;
    const uint32_t split = gi0 + ng > GROUPS ? GROUPS - gi0 : ng;
    for (uint32_t k = 0; k < ng - split; k++) lock_group(g_groups[k]);
    for (uint32_t k = 0; k < split; k++) lock_group(g_groups[gi0 + k]);
    uint64_t saved[256];
    Cursor c(addr);
    for (uint32_t k = 0; k < n; k++, c.next()) saved[k] = mark_line(*c);
    if (g_logged) {
        uint32_t done = 0;
        while (done < size) {
            uint32_t a = addr + done;
            uint32_t chunk = (std::min)(size - done, 128 - (a & 127));
            log_change(a & ~127u, a & 127u, data + done, chunk, "store");
            done += chunk;
        }
    }
    /* RPCS3 compares contents before invalidating a reservation
     * (cmp_rdata in do_putllc): a store rewriting identical bytes does not
     * break a reservation, and unchanged-data PUTLLC succeeds despite drift.
     * Here every store_range bumped the line version by 128 unconditionally,
     * so any PPU store touching a reserved line -- even with the same values
     * -- failed the SPU completion PUTLLC forever. Compare each touched line
     * segment with memcmp before writing; advance the version only where
     * bytes really change, otherwise restore the pre-mark version. */
    uint64_t changed[256];
    {
        uint32_t done = 0;
        for (uint32_t k = 0; k < n; k++) {
            const uint32_t a = addr + done;
            const uint32_t chunk = (std::min)(size - done, 128 - (a & 127u));
            const bool diff = std::memcmp(vm::ptr(a), data + done, chunk) != 0;
            changed[k] = diff ? saved[k] + 128 : saved[k];
            done += chunk;
        }
    }
    std::memcpy(vm::ptr(addr), data, size);
    Cursor u(addr);
    for (uint32_t k = 0; k < n; k++, u.next()) (*u).ver.store(changed[k], std::memory_order_release);
    for (uint32_t k = 0; k < ng - split; k++) unlock_group(g_groups[k]);
    for (uint32_t k = 0; k < split; k++) unlock_group(g_groups[gi0 + k]);
    for (uint32_t k = 0; k < n; k++)
        if (changed[k] != saved[k]) watch_note(addr + (k << 7));
    if (sleepers())
        for (uint32_t k = 0; k < n; k++)
            if (changed[k] != saved[k]) entry(addr + (k << 7)).ver.notify_all();
}

void merge_bits(uint32_t addr, const uint8_t* data, const uint8_t* base, uint32_t size) {
    Entry& e = entry(addr & ~127u);
    uint64_t v0 = lock_line(e);
    uint8_t* dst = vm::ptr(addr);
    bool diff = false;
    for (uint32_t i = 0; i < size; i++) {
        uint8_t changed = data[i] ^ base[i];
        if (changed) {
            uint8_t want = static_cast<uint8_t>((dst[i] & ~changed) | (data[i] & changed));
            if (want != dst[i]) diff = true;
            dst[i] = want;
        }
    }
    cw::block_store(addr, size, dst, "rsv::merge_bits");
    cw::check_store(addr, size, dst, "rsv::merge_bits");
    cw::note_hit(addr, size, "rsv::merge_bits", size >= 4 ? vm::read32(addr) : 0);
    unlock_line(e, v0, diff);
    if (diff && sleepers()) e.ver.notify_all();
    if (diff) watch_note(addr);
}

bool sleepers() {
    static const bool on = std::getenv("GOWA_RSV_SLEEP_US") != nullptr;
    return on;
}

void wake(uint32_t addr) {
    if (sleepers()) entry(addr).ver.notify_all();
}

bool copy_if_changed(uint32_t addr, uint8_t* dst, uint32_t size) {
    uint32_t spins = 0;
    Entry& e = entry(addr & ~127u);
    const uint8_t* src = vm::ptr(addr);
    bool changed = false;
    for (;;) {
        uint64_t v1 = e.ver.load(std::memory_order_acquire);
        if (v1 & 64) {
            spin_wait(spins);
            continue;
        }
        uint32_t i = 0;
        for (; i + 32 <= size; i += 32) {
            __m256i s = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + i));
            __m256i d = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dst + i));
            if (static_cast<uint32_t>(_mm256_movemask_epi8(_mm256_cmpeq_epi8(s, d))) != 0xFFFFFFFFu) {
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i), s);
                changed = true;
            }
        }
        for (; i + 16 <= size; i += 16) {
            __m128i s = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
            __m128i d = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst + i));
            if (_mm_movemask_epi8(_mm_cmpeq_epi8(s, d)) != 0xFFFF) {
                _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), s);
                changed = true;
            }
        }
        for (; i < size; i++) {
            if (dst[i] != src[i]) {
                dst[i] = src[i];
                changed = true;
            }
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        if (e.ver.load(std::memory_order_acquire) == v1) return changed;
    }
}

bool copy_range_if_changed(uint32_t addr, uint8_t* dst, uint32_t size, uint32_t& dirty_lo, uint32_t& dirty_hi) {
    uint32_t spins = 0;
    const uint8_t* src = vm::ptr(addr);
    bool any = false;
    uint32_t done = 0;
    Cursor c(addr);
    while (done < size) {
        uint32_t a = addr + done;
        uint32_t chunk = (std::min)(size - done, 128 - (a & 127));
        Entry& e = *c;
        for (;;) {
            uint64_t v1 = e.ver.load(std::memory_order_acquire);
            if (v1 & 64) {
                spin_wait(spins);
                continue;
            }
            bool changed = false;
            const uint8_t* s = src + done;
            uint8_t* d = dst + done;
            uint32_t i = 0;
            for (; i + 32 <= chunk; i += 32) {
                __m256i x = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + i));
                __m256i y = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(d + i));
                if (static_cast<uint32_t>(_mm256_movemask_epi8(_mm256_cmpeq_epi8(x, y))) != 0xFFFFFFFFu) {
                    _mm256_storeu_si256(reinterpret_cast<__m256i*>(d + i), x);
                    changed = true;
                }
            }
            for (; i < chunk; i++) {
                if (d[i] != s[i]) {
                    d[i] = s[i];
                    changed = true;
                }
            }
            std::atomic_thread_fence(std::memory_order_acquire);
            if (e.ver.load(std::memory_order_acquire) != v1) continue;
            if (changed) {
                any = true;
                dirty_lo = (std::min)(dirty_lo, done);
                dirty_hi = (std::max)(dirty_hi, done + chunk);
            }
            break;
        }
        done += chunk;
        c.next();
    }
    return any;
}

bool copy_range_prefetch(uint32_t addr, uint8_t* dst, uint32_t size, uint32_t& dirty_lo, uint32_t& dirty_hi) {
    uint32_t spins = 0;
    for (uint32_t a = (addr & ~127u) + 128; a < addr + size && a < (addr & ~127u) + 128 * 9; a += 128) _mm_prefetch(reinterpret_cast<const char*>(&entry(a).ver), _MM_HINT_T0);
    const uint8_t* src = vm::ptr(addr);
    bool any = false;
    uint32_t done = 0;
    Cursor c(addr);
    while (done < size) {
        uint32_t a = addr + done;
        uint32_t chunk = (std::min)(size - done, 128 - (a & 127));
        if (done + chunk + 1024 < size) {
            _mm_prefetch(reinterpret_cast<const char*>(&entry(a + 1024).ver), _MM_HINT_T0);
            _mm_prefetch(reinterpret_cast<const char*>(src + done + 1024), _MM_HINT_T0);
            _mm_prefetch(reinterpret_cast<const char*>(src + done + 1024 + 64), _MM_HINT_T0);
        }
        Entry& e = *c;
        for (;;) {
            uint64_t v1 = e.ver.load(std::memory_order_acquire);
            if (v1 & 64) {
                spin_wait(spins);
                continue;
            }
            uint32_t diff = 0;
            const uint8_t* s = src + done;
            uint8_t* d = dst + done;
            uint32_t i = 0;
            for (; i + 32 <= chunk; i += 32) {
                __m256i x = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(s + i));
                __m256i y = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(d + i));
                diff |= ~static_cast<uint32_t>(_mm256_movemask_epi8(_mm256_cmpeq_epi8(x, y)));
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(d + i), x);
            }
            for (; i < chunk; i++) {
                diff |= d[i] != s[i];
                d[i] = s[i];
            }
            std::atomic_thread_fence(std::memory_order_acquire);
            if (e.ver.load(std::memory_order_acquire) != v1) continue;
            if (diff) {
                any = true;
                dirty_lo = (std::min)(dirty_lo, done);
                dirty_hi = (std::max)(dirty_hi, done + chunk);
            }
            break;
        }
        done += chunk;
        c.next();
    }
    return any;
}

bool lost(uint32_t line, uint64_t rtime, const uint8_t* rdata) {
    static const bool strict = std::getenv("PS3BASE_RSV_STRICT") != nullptr || std::getenv("GOWA_RSV_STRICT") != nullptr;
    if (strict && entry(line).ver.load(std::memory_order_acquire) != rtime) return true;
    return std::memcmp(vm::ptr(line), rdata, 128) != 0;
}

void wait_change(uint32_t line, uint64_t rtime, uint32_t micros) {
    Entry& e = entry(line);
    auto deadline = std::chrono::steady_clock::now() + std::chrono::microseconds(micros);
    while (e.ver.load(std::memory_order_acquire) == rtime && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::yield();
    }
}

namespace {
struct WaitStat {
    uint64_t calls = 0, ver = 0, data = 0, timeout = 0, us = 0;
    uint64_t hist[6] = {};
    std::map<uint32_t, uint64_t> offs;
};
std::mutex g_wait_lock;
std::map<uint32_t, WaitStat> g_wait_stats;
const bool g_wait_stats_on = std::getenv("GOWA_SPU_OCC") != nullptr;
uint64_t g_qpf = host::qpf();
uint64_t qpc() { return host::qpc(); }
void note_wait(uint32_t line, uint64_t t0, uint64_t rtime, const uint8_t* rdata, int outcome) {
    uint64_t us = (qpc() - t0) * 1000000ull / g_qpf;
    bool ver_changed = entry(line).ver.load(std::memory_order_relaxed) != rtime;
    uint32_t off = 0xFFFF;
    if (outcome && !ver_changed) {
        const uint8_t* cur = vm::ptr(line);
        off = 0;
        for (uint32_t i = 0; i < 128; i++)
            if (cur[i] != rdata[i]) off = (off << 8) | (i + 1);
        off &= 0xFFFFFF;
    }
    std::lock_guard lk(g_wait_lock);
    WaitStat& w = g_wait_stats[line];
    w.calls++;
    w.us += us;
    int b = us < 10 ? 0 : us < 30 ? 1 : us < 100 ? 2 : us < 300 ? 3 : us < 900 ? 4 : 5;
    w.hist[b]++;
    if (outcome == 0) w.timeout++;
    else if (ver_changed) w.ver++;
    else {
        w.data++;
        w.offs[off]++;
    }
}
bool wait_lost_impl(uint32_t line, uint64_t rtime, const uint8_t* rdata, uint32_t micros);
}

std::string wait_stats_take() {
    std::vector<std::pair<uint32_t, WaitStat>> v;
    {
        std::lock_guard lk(g_wait_lock);
        v.assign(g_wait_stats.begin(), g_wait_stats.end());
        g_wait_stats.clear();
    }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second.us > b.second.us; });
    std::string out;
    for (size_t i = 0; i < v.size() && i < 8; i++) {
        char b[160];
        std::snprintf(b, sizeof b, " [%08x n %llu %.1f ms ver %llu data %llu to %llu]", v[i].first, (unsigned long long)v[i].second.calls, v[i].second.us / 1000.0,
                      (unsigned long long)v[i].second.ver, (unsigned long long)v[i].second.data, (unsigned long long)v[i].second.timeout);
        out += b;
        std::snprintf(b, sizeof b, " hist<10/30/100/300/900/+ %llu %llu %llu %llu %llu %llu offs", (unsigned long long)v[i].second.hist[0], (unsigned long long)v[i].second.hist[1],
                      (unsigned long long)v[i].second.hist[2], (unsigned long long)v[i].second.hist[3], (unsigned long long)v[i].second.hist[4], (unsigned long long)v[i].second.hist[5]);
        out += b;
        std::vector<std::pair<uint32_t, uint64_t>> o(v[i].second.offs.begin(), v[i].second.offs.end());
        std::sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.second > b.second; });
        for (size_t j = 0; j < o.size() && j < 6; j++) {
            std::snprintf(b, sizeof b, " %06x:%llu", o[j].first, (unsigned long long)o[j].second);
            out += b;
        }
    }
    return out;
}

bool wait_lost(uint32_t line, uint64_t rtime, const uint8_t* rdata, uint32_t micros) {
    if (!g_wait_stats_on) return wait_lost_impl(line, rtime, rdata, micros);
    uint64_t t0 = qpc();
    bool r = wait_lost_impl(line, rtime, rdata, micros);
    note_wait(line, t0, rtime, rdata, r ? 1 : 0);
    return r;
}

namespace {
bool wait_lost_impl(uint32_t line, uint64_t rtime, const uint8_t* rdata, uint32_t micros) {
    Entry& e = entry(line);
    for (int i = 0; i < 200; i++) {
        if (lost(line, rtime, rdata)) return true;
        _mm_pause();
    }
    auto deadline = std::chrono::steady_clock::now() + std::chrono::microseconds(micros);
    for (;;) {
        uint64_t v = e.ver.load(std::memory_order_acquire);
        if (lost(line, rtime, rdata)) return true;
        auto left = std::chrono::duration_cast<std::chrono::microseconds>(deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) return false;
        static const long sleep_after = std::getenv("GOWA_RSV_SLEEP_US") ? std::atol(std::getenv("GOWA_RSV_SLEEP_US")) : -1;
        static const long yield_after = std::getenv("GOWA_RSV_YIELD_US") ? std::atol(std::getenv("GOWA_RSV_YIELD_US")) : 30;
        if (sleep_after >= 0 && micros - left >= sleep_after) host::wait_on(&e.ver, &v, sizeof v, static_cast<uint32_t>((left + 999) / 1000));
        else if (yield_after >= 0 && micros - left >= yield_after) host::yield();
        else _mm_pause();
    }
}
}

namespace {
constexpr int PARK_SLOTS = 64;
std::atomic<uint64_t> g_park_used{0};
std::atomic<uint32_t> g_park_line[PARK_SLOTS];
struct alignas(64) ParkWord {
    std::atomic<uint32_t> w{0};
};
ParkWord g_park_word[PARK_SLOTS];
struct alignas(64) SpinRole {
    std::atomic<uint32_t> line{0};
};
SpinRole g_spin_role[16];
SpinRole& spin_role(uint32_t line) { return g_spin_role[(line >> 7) & 15]; }

long env_long(const char* name, long def) {
    const char* e = std::getenv(name);
    return e ? std::atol(e) : def;
}

const long g_park_spin_us = env_long("GOWA_SPU_PARK_SPIN_US", 30);
const long g_park_timeout_us = env_long("GOWA_SPU_PARK_TIMEOUT_US", 2000);

void kick_line(uint32_t line) {
    for (int i = 0; i < PARK_SLOTS; i++) {
        if (g_park_line[i].load(std::memory_order_relaxed) == line) {
            g_park_word[i].w.fetch_add(1, std::memory_order_seq_cst);
            host::wake_one(&g_park_word[i].w);
        }
    }
}

int poll_once(uint32_t line, uint64_t rtime, const uint8_t* rdata, int slot, uint32_t w0, const std::atomic<bool>& stop) {
    if (lost(line, rtime, rdata)) return 1;
    if (g_park_word[slot].w.load(std::memory_order_acquire) != w0) return 2;
    if (stop.load(std::memory_order_relaxed)) return 3;
    return 0;
}
}

bool park_enabled() {
    /* getenv is inert under wasm, so the env knob can never enable the futex park
     * there: the SPU falls back to wait_lost, which SPINS on _mm_pause() and
     * host::yield() without executing a single guest instruction (measured: insns
     * frozen at ~12,288 against native's 287 billion). Force it on for wasm so the
     * parked thread is woken by kick_line() instead of burning its quantum. */
#if defined(__wasm__) || defined(__EMSCRIPTEN__) || \
    (defined(PS3BASE_SPU_PARK_FORCED) && PS3BASE_SPU_PARK_FORCED)
    /* Under wasm the environment cannot enable this (getenv is inert), and the
     * measured cost of leaving it off is severe: SPU instruction throughput drops
     * 2,425x (3,072 against 7,450,624) and putllc failures rise from 1.03M to
     * 3.43M. Forcing the futex park is the correct default for this target. */
    return true;
#else
    static const bool on = env_long("PS3BASE_SPU_PARK", env_long("GOWA_SPU_PARK", 0)) != 0;
    return on;
#endif
}

int park_alloc() {
    uint64_t used = g_park_used.load();
    for (;;) {
        if (used == ~0ull) return -1;
        /* _tzcnt_u64 is BMI1 and does not exist in WebAssembly. countr_zero is
         * the portable spelling of the same operation: index of the lowest set
         * bit, which is exactly the free slot. */
        int i = std::countr_zero(~used);
        if (g_park_used.compare_exchange_weak(used, used | (1ull << i))) return i;
    }
}

void park_free(int slot) {
    if (slot >= 0) g_park_used.fetch_and(~(1ull << slot));
}

uint32_t park_word(int slot) { return g_park_word[slot].w.load(std::memory_order_acquire); }

void park_kick(int slot) {
    if (slot < 0 || !park_enabled()) return;
    g_park_word[slot].w.fetch_add(1, std::memory_order_seq_cst);
    host::wake_one(&g_park_word[slot].w);
}

void kick_parked_all() {
    for (int i = 0; i < PARK_SLOTS; i++) {
        if (g_park_line[i].load(std::memory_order_relaxed)) {
            g_park_word[i].w.fetch_add(1, std::memory_order_seq_cst);
            host::wake_one(&g_park_word[i].w);
        }
    }
}

namespace {
int wait_parked_impl(uint32_t line, uint64_t rtime, const uint8_t* rdata, int slot, uint32_t w0, int64_t limit_us, const std::atomic<bool>& stop);
}

int wait_parked(uint32_t line, uint64_t rtime, const uint8_t* rdata, int slot, uint32_t w0, int64_t limit_us, const std::atomic<bool>& stop) {
    if (!g_wait_stats_on) return wait_parked_impl(line, rtime, rdata, slot, w0, limit_us, stop);
    uint64_t t0 = qpc();
    int r = wait_parked_impl(line, rtime, rdata, slot, w0, limit_us, stop);
    note_wait(line, t0, rtime, rdata, r);
    return r;
}

namespace {
int wait_parked_impl(uint32_t line, uint64_t rtime, const uint8_t* rdata, int slot, uint32_t w0, int64_t limit_us, const std::atomic<bool>& stop) {
    const uint64_t t0 = qpc();
    auto elapsed_us = [&] { return static_cast<int64_t>((qpc() - t0) * 1000000ull / g_qpf); };
    const int64_t limit = limit_us >= 0 ? limit_us : INT64_MAX;
    for (int i = 0; i < 200; i++) {
        if (int r = poll_once(line, rtime, rdata, slot, w0, stop)) return r;
        _mm_pause();
    }
    for (;;) {
        if (int r = poll_once(line, rtime, rdata, slot, w0, stop)) return r;
        int64_t t = elapsed_us();
        if (t >= limit) return 0;
        if (t >= g_park_spin_us) break;
        _mm_pause();
    }
    SpinRole& role = spin_role(line);
    for (;;) {
        uint32_t holder = 0;
        if (role.line.compare_exchange_strong(holder, line, std::memory_order_seq_cst)) {
            int r = 0;
            const uint64_t s0 = qpc();
            for (;;) {
                if ((r = poll_once(line, rtime, rdata, slot, w0, stop))) break;
                int64_t t = elapsed_us();
                if (t >= limit) break;
                if ((qpc() - s0) * 1000000ull / g_qpf >= 30) host::yield();
                else _mm_pause();
            }
            role.line.exchange(0, std::memory_order_seq_cst);
            kick_line(line);
            return r;
        }
        if (holder != line) {
            for (;;) {
                if (int r = poll_once(line, rtime, rdata, slot, w0, stop)) return r;
                int64_t t = elapsed_us();
                if (t >= limit || t >= 1000) return 0;
                host::yield();
            }
        }
        int64_t left = limit - elapsed_us();
        if (left < 1000) {
            for (;;) {
                if (int r = poll_once(line, rtime, rdata, slot, w0, stop)) return r;
                if (elapsed_us() >= limit) return 0;
                host::yield();
            }
        }
        g_park_line[slot].exchange(line, std::memory_order_seq_cst);
        if (role.line.load(std::memory_order_seq_cst) != line) {
            g_park_line[slot].store(0, std::memory_order_relaxed);
            continue;
        }
        if (int r = poll_once(line, rtime, rdata, slot, w0, stop)) {
            g_park_line[slot].store(0, std::memory_order_relaxed);
            return r;
        }
        int64_t wait_us = (std::min<int64_t>)(left - 500, g_park_timeout_us);
        uint32_t expect = w0;
        host::wait_on(&g_park_word[slot].w, &expect, sizeof expect, static_cast<uint32_t>((std::max<int64_t>)(wait_us / 1000, 1)));
        g_park_line[slot].store(0, std::memory_order_relaxed);
        if (int r = poll_once(line, rtime, rdata, slot, w0, stop)) return r;
        if (elapsed_us() >= limit) return 0;
    }
}
}

uint32_t group_wrap_addr(uint32_t from) {
    for (uint32_t l = from >> 7;; l++)
        if (((l / PER_GROUP) & GROUP_MASK) == GROUP_MASK && l % PER_GROUP == PER_GROUP - 1) return (l + 1) << 7;
}

}
