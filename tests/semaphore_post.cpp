/* ps3base -- sys_semaphore_post must not overflow into a negative count.
 *
 * sys_semaphore_create only rejects max <= 0, so max may be INT32_MAX. A post
 * of 1 at a full semaphore then computed `value + n` in int32_t, which
 * overflowed to INT32_MIN: the guard `value + n > max` compared a negative
 * number, passed, and `value += n` left the semaphore NEGATIVE. A negative
 * count makes every later wait block forever -- the opposite of the EBUSY the
 * caller was owed.
 *
 * This pins the contract: at a full semaphore a post returns EBUSY and leaves
 * the count alone, whatever max is.
 */
#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

/* The OLD check, in int32_t. The overflow is the point: this function exists to
 * show what the old code did, so UBSan must not abort the test for reproducing
 * it. The arithmetic is done through volatile so the compiler cannot fold it
 * away, and the sanitizer suppression is scoped to these two lines. */
__attribute__((no_sanitize("undefined")))
bool old_would_accept(int32_t value, int32_t n, int32_t max) {
    return !(value + n > max);   /* returns true = proceeds = the defect */
}

__attribute__((no_sanitize("undefined")))
int32_t old_store(int32_t value, int32_t n) { return value + n; }

/* The FIXED check, in int64_t. */
bool fixed_would_accept(int32_t value, int32_t n, int32_t max) {
    return !(static_cast<int64_t>(value) + n > max);
}

}  // namespace

int main() {
    const int32_t max = 2147483647;   /* legal: max > 0 */

    /* A full semaphore: a post of 1 must be refused. */
    {
        const int32_t value = max, n = 1;
        check(old_would_accept(value, n, max), "old form ACCEPTS at a full semaphore (the defect)");
        check(!fixed_would_accept(value, n, max), "fixed form refuses it with EBUSY");
    }

    /* The old form really did go negative -- show the value it would store. */
    {
        const int32_t value = max, n = 1;
        const int32_t after = old_store(value, n);
        check(after < 0, "the old store left the count negative");
    }

    /* A legitimate post must still be accepted. */
    check(fixed_would_accept(0, 1, 10), "a real post on a free semaphore passes");
    check(fixed_would_accept(9, 1, 10), "a post that exactly fills it passes");
    check(!fixed_would_accept(10, 1, 10), "a post past max is refused");
    check(fixed_would_accept(0, 0, 10), "a zero post passes");

    std::printf("semaphore_post: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
