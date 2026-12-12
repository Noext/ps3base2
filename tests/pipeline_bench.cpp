/* perf/pipe micro-bench: what a pipeline lookup costs per draw, before and
 * after the memo + pointer-identity fast path.
 *
 * Two lookup implementations run over the SAME deterministic draw sequence:
 *   OLD  -- FNV-1a over the whole key + linear probe + memcmp (the original
 *           PipelineCache::find, replicated here so the A/B fits in one binary
 *           and one minute on the same machine);
 *   NEW  -- PipelineCache::find (fold + 2-entry memo + probe) and, on the
 *           identity path, find_by_identity (one integer compare) with a
 *           find() fallback -- the pattern a renderer that carries the state
 *           block between draws would use.
 *
 * Parity is checked per draw: NEW must return the same handle OLD returns,
 * on every draw of every frame. A mismatch fails the bench before any number
 * is printed, so a fast-but-wrong cache cannot pass as a win.
 *
 * The sequence models a GTA-like frame: 2224 draws, most repeating the
 * previous state, a hot A/B alternation (world/UI), and a few genuine changes
 * to a pool of ~180 distinct states. Runs: change_every sweep like
 * pipeline_cost, plus the identity path.
 *
 * Output: ns/lookup per path (min of R reps), µs/draw, and the gain on one
 * 2224-draw frame -- the number the 19 µs/draw median budget is spent in.
 */
#include "runtime/pipeline_cache.h"

#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace gpu::wgpu;

namespace {

struct Rng {
    uint64_t s = 0x9E3779B97F4A7C15ull;
    uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return uint32_t(s >> 32); }
    uint32_t below(uint32_t n) { return next() % n; }
};

PipelineKey make_key(uint32_t seed) {
    PipelineKey k{};
    k.blend.enabled = (seed & 1) != 0;
    k.blend.src_color = static_cast<BlendFactor>(seed % 12);
    k.blend.dst_color = static_cast<BlendFactor>((seed / 12) % 12);
    k.blend.alpha_op = static_cast<BlendOp>((seed / 7) % 5);
    k.blend.write_mask = uint8_t(0xF);
    k.depth_stencil.depth_test = true;
    k.depth_stencil.depth_write = (seed & 2) != 0;
    k.depth_stencil.depth_compare = static_cast<CompareOp>(seed % 8);
    k.depth_stencil.stencil_test = (seed % 5) == 0;
    k.topology = static_cast<Topology>(seed % 5);
    k.cull = static_cast<CullMode>(seed % 3);
    k.color_format = static_cast<Format>(seed % 8);
    return k;
}

/* The original lookup, replicated: FNV over the bytes, linear probe, memcmp
 * equality (PipelineKey::operator==). No memo, no fold. */
struct OldCache {
    struct Entry { PipelineKey key{}; uint64_t handle = 0; bool live = false; };
    explicit OldCache(size_t cap) : slots_(cap), cap_(cap ? cap : 1) {}
    uint64_t find(const PipelineKey& key) const {
        const size_t start = size_t(hash_key(key) % cap_);
        for (size_t i = 0; i < cap_; i++) {
            const Entry& e = slots_[(start + i) % cap_];
            if (!e.live) return 0;
            if (e.key == key) return e.handle;
        }
        return 0;
    }
    void insert(const PipelineKey& key, uint64_t handle) {
        const size_t start = size_t(hash_key(key) % cap_);
        for (size_t i = 0; i < cap_; i++) {
            Entry& e = slots_[(start + i) % cap_];
            if (!e.live || e.key == key) { e.key = key; e.handle = handle; e.live = true; return; }
        }
    }
    std::vector<Entry> slots_;
    size_t cap_;
};

/* One frame of the sequence: a key index per draw into `pool`. */
std::vector<uint32_t> make_frame(uint32_t pool_size, uint32_t draws, Rng& rng) {
    std::vector<uint32_t> seq;
    seq.reserve(draws);
    uint32_t hot_a = 0, hot_b = 1, cur = 0;
    for (uint32_t d = 0; d < draws; d++) {
        const uint32_t r = rng.below(100);
        if (r < 92) {
            /* repeat previous state: the measured majority */
        } else if (r < 97) {
            cur = (d & 1) ? hot_b : hot_a; /* world/UI alternation */
        } else {
            cur = rng.below(pool_size); /* genuine change */
        }
        if (d == 0) cur = hot_a;
        seq.push_back(cur);
    }
    return seq;
}

/* Handles are pre-assigned per pool index, so the timed loop is lookup-only:
 * measuring insert-on-miss would fold creation bookkeeping into the lookup
 * number both paths share identically anyway. */
uint64_t handle_for(uint32_t idx) { return uint64_t(idx) + 1; }

double bench_old(const std::vector<PipelineKey>& pool, const std::vector<uint32_t>& seq,
                 uint32_t frames) {
    OldCache c(512);
    for (uint32_t i = 0; i < pool.size(); i++) c.insert(pool[i], handle_for(i)); /* warm: all hits */
    uint64_t sink = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (uint32_t f = 0; f < frames; f++)
        for (uint32_t idx : seq) sink += c.find(pool[idx]);
    const double ns = double(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                 std::chrono::steady_clock::now() - t0).count()) /
                      double(uint64_t(frames) * seq.size());
    std::printf("  OLD  fnv+probe+memcmp : %8.2f ns/lookup  (sink %llu)\n", ns,
                (unsigned long long)sink);
    return ns;
}

/* The fold alone, timed: if this is the whole regression, the memo design is
 * fine and the fold function is the problem. */
double bench_fold(const std::vector<PipelineKey>& pool, const std::vector<uint32_t>& seq,
                  uint32_t frames) {
    uint64_t sink = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (uint32_t f = 0; f < frames; f++)
        for (uint32_t idx : seq) sink += fold_key(pool[idx]);
    const double ns = double(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                 std::chrono::steady_clock::now() - t0).count()) /
                      double(uint64_t(frames) * seq.size());
    std::printf("  FOLD fold_key seul     : %8.2f ns/lookup  (sink %llu)\n", ns,
                (unsigned long long)sink);
    return ns;
}

/* The identity path with the state-change detection REMOVED: the caller is
 * told the block and epoch never change (the pure "same state block, carry
 * the fold" pattern), so find_by_identity is measured alone. This is the
 * number a renderer that keeps the last block between draws would see. */
double bench_identity_pure(const std::vector<PipelineKey>& pool, const std::vector<uint32_t>& seq,
                           uint32_t frames) {
    PipelineCache c(512);
    for (uint32_t i = 0; i < pool.size(); i++) c.insert(pool[i], handle_for(i));
    struct Block { PipelineKey k{}; };
    Block blk{pool[seq[0]]};
    const uint64_t folded = fold_key(blk.k);
    c.insert_by_identity(blk.k, handle_for(seq[0]), &blk, /*epoch=*/1, folded);
    uint64_t sink = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (uint32_t f = 0; f < frames; f++)
        for (uint32_t idx : seq) {
            (void)idx;
            sink += c.find_by_identity(&blk, 1, folded);
        }
    const double ns = double(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                 std::chrono::steady_clock::now() - t0).count()) /
                      double(uint64_t(frames) * seq.size());
    std::printf("  IDE  find_by_identity seul: %8.2f ns/lookup (sink %llu)\n", ns,
                (unsigned long long)sink);
    return ns;
}

double bench_new(const std::vector<PipelineKey>& pool, const std::vector<uint32_t>& seq,
                 uint32_t frames, bool identity_path) {
    PipelineCache c(512);
    for (uint32_t i = 0; i < pool.size(); i++) c.insert(pool[i], handle_for(i)); /* warm: all hits */
    struct Block { PipelineKey k{}; };
    Block blk{};
    uint64_t epoch = 1;
    uint64_t sink = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (uint32_t f = 0; f < frames; f++) {
        uint64_t prev_fold = 0;
        for (uint32_t idx : seq) {
            const PipelineKey& key = pool[idx];
            uint64_t h = 0;
            if (identity_path) {
                if (fold_key(key) != prev_fold) { epoch++; blk.k = key; prev_fold = fold_key(key); }
                h = c.find_by_identity(&blk, epoch, prev_fold);
                if (!h) h = c.find(key);
            } else {
                h = c.find(key);
            }
            sink += h;
        }
    }
    const double ns = double(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                 std::chrono::steady_clock::now() - t0).count()) /
                      double(uint64_t(frames) * seq.size());
    std::printf("  NEW  %s    : %8.2f ns/lookup  (sink %llu)\n",
                identity_path ? "identity+memo  " : "fold+memo+probe", ns,
                (unsigned long long)sink);
    return ns;
}

int parity(const std::vector<PipelineKey>& pool, const std::vector<uint32_t>& seq, uint32_t frames) {
    OldCache oc(512);
    PipelineCache nc(512);
    struct Block { PipelineKey k{}; };
    Block blk{};
    uint64_t epoch = 1, prev_fold = 0;
    for (uint32_t i = 0; i < pool.size(); i++) { oc.insert(pool[i], handle_for(i)); nc.insert(pool[i], handle_for(i)); }
    for (uint32_t f = 0; f < frames; f++) {
        for (uint32_t idx : seq) {
            const PipelineKey& key = pool[idx];
            const uint64_t ho = oc.find(key);
            if (fold_key(key) != prev_fold) { epoch++; blk.k = key; prev_fold = fold_key(key); }
            uint64_t hn = nc.find_by_identity(&blk, epoch, prev_fold);
            if (!hn) hn = nc.find(key);
            if (hn != ho) {
                std::printf("PARITY FAIL frame %u draw %u pool %u: old %llu new %llu\n", f, idx, idx,
                            (unsigned long long)ho, (unsigned long long)hn);
                return 1;
            }
        }
    }
    std::printf("  parity: old == new on every draw (%u frames x %zu draws)\n", frames, seq.size());
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    const uint32_t draws = argc > 1 ? uint32_t(std::atoi(argv[1])) : 2224;
    const uint32_t frames = argc > 2 ? uint32_t(std::atoi(argv[2])) : 200;
    const int reps = argc > 3 ? std::atoi(argv[3]) : 3;

    std::vector<PipelineKey> pool;
    for (uint32_t i = 0; i < 180; i++) pool.push_back(make_key(i * 2654435761u >> 8));

    Rng rng;
    const std::vector<uint32_t> seq = make_frame(180, draws, rng);

    std::printf("pipeline_bench: %u draws/frame x %u frames x %d reps, pool 180 states\n",
                draws, frames, reps);
    if (parity(pool, seq, frames)) return 1;

    double best_old = 1e30, best_new = 1e30, best_id = 1e30, best_fold = 1e30, best_pure = 1e30;
    for (int r = 0; r < reps; r++) {
        /* Interleave so a thermal/load drift hits all three paths alike. */
        best_old = std::min(best_old, bench_old(pool, seq, frames));
        best_fold = std::min(best_fold, bench_fold(pool, seq, frames));
        best_new = std::min(best_new, bench_new(pool, seq, frames, false));
        best_id = std::min(best_id, bench_new(pool, seq, frames, true));
        best_pure = std::min(best_pure, bench_identity_pure(pool, seq, frames));
    }
    std::printf("  fold_key seul (min)    : %8.2f ns/lookup\n", best_fold);
    std::printf("  identité pure (min)    : %8.2f ns/lookup\n", best_pure);
    const double us_old = best_old / 1000.0, us_new = best_new / 1000.0, us_id = best_id / 1000.0;
    std::printf("\nper draw: old %.4f µs | fold+memo %.4f µs | identity %.4f µs\n", us_old, us_new, us_id);
    std::printf("gain on %u draws (one frame): old %.2f ms -> fold+memo %.2f ms (save %.2f ms), "
                "identity %.2f ms (save %.2f ms)\n",
                draws, us_old * draws / 1000.0, us_new * draws / 1000.0,
                (us_old - us_new) * draws / 1000.0, us_id * draws / 1000.0,
                (us_old - us_id) * draws / 1000.0);
    std::printf("against the 19 µs/draw median: lookup share old %.2f%% -> identity %.2f%%\n",
                100.0 * us_old / 19.0, 100.0 * us_id / 19.0);
    return 0;
}
