#!/usr/bin/env python3
"""The unguarded-count may not go UP.

The two detectors report how many guest reads and writes reach memory without an
extent guard. Those numbers were reduced from 102/116 to 46/77 over this series, one
defect class at a time.

Nothing stopped them from going back up. Removing a guard is a one-line edit, and it
was measured to be invisible: with the read_src_bytes guard deleted, ctest was still
69/69. A number that can silently regress is not a measurement, it is a snapshot.

So this test pins both counts. It fails when either grows. When you FIX a case, lower
the corresponding number in the same change -- the test then records the improvement
instead of merely permitting it.
"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent

# Lower these when you fix a case. Never raise them. A raise means a guard was lost.
#
# SCOPE, written down because three separate confusions came from leaving it implicit:
#   these budgets cover runtime/src/hle/ ONLY -- 56 writes and 36 reads.
#   The tool is invoked with no argument, and its default is that directory.
#   runtime/src as a whole has 243 writes, most of them outside hle/ (the lv2 emulation:
#   thread, synchronisation, memory). Those are not counted here on purpose: they are a
#   different review, and folding them in would take the budget from 56 to 243 in one step,
#   which would stop measuring anything. Measured 2026-12-07, docs/perf/0095.
#
# If you change the scope, change these numbers in the same commit and say why.
# 2026-12-08: 26 -> 7, the DETECTOR again. check-hle-read-guards.py now follows
# `lhs = rhs` and knows a vm::alloc buffer is mapped, like its write twin -- that
# removed the seven reads through cellSaveData's `cb` and `list_set`, which are
# `g_scratch + offset`.
#
# The seven that remain are ALL reads from the guest stack (`sp+0x70`,
# ctx.gpr[1]+0x70), which is mapped for the whole life of the PPU thread. They
# are left reported on purpose: a rule "anything off sp is fine" would also clear
# `sp + 0x100000`, which is the class this detector exists to catch. See
# docs/perf/0235-audit-lectures-hle.md for the full triage.
# 2026-12-11: 7 -> 21, and this one is NOT a lost guard. Merging hle-conformite
# brought its rewritten cellSaveData.cpp, whose writes go through helper shapes
# this detector does not follow; that file ALONE reports 39 writes / 32 reads on
# its own branch, so the merge (38/21 for the whole tree, with gta's guard layer
# on top) is an improvement over the branch it came from, not a regression
# against main. The two limits are pinned at the merged tree: from here they may
# only go down. Making the detector understand that subsystem is the real fix and
# is recorded as outstanding in docs/unification/06-ecarts.md.
MAX_READS = 21
# 2026-12-08: 55 -> 24. Not a fix in the runtime -- a fix in the DETECTOR.
# check-hle-guards.py now follows `lhs = rhs` inside a handler, so a write
# through a pointer derived from a guarded one (cellVdecGetPicItem's `item =
# d->mem_addr + ...`, guarded by range_mapped(d->mem_addr, ...)) is no longer
# reported. 29 of the 53 hits were that one pattern. The remaining 24 were
# reviewed by hand: see docs/perf/0234-audit-gardes-hle.md.
# 2026-12-08: 24 -> 22. A real fix this time, in the runtime: cellUserInfoGetList
# wrote `current` with only a null check on its early path, and `list_num` with no
# extent check at all. Both now refuse an unmapped pointer with the handler's own
# error instead of faulting. See docs/perf/0238-celluserinfo-gardes.md.
#
# 2026-12-08: 22 -> 6, and this one is the DETECTOR, not the runtime. It now knows
# two more things: a buffer assigned from vm::alloc() is mapped (that removed the
# sixteen cellSaveData hits, all of them `g_scratch + offset`), and the tree's two
# house guards vdec::destination_ok and fill_guest count like range_mapped (one
# more). The remaining six were each read and judged: cellAudio's pointer comes
# from alloc_index_area, cellFiber writes the guest stack, cellL10n tests dst_ea
# and the module is never imported by this title, and cellSaveData's `fg` is a
# parameter its caller checks with fill_guest. See docs/perf/0239-guards-intersection.md.
# 2026-12-11: 38 -> 20, and the arithmetic is written down because 38 + 3 - 21
# is not a straight improvement.
#
# At d4a62e5d the detector reports 41: the 38 this file was pinned at, plus the
# three stores in cellGame's write_size, whose extent guard commit 7ac8ad1b
# removed on purpose with an A/B on spurs-rc2 (the comment in the function says
# what it measured: with the guard, nothing was written and the title parked).
# That is a decision to revisit -- it is recorded here, not silently accepted --
# and this patch is not the place to revert another agent's measurement.
#
# The -21 is this change: every one of them a pointer the CALLER supplied.
#   cellL10n      UTF8stoUTF16s destination (3 stores, 1 check), plus its
#                 UTF16stoUTF8s twin, which writes through memcpy and the
#                 detector cannot see at all
#   cellMusicDecode  Read2's three out-parameters
#   cellSaveData  the four dirList buffers, and GetListItem's four out-parameters
#   sceNpTrophy   GetTrophyUnlockState's flags and count, GetGameProgress' pct
#   cellFiber     the guest-stack back-chain write, at resume
#
# The seventeen that remain were each read and judged internal: cellMic,
# cellMouse and cellPamf write from a helper whose every caller range-checks the
# whole structure, and cellSaveData's dg/cb/fg are g_scratch + offset -- a buffer
# this process allocated with vm::alloc, at a different offset than the one the
# detector followed.
MAX_WRITES = 20


def count(tool):
    r = subprocess.run([sys.executable, str(ROOT / "tools" / tool)], capture_output=True, text=True)
    m = re.search(r"(\d+) unguarded (read|write)", r.stdout)
    if not m:
        print("FAIL: %s printed no count; the report format changed" % tool)
        return None
    return int(m.group(1))


fails = 0
reads = count("check-hle-read-guards.py")
writes = count("check-hle-guards.py")

if reads is None or writes is None:
    sys.exit(1)

if reads > MAX_READS:
    print("FAIL: %d unguarded reads, budget is %d -- a guard was lost" % (reads, MAX_READS))
    fails += 1

if writes > MAX_WRITES:
    print("FAIL: %d unguarded writes, budget is %d -- a guard was lost" % (writes, MAX_WRITES))
    fails += 1

if not fails:
    print("ok: reads %d/%d, writes %d/%d" % (reads, MAX_READS, writes, MAX_WRITES))
    if reads < MAX_READS or writes < MAX_WRITES:
        print("note: the counts went DOWN -- lower MAX_READS/MAX_WRITES in this file to record it")

sys.exit(1 if fails else 0)