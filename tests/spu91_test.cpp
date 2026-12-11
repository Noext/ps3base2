/* ecart 9.1 -- refused channel operations leave evidence.
 *
 * The three defects this file pins, all of the same shape: the runtime logged
 * and carried on where rpcs3 raises.
 *
 *   1. a WRCH to a channel spu_thread::set_ch_value does not implement, and in
 *      particular ch 9 (MFC_WrMSSyncReq, declared at SPUThread.h:64 and handled
 *      nowhere) -- SPUThread.cpp:6630 throws "Unknown/illegal channel in WRCH";
 *   2. MFC_WrTagUpdate with a value above MFC_TAG_UPDATE_ALL --
 *      SPUThread.cpp:6446 breaks out to that same throw, before ch_tag_upd or
 *      ch_tag_stat is written, so the update is not armed and no tag is marked;
 *   3. MFC_Cmd with no case in process_mfc_cmd -- SPUThread.cpp:5135 throws
 *      "Unknown command", and because nothing is queued no tag is fenced.
 *
 * The test drives spu/channel_state.h, which is the code thread.cpp calls:
 * TagState::write_update decides the tag state, ChannelFaults records the
 * refusal, channel_fault_line produces the text thread.cpp logs verbatim. What
 * is asserted here is therefore what the shipped log says and what the shipped
 * tag state holds -- not a copy of either.
 *
 * Built against the tree before the change this file does not compile: there is
 * no way to express a refusal at all, which is precisely the defect.
 */
#include "spu/channel_state.h"

#include <cstdio>
#include <cstring>
#include <string>

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    checks++;
    if (!ok) {
        failures++;
        std::printf("FAIL: %s\n", what);
    }
}

static bool has(const std::string& s, const char* needle) {
    return s.find(needle) != std::string::npos;
}

static std::string line_for(const spu::ChannelFaultInfo& f, uint64_t count) {
    char buf[256] = {};
    const int n = spu::channel_fault_line(buf, sizeof buf, f, count);
    if (n <= 0) return std::string();
    return std::string(buf, static_cast<size_t>(n) < sizeof buf ? static_cast<size_t>(n) : sizeof buf - 1);
}

int main() {
    /* ======================================================================
     * MFC_WrTagUpdate above ALL: refused, and the tag is left exactly as it
     * was -- not armed, not marked.
     *   rpcs3/Emu/Cell/SPUThread.cpp:6446-6450 (break before any write)
     *                                        SPUThread.cpp:6630 (the throw)
     * ==================================================================== */
    {
        spu::TagState t;
        t.tag_mask = 0xFF;
        t.fence = 0;
        check(t.write_update(3) == false, "write_update(3) reports the refusal");
        check(t.update == spu::TAG_UPDATE_IMMEDIATE,
              "a refused update does not arm ANY/ALL");
        check(!t.stat_count && t.stat == 0,
              "a refused update does not mark a tag (reference throws before set_value)");

        /* The interesting case: an ALL already armed is not silently resolved
         * by the illegal write, and the illegal write does not report the
         * completed mask either. */
        spu::TagState armed;
        armed.tag_mask = 0x3;
        armed.fence = 0x2;
        check(armed.write_update(spu::TAG_UPDATE_ALL) == true, "a legal ALL is accepted");
        check(armed.update == spu::TAG_UPDATE_ALL, "ALL stays armed while tag 1 is fenced");
        check(armed.write_update(7) == false, "the illegal write is refused while ALL is armed");
        check(armed.update == spu::TAG_UPDATE_ALL, "the armed update survives the refused write");
        check(!armed.stat_count, "the refused write does not post a partial status");

        armed.fence = 0;
        armed.command_completed();
        check(armed.update == spu::TAG_UPDATE_IMMEDIATE && armed.stat == 0x3,
              "the pre-existing ALL still resolves normally afterwards");

        /* And a fresh state: 3 must not be mistaken for ALL even when every tag
         * has completed, which is the shape the old "unconditional" bug had. */
        spu::TagState fresh;
        fresh.tag_mask = 0xFF;
        fresh.fence = 0;
        check(fresh.write_update(spu::TAG_UPDATE_ALL) == true && fresh.stat == 0xFF &&
                  fresh.stat_count,
              "ALL on a fully completed mask reports 0xFF");
        spu::TagState noall;
        noall.tag_mask = 0xFF;
        noall.fence = 0;
        check(noall.write_update(3) == false && !noall.stat_count && noall.update == 0,
              "3 on a fully completed mask reports nothing at all");

        for (uint32_t v = 0; v <= spu::TAG_UPDATE_ALL; v++) {
            spu::TagState ok;
            ok.tag_mask = 0x1;
            check(ok.write_update(v) == true, "0..2 are the values the guest may name");
        }
        for (uint32_t v = spu::TAG_UPDATE_ALL + 1; v < 8; v++) {
            spu::TagState bad;
            bad.tag_mask = 0x1;
            check(bad.write_update(v) == false, "every value above ALL is refused");
        }
    }

    /* ======================================================================
     * ch 9 is a refusal, not an ignored channel.
     *   SPUThread.h:64 declares MFC_WrMSSyncReq; set_ch_value never handles it,
     *   so WRCH 9 reaches SPUThread.cpp:6630 with the tag mask in its value.
     *   The three channels the reference really does ignore are 69/70/71
     *   (SPUThread.cpp:6619-6624).
     * ==================================================================== */
    {
        check(spu::wrch_is_mssync(9), "ch 9 is MFC_WrMSSyncReq");
        check(!spu::wrch_ignored(9), "ch 9 is not one of the ignored channels");
        check(!spu::wrch_is_mssync(69), "ch 69 is not MSSYNC");
        check(spu::wrch_ignored(69) && spu::wrch_ignored(70) && spu::wrch_ignored(71),
              "Set_Bkmk_Tag, PM_Start_Ev, PM_Stop_Ev are real no-ops");
        check(!spu::wrch_ignored(100), "an unknown channel is not ignored either");

        /* RCHCNT is the one refusal the reference returns from, so it must not
         * be fatal even when the others are. */
        check(!spu::channel_fault_fatal(spu::CHANNEL_FAULT_RCHCNT_UNKNOWN),
              "an unknown RCHCNT does not stop the thread (get_ch_count returns 0)");
        check(spu::channel_fault_fatal(spu::CHANNEL_FAULT_WRCH_MSSYNC) &&
                  spu::channel_fault_fatal(spu::CHANNEL_FAULT_WRCH_UNKNOWN) &&
                  spu::channel_fault_fatal(spu::CHANNEL_FAULT_TAG_UPDATE_RANGE) &&
                  spu::channel_fault_fatal(spu::CHANNEL_FAULT_MFC_UNKNOWN) &&
                  spu::channel_fault_fatal(spu::CHANNEL_FAULT_OUTINTR_UNKNOWN),
              "the five motifs the reference throws on are fatal under strict mode");
    }

    /* ======================================================================
     * The refusal state: counted per motif, bounded log, first operand kept.
     * A guest that retries must not be able to make the state silent.
     * ==================================================================== */
    {
        spu::ChannelFaults c;
        const spu::ChannelFaultInfo mssync{spu::CHANNEL_FAULT_WRCH_MSSYNC, 9, 0x5, 0xFF, 0x1234};

        check(c.total() == 0, "a fresh thread has no refusals");
        check(c.record(mssync) == true, "the first refusal is logged");
        check(c.count[spu::CHANNEL_FAULT_WRCH_MSSYNC] == 1, "the first refusal is counted");
        check(c.first[spu::CHANNEL_FAULT_WRCH_MSSYNC].value == 0x5,
              "the first operand is kept (the tag mask the guest asked for)");
        check(c.first[spu::CHANNEL_FAULT_WRCH_MSSYNC].pc == 0x1234,
              "the first pc is kept");

        /* Same motif, different operand: the count rises, the first stays. */
        const spu::ChannelFaultInfo later{spu::CHANNEL_FAULT_WRCH_MSSYNC, 9, 0x60000000, 0xFF, 0x4321};
        check(c.record(later) == true, "the second refusal is still logged");
        check(c.count[spu::CHANNEL_FAULT_WRCH_MSSYNC] == 2, "the count rises");
        check(c.first[spu::CHANNEL_FAULT_WRCH_MSSYNC].value == 0x5,
              "the first operand does not move");

        /* The budget is a PINNED number, not the constant compared to itself:
         * BUDGET 8 -> 3 passed 70/70 before this line (audit/mutations-tests.md). */
        check(spu::ChannelFaults::BUDGET == 8, "the per-reason log budget is 8, a literal");

        /* Budget: past it the log stops, the count does not. */
        while (c.count[spu::CHANNEL_FAULT_WRCH_MSSYNC] < spu::ChannelFaults::BUDGET) {
            check(c.record(later) == true, "inside the budget every refusal is logged");
        }
        check(c.record(later) == false, "past the budget the log line is suppressed");
        check(c.count[spu::CHANNEL_FAULT_WRCH_MSSYNC] == spu::ChannelFaults::BUDGET + 1,
              "but the refusal is still counted -- silence is impossible");

        /* Motifs are independent: a flood of ch 9 does not silence the MFC one. */
        check(c.logged[spu::CHANNEL_FAULT_MFC_UNKNOWN] == 0,
              "another motif has its own log budget");
        check(c.record({spu::CHANNEL_FAULT_MFC_UNKNOWN, 21, 0x28, 3, 0x200}),
              "an unrelated motif still logs");

        const spu::ChannelFaults frozen = c;
        check(frozen.total() == spu::ChannelFaults::BUDGET + 2,
              "total() sums every motif, including the ones past their budget");
    }

    /* ======================================================================
     * The log line names the motif, the channel, the command, the tag, the pc
     * and the running count. thread.cpp prints this string verbatim, so this is
     * what an operator reading gowa.log sees.
     * ==================================================================== */
    {
        const std::string mssync =
            line_for({spu::CHANNEL_FAULT_WRCH_MSSYNC, 9, 0x00000005, 0xFF, 0x01234}, 1);
        check(has(mssync, "MFC_WrMSSyncReq"), "the MSSYNC line names the channel by function");
        check(has(mssync, "channel 9"), "the MSSYNC line names the channel number");
        check(has(mssync, "0x00000005"), "the MSSYNC line names the tag mask");
        check(has(mssync, "pc 0x01234"), "the MSSYNC line names the pc");
        check(has(mssync, "refusal 1"), "the MSSYNC line names the count");

        const std::string unknown_ch =
            line_for({spu::CHANNEL_FAULT_WRCH_UNKNOWN, 100, 0xDEADBEEF, 0xFF, 0x0ABCD}, 4);
        check(has(unknown_ch, "WRCH"), "the unknown-channel line names the operation");
        check(has(unknown_ch, "channel 100"), "the unknown-channel line names the channel");
        check(has(unknown_ch, "0xdeadbeef"), "the unknown-channel line names the value");
        check(has(unknown_ch, "no case in set_ch_value"),
              "the unknown-channel line says it is unimplemented, not illegal hardware");
        check(has(unknown_ch, "refusal 4"), "the unknown-channel line carries its count");

        const std::string tagupd =
            line_for({spu::CHANNEL_FAULT_TAG_UPDATE_RANGE, 23, 7, 3, 0x04000}, 2);
        check(has(tagupd, "MFC_WrTagUpdate"), "the tag-update line names the operation");
        check(has(tagupd, "value 7"), "the tag-update line names the refused value");
        check(has(tagupd, "MFC_TAG_UPDATE_ALL=2"), "the tag-update line names the legal range");
        check(has(tagupd, "tag 3 left unmarked"), "the tag-update line says no tag was marked");

        const std::string mfc = line_for({spu::CHANNEL_FAULT_MFC_UNKNOWN, 21, 0x28, 5, 0x0B00}, 1);
        check(has(mfc, "cmd 0x28"), "the MFC line names the command");
        check(has(mfc, "tag 5"), "the MFC line names the tag that stays unfenced");
        check(has(mfc, "nothing is queued"), "the MFC line says no completion will be reported");

        const std::string outintr =
            line_for({spu::CHANNEL_FAULT_OUTINTR_UNKNOWN, 30, 0xC8000001, 0xFF, 0x0C00}, 1);
        check(has(outintr, "SPU_WrOutIntrMbox"), "the out-intr line names the channel");
        check(has(outintr, "code 200"), "the out-intr line names the refused code");

        const std::string rchcnt =
            line_for({spu::CHANNEL_FAULT_RCHCNT_UNKNOWN, 9, 0, 0xFF, 0x0D00}, 1);
        check(has(rchcnt, "RCHCNT"), "the RCHCNT line names the operation");
        check(has(rchcnt, "channel 9"), "the RCHCNT line names the channel");
    }

    /* ======================================================================
     * One guest thread doing what a broken port does: poll RCHCNT(9), WRCH 9,
     * a WRCH nobody implements, an out-of-range tag update, an MFC command with
     * no case. Every step must leave its own evidence, and the tag state must
     * not pretend any of them completed.
     * ==================================================================== */
    {
        spu::ChannelFaults c;
        spu::TagState tag;

        const spu::ChannelFaultInfo poll{spu::CHANNEL_FAULT_RCHCNT_UNKNOWN, 9, 0, 0xFF, 0x05000};
        const spu::ChannelFaultInfo wr{spu::CHANNEL_FAULT_WRCH_MSSYNC, 9, 0x1, 0xFF, 0x05004};
        const spu::ChannelFaultInfo bad_ch{spu::CHANNEL_FAULT_WRCH_UNKNOWN, 45, 0x1, 0xFF, 0x05008};
        const spu::ChannelFaultInfo bad_upd{spu::CHANNEL_FAULT_TAG_UPDATE_RANGE, 23, 9, 0, 0x0500C};
        const spu::ChannelFaultInfo bad_cmd{spu::CHANNEL_FAULT_MFC_UNKNOWN, 21, 0x28, 0, 0x05010};

        check(c.record(poll), "RCHCNT(9) is recorded");
        check(c.record(wr), "WRCH 9 is recorded");
        check(c.record(bad_ch), "WRCH 45 is recorded");
        if (!tag.write_update(bad_upd.value)) c.record(bad_upd);
        c.record(bad_cmd);

        check(c.total() == 5, "five refusals, five counts");
        check(c.count[spu::CHANNEL_FAULT_WRCH_MSSYNC] == 1 && c.count[spu::CHANNEL_FAULT_WRCH_UNKNOWN] == 1 &&
                  c.count[spu::CHANNEL_FAULT_TAG_UPDATE_RANGE] == 1 &&
                  c.count[spu::CHANNEL_FAULT_MFC_UNKNOWN] == 1 &&
                  c.count[spu::CHANNEL_FAULT_RCHCNT_UNKNOWN] == 1,
              "each motif is counted once");
        check(c.first[spu::CHANNEL_FAULT_WRCH_UNKNOWN].ch == 45,
              "the unknown-channel refusal keeps the channel number");
        check(c.first[spu::CHANNEL_FAULT_MFC_UNKNOWN].value == 0x28,
              "the unknown-command refusal keeps the command byte");
        check(tag.update == spu::TAG_UPDATE_IMMEDIATE && !tag.stat_count && tag.stat == 0,
              "the tag state after five refusals holds nothing: no tag marked, none armed");
        check(tag.completed() == 0, "no tag is reported complete");
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
