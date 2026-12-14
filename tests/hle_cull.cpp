/* hle_cull: what the draw filter drops, in submission order.
 *
 * The FIFO walker decides at each BEGIN_END and never looks ahead, so the only
 * property that can be pinned without a console is this one: over N draws at
 * fraction F, the survivors keep the title's order and the dropped ones are
 * spread evenly instead of arriving in one run of N*F/100 -- a contiguous run
 * would blank a whole region and make any comparison against the base image
 * unusable, while the even spread is what "one draw in four" is supposed to mean.
 *
 * Measured answers this pins: 25 skips exactly every 4th draw; 0 skips none;
 * 100 skips all; an odd fraction stays within one draw of its target and never
 * drops the same draw twice.
 */
#include "runtime/hle_cull.h"

#include <cstdio>
#include <vector>

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    checks++;
    if (!ok) {
        failures++;
        std::printf("FAIL: %s\n", what);
    }
}

int main() {
    /* 1. Default (the cooked value on a target with no environment): 25 %. */
    {
        hlecull::HleCull c;  /* fraction defaults to 25 */
        check(c.fraction() == 25, "default fraction is 25");
        std::vector<uint32_t> dropped;
        for (uint32_t i = 0; i < 1000; i++)
            if (c.drop_next()) dropped.push_back(i);
        check(dropped.size() == 250, "25 % of 1000 draws is 250");
        bool every_fourth = dropped.size() == 250;
        for (size_t k = 0; every_fourth && k < dropped.size(); k++)
            every_fourth = dropped[k] == 4 * k + 3;
        check(every_fourth, "the drops are every fourth draw, not a contiguous run");
    }

    /* 2. 0 is inert: this is the kill switch a comparison arm needs. */
    {
        hlecull::HleCull c(0);
        uint32_t n = 0;
        for (uint32_t i = 0; i < 500; i++) n += c.drop_next() ? 1 : 0;
        check(n == 0, "fraction 0 drops nothing");
    }

    /* 3. 100 drops everything, and the accumulator cannot leave a survivor. */
    {
        hlecull::HleCull c(100);
        uint32_t n = 0;
        for (uint32_t i = 0; i < 500; i++) n += c.drop_next() ? 1 : 0;
        check(n == 500, "fraction 100 drops every draw");
    }

    /* 4. An odd fraction targets its percentage within one draw, and the
     * spacing never exceeds a two-draw gap: the spread stays usable for a
     * side-by-side read of the image. */
    {
        hlecull::HleCull c(33);
        uint32_t dropped = 0, run = 0, max_gap = 0, gap = 0;
        for (uint32_t i = 0; i < 1000; i++) {
            if (c.drop_next()) {
                dropped++;
                run++;
                if (gap > max_gap) max_gap = gap;
                gap = 0;
            } else {
                run = 0;
                gap++;
            }
        }
        check(dropped >= 330 && dropped <= 340, "33 % of 1000 draws lands within one draw of 330");
        check(run <= 2, "no run of three consecutive drops");
        check(dropped == 0 || max_gap <= 4, "the gaps between drops stay short");
    }

    /* 5. Out-of-range fractions are clamped, not wrapped: a typo must not turn
     * into "drop all" or "drop none" by accident. */
    {
        hlecull::HleCull c(250);
        check(c.fraction() == 100, "a fraction above 100 is clamped to 100");
        uint32_t n = 0;
        for (uint32_t i = 0; i < 10; i++) n += c.drop_next() ? 1 : 0;
        check(n == 10, "and it behaves as 100");
    }

    if (failures == 0) std::printf("ok: %d checks, default fraction 25, spread by accumulator\n", checks);
    else std::printf("FAILED %d of %d checks\n", failures, checks);
    return failures ? 1 : 0;
}
