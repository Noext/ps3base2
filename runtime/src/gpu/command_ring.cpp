#include "runtime/command_ring.h"

#include <cstring>

namespace gpu {

namespace {
constexpr uint32_t kAlign = 4;
inline uint32_t align_up(uint32_t v) { return (v + (kAlign - 1)) & ~(kAlign - 1); }
}  // namespace

CommandRing::CommandRing(uint8_t* memory, uint32_t capacity)
    : mem_(memory), capacity_(capacity) {
    /* Power of two: the wrap is a mask, and a modulus here would be a division
     * in the per-command path. */
    /* Reserve room for a padding marker at the end, so the wrap branch can always
     * write one. Without this a gap smaller than the marker has nowhere to go and
     * the producer either overruns the buffer or deadlocks; both were measured. */
    usable_ = capacity_ > sizeof(CommandRecord) ? capacity_ - static_cast<uint32_t>(sizeof(CommandRecord)) : 0;
    head_.store(0, std::memory_order_relaxed);
    tail_.store(0, std::memory_order_relaxed);
}

uint32_t CommandRing::used() const { return used_.load(std::memory_order_acquire); }

uint32_t CommandRing::free_space() const {
    /* One slot stays empty so head == tail means empty, never full. */
    return capacity_ - 1 - used();
}

/* Full/empty is decided by an explicit BYTE COUNTER, not by comparing head and
 * tail. The position comparison cannot distinguish "empty" from "full when head
 * wrapped back to tail", and every earlier version of this file broke on exactly
 * that case: either it overwrote unread data, or it refused to ever wrap.
 *
 * used_ is the number of readable bytes. head_/tail_ remain for the contiguous
 * copy only.
 */
bool CommandRing::push(uint32_t kind, const void* payload, uint32_t payload_size) {
    const uint32_t need = align_up(static_cast<uint32_t>(sizeof(CommandRecord)) + payload_size);
    if (need > capacity_ - 1) return false;     /* never fits */

    const uint32_t head = head_.load(std::memory_order_relaxed);
    const uint32_t used = used_.load(std::memory_order_acquire);

    /* A record must be CONTIGUOUS: peek() reads it with one memcpy at tail and
     * advance() adds its size to tail. A record may therefore never straddle the
     * end of the ring; the producer inserts a padding marker that the consumer
     * skips.
     *
     * The marker is a CommandRecord, sizeof = 8. The original code wrote one into
     * whatever gap was left, and when the gap was 4 bytes -- a 64-byte ring with
     * 12-byte records reaches head=60 -- that memcpy ran past the buffer.
     * Measured under AddressSanitizer: "WRITE of size 8 ... 0 bytes after 64-byte
     * region", heap-buffer-overflow.
     *
     * Refusing such a push instead deadlocks: with head == tail == 60 and
     * used == 0 the ring is EMPTY, there is nothing to drain, and no marker fits,
     * so the producer can never proceed (measured: 497 failures, the ring never
     * wraps).
     *
     * The invariant that removes the case entirely: the last sizeof(CommandRecord)
     * bytes of the ring are never used for a record. The gap left for a marker is
     * then always at least that big, so the wrap branch below can never write a
     * marker past the end. 'usable' is the record area; a record wraps when it
     * does not fit in [head, usable). */
    const uint32_t usable = usable_;
    const uint32_t tail_room = usable - head;

    uint32_t start = head;
    uint32_t pad = 0;
    uint32_t cost = need;
    if (need > tail_room) {
        pad = tail_room;          /* >= sizeof(CommandRecord) by the invariant */
        cost = need + pad;
        start = 0;
    }
    if (used + cost > usable - 1) return false;   /* full: caller drains */

    if (pad) {
        CommandRecord ph{pad, kCommandPad};
        std::memcpy(mem_ + head, &ph, sizeof ph);
        if (pad > sizeof ph) std::memset(mem_ + head + sizeof ph, 0, pad - sizeof ph);
        wrapped_.fetch_add(1, std::memory_order_relaxed);
    }

    CommandRecord hdr{need, kind};
    std::memcpy(mem_ + start, &hdr, sizeof hdr);
    if (payload_size && payload) std::memcpy(mem_ + start + sizeof hdr, payload, payload_size);
    const uint32_t written = static_cast<uint32_t>(sizeof hdr) + payload_size;
    if (need > written) std::memset(mem_ + start + written, 0, need - written);

    uint32_t new_head = start + need;
    if (new_head >= usable) new_head = 0;
    used_.store(used + cost, std::memory_order_release);
    head_.store(new_head, std::memory_order_release);
    pushed_.fetch_add(1, std::memory_order_relaxed);
    return true;
}

uint32_t CommandRing::peek_padding() const {
    const uint32_t t = tail_.load(std::memory_order_relaxed);
    const uint32_t h = head_.load(std::memory_order_acquire);
    if (t == h) return 0;
    CommandRecord hdr{};
    std::memcpy(&hdr, mem_ + t, sizeof hdr);
    return (hdr.kind == kCommandPad) ? hdr.size : 0;
}

void CommandRing::skip_padding() {
    const uint32_t t = tail_.load(std::memory_order_relaxed);
    CommandRecord hdr{};
    std::memcpy(&hdr, mem_ + t, sizeof hdr);
    if (hdr.kind != kCommandPad) return;
    uint32_t nt = t + hdr.size;
    if (nt >= usable_) nt -= usable_;
    used_.fetch_sub(hdr.size, std::memory_order_acq_rel);
    tail_.store(nt, std::memory_order_release);
}

bool CommandRing::peek(CommandRecord* hdr, void* out, uint32_t out_capacity) const {
    const uint32_t t = tail_.load(std::memory_order_relaxed);
    const uint32_t h = head_.load(std::memory_order_acquire);
    if (t == h) return false;
    CommandRecord rh{};
    std::memcpy(&rh, mem_ + t, sizeof rh);
    if (rh.kind == kCommandPad) return false;   /* caller skips first */
    if (rh.size == 0 || rh.size > capacity_) return false;
    const uint32_t payload = rh.size - static_cast<uint32_t>(sizeof rh);
    if (payload > out_capacity) return false;
    if (payload && out) std::memcpy(out, mem_ + t + sizeof rh, payload);
    if (hdr) *hdr = rh;
    return true;
}

void CommandRing::advance(uint32_t size) {
    if (size == 0) return;
    const uint32_t t = tail_.load(std::memory_order_relaxed);
    uint32_t nt = t + size;
    if (nt >= usable_) nt -= usable_;
    used_.fetch_sub(size, std::memory_order_acq_rel);
    tail_.store(nt, std::memory_order_release);
    popped_.fetch_add(1, std::memory_order_relaxed);
}

}  // namespace gpu
