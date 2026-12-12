#pragma once

#include "runtime/critpath.h"
#include "runtime/reservation.h"

#include "spu/aot.h"
#include "spu/channel_state.h"
#include "spu/context.h"
#include "spu/dma_list.h"
#include "hle.h"

#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace spu {

struct Group;

extern int g_edge_direct;
extern std::atomic<uint64_t> g_edge_merge_hits;

struct SpuThread : Host {
    uint32_t id = 0;
    uint32_t slot = 0;
    uint32_t order = 0;
    bool aux = false;
    std::string name;
    Group* group = nullptr;
    Context ctx{};
    uint8_t* ls = nullptr;
    std::vector<uint32_t> region_valid;
    struct DmaSnap {
        uint32_t ea = 0;
        uint32_t size = 0;
        uint32_t lsa = 0;
        std::vector<uint8_t> data;
    };
    std::array<DmaSnap, 64> dma_snaps{};
    std::array<uint64_t, 0x40000 / 128> snap_line{};
    void clear_snap(uint32_t k);
    std::unique_ptr<uint32_t[]> line_src{new uint32_t[0x40000 / 128]()};
    uint32_t cur_src = 0;
    critpath::SpuState cp;
    uint64_t src_insn_mark = 0;
    uint32_t dma_snap_next = 0;
    void remember_get(uint32_t ea, uint32_t size, uint32_t lsa);
    void log_watched_dma(const char* what, uint32_t cmd, uint32_t ea, uint32_t lsa, uint32_t size, const uint8_t* data);
    void forget_ls(uint32_t lsa, uint32_t size);
    bool merge_put(uint32_t ea, uint32_t size, uint32_t lsa);
    bool merge_hit = false;
    uint64_t edge_direct_puts = 0;
    uint64_t edge_nosnap_gets = 0;
    std::atomic<uint32_t> ls_epoch{1};
    std::atomic<uint32_t> ls_all_epoch{1};
    std::unique_ptr<std::atomic<uint32_t>[]> line_epoch{new std::atomic<uint32_t>[0x40000 / 128]()};
    std::atomic<bool> cap_on{false};
    std::atomic_flag cap_lock = ATOMIC_FLAG_INIT;
    std::vector<uint32_t> cap_lines;
    void note_cap_write(uint32_t lsa, uint32_t size) {
        while (cap_lock.test_and_set(std::memory_order_acquire)) {
        }
        uint32_t first = (lsa & 0x3FFFF) >> 7, last = ((lsa & 0x3FFFF) + size - 1) >> 7;
        for (uint32_t l = first; l <= last && l < 0x40000 / 128; l++) cap_lines.push_back(l);
        cap_lock.clear(std::memory_order_release);
    }
    void mark_ls(uint32_t lsa, uint32_t size) {
        if (!size) return;
        if (cap_on.load(std::memory_order_relaxed)) note_cap_write(lsa, size);
        uint32_t e = ls_epoch.fetch_add(1, std::memory_order_acq_rel) + 1;
        uint32_t first = (lsa & 0x3FFFF) >> 7, last = ((lsa & 0x3FFFF) + size - 1) >> 7;
        for (uint32_t l = first; l <= last && l < 0x40000 / 128; l++) line_epoch[l].store(e, std::memory_order_release);
    }
    int park_slot = rsv::park_alloc();
    void wake_rsv_waiter() {
        uint32_t r = raddr;
        if (r) rsv::wake(r);
        rsv::park_kick(park_slot);
    }
    void mark_all_ls() {
        if (cap_on.load(std::memory_order_relaxed)) note_cap_write(0, 0x40000);
        uint32_t e = ls_epoch.fetch_add(1, std::memory_order_acq_rel) + 1;
        ls_all_epoch.store(e, std::memory_order_release);
    }
    bool ls_fresh(uint32_t pc, uint32_t words, uint32_t validated) const {
        if (!validated || ls_all_epoch.load(std::memory_order_acquire) > validated) return false;
        uint32_t first = pc >> 7, last = (pc + words * 4 - 1) >> 7;
        for (uint32_t l = first; l <= last && l < 0x40000 / 128; l++) {
            if (line_epoch[l].load(std::memory_order_acquire) > validated) return false;
        }
        return true;
    }
    uint32_t image_entry = 0;
    std::vector<std::array<uint32_t, 4>> segments;
    uint64_t args[4] = {};
    uint32_t option = 0;

    std::mutex m;
    std::condition_variable cv;
    std::atomic<bool> stop_flag{false};
    std::atomic<uint64_t> insns{0};
    std::atomic<uint32_t> waiting{0};
    uint32_t pc_samples[256] = {};
    std::atomic<uint32_t> pc_sample_pos{0};
    bool running = false;
    uint32_t exit_status = 0;
    bool exited_by_thread_exit = false;
    /* Last stop code this thread asked for, so the `stopped` line printed by
     * whichever thread reaps it can say who ended it (0x101 = group exit). */
    uint32_t last_stop_code = 0xFFFFFFFFu;

    std::deque<uint32_t> in_mbox;
    bool out_mbox_full = false;
    uint32_t out_mbox = 0;
    bool out_intr_full = false;
    uint32_t out_intr = 0;
    uint32_t snr[2] = {};
    bool snr_count[2] = {};
    uint32_t snr_config = 0;

    uint32_t events = 0;
    uint32_t event_mask = 0;
    bool event_count = false;
    uint64_t dec_start = 0;
    uint32_t dec_value = 0;
    bool dec_frozen = false;
    bool irq_taken = false;
    void* native = nullptr;

    uint32_t mfc_lsa = 0, mfc_eal = 0, mfc_size = 0, mfc_tag = 0;
    /* N3b: EVERY rdch/wrch of this thread, not just the MFC parameter channels.
     * The refusal dump could only say what ch16-19 held; the question "did the
     * mixer ever receive its block event" is about ch0/ch1/ch2/ch7/ch8, so the
     * ring has to carry every channel. 256 entries because a mixer polling its
     * event status in a loop fills 64 with ch0 reads in microseconds and the
     * reads that matter are the ones just before the write that follows them. */
    struct ChRec { uint32_t pc = 0, ch = 0, value = 0; uint8_t wr = 0; } ch_ring[256]{};
    uint32_t ch_ring_i = 0;
    /* Per-channel aggregate, printed as a table. Counts and the first/last value
     * are what turn "the trace has 4096 lines" into "ch0 was read 3102 times and
     * last returned 0x0". */
    /* First/last is not enough: the SPURS kernel writes ch22 a million times and
     * both the first and the last value are legal, so a wrong value in the
     * middle of the stream is invisible. The histogram is the actual table the
     * audit needs -- the SET of distinct values each channel carried, with how
     * often. Eight slots per channel covers every real pattern (16 tag groups,
     * a handful of event masks); beyond that the excess is counted as "other"
     * so a counter that takes thousands of distinct values cannot blow up the
     * structure or the log. */
    struct ChDir {
        ChHist rd, wr;
        ChHist cnt;
    } ch_hist[128]{};
    struct ChStat {
        uint64_t rd = 0, wr = 0, cnt = 0;
        uint32_t rd_first = 0, rd_last = 0, wr_first = 0, wr_last = 0, cnt_last = 0;
    } ch_stat[128]{};
    /* kind: 0 = rdch, 1 = wrch, 2 = rchcnt. RCHCNT is the poll a mixer performs
     * to decide whether to read the event-status channel at all, so leaving it
     * out would hide the very loop the question is about. */
    void ch_note(uint32_t ch, uint32_t value, uint32_t pc, int kind);
    void dump_channel_table(const char* why);
    struct MfcHist { uint32_t ch = 0, value = 0, pc = 0; } mfc_hist[64]{};
    struct TrapRec { uint32_t pc = 0, ch = 0, value = 0, r3 = 0, r4 = 0, r0 = 0; } trap_ring[16]{};
    uint32_t trap_ring_i = 0;
    uint32_t mfc_hist_i = 0;
    /* N1: the last 64 conditional branches, so a refused DMA can be traced back
     * to the branch that chose the path to it: the branch's own address, the two
     * values it compared, and which way it went. */
    struct BranchRec { uint32_t pc = 0, a = 0, b = 0; uint8_t taken = 0; } branch_ring[64]{};
    uint32_t branch_ring_i = 0;
    void branch_note(uint32_t pc, uint32_t a, uint32_t b, bool taken);
    void on_branch(uint32_t pc, uint32_t a, uint32_t b, bool taken) override { branch_note(pc, a, b, taken); }
    void dump_refusal_context();
    /* N1: the block the guest Most recently loaded, for the refusal dump. */
    uint32_t block_ls = 0, block_size = 0;
    void mfc_hist_note(uint32_t ch, uint32_t value, uint32_t pc);
    /* The tag-status state machine lives in spu/channel_state.h so the unit test
     * drives the same code the runtime does. */
    TagState tag{};
    /* Commands accepted but not yet complete. This runtime performs DMA inline,
     * so the only occupant of the queue is a DMA list stopped at a
     * stall-and-notify element: RPCS3 keeps that command in mfc_queue with the
     * stall bit set and resumes it from MFC_WrListStallAck (SPUThread.cpp:4965).
     * The count matters because RCHCNT(MFC_Cmd) reports 16 - queued, and the
     * SPURS kernel decides whether to issue a command from that number. */
    /* The table is spu/dma_list.h so the unit test drives the same rules; a
     * list that stalls three times holds ONE slot, which is what makes the
     * count survive a multi-stall list. */
    ListStallTable lists{};
    uint32_t mfc_queued_count() const { return lists.count(); }
    uint32_t stall_stat = 0;
    bool stall_stat_count = false;
    /* A refused transfer is an MFC error. Hardware latches the cause in the SPU
     * and raises the group exception; the guest's handler then decides what to
     * do. `dma_fault_count` is the running total, `dma_fault_logged` bounds the
     * log so a retrying guest cannot flood it. */
    uint64_t dma_fault_count = 0;
    uint32_t dma_fault_logged = 0;
    /* The transfer has already been abandoned without touching memory. This
     * reports it and hands the guest the MFC error. */
    void note_dma_refusal(uint32_t cmd, uint32_t lsa, uint32_t ea, uint32_t size, bool put,
                          DmaRefusal refusal, uint32_t list_element, uint32_t list_pos);
    /* Channel operations the reference raises on: an unknown WRCH channel, ch 9
     * (MFC_WrMSSyncReq), MFC_WrTagUpdate above ALL, an unknown MFC command, an
     * unknown SPU_WrOutIntrMbox code. The request is not performed and must not
     * look completed -- the tag stays unmarked and no status is posted. Every
     * refusal is counted per motif here, so the state outlives the log, and with
     * PS3BASE_SPU_STRICT_CHANNELS set the thread stops at the instruction, which
     * is what the reference's throw does. */
    ChannelFaults channel_faults{};
    void note_channel_fault(ChannelFault kind, uint32_t ch, uint32_t value, uint32_t tag, uint32_t pc);
    uint32_t atomic_stat = 0;
    bool atomic_stat_count = false;

    uint32_t raddr = 0;
    uint64_t rtime = 0;
    alignas(16) uint8_t rdata[128] = {};

    uint32_t spup[64] = {};
    std::array<std::pair<uint32_t, uint32_t>, 32> spuq{};

    SpuThread();
    ~SpuThread() override;

    uint32_t read_channel(uint32_t ch) override;
    void write_channel(uint32_t ch, uint32_t value) override;
    uint32_t channel_count(uint32_t ch) override;
    uint32_t channel_count_impl(uint32_t ch);
    /* The traced entry points. The public override records what the channel
     * actually returned, then calls these; keeping the recording in one place
     * means a channel handled on a fast path (ch8 returns before the lock) is
     * still in the table. */
    uint32_t read_channel_impl(uint32_t ch);
    void write_channel_impl(uint32_t ch, uint32_t value);
    bool stop_and_signal(uint32_t code) override;
    void halt(uint32_t pc, uint32_t word) override;
    bool interrupt_pending() override;

    void push_snr(uint32_t number, uint32_t value);
    void push_in_mbox(uint32_t value);
    void deploy();
    void start();
    void run();
    void exec();

    bool job_mode = false;
    uint32_t job_stop = 0;
    bool (*job_next)(SpuThread&) = nullptr;
    bool (*job_trap)(SpuThread&) = nullptr;
    void* job_user = nullptr;
    Host* exec_host = nullptr;
    uint64_t exec_insns = 0;
    struct alignas(32) ExecSlot {
        const CompiledBlock* b;
        BlockFn fn;
        BlockFn region;
        uint32_t words;
        uint32_t valid;
    };
    struct ExecHleSlot {
        const hle::Function* f;
        uint32_t valid;
    };
    std::vector<ExecSlot> exec_blocks;
    std::vector<ExecHleSlot> exec_hle;

private:
    void set_events(uint32_t bits);
    void check_interrupt();
    /* get_events(mask_hint) in RPCS3 (SPUThread.cpp:5404): mask_hint names the
     * event SOURCES to poll, and it is not the same as the mask the guest
     * subscribed to. A WrDec polls TM explicitly (SPUThread.cpp:6542), a ch0
     * read polls the guest's mask, a WrEventMask/WrEventAck poll value|mask.
     * Defaults to 'everything', which is RPCS3's umax default. */
    void collect_events(uint32_t mask_hint = 0xFFFFFFFFu);
    uint32_t dec_now();
    void process_mfc(uint32_t cmd);
    void dma(uint32_t cmd, uint32_t lsa, uint32_t ea, uint32_t size, uint32_t list_element = 0xFFFFFFFFu,
             uint32_t list_pos = 0);
    bool dma_direct(uint32_t cmd, uint32_t lsa, uint32_t ea, uint32_t size);
    bool run_list(uint32_t tag, uint32_t cmd, uint32_t lsa, uint32_t list, uint32_t size);
    uint8_t* translate(uint32_t ea, uint32_t size, bool write, bool& handled, uint32_t lsa);
    template <class Pred>
    bool block(std::unique_lock<std::mutex>& lk, Pred pred);
    uint32_t pop_out_mbox();
};

void register_thread(SpuThread* t);
void status_dump();
/* PS3BASE_DMA_PUT_LOG: histogram of SPU->memory DMA targets (see thread.cpp). */
void dma_put_dump();
std::string brief();
void request_capture(const std::string& dir);
void lowfps_tick(uint64_t flips);

struct Group {
    uint32_t id = 0;
    std::string name;
    uint32_t num = 0;
    int32_t prio = 0;
    int32_t type = 0;
    std::mutex m;
    std::condition_variable cv;
    uint32_t state = 0;
    uint32_t init = 0;
    std::vector<std::shared_ptr<SpuThread>> threads;
    std::vector<std::shared_ptr<SpuThread>> aux;
    uint32_t running = 0;
    uint32_t join_state = 0;
    uint32_t exit_status = 0;
    bool joining = false;
    uint32_t run_queue = 0;
    uint32_t exception_queue = 0;
    uint32_t system_queue = 0;

    SpuThread* by_slot(uint32_t slot);
    void thread_stopped(SpuThread& t);
    void stop_all();
};

}
