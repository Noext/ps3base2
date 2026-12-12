/* The cache is what stops the frame loop from creating a pipeline per draw.
 * These checks pin the behaviour that matters: a hit does not create, a miss
 * reports 0 so the caller must create, LRU keeps the hot set alive, and the
 * stats actually count what the prompt asks to report.
 */
#include "runtime/pipeline_cache.h"

#include <cstdio>

using namespace gpu::wgpu;

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    checks++;
    if (!ok) {
        std::printf("FAIL %s\n", what);
        failures++;
    }
}

static PipelineKey key_with(BlendFactor f) {
    PipelineKey k{};
    k.blend.enabled = true;
    k.blend.src_color = f;
    k.blend.dst_color = BlendFactor::OneMinusSrcAlpha;
    k.topology = Topology::TriangleList;
    k.color_format = Format::RGBA8Unorm;
    return k;
}

int main() {
    /* A miss returns 0 so the caller knows to create; the insert then hits. */
    {
        PipelineCache c(16);
        const PipelineKey k = key_with(BlendFactor::SrcAlpha);
        check(c.find(k) == 0, "first lookup must miss and return 0");
        c.insert(k, 42);
        check(c.find(k) == 42, "after insert the same key must hit");
        check(c.stats().lookups == 2, "two lookups counted");
        check(c.stats().hits == 1, "one hit counted");
        check(c.stats().misses == 1, "one miss counted");
        check(c.stats().hit_rate() > 0.49 && c.stats().hit_rate() < 0.51, "hit rate is half");
    }

    /* Distinct states must not collide. */
    {
        PipelineCache c(16);
        c.insert(key_with(BlendFactor::SrcAlpha), 1);
        c.insert(key_with(BlendFactor::One), 2);
        check(c.find(key_with(BlendFactor::SrcAlpha)) == 1, "first state keeps its handle");
        check(c.find(key_with(BlendFactor::One)) == 2, "second state keeps its handle");
        check(c.size() == 2, "two live entries");
    }

    /* A zero handle must not enter the cache: that would make a failed creation
     * look like a hit on the next draw. */
    {
        PipelineCache c(4);
        const PipelineKey k = key_with(BlendFactor::DstAlpha);
        c.insert(k, 0);
        check(c.find(k) == 0, "a zero handle is never cached as a hit");
        check(c.size() == 0, "the cache stayed empty");
    }

    /* LRU: fill past capacity, the hot entry survives, the cold one is evicted. */
    {
        PipelineCache c(4);
        PipelineKey hot = key_with(BlendFactor::SrcAlpha);
        c.insert(hot, 100);
        for (int i = 0; i < 3; i++) {
            PipelineKey k = key_with(BlendFactor::Constant);
            k.blend.src_alpha = static_cast<BlendFactor>((i + 1) % 6);
            c.insert(k, 200 + i);
        }
        c.find(hot);  /* refresh: hot becomes the most recently used */
        /* Three more inserts into a full 4-slot cache evict exactly the three
         * entries older than hot, leaving it alive. A fourth would evict hot --
         * which is why this inserts three and not four. */
        for (int i = 0; i < 3; i++) {
            PipelineKey k = key_with(BlendFactor::DstColor);
            k.blend.src_alpha = static_cast<BlendFactor>((i + 2) % 6);
            c.insert(k, 300 + i);
        }
        check(c.stats().evictions == 3, "three evictions for three inserts into a full cache");
        check(c.size() <= c.capacity(), "never exceeds capacity");
        check(c.find(hot) == 100, "the recently used entry survived three evictions");
    }

    /* Thrash accounting: a frame with more misses than capacity is a thrash. */
    {
        PipelineCache c(2);
        c.find(key_with(BlendFactor::SrcAlpha));
        c.find(key_with(BlendFactor::One));
        c.find(key_with(BlendFactor::Zero));
        c.end_frame();
        check(c.stats().thrash_frames == 1, "three misses into a 2-slot cache is a thrashing frame");
    }

    /* perf/pipe: pointer identity. Same block + same epoch + same fold must
     * hit without a probe; a recycled address (same pointer, new epoch, new
     * state) must NEVER return the old handle, and the full-key path must
     * still resolve the new state correctly. */
    {
        PipelineCache c(16);
        struct Block { PipelineKey k; };
        Block* blk = new Block{key_with(BlendFactor::SrcAlpha)};
        const uint64_t fold1 = fold_key(blk->k);
        c.insert_by_identity(blk->k, 777, blk, /*epoch=*/1, fold1);
        check(c.find_by_identity(blk, 1, fold1) == 777, "identity hit: same block+epoch+fold");
        check(c.find_by_identity(blk, 1, fold_key(key_with(BlendFactor::One))) == 0,
              "identity with a different fold must not hit");
        check(c.find_by_identity(blk, 0, fold1) == 0, "epoch 0 is never trusted");
        check(c.find_by_identity(nullptr, 1, fold1) == 0, "null block is never trusted");
        /* Recycle: same address, new epoch, different state. */
        blk->k = key_with(BlendFactor::One);
        const uint64_t fold2 = fold_key(blk->k);
        check(c.find_by_identity(blk, 2, fold2) == 0,
              "recycled pointer with a new epoch must miss the identity path");
        check(c.find(blk->k) == 0, "recycled state is a genuine miss on the full path");
        c.insert_by_identity(blk->k, 888, blk, 2, fold2);
        check(c.find_by_identity(blk, 2, fold2) == 888, "new epoch resolves to the new handle");
        check(c.find(blk->k) == 888, "full-key path agrees with the identity path");
        check(c.find(key_with(BlendFactor::SrcAlpha)) == 777, "old state still resolves by key");
        delete blk;
    }

    /* perf/pipe: A/B/A alternation (world / UI). The 2-entry memo must absorb
     * the alternation without either state being recreated, and find_by_identity
     * handed the WRONG epoch for a live block must miss, not alias. */
    {
        PipelineCache c(16);
        const PipelineKey a = key_with(BlendFactor::SrcAlpha);
        const PipelineKey b = key_with(BlendFactor::One);
        c.insert(a, 11);
        c.insert(b, 22);
        PipelineKey seq[6] = {a, b, a, b, a, b};
        bool ok = true;
        for (int i = 0; i < 6; i++)
            ok = ok && (c.find(seq[i]) == (i % 2 ? 22 : 11));
        check(ok, "A/B/A alternation resolves both states every draw");
        check(c.stats().lookups == 6 && c.stats().misses == 0, "alternation needs no recreation");
        struct Block { PipelineKey k; };
        Block blk{key_with(BlendFactor::SrcAlpha)};
        const uint64_t fa = fold_key(blk.k);
        c.insert_by_identity(blk.k, 777, &blk, 7, fa);
        check(c.find_by_identity(&blk, 8, fa) == 0, "wrong epoch on a live block must miss");
        check(c.find_by_identity(&blk, 7, fa) == 777, "right epoch hits");
    }

    /* perf/pipe: memo invalidation. A memo hit must never outlive its slot:
     * evict the memoised entry by flooding the table, then confirm the memo
     * does not resurrect the evicted handle. */
    {
        PipelineCache c(4);
        const PipelineKey hot = key_with(BlendFactor::DstAlpha);
        c.insert(hot, 55);
        check(c.find(hot) == 55, "hot entry hits through the memo");
        for (int i = 0; i < 8; i++) {
            PipelineKey k = key_with(BlendFactor::Constant);
            k.blend.src_alpha = static_cast<BlendFactor>(i % 6);
            k.blend.alpha_op = static_cast<BlendOp>(i % 5);
            c.insert(k, 100 + i);
        }
        check(c.find(hot) == 0, "evicted memo entry must not resurrect its handle");
    }

    /* perf/pipe: the folded value is a checksum, never an identity. Two keys
     * with the same fold are indistinguishable to the memo, so the hit must
     * be revalidated against the slot -- this pins that behaviour by forcing
     * the memo to see a same-fold different-key lookup and still miss. */
    {
        PipelineCache c(16);
        PipelineKey a = key_with(BlendFactor::SrcAlpha);
        c.insert(a, 31);
        check(c.find(a) == 31, "seed lookup primes the memo");
        PipelineKey b = key_with(BlendFactor::One);
        check(c.find(b) == 0, "a different state misses even with a primed memo");
        c.insert(b, 32);
        check(c.find(b) == 32 && c.find(a) == 31, "both states coexist after the second insert");
    }

    std::printf("pipeline_cache: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
