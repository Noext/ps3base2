#ifndef PS3BASE_GPU_FLIP_ID_H
#define PS3BASE_GPU_FLIP_ID_H

/* Which display buffer a flip presents, and where the buffer number comes from.
 *
 * Two packets can ask for a presentation and they do not store the buffer the
 * same way:
 *
 *   GCM_FLIP_COMMAND (0xFEAC)  the argument IS the buffer id. RPCS3 writes it
 *                              with make_command(current, GCM_FLIP_COMMAND,
 *                              {id}) after refusing id > 7
 *                              (cellGcmSys.cpp:672-686, master), which is what
 *                              the title reaches through _cellGcmSetFlipCommand.
 *
 *   GCM_FLIP_HEAD    (0xE920 / 0xE924)
 *                              selects the display head, it does not carry a
 *                              buffer. The firmware's own _cellGcmSetFlipCommand
 *                              (libgcm_sys, 0x33008a40..0x33008ac8) announces the
 *                              id with a queue word, 0x0004E944 + id, and then
 *                              flips with 0x0004E924 + 0x8000010F. Bit 31 is a
 *                              flag and the low nibble is 0xF -- a sentinel that
 *                              means "use the id you were queued", not buffer 15.
 *
 * Reading that 0xF as a buffer number is what produced "buffer 0" for the whole
 * of every GTA run: 15 > 7 sent the decode to the driver's head+0x14 register,
 * which this runtime only fills from a queue packet, and the fallback was 0.
 *
 * This header is pure: no guest memory, no allocation, no environment. The
 * caller resolves the id and presents it, and the counters it leaves behind are
 * what the five-second "flip: id0=.. id1=.. mismatch=.." line reports.
 */
#include <cstdint>

namespace gpu {
namespace flipid {

constexpr uint32_t kHeads = 8;

struct Window {
    uint64_t id[kHeads] = {};
    uint64_t mismatch = 0; /* the same buffer presented twice in a row */
    uint64_t no_id = 0;    /* nothing identified the buffer: fell back to 0 */
    uint64_t heads = 0;    /* 0xE920/0xE924 packets seen in the window */
    uint64_t command = 0;  /* 0xFEAC packets seen in the window */
};

struct Tracker {
    uint32_t queued[kHeads] = {};
    bool queued_set[kHeads] = {};
    /* The most recent queue, whatever head it named: a head that was never named
     * still displays what the guest last announced, which is a better answer than
     * a hard-coded 0 and is counted the same way. */
    uint32_t last_queued = 0;
    bool any_queued = false;
    uint32_t last = 0;
    bool have_last = false;
    /* Once a title speaks GCM_FLIP_COMMAND, 0xE920/0xE924 are head markers and
     * must not present a second time: one packet, one frame. */
    bool command_seen = false;
    Window win;

    static bool is_queue(uint32_t method) { return method >= 0xE940 && method < 0xE95C; }

    /* GCM_QUEUE (0xE940 + head*4): the guest names the buffer the next flip of
     * that head will display. */
    void queue(uint32_t method, uint32_t arg) {
        if (!is_queue(method)) return;
        const uint32_t head = (method - 0xE940) / 4;
        if (head >= kHeads) return;
        queued[head] = arg & 7u;
        queued_set[head] = true;
        last_queued = queued[head];
        any_queued = true;
    }

    /* Returns true when this packet presents, with `id` set to the buffer.
     * Returns false for the packets that only move a head. */
    bool present(uint32_t method, uint32_t arg, uint32_t& id) {
        if (method == 0xFEAC) {
            command_seen = true;
            win.command++;
            id = arg & 7u;
            note(id);
            return true;
        }
        if (method != 0xE920 && method != 0xE924) return false;
        win.heads++;
        if (command_seen) return false; /* head marker: the flip came on 0xFEAC */
        const uint32_t head = (method - 0xE920) / 4;
        if (head >= kHeads) return false;
        if (queued_set[head]) {
            id = queued[head];
        } else if (any_queued) {
            id = last_queued;
        } else if ((arg & 0x80000000u) && (arg & 0xFu) <= 7u) {
            /* Some titles put the buffer straight in the flag word. */
            id = arg & 7u;
        } else {
            id = 0;
            win.no_id++;
        }
        note(id);
        return true;
    }

    void note(uint32_t id) {
        id &= 7u;
        win.id[id]++;
        if (have_last && id == last) win.mismatch++;
        last = id;
        have_last = true;
    }

    /* Hand over the window's counters and start a new one. */
    Window take_window() {
        Window w = win;
        win = Window{};
        return w;
    }
};

}  // namespace flipid
}  // namespace gpu

#endif  // PS3BASE_GPU_FLIP_ID_H
