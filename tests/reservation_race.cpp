/* ps3base -- concurrent reservation race: a fast store_range must never make a
 * PUTLLC (commit_if) lose an update.
 *
 * The fast path posts `inflight` per 4K page before its memcpy, then re-reads
 * `armed` and each line's &64 bit; GETLLAR (snapshot) arms and re-reads
 * `inflight` after its memcpy; PUTLLC (commit_if) marks &64, fences, then waits
 * `inflight == 0`.  The handshake is a Dekker pair, so the two memcpys must be
 * ordered, never interleaved.
 *
 * This test drives the public reservation API only (rsv::snapshot / commit_if /
 * store_range / version), exactly the shapes PPU lwarx/stwcx and SPU getllar/
 * putllc use.  It checks three invariants:
 *
 *   I1  every successful snapshot is a coherent 128-byte record: never a mix of
 *       two stores (this is what the post-memcpy `inflight` recheck buys us).
 *       It is the sharpest probe of the handshake: if it turns red, the
 *       snapshot must re-read `inflight` right after arming (before the version
 *       load), because a fast store that passed its own armed recheck before
 *       the arm can drop `inflight` before the post-memcpy recheck runs;
 *   I2  a successful commit is linearised: a store visible after it carries a
 *       strictly newer A sequence, and a failed commit writes nothing;
 *   I3  an A-B-A (write a new value, restore the old one) while a reservation is
 *       armed is rejected by the funnel, because the funnel advances the line
 *       version.  A raw host memcpy, which does not participate in the
 *       protocol, is printed as the control/boundary (it is the defect that
 *       tests/host_write_invalidation.cpp measures).
 *
 * All records are self-describing: magic, sequence, carried tag, and an FNV-1a
 * checksum over bytes 16..127, so a torn line is detected without trusting the
 * allocator or the guest's byte order.
 *
 * Wall clock is bounded (18 s of stress, then 2 x 20000 gated rounds) so the
 * suite stays well under 30 s; the loops report how far they got.
 */
#include "runtime/memory.h"
#include "runtime/reservation.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    const bool _ok = (cond); \
    if (!_ok) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {

using Clock = std::chrono::steady_clock;

constexpr uint32_t kLineBytes = 128;
constexpr uint32_t kStressIters = 1000000;   /* B: PUTLLC attempts, as asked */
constexpr uint32_t kStoreCap = 50000000;     /* A: hard cap, deadline first */
constexpr int kGateRounds = 20000;
constexpr auto kStressBudget = std::chrono::seconds(18);

constexpr uint8_t MAGIC_A = 'A';
constexpr uint8_t MAGIC_B = 'B';

inline uint8_t fill_byte(uint32_t i, uint8_t who, uint32_t seq) {
    return static_cast<uint8_t>((i * 131u) + (static_cast<uint32_t>(who) * 17u) +
                                (seq * 29u) + 0x5Au);
}

struct Pattern {
    uint8_t b[kLineBytes];
};

void make_pattern(Pattern& p, uint8_t who, uint32_t seq, uint32_t carried) {
    std::memset(p.b, 0, sizeof p.b);
    p.b[0] = who;
    std::memcpy(p.b + 4, &seq, sizeof seq);
    std::memcpy(p.b + 8, &carried, sizeof carried);
    uint32_t chk = 2166136261u;
    for (uint32_t i = 16; i < kLineBytes; i++) {
        p.b[i] = fill_byte(i, who, seq);
        chk = (chk ^ p.b[i]) * 16777619u;
    }
    std::memcpy(p.b + 12, &chk, sizeof chk);
}

struct Classified {
    uint8_t who = 0;
    uint32_t seq = 0;
    uint32_t carried = 0;
    bool torn = true;
};

Classified classify(const uint8_t* b) {
    Classified c;
    c.who = b[0];
    std::memcpy(&c.seq, b + 4, sizeof c.seq);
    std::memcpy(&c.carried, b + 8, sizeof c.carried);
    if (c.who != MAGIC_A && c.who != MAGIC_B) return c;
    uint32_t chk = 0;
    std::memcpy(&chk, b + 12, sizeof chk);
    uint32_t want = 2166136261u;
    for (uint32_t i = 16; i < kLineBytes; i++) {
        if (b[i] != fill_byte(i, c.who, c.seq)) return c;
        want = (want ^ b[i]) * 16777619u;
    }
    if (want != chk) return c;
    c.torn = false;
    return c;
}

uint32_t alloc_line() {
    const uint32_t page = vm::reserve_slot(0x10000, 0x1000);
    if (!page) return 0;
    if (!vm::commit(page, 0x10000)) return 0;
    return page + 0x80;  /* 128-byte aligned */
}

bool past(Clock::time_point deadline) { return Clock::now() >= deadline; }

struct Counters {
    std::atomic<uint64_t> snapshots{0};
    std::atomic<uint64_t> commit_ok{0};
    std::atomic<uint64_t> commit_fail{0};
    std::atomic<uint64_t> torn_snapshot{0};        /* I1 */
    std::atomic<uint64_t> stale_after_commit{0};   /* I2 */
    std::atomic<uint64_t> failed_commit_wrote{0};  /* I2 */
    std::atomic<uint64_t> quiet_clobber{0};        /* I2 */
};

/* Scenario 1: A stores a fresh 128-byte A-record through rsv::store_range while
 * B snapshots and conditionally commits a B-record derived from that snapshot. */
void run_stress(uint32_t line, Counters& v) {
    std::atomic<bool> stop{false};
    std::atomic<bool> b_finished{false};
    std::atomic<uint32_t> a_done{0};
    std::atomic<int> a_active{0};
    const Clock::time_point deadline = Clock::now() + kStressBudget;

    std::thread a([&] {
        Pattern p;
        for (uint32_t seq = 1; seq < kStoreCap; seq++) {
            if (stop.load(std::memory_order_relaxed) ||
                b_finished.load(std::memory_order_relaxed)) break;
            make_pattern(p, MAGIC_A, seq, 0);
            a_active.fetch_add(1, std::memory_order_seq_cst);
            rsv::store_range(line, p.b, kLineBytes);
            a_active.fetch_sub(1, std::memory_order_seq_cst);
            a_done.store(seq, std::memory_order_release);
            if ((seq & 0xFFF) == 0) {
                if (past(deadline)) { stop.store(true, std::memory_order_relaxed); break; }
                std::this_thread::yield();
            }
        }
    });

    std::thread b([&] {
        Pattern data;
        for (uint32_t j = 1; j <= kStressIters; j++) {
            if (stop.load(std::memory_order_relaxed)) break;

            const uint32_t a0 = a_done.load(std::memory_order_acquire);
            const int act0 = a_active.load(std::memory_order_acquire);

            uint8_t snap[kLineBytes];
            const uint64_t rt = rsv::snapshot(line, snap);
            v.snapshots.fetch_add(1, std::memory_order_relaxed);

            const Classified cs = classify(snap);
            if (cs.torn) v.torn_snapshot.fetch_add(1, std::memory_order_relaxed);

            /* A store that was in memory when the snapshot was taken, or (for a
             * B snapshot) the newest A store completed before it.  A visible A
             * record older than this after a successful commit is a lost
             * update. */
            const uint32_t floor = (!cs.torn && cs.who == MAGIC_A) ? cs.seq : a0;
            make_pattern(data, MAGIC_B, j, floor);

            /* commit_if still runs on a torn snapshot: it must not commit a
             * mismatched line, and it releases the TLS arm exactly once. */
            if (!rsv::commit_if(line, rt, snap, data.b, 0, kLineBytes)) {
                v.commit_fail.fetch_add(1, std::memory_order_relaxed);
                uint8_t cur[kLineBytes];
                std::memcpy(cur, vm::ptr(line), kLineBytes);
                /* A's magic is 'A', the commit's is 'B': equality means the
                 * failed commit wrote anyway. */
                if (std::memcmp(cur, data.b, kLineBytes) == 0)
                    v.failed_commit_wrote.fetch_add(1, std::memory_order_relaxed);
            } else {
                v.commit_ok.fetch_add(1, std::memory_order_relaxed);

                uint8_t cur[kLineBytes];
                std::memcpy(cur, vm::ptr(line), kLineBytes);
                const Classified cn = classify(cur);
                if (!cn.torn && cn.who == MAGIC_A && cn.seq <= floor)
                    v.stale_after_commit.fetch_add(1, std::memory_order_relaxed);

                /* Quiet-window oracle: no A store active or completed across the
                 * whole transaction, so the line must still hold B's bytes. */
                const int act1 = a_active.load(std::memory_order_acquire);
                const uint32_t d1 = a_done.load(std::memory_order_acquire);
                if (act0 == 0 && act1 == 0 && d1 == a0 &&
                    std::memcmp(cur, data.b, kLineBytes) != 0 &&
                    a_active.load(std::memory_order_acquire) == 0)
                    v.quiet_clobber.fetch_add(1, std::memory_order_relaxed);
            }

            if ((j & 0x3FF) == 0) {
                if (past(deadline)) { stop.store(true, std::memory_order_relaxed); break; }
                std::this_thread::yield();
            }
        }
        b_finished.store(true, std::memory_order_release);
    });

    a.join();
    b.join();
}

/* Scenario 2/3: B arms (snapshot) and holds the reservation while A writes a
 * new value and restores the old one.  Through the funnel the version must move
 * and the commit must fail; via a raw memcpy the write is invisible and the
 * same commit succeeds -- the boundary the funnel exists to close.
 * Returns the number of commits that succeeded. */
uint64_t run_aba_gate(uint32_t line, int rounds, bool funnel) {
    Pattern base;
    make_pattern(base, MAGIC_B, 0xFF000000u, 0);
    rsv::store_unconditional(line, base.b);

    std::atomic<uint32_t> go{0};
    std::atomic<uint32_t> done{0};
    Pattern shared;  /* B's snapshot for the current round, published by `go` */
    uint64_t ok = 0;

    std::thread b([&] {
        for (int g = 1; g <= rounds; g++) {
            uint8_t snap[kLineBytes];
            const uint64_t rt = rsv::snapshot(line, snap);  /* arms, and holds */
            std::memcpy(shared.b, snap, kLineBytes);
            go.store(uint32_t(g), std::memory_order_release);
            while (done.load(std::memory_order_acquire) < uint32_t(g))
                std::this_thread::yield();

            Pattern data;
            make_pattern(data, MAGIC_B, 0x00B00000u + uint32_t(g), 0);
            if (rsv::commit_if(line, rt, snap, data.b, 0, kLineBytes)) ok++;
        }
    });

    std::thread a([&] {
        for (int g = 1; g <= rounds; g++) {
            while (go.load(std::memory_order_acquire) < uint32_t(g))
                std::this_thread::yield();
            Pattern nw;
            make_pattern(nw, MAGIC_A, uint32_t(g), 0);
            if (funnel) {
                rsv::store_range(line, nw.b, kLineBytes);      /* versioned */
                rsv::store_range(line, shared.b, kLineBytes);  /* A-B-A restore */
            } else {
                std::memcpy(vm::ptr(line), nw.b, kLineBytes);      /* raw host */
                std::memcpy(vm::ptr(line), shared.b, kLineBytes);  /* A-B-A */
            }
            done.store(uint32_t(g), std::memory_order_release);
        }
    });

    a.join();
    b.join();
    return ok;
}

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }

    /* The classifier is the oracle: it must accept an intact record and reject
     * a single flipped byte, or every "no torn line" result below is empty. */
    {
        Pattern pa;
        make_pattern(pa, MAGIC_A, 42, 7);
        const Classified ca = classify(pa.b);
        CHECK(!ca.torn && ca.who == MAGIC_A && ca.seq == 42 && ca.carried == 7,
              "record round-trips through the classifier");
        Pattern torn = pa;
        torn.b[64] ^= 0xFF;
        CHECK(classify(torn.b).torn, "the classifier rejects a torn record");
    }

    const uint32_t line = alloc_line();
    if (!line) {
        std::fprintf(stderr, "could not map a test line\n");
        return 1;
    }

    /* Control: an uncontended PUTLLC commits and its bytes are visible. */
    {
        Pattern base;
        make_pattern(base, MAGIC_B, 1, 0);
        rsv::store_unconditional(line, base.b);
        uint8_t snap[kLineBytes];
        const uint64_t rt = rsv::snapshot(line, snap);
        Pattern next;
        make_pattern(next, MAGIC_B, 2, 0);
        CHECK(rsv::commit_if(line, rt, snap, next.b, 0, kLineBytes),
              "control: an uncontended PUTLLC commits");
        CHECK(std::memcmp(vm::ptr(line), next.b, kLineBytes) == 0,
              "control: the committed bytes are visible");
    }

    /* Scenario 1: concurrent stores vs snapshot+commit, up to 1e6 B attempts. */
    Pattern start;
    make_pattern(start, MAGIC_B, 0, 0);
    rsv::store_unconditional(line, start.b);

    Counters c;
    run_stress(line, c);

    std::fprintf(stderr,
                 "  stress: snapshots=%llu commit_ok=%llu commit_fail=%llu\n",
                 (unsigned long long)c.snapshots.load(),
                 (unsigned long long)c.commit_ok.load(),
                 (unsigned long long)c.commit_fail.load());
    std::fprintf(stderr,
                 "  I1 torn snapshots=%llu\n"
                 "  I2 stale-A-after-commit=%llu failed-commit-wrote=%llu quiet-clobber=%llu\n",
                 (unsigned long long)c.torn_snapshot.load(),
                 (unsigned long long)c.stale_after_commit.load(),
                 (unsigned long long)c.failed_commit_wrote.load(),
                 (unsigned long long)c.quiet_clobber.load());

    CHECK(c.snapshots.load() > 0, "the stress loop actually ran");
    CHECK(c.commit_ok.load() > 0, "some PUTLLC succeeded, so I2 is not vacuous");
    CHECK(c.torn_snapshot.load() == 0,
          "I1: snapshot never returns a line mixed by a concurrent fast store");
    CHECK(c.stale_after_commit.load() == 0,
          "I2: no A store older than the snapshot appears after a successful commit");
    CHECK(c.failed_commit_wrote.load() == 0,
          "I2: a failed PUTLLC writes nothing");
    CHECK(c.quiet_clobber.load() == 0,
          "I2: a successful commit in a quiet window is not silently overwritten");

    /* Scenario 2: A-B-A with and without participation in the handshake. */
    const uint64_t funnel_ok = run_aba_gate(line, kGateRounds, true);
    const uint64_t raw_ok = run_aba_gate(line, kGateRounds, false);
    std::fprintf(stderr,
                 "  I3 A-B-A while armed: funnel commits=%llu/%d (must be 0), "
                 "raw-host control commits=%llu/%d\n",
                 (unsigned long long)funnel_ok, kGateRounds,
                 (unsigned long long)raw_ok, kGateRounds);
    CHECK(funnel_ok == 0,
          "I3: an A-B-A through rsv::store_range must cancel the armed PUTLLC");

    std::fprintf(stderr,
                 "  (the raw-host control is expected to commit: a plain memcpy "
                 "does not post inflight and is outside the protocol)\n");

    std::printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
