#pragma once

#include <cstdint>

/* HLE-CULL -- EXPERIENCE HORS FIDELITE (docs/perf/HLECULL.md).
 *
 * The decision half of the draw filter, kept out of the FIFO walker so it can be
 * checked by a test instead of by a run: the walker's skip order is the only part
 * of the experiment whose answer can be known without a console.
 *
 * What it decides: given the draws' submission order and a percentage 0..100,
 * drop a spread of them, keeping the survivors in the order the title emitted
 * them (skip, never reorder -- a reorder would change what a stencil or a
 * blending chain sees).
 *
 * The fraction is spread by a running accumulator rather than by a per-frame
 * sort: no lookahead means the walker can decide at the BEGIN_END the moment it
 * decodes it, and no buffer means nothing is held back to the next image. At 25
 * this drops exactly every fourth draw; at 0, nothing; at 100, everything.
 *
 * NOT a general filter: the criterion is draw *position*, not draw size, so the
 * cost saved varies with what the title happens to emit. A size criterion is not
 * available at this point of the FIFO walk -- the vertex count only arrives with
 * the DRAW method itself, one word before the geometry -- and a per-frame sort
 * would need the whole image buffered, which is the very thing that costs.
 */
namespace hlecull {

class HleCull {
public:
    explicit HleCull(uint32_t fraction = 25)
        : fraction_(fraction > 100 ? 100u : fraction) {}

    /* One draw block, called once per BEGIN_END that opens a primitive, in
     * submission order. True = this block's geometry is dropped. */
    bool drop_next() {
        if (!fraction_) return false;
        acc_ += fraction_;
        if (acc_ < 100) return false;
        acc_ -= 100;
        return true;
    }

    uint32_t fraction() const { return fraction_; }

private:
    uint32_t fraction_;
    uint32_t acc_ = 0;
};

}  // namespace hlecull
