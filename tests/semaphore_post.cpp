/* ps3base -- sys_semaphore_post must not overflow into a negative count.
 *
 * sys_semaphore_create only rejects max <= 0, so max may be INT32_MAX. A post
 * of 1 at a full semaphore then computed `value + n` in int32_t, which
 * overflowed to INT32_MIN: the guard `value + n > max` compared a negative
 * number, passed, and `value += n` left the semaphore NEGATIVE. A negative
 * count makes every later wait block forever -- the opposite of the EBUSY the
 * caller was owed.
 *
 * This drives the REAL decision function the handler calls
 * (lv2::semaphore_post_fits in lv2/sync.h), not a copy of it. An earlier
 * version of this test restated the arithmetic locally and passed with the bug
 * reintroduced in sync.cpp -- it documented the fix without protecting it.
 */
#include "lv2/sync.h"

#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

}  // namespace

int main() {
    const int32_t max = 2147483647;   /* legal: create only rejects max <= 0 */

    /* THE REGRESSION: a full semaphore must refuse a post of 1. With the old
     * int32_t arithmetic this returned true (accepted) and the store went
     * negative. */
    check(!lv2::semaphore_post_fits(max, 1, max), "a post at a full semaphore is refused");
    check(!lv2::semaphore_post_fits(max, max, max), "a huge post at a full semaphore is refused");

    /* The legitimate cases must still pass. */
    check(lv2::semaphore_post_fits(0, 1, 10), "a post on a free semaphore passes");
    check(lv2::semaphore_post_fits(9, 1, 10), "a post that exactly fills it passes");
    check(!lv2::semaphore_post_fits(10, 1, 10), "a post past max is refused");
    check(lv2::semaphore_post_fits(0, 0, 10), "a zero post passes");
    check(lv2::semaphore_post_fits(0, max, max), "a post of exactly max on an empty one passes");

    /* The boundary that made the bug invisible: value + n == INT32_MAX + 1. */
    check(!lv2::semaphore_post_fits(max - 1, 2, max), "a post that would cross INT32_MAX is refused");
    check(lv2::semaphore_post_fits(max - 1, 1, max), "a post that lands exactly on max passes");

    std::printf("semaphore_post: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
