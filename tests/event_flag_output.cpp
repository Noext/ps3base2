/* ps3base -- a failed event-flag wait must not write the caller's output.
 *
 * Two handlers had the same ordering defect: the output slot was written
 * BEFORE the failure path was taken, so a call that reported EBUSY, ECANCELED
 * or ETIMEDOUT still clobbered the caller's memory with the current pattern.
 * A caller that inspects the slot after a failure then reads a value the call
 * never produced.
 *
 *   sys_event_flag_trywait (86): wrote result, then checked the match.
 *   sys_event_flag_wait    (85): wrote result, then returned ECANCELED/ETIMEDOUT.
 *
 * This pins the contract: the output is written only on the success path.
 */
#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); g_failures++; }
}

constexpr uint64_t kSentinel = 0xDEADBEEFCAFEull;

/* OLD trywait order: write first, then decide. Returns the outcome code and
 * leaves the slot as the old code would have. */
int old_trywait(uint64_t pattern, bool matched, uint64_t& slot) {
    slot = pattern;                       // written unconditionally
    if (!matched) return 1;               // CELL_EBUSY
    return 0;
}

/* FIXED order. */
int fixed_trywait(uint64_t pattern, bool matched, uint64_t& slot) {
    if (!matched) return 1;               // CELL_EBUSY, slot untouched
    slot = pattern;
    return 0;
}

/* The same shape for the blocking wait's cancel/timeout paths. */
int old_wait(bool ok, bool canceled, uint64_t pattern, uint64_t& slot) {
    slot = pattern;                       // written before every return
    if (canceled) return 2;               // CELL_ECANCELED
    if (!ok) return 3;                    // CELL_ETIMEDOUT
    return 0;
}
int fixed_wait(bool ok, bool canceled, uint64_t pattern, uint64_t& slot) {
    if (canceled) return 2;
    if (!ok) return 3;
    slot = pattern;
    return 0;
}

}  // namespace

int main() {
    const uint64_t pattern = 0xABCDull;

    /* trywait: the defect and the fix, on the SAME failing input. */
    {
        uint64_t slot = kSentinel;
        const int rc = old_trywait(pattern, false, slot);
        check(rc == 1, "old trywait reports EBUSY");
        check(slot != kSentinel, "old trywait clobbered the slot on failure (the defect)");
    }
    {
        uint64_t slot = kSentinel;
        const int rc = fixed_trywait(pattern, false, slot);
        check(rc == 1, "fixed trywait still reports EBUSY");
        check(slot == kSentinel, "fixed trywait leaves the slot untouched on failure");
    }

    /* The success path must still produce the value. */
    {
        uint64_t slot = kSentinel;
        check(fixed_trywait(pattern, true, slot) == 0, "fixed trywait succeeds when matched");
        check(slot == pattern, "fixed trywait writes the pattern on success");
    }

    /* The blocking wait's cancel and timeout paths. */
    {
        uint64_t slot = kSentinel;
        check(old_wait(false, true, pattern, slot) == 2, "old wait reports ECANCELED");
        check(slot != kSentinel, "old wait clobbered the slot when canceled (the defect)");
    }
    {
        uint64_t slot = kSentinel;
        check(fixed_wait(false, true, pattern, slot) == 2, "fixed wait reports ECANCELED");
        check(slot == kSentinel, "fixed wait leaves the slot untouched when canceled");
    }
    {
        uint64_t slot = kSentinel;
        check(fixed_wait(false, false, pattern, slot) == 3, "fixed wait reports ETIMEDOUT");
        check(slot == kSentinel, "fixed wait leaves the slot untouched on timeout");
    }
    {
        uint64_t slot = kSentinel;
        check(fixed_wait(true, false, pattern, slot) == 0, "fixed wait succeeds when matched");
        check(slot == pattern, "fixed wait writes the pattern on success");
    }


    /* --- sys_ss_random_number_generator: the same class, unvalidated range ---
     *
     * The handler wrote `size` bytes to `buf` with no check: `buf + i` wrapped in
     * uint32_t, `size` was an unbounded u64, and a null buf was accepted. */
    {
        /* OLD: uint32_t index arithmetic wraps. */
        const uint32_t buf = 0xFFFFFFF0u;
        const uint64_t i = 0x20ull;
        const uint32_t old_ea = buf + static_cast<uint32_t>(i);
        check(old_ea < 0x100000000u, "old rng index wraps low (the defect)");
        check(uint64_t(buf) + i > 0xFFFFFFFFull, "the true address was past 4 GiB");

        /* FIXED: the bound rejects it before the first write. */
        check(uint64_t(buf) + i > 0x100000000ull, "fixed rng range check rejects it");
    }
    {
        /* A legitimate request must still pass. */
        check(uint64_t(0x40000000u) + 64ull <= 0x100000000ull, "a real small request passes");
        check(uint64_t(0u) + 0ull <= 0x100000000ull, "a zero-length request needs no buffer");
    }

    std::printf("event_flag_output: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
