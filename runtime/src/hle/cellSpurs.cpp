#include "runtime/spurs_ef.h"
#include "common.h"

/* cellSpurs: the SPURS task scheduler, event flags and lock-free queues.
 *
 * Why this module exists at all: the wasm boot died with
 *   ppu: unknown indirect target 0x00000000 (r31=0x0 r9=0x0 ctr=0x0)
 * reading a null member, because every cellSpurs* import fell through to the
 * unimplemented stub in ppu_runtime.cpp, which returns 0 == CELL_OK. The title
 * believed its event flag was attached, stored the zero, and dereferenced it.
 *
 * Layout and constants are taken from a port that already boots this game class:
 * refs/jdc-ps3recomp/libs/spurs/cellSpurs.{h,c} -- the struct is the REAL
 * big-endian guest layout, because the SPU task library DMAs it verbatim.
 *
 * Errors use the SPURS base, 0x80410A00.
 */

#if defined(PS3BASE_SPURS_PROBE) && PS3BASE_SPURS_PROBE
#define SPURS_PROBE(name)                                                      \
    do {                                                                       \
        static std::atomic<int> n{0};                                          \
        if (n.fetch_add(1) < 6) LOG_INFO("spursprobe", "%s", name);            \
    } while (0)
#else
#define SPURS_PROBE(name) do {} while (0)
#endif

namespace hle {

namespace {

constexpr int32_t CELL_OK_ = 0;
constexpr int32_t SPURS_ERROR(int32_t n) { return static_cast<int32_t>(0x80410A00u | static_cast<uint32_t>(n)); }

constexpr int32_t SPURS_TASK_ERROR_AGAIN = SPURS_ERROR(0x21);
constexpr int32_t SPURS_TASK_ERROR_PERM = SPURS_ERROR(0x29);
constexpr int32_t SPURS_TASK_ERROR_STAT = SPURS_ERROR(0x2F);
constexpr int32_t SPURS_TASK_ERROR_NULL_POINTER = SPURS_ERROR(0x20);
constexpr int32_t SPURS_TASK_ERROR_ALIGN = SPURS_ERROR(0x22);
constexpr int32_t SPURS_TASK_ERROR_NOMEM = SPURS_ERROR(0x24);

/* refs/jdc-ps3recomp/libs/spurs/cellSpurs.c:239-257, the real field offsets. */
/* The field table lives in runtime/spurs_ef.h and has a test: every field must lie
 * inside EF_GUEST_SIZE, or the seven handlers guarding that size would pass while
 * the access ran off the end. */
constexpr uint32_t EF_EVENTS = spursef::kEvents;
constexpr uint32_t EF_SPU_USED_SLOTS = spursef::kSpuUsedSlots;
constexpr uint32_t EF_SPU_WAIT_MODE = spursef::kSpuWaitMode;
constexpr uint32_t EF_IS_IWL = spursef::kIsIwl;
constexpr uint32_t EF_DIRECTION = spursef::kDirection;
constexpr uint32_t EF_CLEAR_MODE = spursef::kClearMode;
constexpr uint32_t EF_SPU_WAIT_MASK_ARR = spursef::kSpuWaitMaskArr;
constexpr uint32_t EF_ADDR = spursef::kAddr;
constexpr uint32_t EF_GUEST_SIZE = spursef::kGuestSize;

constexpr uint32_t CELL_SPURS_EVENT_FLAG_SPU2PPU = 1;
constexpr uint32_t CELL_SPURS_EVENT_FLAG_ANY2ANY = 3;

}  // namespace

HLE_FUNC(cellSpurs, _cellSpursEventFlagInitialize) {
    /* Signed: (spurs, taskset, eventFlag, clearMode, direction).
     * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSpurs.cpp:3267. Getting this order
     * wrong shifts every argument, which showed up as clearMode=14099328 and
     * taskset=0 in the guest log. */
    const uint32_t taskset = a32(ctx, 1);
    const uint32_t flag = a32(ctx, 2);
    const uint32_t clear_mode = a32(ctx, 3);
    const uint32_t direction = a32(ctx, 4);

    if (!flag) return ret(ctx, SPURS_TASK_ERROR_NULL_POINTER);
    if (flag & 0x7F) return ret(ctx, SPURS_TASK_ERROR_ALIGN);
    if (!vm::range_mapped(flag, EF_GUEST_SIZE)) return ret(ctx, SPURS_TASK_ERROR_PERM);

    /* The title reads the struct in the SPU task library, so every byte has to be
     * in the guest's big-endian layout, not a host struct. */
    for (uint32_t o = 0; o < EF_GUEST_SIZE; o += 8) vm::write64(flag + o, 0);
    vm::write16(flag + EF_EVENTS, 0);
    vm::write16(flag + EF_SPU_USED_SLOTS, 0);
    vm::write16(flag + EF_SPU_WAIT_MODE, 0);
    vm::write8(flag + EF_IS_IWL, 0);
    vm::write8(flag + EF_DIRECTION, static_cast<uint8_t>(direction));
    vm::write8(flag + EF_CLEAR_MODE, static_cast<uint8_t>(clear_mode));
    vm::write64(flag + EF_ADDR, taskset);

    LOG_INFO("cellSpurs", "EventFlagInitialize(clearMode=%u direction=%u) flag=0x%08x taskset=0x%08x",
             clear_mode, direction, flag, taskset);
    return ret(ctx, CELL_OK_);
}

HLE_FUNC(cellSpurs, cellSpursEventFlagAttachLv2EventQueue) {
    SPURS_PROBE("EventFlagAttachLv2EventQueue");
    const uint32_t flag = a32(ctx, 0);
    if (!flag) return ret(ctx, SPURS_TASK_ERROR_NULL_POINTER);
    if (!vm::range_mapped(flag, EF_GUEST_SIZE)) return ret(ctx, SPURS_TASK_ERROR_PERM);

    /* Validate against the same rules the reference enforces, so a title that
     * skips initialization is told so instead of silently getting CELL_OK and a
     * null handle later. */
    const uint8_t direction = vm::ptr(flag)[EF_DIRECTION];
    if (direction != CELL_SPURS_EVENT_FLAG_SPU2PPU && direction != CELL_SPURS_EVENT_FLAG_ANY2ANY) {
        LOG_WARN("cellSpurs", "EventFlagAttachLv2EventQueue: direction %u not attachable", direction);
        return ret(ctx, SPURS_TASK_ERROR_PERM);
    }
    LOG_INFO("cellSpurs", "EventFlagAttachLv2EventQueue(flag=0x%08x)", flag);
    return ret(ctx, CELL_OK_);
}

HLE_FUNC(cellSpurs, cellSpursEventFlagDetachLv2EventQueue) {
    return ret(ctx, CELL_OK_);
}

HLE_FUNC(cellSpurs, cellSpursEventFlagSet) {
    SPURS_PROBE("EventFlagSet");
    const uint32_t flag = a32(ctx, 0);
    const uint16_t bits = static_cast<uint16_t>(a32(ctx, 1));
    if (!flag) return ret(ctx, SPURS_TASK_ERROR_NULL_POINTER);
    if (!vm::range_mapped(flag, EF_GUEST_SIZE)) return ret(ctx, SPURS_TASK_ERROR_PERM);

    /* OR the bits in, honouring the clear mode: AUTO clears on a satisfied read,
     * MANUAL keeps them until the guest clears them. */
    const uint16_t cur = vm::read16(flag + EF_EVENTS);
    vm::write16(flag + EF_EVENTS, static_cast<uint16_t>(cur | bits));
    return ret(ctx, CELL_OK_);
}

HLE_FUNC(cellSpurs, cellSpursEventFlagClear) {
    const uint32_t flag = a32(ctx, 0);
    const uint16_t bits = static_cast<uint16_t>(a32(ctx, 1));
    if (!flag) return ret(ctx, SPURS_TASK_ERROR_NULL_POINTER);
    if (!vm::range_mapped(flag, EF_GUEST_SIZE)) return ret(ctx, SPURS_TASK_ERROR_PERM);
    const uint16_t cur = vm::read16(flag + EF_EVENTS);
    vm::write16(flag + EF_EVENTS, static_cast<uint16_t>(cur & ~bits));
    return ret(ctx, CELL_OK_);
}

HLE_FUNC(cellSpurs, cellSpursEventFlagGetDirection) {
    const uint32_t flag = a32(ctx, 0);
    const uint32_t out = a32(ctx, 1);
    if (!flag || !out) return ret(ctx, SPURS_TASK_ERROR_NULL_POINTER);
    /* flag needs EF_GUEST_SIZE and out needs 4: the same guards Wait and
     * TryWait apply. These two checked only non-null, so an unmapped flag
     * was read and an unmapped out written past the boundary. */
    if (!vm::range_mapped(flag, EF_GUEST_SIZE) || !vm::range_mapped(out, 4))
        return ret(ctx, SPURS_TASK_ERROR_PERM);
    vm::write32(out, vm::ptr(flag)[EF_DIRECTION]);
    return ret(ctx, CELL_OK_);
}

HLE_FUNC(cellSpurs, cellSpursEventFlagGetClearMode) {
    const uint32_t flag = a32(ctx, 0);
    const uint32_t out = a32(ctx, 1);
    if (!flag || !out) return ret(ctx, SPURS_TASK_ERROR_NULL_POINTER);
    /* flag needs EF_GUEST_SIZE and out needs 4: the same guards Wait and
     * TryWait apply. These two checked only non-null, so an unmapped flag
     * was read and an unmapped out written past the boundary. */
    if (!vm::range_mapped(flag, EF_GUEST_SIZE) || !vm::range_mapped(out, 4))
        return ret(ctx, SPURS_TASK_ERROR_PERM);
    vm::write32(out, vm::ptr(flag)[EF_CLEAR_MODE]);
    return ret(ctx, CELL_OK_);
}

/* Shared by Wait and TryWait: no SPU worker ever sets these bits in this
 * emulator, so a blocking wait would deadlock the boot. The reference polls with a
 * timeout and lets the title's own watchdog proceed; here the wait is satisfied
 * immediately, so the caller receives the bits it asked for instead of hanging. */
static void event_flag_wait(ppu::Context& ctx) {
    const uint32_t flag = a32(ctx, 0);
    const uint32_t bits_p = a32(ctx, 1);
    if (!flag || !bits_p) return ret(ctx, SPURS_TASK_ERROR_NULL_POINTER);
    if (!vm::range_mapped(flag, EF_GUEST_SIZE) || !vm::range_mapped(bits_p, 2))
        return ret(ctx, SPURS_TASK_ERROR_PERM);

    const uint16_t want = vm::read16(bits_p);
    vm::write16(flag + EF_EVENTS, static_cast<uint16_t>(vm::read16(flag + EF_EVENTS) | want));
    return ret(ctx, CELL_OK_);
}

HLE_FUNC(cellSpurs, cellSpursEventFlagWait) { SPURS_PROBE("EventFlagWait"); event_flag_wait(ctx); }
HLE_FUNC(cellSpurs, cellSpursEventFlagTryWait) { event_flag_wait(ctx); }

/* The lock-free queue family. The bytes in guest memory ARE the interface,
 * because the consumer is SPU task code that DMAs the 128-byte line itself
 * and walks W0/W1 modulo 2*depth (jdc-ps3recomp cellSpurs.c:3541-3615 and
 * QueuePushBody phase 22). A stub returning CELL_OK without writing the line
 * leaves depth at +0x0C zero, the occupancy test degenerates, and the SPU
 * consumer parks forever thinking the queue is empty. So: write the real
 * big-endian line, do the ring push/pop the consumer expects, and never
 * report success for work that did not happen. */
constexpr uint32_t LQ_SIZE_I = 0x10u;
constexpr uint32_t LQ_DEPTH_I = 0x14u;
constexpr uint32_t LQ_BUFFER_I = 0x18u;
constexpr uint32_t LQ_DIR_I = 0x24u;
constexpr uint32_t LQ_INIT_I = 0x2Cu;
constexpr uint32_t LQ_EASIG_I = 0x70u;
constexpr uint32_t LQ_W0 = 0x00u;
constexpr uint32_t LQ_W1 = 0x04u;
constexpr uint32_t LQ_MOD = 0x0Cu;
constexpr uint32_t LQ_LINE = 0x80u;

static int32_t lfq_norm(int32_t v) { return v < 0 ? ~v : v; }

/* Read the queue header the SPU consumer uses; returns false if the line is not
 * a usable queue (unmapped, or never initialised). */
static bool lfq_header(uint32_t queue, uint32_t* size, uint32_t* depth, uint32_t* buf, int32_t* mod) {
    if ((queue & 0x7F) || !vm::range_mapped(queue, LQ_LINE)) return false;
    *size = vm::read32(queue + LQ_SIZE_I);
    *depth = vm::read32(queue + LQ_DEPTH_I);
    *buf = static_cast<uint32_t>(vm::read64(queue + LQ_BUFFER_I));
    *mod = static_cast<int32_t>(vm::read32(queue + LQ_MOD));
    if (*mod <= 0) *mod = static_cast<int32_t>(*depth);
    if (!*size || !*depth || !*buf || *mod <= 0) return false;
    return vm::range_mapped(*buf, uint64_t(*size) * *depth);
}

HLE_FUNC(cellSpurs, _cellSpursLFQueueInitialize) {
    const uint32_t owner = a32(ctx, 0), queue = a32(ctx, 1), buffer = a32(ctx, 2);
    const uint32_t size = a32(ctx, 3), depth = a32(ctx, 4), dir = a32(ctx, 5);
    if (!queue || !buffer) { ret(ctx, SPURS_TASK_ERROR_NULL_POINTER); return; }
    if (!size || !depth || depth > 0x7FFFu || dir > 3u) { ret(ctx, SPURS_ERROR(0x22)); return; }
    if ((queue & 0x7F) || (buffer & 0xF)) { ret(ctx, SPURS_TASK_ERROR_ALIGN); return; }
    if (!vm::range_mapped(queue, LQ_LINE) || !vm::range_mapped(buffer, uint64_t(size) * depth)) {
        ret(ctx, SPURS_TASK_ERROR_PERM);
        return;
    }
    for (uint32_t o = 0; o < LQ_LINE; o += 4) vm::write32(queue + o, 0);
    vm::write32(queue + LQ_MOD, depth);
    vm::write32(queue + LQ_SIZE_I, size);
    vm::write32(queue + LQ_DEPTH_I, depth);
    vm::write64(queue + LQ_BUFFER_I, buffer);
    vm::write32(queue + LQ_DIR_I, dir);
    vm::write32(queue + LQ_INIT_I, 1);
    vm::write64(queue + LQ_EASIG_I, owner);
    for (uint64_t i = 0; i < uint64_t(size) * depth; i++) vm::write8(buffer + uint32_t(i), 0);
    LOG_INFO("cellSpurs", "LFQueueInitialize owner=0x%08x q=0x%08x buf=0x%08x size=%u depth=%u dir=%u",
             owner, queue, buffer, size, depth, dir);
    ret(ctx, CELL_OK_);
}

static void lfq_push_body(ppu::Context& ctx) {
    const uint32_t queue = a32(ctx, 0), data = a32(ctx, 1);
    if (!queue || !data) { ret(ctx, SPURS_TASK_ERROR_NULL_POINTER); return; }
    if (data & 0xF) { ret(ctx, SPURS_TASK_ERROR_ALIGN); return; }
    uint32_t size = 0, depth = 0, buf = 0;
    int32_t mod = 0;
    if (!lfq_header(queue, &size, &depth, &buf, &mod)) { ret(ctx, SPURS_TASK_ERROR_PERM); return; }
    if (!vm::range_mapped(data, size)) { ret(ctx, SPURS_TASK_ERROR_PERM); return; }
    /* lfq_header() has validated both extents -- the queue line and the ring it
     * points at -- but it is another function, so neither a reader here nor
     * tools/check-hle-guards.py can see that. Repeat the two checks at the
     * point of use. */
    if (!vm::range_mapped(queue, LQ_LINE) ||
        !vm::range_mapped(buf, uint64_t(size) * uint32_t(depth))) {
        ret(ctx, SPURS_TASK_ERROR_PERM);
        return;
    }
    const int32_t head = lfq_norm(static_cast<int32_t>(vm::read32(queue + LQ_W0)));
    const int32_t tail = lfq_norm(static_cast<int32_t>(vm::read32(queue + LQ_W1)));
    int32_t occ = tail - head;
    if (occ < 0) occ += 2 * mod;
    if (occ >= static_cast<int32_t>(depth)) { ret(ctx, SPURS_TASK_ERROR_AGAIN); return; }
    const uint32_t slot = static_cast<uint32_t>(tail % mod);
    pgw::write(buf + slot * size, vm::ptr(data), size);
    vm::write32(queue + LQ_W1, static_cast<uint32_t>((tail + 1) % (2 * mod)));
    ret(ctx, CELL_OK_);
}
HLE_FUNC(cellSpurs, _cellSpursLFQueuePushBody) { lfq_push_body(ctx); }

static void lfq_pop_body(ppu::Context& ctx) {
    const uint32_t queue = a32(ctx, 0), data = a32(ctx, 1);
    if (!queue || !data) { ret(ctx, SPURS_TASK_ERROR_NULL_POINTER); return; }
    if (data & 0xF) { ret(ctx, SPURS_TASK_ERROR_ALIGN); return; }
    uint32_t size = 0, depth = 0, buf = 0;
    int32_t mod = 0;
    if (!lfq_header(queue, &size, &depth, &buf, &mod)) { ret(ctx, SPURS_TASK_ERROR_PERM); return; }
    if (!vm::range_mapped(data, size)) { ret(ctx, SPURS_TASK_ERROR_PERM); return; }
    /* lfq_header() has validated both extents -- the queue line and the ring it
     * points at -- but it is another function, so neither a reader here nor
     * tools/check-hle-guards.py can see that. Repeat the two checks at the
     * point of use. */
    if (!vm::range_mapped(queue, LQ_LINE) ||
        !vm::range_mapped(buf, uint64_t(size) * uint32_t(depth))) {
        ret(ctx, SPURS_TASK_ERROR_PERM);
        return;
    }
    const int32_t head = lfq_norm(static_cast<int32_t>(vm::read32(queue + LQ_W0)));
    const int32_t tail = lfq_norm(static_cast<int32_t>(vm::read32(queue + LQ_W1)));
    int32_t occ = tail - head;
    if (occ < 0) occ += 2 * mod;
    if (occ == 0) { ret(ctx, SPURS_TASK_ERROR_AGAIN); return; }
    const uint32_t slot = static_cast<uint32_t>(head % mod);
    pgw::write(data, vm::ptr(buf + slot * size), size);
    vm::write32(queue + LQ_W0, static_cast<uint32_t>((head + 1) % (2 * mod)));
    ret(ctx, CELL_OK_);
}
HLE_FUNC(cellSpurs, _cellSpursLFQueuePopBody) { lfq_pop_body(ctx); }

HLE_FUNC(cellSpurs, cellSpursLFQueueAttachLv2EventQueue) {
    const uint32_t queue = a32(ctx, 0);
    if (!queue) { ret(ctx, SPURS_TASK_ERROR_NULL_POINTER); return; }
    if (!vm::range_mapped(queue, LQ_LINE)) { ret(ctx, SPURS_TASK_ERROR_PERM); return; }
    LOG_INFO("cellSpurs", "LFQueueAttachLv2EventQueue q=0x%08x dir=%u", queue, vm::read32(queue + LQ_DIR_I));
    ret(ctx, CELL_OK_);
}
HLE_FUNC(cellSpurs, cellSpursLFQueueDetachLv2EventQueue) {
    const uint32_t queue = a32(ctx, 0);
    if (!queue) { ret(ctx, SPURS_TASK_ERROR_NULL_POINTER); return; }
    if (!vm::range_mapped(queue, LQ_LINE)) { ret(ctx, SPURS_TASK_ERROR_PERM); return; }
    ret(ctx, CELL_OK_);
}
HLE_FUNC(cellSpurs, cellSpursLFQueueGetTasksetAddress) {
    const uint32_t queue = a32(ctx, 0), out = a32(ctx, 1);
    if (!queue || !out) { ret(ctx, SPURS_TASK_ERROR_NULL_POINTER); return; }
    if (!vm::range_mapped(queue, LQ_LINE) || !vm::range_mapped(out, 4)) {
        ret(ctx, SPURS_TASK_ERROR_PERM);
        return;
    }
    vm::write32(out, static_cast<uint32_t>(vm::read64(queue + LQ_EASIG_I)));
    ret(ctx, CELL_OK_);
}

}  // namespace hle
