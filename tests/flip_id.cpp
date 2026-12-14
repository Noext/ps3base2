/* The flip id: what buffer a presentation shows.
 *
 * The bug this pins is silent. GTA declares two display buffers, 0 at offset
 * 0x0 and 1 at 0x384000, alternates its flips 0/1, and every run's log said
 * "buffer 0" for the whole title's life. The packers disagree about where the
 * id lives, so the test walks the exact FIFO words the firmware writes and the
 * exact words GCM_FLIP_COMMAND writes, and checks the offset presented.
 *
 * No guest, no GPU, no environment: gpu/flip_id.h is the decode under test.
 */
#include "gpu/flip_id.h"

#include <cstdio>
#include <initializer_list>

using gpu::flipid::Tracker;

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); failures++; }
}

/* What cellGcmSetDisplayBuffer gave the runtime for this title (gowa-runA.log:
 * display buffer 0: offset 0x0 ..., display buffer 1: offset 0x384000), so a
 * presented id can be turned into the surface the guest actually rendered. */
struct Surface {
    uint32_t offset;
    uint32_t pitch;
    uint32_t width;
    uint32_t height;
};
static const Surface kBuffers[2] = {
    {0x000000u, 5120u, 1280u, 720u},
    {0x384000u, 5120u, 1280u, 720u},
};

/* FIFO words, filtered to the ones that present or name a buffer. The firmware
 * (libgcm_sys 0x33008948) writes, in order, 0x0004E944 + id, five semaphore
 * methods, then 0x0004E924 + 0x8000010F; GCM_FLIP_COMMAND writes one
 * 0x0004FEAC + id. Both forms are used here verbatim. */
static const uint32_t kHeadWord = 0x0004E924u;
static const uint32_t kQueueWord = 0x0004E944u;
static const uint32_t kCommandWord = 0x0004FEACu;
static const uint32_t kFlipHint = 0x8000010Fu;

/* Walk a packet stream the way the runtime's FIFO walker does: count in bits
 * 18-28, method in bits 2-15, argument one word later. */
static void walk(Tracker& t, const uint32_t* words, unsigned n, uint32_t* ids, unsigned& shown) {
    for (unsigned i = 0; i + 1 < n; i += 2) {
        const uint32_t word = words[i];
        const uint32_t arg = words[i + 1];
        const uint32_t method = word & 0xFFFCu;
        if (Tracker::is_queue(method)) {
            t.queue(method, arg);
            continue;
        }
        uint32_t id = 0;
        if (t.present(method, arg, id)) ids[shown++] = id;
    }
}

int main() {
    /* 1. The firmware's six flips, 0,1,0,1,0,1: the queue word carries the id
     *    and the flip word carries the 0xF sentinel that used to be read as
     *    buffer 15 (and then fell back to 0). */
    {
        Tracker t;
        uint32_t ids[8] = {};
        unsigned n = 0;
        for (uint32_t id : {0u, 1u, 0u, 1u, 0u, 1u}) {
            const uint32_t words[4] = {kQueueWord, id, kHeadWord, kFlipHint};
            walk(t, words, 4, ids, n);
        }
        check(n == 6, "six flip packets present six times");
        bool alternate = (n == 6);
        for (unsigned i = 0; i < n; i++) alternate = alternate && ids[i] == (i & 1u);
        check(alternate, "the presented ids are 0,1,0,1,0,1");
        const gpu::flipid::Window w = t.take_window();
        check(w.id[0] == 3 && w.id[1] == 3, "window counts three flips on each buffer");
        check(w.mismatch == 0, "an alternating title never repeats a buffer");
        check(w.no_id == 0, "both ids were named by the queue word");
        check(w.heads == 6, "six FLIP_HEAD packets were seen");
        /* The offset is what the guest rendered into: id * 0x384000. */
        for (unsigned i = 0; i < n; i++)
            check(kBuffers[ids[i]].offset == ids[i] * 0x384000u, "presented offset is id * 0x384000");
    }

    /* 2. GCM_FLIP_COMMAND: the argument is the id itself (RPCS3
     *    cellGcmSetPrepareFlip). Six of them present six different surfaces. */
    {
        Tracker t;
        uint32_t ids[8] = {};
        unsigned n = 0;
        for (uint32_t id : {0u, 1u, 0u, 1u, 0u, 1u}) {
            const uint32_t words[2] = {kCommandWord, id};
            walk(t, words, 2, ids, n);
        }
        check(n == 6, "six FLIP_COMMAND packets present six times");
        bool alternate = (n == 6);
        for (unsigned i = 0; i < n; i++) alternate = alternate && ids[i] == (i & 1u);
        check(alternate, "FLIP_COMMAND ids are 0,1,0,1,0,1");
        const gpu::flipid::Window w = t.take_window();
        check(w.command == 6, "the window counts six FLIP_COMMAND packets");
        check(w.mismatch == 0 && w.no_id == 0, "FLIP_COMMAND needs no fallback");
    }

    /* 3. One packet, one frame: once FLIP_COMMAND is in use, a FLIP_HEAD packet
     *    moves a head and must not present a second time. */
    {
        Tracker t;
        uint32_t ids[8] = {};
        unsigned n = 0;
        const uint32_t frames[] = {kCommandWord, 1u, kQueueWord, 0u, kHeadWord, kFlipHint};
        walk(t, frames, 6, ids, n);
        check(n == 1 && ids[0] == 1, "FLIP_COMMAND presents once, the head packet does not");
    }

    /* 4. FLIP_HEAD with no queue: nothing names a buffer. The decode says so
     *    (no_id) and presents 0, which is exactly what every run logged before
     *    the id was read; the counter is what makes it visible instead of
     *    silent. */
    {
        Tracker t;
        uint32_t ids[8] = {};
        unsigned n = 0;
        for (int i = 0; i < 2; i++) {
            const uint32_t words[2] = {kHeadWord, kFlipHint};
            walk(t, words, 2, ids, n);
        }
        const gpu::flipid::Window w = t.take_window();
        check(n == 2 && ids[0] == 0 && ids[1] == 0, "no queue: buffer 0, as before");
        check(w.no_id == 2, "both presentations are reported as unnamed");
        check(w.mismatch == 1, "two identical buffers are one mismatch");
    }

    /* 5. A hint word that really does carry a small id (bit 31 set, low nibble
     *    <= 7) is read as the buffer instead of being discarded. */
    {
        Tracker t;
        uint32_t ids[8] = {};
        unsigned n = 0;
        const uint32_t words[2] = {kHeadWord, 0x80000001u};
        walk(t, words, 2, ids, n);
        check(n == 1 && ids[0] == 1, "hint word with a low nibble id presents that buffer");
    }

    /* 6. A flip on a head that was never named still displays what the guest
     *    last announced, instead of a hard-coded 0. */
    {
        Tracker t;
        uint32_t ids[8] = {};
        unsigned n = 0;
        const uint32_t words[] = {kQueueWord, 1u, 0x0004E920u, kFlipHint};
        walk(t, words, 4, ids, n);
        check(n == 1 && ids[0] == 1, "a flip on the other head uses the last queued buffer");
        const gpu::flipid::Window w = t.take_window();
        check(w.no_id == 0, "the last queued buffer names it");
    }

    /* 7. The decode that was there before, on the same six frames: read the flag
     *    word's low nibble as a buffer, and when it is 15 read the driver's
     *    head+0x14 register. That register is 0 by the time the flip executes --
     *    the run logs say so, 67 lines of "flip N (buffer 0)" -- so the old
     *    decode presents buffer 0 six times. The new one keeps the id in host
     *    memory when the queue packet arrives and does not read the register
     *    back, which is what makes the difference. */
    {
        const uint32_t flip_register = 0; /* measured: every run logged buffer 0 */
        uint32_t old_ids[6] = {};
        for (unsigned i = 0; i < 6; i++) {
            const uint32_t v = kFlipHint;
            uint32_t buffer = (v & 0x80000000u) ? (v & 0xFu) : 0u;
            if ((v & 0x80000000u) && buffer > 7u) buffer = flip_register;
            old_ids[i] = buffer;
        }
        bool all_zero = true;
        for (unsigned i = 0; i < 6; i++) all_zero = all_zero && old_ids[i] == 0;
        check(all_zero, "the previous decode presented buffer 0 for all six flips");

        Tracker t;
        uint32_t ids[8] = {};
        unsigned n = 0;
        for (uint32_t id : {0u, 1u, 0u, 1u, 0u, 1u}) {
            const uint32_t words[4] = {kQueueWord, id, kHeadWord, kFlipHint};
            walk(t, words, 4, ids, n);
        }
        bool alternate = (n == 6);
        for (unsigned i = 0; i < n; i++) alternate = alternate && ids[i] == (i & 1u);
        check(alternate, "the new decode presents the queued id without re-reading the register");
    }

    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("flip_id: ok\n");
    return 0;
}
