# HLE / LV2 conflict analysis — decision table per file

Read-only analysis of `/root/Dev/ps3/moteur/ps3base2`. No branch was checked out, no
build was run, no file in the repo was written.

## Tips actually measured (they drifted from the brief)

| branch | brief | actual | note |
|---|---|---|---|
| spurs-rc2 | 183a2adc | **183a2adc** | ok |
| ssx-rt | 5512bae0 | **5512bae0** | ok |
| lego-rt | 8aa57444 | **8aa57444** | ok |
| gta-xbox-runtime | 412a3c2a | **3516f21f** | +3 commits, all xbox/WebGPU (0.8.278/0.8.279 + one revert); **no HLE change** |
| gta-sa-runtime | 4a9894d0 | **4a9894d0** | ok |
| hle-conformite | 1bec8f58 | **cd1ac201** | +2 commits, **both savedata**: 51457339, cd1ac201 |
| main | 78853439 | **78853439** | ok |

The conflict list in the brief is stale in two places, verified with
`git merge-tree --write-tree --name-only` at these tips:

- `runtime/src/hle/savedata_hle.h` **no longer conflicts** with gta-* (auto-merges). It
  still conflicts hle-conformite vs lego-rt (1 hunk).
- `runtime/src/thread.cpp` **no longer conflicts** spurs vs lego (0 hunks; the two
  branches carry byte-identical `thread.cpp` for that commit).
- Additional conflict not in the brief: `runtime/src/hle/cellSaveData.cpp`,
  hle-conformite vs **gta-\*** (2 hunks) — the brief only listed it against lego.
- `runtime/src/hle/cellSaveData.cpp` hle-conformite vs lego-rt is 3 hunks (brief said 1 pair).
- `runtime/src/spu/thread.cpp` conflicts ssx-rt vs lego-rt (1 hunk) and **not**
  spurs vs lego.

Method: for every file/pair, three blobs (merge-base, A, B) were extracted with
`git show <rev>:<path>` into `/tmp/unif/` and merged with
`git merge-file -p --diff3` to enumerate real conflict hunks. Nothing was written to
the repository. NID values come from `hle-conformite:docs/conformite/data/console-map.json`.

Cross-cutting fact used below: `HLE_FUNC(module,name)` expands (`runtime/include/runtime/hle.h:33-36`) to
`static void hle_<module>_<name>(...)` plus a `static hle::Reg` keyed `"module::name"`,
and `hle::Reg` assigns into a `std::map` (`registry()[key] = fn`, last-wins). Therefore:

- two registrations of the same key in **different** TUs = silent last-wins (the defect),
- two registrations in the **same** TU = `static` redefinition = hard compile error.

---

## 1. `runtime/src/hle/np.cpp`

| branch | commits vs main on this file | diffstat |
|---|---|---|
| spurs-rc2 | 23b776de np: sceNpDrmIsAvailable2 exists, and the guest klicensee reaches edat | +75/−21 |
| ssx-rt | 23b776de (same SHA) | +75/−21 |
| lego-rt | 4e9ef047 — **cherry-pick of 23b776de** ("(cherry picked from commit 23b776de…)") | +75/−21, file identical |
| gta-xbox-runtime | 199a0708 (22 output writes guarded), ab6f794a (check-hle-guards.py), b1c76ac5, abb12cb4, 12abd3bf | +39/−28 |
| gta-sa-runtime | b2224a14 (trophy handlers moved out) + the 5 above | +27/−88 |
| hle-conformite | 8950da9f (4 sys_net export aliases), 5a5ff697, 2cee6fbb, 0e523d1d, 0e523d1d/2cee6fbb chain | +25/−66 |

`git diff 23b776de 4e9ef047 -- runtime/src/hle/np.cpp` is **empty**: spurs, ssx and lego
carry a byte-identical np.cpp change. No conflict of substance between them.

### Function/export set (what each side adds and removes)

Counted from `HLE_FUNC(...)` keys per tip (main = 82):

| branch | count | adds | removes |
|---|---|---|---|
| spurs-rc2 / ssx-rt / lego-rt | 83 | `sceNp::sceNpDrmIsAvailable2` (**NID F042B14F**) | — |
| gta-xbox-runtime | 82 | **nothing** | nothing (bodies only) |
| gta-sa-runtime | 72 | nothing | all 10 `sceNpTrophy` keys |
| hle-conformite | 72 | nothing (adds 4 *aliases*, not keys: `sys_net` `socket`/`bind`/`setsockopt`/`socketclose`) | all 10 `sceNpTrophy` keys |

**Answer to the NID question: the NIDs are disjoint. There is no NID implemented twice
in np.cpp.** The two sides add/remove different things:

- spurs family adds one export, `sceNpDrmIsAvailable2` (F042B14F), plus rewrites
  `sceNpDrmIsAvailable` to a shared `np_drm_is_available()`; gta and conformite do not
  touch that function.
- gta's np work is **bodies only** (range guards and the presence-details decision
  extracted to a header/decision function, `np_basic`/`np_presence`); it adds no key.
- hle-conformite's np work is the four `sys_net` name aliases (line 71-75) — a
  *different module* that happens to live in np.cpp — plus removal of the trophy block.

### The 10 removals are the same bug fixed twice (both sides agree on the fix)

| | gta-sa b2224a14 | hle-conformite 2cee6fbb + 0e523d1d |
|---|---|---|
| np.cpp result | 0 `sceNpTrophy` handlers | 0 `sceNpTrophy` handlers (after 0e523d1d) |
| where they go | **all 10** moved to `sceNpTrophy.cpp`, the last two as zero stubs with `range_mapped` guards (`gta-sa:sceNpTrophy.cpp:785,791`) | 8 deleted; the last two kept in np.cpp, then **moved and implemented** from TROPUSR (`hle-conformite:sceNpTrophy.cpp:674,713`) |
| durable guard | `tests/hle_unique.cpp` (scans every HLE source for repeated `HLE_FUNC`) — **only on gta-sa** | none (`git cat-file -e hle-conformite:tests/hle_unique.cpp` → absent) |

Both diagnoses are the same and both are correct (last-wins registration, link-order
dependent). They converge on the same final layout: `np.cpp` ends with **zero**
`sceNpTrophy` keys on either branch. So the np.cpp hunk is a *delete-modify* conflict,
not a semantic one — the deletion must win on both sides.

**Hazard that is not in np.cpp and not flagged by git:** because both branches also add
the *same two* handlers to `sceNpTrophy.cpp` at different offsets, `sceNpTrophy.cpp`
**auto-merges** (no CONFLICT) and the result contains
`hle_sceNpTrophy_sceNpTrophyGetTrophyUnlockState` and
`hle_sceNpTrophy_sceNpTrophyGetGameProgress` **twice in one TU** — a `static`
redefinition, i.e. a build break, not a silent one. Verified:
`git diff hle-conformite...gta-sa-runtime -- runtime/src/hle/sceNpTrophy.cpp` shows
conformite's pair at :674/:713 and gta-sa's pair at :785/:791.

**Same hazard inside the gta family:** `gta-xbox-runtime` did **not** take b2224a14, so its
np.cpp still registers all 10 trophy keys (82 keys total). Merging gta-xbox after gta-sa
re-creates the last-wins bug that b2224a14 fixed.

The two the two branches disagree on are only the *bodies* of
`sceNpTrophyGetTrophyUnlockState` (**B3AC3478**) and `sceNpTrophyGetGameProgress`
(**079F0E87**):

| | odd body | return codes |
|---|---|---|
| main / spurs / ssx / lego / gta-xbox (np.cpp) | zero-fill 16 B + write 0 | always `0`, no state consulted |
| gta-sa (moved to sceNpTrophy.cpp) | same zero stub + `range_mapped` | always `0` |
| hle-conformite 0e523d1d (sceNpTrophy.cpp) | real TROPUSR read: flag bits, count = **total** trophies, progress = rounded half-down | `ERR_NOT_INITIALIZED`, `ERR_CONTEXT_NOT_REGISTERED`, `ERR_INVALID_ARGUMENT`, else `0` |

That is a genuine "same NID, different return codes" pair — but it is resolved
automatically by taking conformite's `sceNpTrophy.cpp`, because conformite's is the only
implementation; gta-sa's copy is the old stub in a new file.

**VERDICT: BOTH-ADDITIVE** — keep spurs' `sceNpDrmIsAvailable2` (single copy, cherry-pick
duplicates must collapse to one), keep conformite's four `sys_net` aliases, keep gta's
guard/extraction commits (bodies only, disjoint), **and take the trophy deletion in
np.cpp** (both sides agree). Then hand-resolve `sceNpTrophy.cpp`: conformite's pair wins,
gta-sa's pair is dropped, and `tests/hle_unique.cpp` (gta-sa) should be adopted as the
guard.

---

## 2. `runtime/src/hle/cellSpurs.cpp`

| branch | commits | diffstat |
|---|---|---|
| spurs-rc2 | 4f7844f5 (also the RSX immediate-vertex commit) | +140/−29 |
| ssx-rt | 4f7844f5 (same SHA) | +140/−29 |
| lego-rt | 3e98a535 (cherry-pick of 4f7844f5) | +140/−29 |
| gta-xbox / gta-sa | 01b95ce0 (two EF getters past the boundary), 1e77aca5 (EF field table + test) | +23/−9 |
| hle-conformite | none | — |

`HLE_FUNC(cellSpurs` count is **15 on every branch** — neither side adds or removes an
export, so this is purely bodies. Conflict: **2 hunks**, both in the event-flag getters.

### spurs' side introduces a hard defect

The commit rewrites `return ret(ctx, X);` into

```cpp
if (!flag) ret(ctx, SPURS_TASK_ERROR_NULL_POINTER); return;
if (flag & 0x7F) ret(ctx, SPURS_TASK_ERROR_ALIGN); return;
if (!vm::range_mapped(flag, EF_GUEST_SIZE)) ret(ctx, SPURS_TASK_ERROR_PERM); return;
```

`ret()` is `inline void ret(ppu::Context& c, int64_t v) { c.gpr[3] = ...; }`
(`runtime/src/hle/common.h:17`) — **not** `[[noreturn]]`, and there is no `#define ret`
in that file. So the trailing `return;` fires **unconditionally**, on the first line of
the handler: every one of these handlers now returns before writing anything, leaving
`r3` at whatever the caller had.

Count of `…; return;` lines (i.e. the mangled form):

| main | spurs-rc2 | ssx-rt | lego-rt | gta-xbox | gta-sa |
|---|---|---|---|---|---|
| 0 | **22** | **22** | **22** | 0 | 0 |

The 22 are confined to the **event-flag** region (lines 68-163 of the tip file:
`_cellSpursEventFlagInitialize`, `…AttachLv2EventQueue`, `…DetachLv2EventQueue`,
`…Set`, `…Clear`, `…GetDirection`, `…GetClearMode`, `event_flag_wait`). The
`_cellSpursLFQueue*` code added by the same commit is written correctly with **braces**
(`{ ret(...); return; }`, lines 206-212, 229-233, 249-250) and does the real ring: zero
the 128-byte line, `LQ_MOD = depth`, `W1 = (tail+1) % (2*mod)`, occupancy test, big-endian
payload copy.

This matters because the commit's own measurement — "Measured on R&C 2: never called
(0 occurrences)" — is about the LFQueue, not the event flags. The EF regression is latent
and untested. It is also consistent with hle-conformite's 10a48c62 audit ("les 149 exports
cellSpurs vivent dans libsre … nos 15 handlers cellSpurs ne sont jamais atteints pour
rc2, ssx et lego"), which explains why nobody noticed: the branch that broke the EF
handlers is exactly the branch whose titles resolve spurs to LLE.

### gta's side is the correct fix for the same two functions

01b95ce0 adds, in `GetDirection` (**NID 890F9E5A**) and `GetClearMode`, the guard
`if (!vm::range_mapped(flag, EF_GUEST_SIZE) || !vm::range_mapped(out, 4)) return ret(ctx,
SPURS_TASK_ERROR_PERM);` — the conflict hunks are exactly those two functions. 1e77aca5
then pins the `EF_GUEST_SIZE` field table in a test.

Is one a subset? **No, in code; yes, in scope.** spurs implements a strictly larger
surface (three LFQueue bodies that main only stubs), gta implements no new surface but
fixes two out-of-bounds reads. Neither contains the other, and spurs' EF rewrite is a
regression against main.

**VERDICT: NEEDS-KNOB** — composite, not a pick: take spurs' `_cellSpursLFQueue*` bodies
(the real ring, correct braces), **reject its 22 unbraced `ret(...); return;` lines**
(restore `return ret(...)` on the EF handlers), and take gta's two `range_mapped` guards +
1e77aca5's field table test.

---

## 3. `runtime/src/hle/cellSaveData.cpp`

| branch | commits on this file | diffstat main…branch | `range_mapped` count |
|---|---|---|---|
| lego-rt | a2f9d4c6 (**cherry-pick of 3939a9c6**, conformite's) + 22e4f768 (cherry-pick of **2aff66eb**, which no branch contains) | +117/−? | 10 |
| hle-conformite | **11 commits** (3939a9c6 → cd1ac201) | +? (582 lines between lego and conformite) | 15 |
| gta-xbox-runtime | **32 commits** (bc4d3c14 … 94bf7ba3) | — | 30 |
| gta-sa-runtime | 31 (same minus one) | — | 30 |
| spurs-rc2 / ssx-rt | 0 | — | 8 (= main) |

lego-rt's tip commit 8aa57444 is indeed cellNetCtl; its *savedata* work is two
cherry-picks, and one of them (`3939a9c6`) is **originally hle-conformite's own commit**.
So on this file lego = "conformite's first savedata commit" + one fix from elsewhere.

Conflict hunks: 3 vs lego-rt, 2 vs gta-*.

### Same bug fixed twice, same answer on both sides

| question | gta 244844dd / 64f570f3 | conformite 7770a382 |
|---|---|---|
| `ListAutoSave`/auto path `userdata` | "userdata is the eighth argument" → `a32(ctx, 7)` | "ListSave2 a HUIT arguments, userdata en r10 (a32 index 7)" |
| `ListDelete` `userdata` | "six arguments … userdata is `a32(ctx, 5)`" | "ListDelete en a SIX, userdata en r9 (a32 index 5)" |

Same indices, reached independently, both citing the PPU ABI (r3..r10). Not a
contradiction — a duplicate correction that will conflict textually. Verified in the tips:
`gta-sa:cellSaveData.cpp:548 const uint32_t userdata = a32(ctx, 7);`, conformite routes it
through `stack_userdata` parameters with the same indices.

### What is *not* duplicated

- gta's 30-commit campaign is the **guard/ABI layer**: callback-buffer extents, the
  `cb+0x10` userdata rule ("the clear stops at userdata", 3127d1d1), the scratch plan
  extracted to `runtime/savedata_scratch.h` with `tests/savedata_scratch.cpp`, the SFO
  builder split out (`savedata_sfo.{h,cpp}`), and the console-encrypted refusal moved to
  `sys_fs_read`. conformite has none of it (15 vs 30 `range_mapped`).
- conformite has the **behaviour/policy layer**: `enumerate_saves`, `call_done`,
  `stat_outcome`/`delete_selection`/`ui_policy_from`/`newest_usable`
  (`savedata_hle.h`), the headless UI policy (`PS3BASE_UI=cancel`), and the variants
  (`cellSaveDataListSave2`, `UserListSave`/`UserListLoad`, `FixedSave2`, `ListAutoSave`).
  gta has none of that (main's 6 `OK_LAST` hits vs conformite's 12).
- lego's unique contribution is `22e4f768`: `list_auto_load_op` takes `func_stat`/`func_file`
  and delivers the stat callback (returns `CELL_OK` on `OK_LAST`). **conformite does not
  have it** — `hle-conformite:cellSaveData.cpp:803` still calls
  `list_auto_load_op(..., func_fixed, stack_userdata)` without `func_stat`. So lego is a
  strict subset of conformite *except* this one function, where it is ahead.

The gta hunk at line 42 is the scratch constants refactor
(`sdscratch::kCbResult` … `sdscratch::kScratchSize`, with a test asserting the seven
regions do not overlap) against conformite's local `constexpr`s. gta's is the better
shape (tested, single source of truth), and conformite has no equivalent.

**VERDICT: NEEDS-KNOB** — three-way, with an order: base = **hle-conformite** (policy,
variants, the 10 commits lego only partly cherry-picked), then port lego's **22e4f768**
stat delivery into conformite's newer `list_auto_load_op` signature, then apply gta's
guard/ABI commits on top (they are independent bodies but overlap conformite's text, so
this is real work, not a merge). gta's `sdscratch` extraction should also win over
conformite's local constants.

---

## 4. `runtime/src/hle/savedata_hle.h`

| branch | commits | effect |
|---|---|---|
| hle-conformite | 3939a9c6, c488281a, 6e949c19 | +73 lines over lego |
| lego-rt | a2f9d4c6 (cherry-pick of 3939a9c6) | the same base block |
| gta-xbox / gta-sa | 8af114e7, c7b7925a (test/export hooks) | **auto-merges** vs conformite: 0 conflict hunks |

`git diff lego-rt...hle-conformite -- runtime/src/hle/savedata_hle.h` is a pure insertion
(`@@ -221,6 +221,79 @@`, no `-` lines): conformite contains lego's block verbatim
(`stat_continues`, `stat_outcome`, …) and adds `delete_selection`, `delete_allowed`,
`UiPolicy`/`ui_policy_from`, `newest_usable`. The single conflict hunk vs lego is the
same block added twice at the same offset.

**VERDICT: KEEP-A (hle-conformite)** — it is a strict superset; the lego side adds nothing.
Re-run the gta auto-merge afterwards and confirm 0 hunks (it was 0 at these tips).

---

## 5. `tests/savedata.cpp`

| branch | commits | effect |
|---|---|---|
| hle-conformite | 3939a9c6, 89ad6f6e, c488281a, 6e949c19 | +66 lines over lego, **0 removals** |
| lego-rt | a2f9d4c6 (cherry-pick) | the same block |
| gta-* | 0 commits on this file | — |

1 conflict hunk, the block conformite adds at "--- 9. the callback result word" /
"--- 10. a fixedList name is untrusted guest data" (`stat_continues`, `stat_outcome`,
`delete_selection`, `is_valid_dir_name`). The only `^-` line in
`git diff lego-rt...hle-conformite -- tests/savedata.cpp` is the `--- a/` header, i.e.
conformite is a pure superset.

Who has what: **hle-conformite has both the implementation and the tests** for this
subsystem (`tests/savedata.cpp`, `tests/savedata_arity.cpp`, 72 verifications quoted in
the 3939a9c6 message). lego has the implementation plus the cherry-picked test block.
gta has a *different and larger* test set (`savedata_guards`, `savedata_guest`,
`savedata_scratch`, `savedata_sfo`, `savedata_userdata`, `savedata_encrypted`) that
neither conformite nor lego carries — it tests gta's guard layer, not conformite's policy.

**VERDICT: KEEP-A (hle-conformite)**, then add gta's guard tests when gta's guards land.

---

## 6. `runtime/src/hle/cellGame.cpp`

| branch | commits |
|---|---|
| gta-xbox | bb1eb7d6 (size + boot-check outputs unguarded), c71d990a (`GetParamInt`), b639eef1 (`GetSizeKB`) |
| gta-sa | those three + a055730a (`GetDiscContentInfoUpdatePath`) |
| hle-conformite | ca880504 (`GetParamInt` + ids), 6a031dcc (`GetSizeKB`), 7d338824 ("trois faux pas corriges par la revue") |
| lego-rt / ssx-rt | 5b61202e/a6dfdb37, aebb4039 (ContentPermit/DataCheck) — **auto-merge with both**, different region |

**Two exports implemented twice**, at the same place, hence 1 conflict hunk of ~160 lines:
`cellGameGetParamInt` (**NID B7A45CAF**) and `cellGameGetSizeKB` (**NID EF9D42D5**).

### `cellGameGetParamInt` — equivalent results, each is missing one thing

| | conformite | gta |
|---|---|---|
| valid ids | 102/103/104 via `int_key_for()` | 102/103/104 inline |
| NotSet | `ERR_FAILURE` | `ERR_FAILURE` |
| other id | `ERR_INVALID_ID` | `ERR_INVALID_ID` |
| absent key | distinguishes absent from 0 (`p.sfo.ints.count`) then `get_param_int(id, has, value, &out)` | `p.sfo.num(key)` → 0, logs "absent" |
| output guard | **`if (!out)` only — no `range_mapped`** | **`range_mapped(value_ea, 4)`** |

Neither is a superset: conformite has the better absent/zero decision and routes it
through a testable helper (`tests/cellgame.cpp` exists on both branches but was extended by
7d338824), gta has the write guard conformite lacks.

### `cellGameGetSizeKB` — same documented behaviour, different fidelity

Both implement the same RPCS3-cited shape: zero `*size` first, `NotSet` → `FAILURE`,
absent dir → `CELL_OK` + 0, unwalkable dir → `ACCESS_ERROR`, sum/1024.

conformite adds, from its own audit (`docs/conformite/audit/sizekb-review.md`, which quotes
`rpcs3/Emu/Cell/Modules/cellGame.cpp:1639-1680` and `Utilities/File.cpp:2870`):
guest→host translation via `vfs::host_path`, elapsed-time subtraction from the budget,
sleeping on the ACCESS_ERROR path too, and `increment(ec)` instead of the throwing
iterator. gta's version has the `vfs::host_path` translation but **no timing emulation**
at all.

The behavioural difference is real and one-directional: conformite's handler **sleeps
200 ms per call** (`size_kb_remaining_us`, measured budget), gta's returns immediately. A
title that calls it on its boot path (both commit messages say it does) sees a 200 ms
stall on conformite. That is a knob, not a correctness question.

Neither fixed audit point #11 (RPCS3 aligns **each file** to 1024 before summing:
`File.cpp:2870`), and conformite still uses `std::this_thread::sleep_for` where its own
audit #10 asks for `host::sleep_us()`. So conformite's own audit says both are still
slightly wrong.

**VERDICT: NEEDS-KNOB** — one implementation must be chosen per export:
`GetParamInt` = conformite's decision helper + **gta's `range_mapped(value_ea, 4)`**;
`GetSizeKB` = conformite's (host translation, elapsed subtraction, `increment(ec)`), with
the 200 ms sleep behind an env gate/default, plus gta's guard style. Keep gta-sa's
`GetDiscContentInfoUpdatePath` (unique). Do not keep both copies.

---

## 7. `runtime/src/lv2/fs.cpp`

| branch | commits |
|---|---|
| ssx-rt | 27261d2e "fs: journal directory and stat calls for SSX cache copier" |
| gta-xbox / gta-sa | bba4375a (`sys_fs_access` answered a probe with a lie), 59cc7acd (constants from `kernel.h`), f82cdc87 (`sys_fs_read` refuses a console-encrypted save) |

1 conflict hunk, in `sys_fs_access`.

ssx's commit says of itself: *"Observation only: … **No return code changes.**"* Its
hunk keeps `return CELL_OK;` and adds `LOG_INFO("fsdir", "access '%s' exists=%d …")`.

gta's hunk replaces the unconditional `return CELL_OK;` with the real decision:
`resolve()` failure returns the error, `ENOENT` when the path is missing, `EACCES` when a
write bit is asked (VFS read-only), else `OK`, via `fsaccess::answer()` in
`runtime/fs_access.h` with `tests/fs_access.cpp`.

Which matches RPCS3 / the repo rules? gta, and not narrowly:

- ssx's version **is** the "fake success" AGENTS.md names: the lvalue is `CELL_OK` for a
  path that does not exist, so the caller skips its missing-file branch.
- gta's cites the console constants read from the real header, and 59cc7acd explicitly
  records the earlier mistake of transcribing `0x80010002/0x8001000D` from memory and
  corrects them to `kernel.h`'s `0x80010006/0x80010029`.
- gta's version also keeps ssx's diagnostic intent: it logs the guest path and host path
  and the verdict, which is what ssx wanted.

The only ssx content gta does not have is the `exists=%d` field and the `fsdir` log tag.
That is a formatting preference, not behaviour, and it is easy to fold in.

**VERDICT: KEEP-B (gta-*)**. ssx's `sys_fs_access` hunk must not survive as-is; its
logging fields can be folded into gta's `LOG_INFO("fs", …)` lines. Do not merge this pair
by hand-picking ssx's "no return code changes" text — it silently reinstates a fake
success for the title ssx was chasing.

---

## 8. `runtime/src/thread.cpp`

| branch | commits |
|---|---|
| spurs-rc2 | ee59673d (wide host stack via `pthread_setattr_default_np`, 64 MiB, `ensure_host_stack()`/`spawn_with_stack()`) |
| lego-rt | b1e1b063 — **cherry-pick of ee59673d**; `thread.cpp` byte-identical (`git diff ee59673d b1e1b063 -- runtime/src/thread.cpp` empty) |
| ssx-rt | ee59673d + 45d951ae, 1f557ce0 (HLE TLS wrappers) + **8734f214 revert** of both + 2ffd011f, 88140386 (`PS3BASE_OPD_PROBE` register log) |
| gta-xbox / gta-sa | 91d94c55 (`call_opd` OPD existence guard), a72225cf (`PS3BASE_THREAD_ARG_TRACE` arg-buffer dump at thread start) + xbox-only thread commits |

ssx-rt net effect vs main is `+68/−3`: the wide stack (ee59673d) plus the OPD probe. Its
TLS-wrapper experiment is present and then reverted inside the same branch
(8734f214: "RPCS3 measured LLE liblv2"), so it does not have to be reconciled — but note
that merging ssx therefore also carries two commits that main never needs, in sequence.

spurs vs lego: **0 conflict hunks**. spurs vs gta-*: `thread.cpp` auto-merges.
ssx vs gta-sa: 1 conflict hunk, and it is purely additive — the two branches insert
different env-gated probes at the same point (after
`LOG_INFO("ppu", "thread 0x%x '%s' start entry opd …")`):

- ssx: `PS3BASE_OPD_PROBE` → `LOG_INFO("opd", "pre-call_opd …")` (r3-r12).
- gta: `PS3BASE_THREAD_ARG_TRACE` → `LOG_INFO("threadarg", "at-start '%s' arg …")` (8 words
  of the arg buffer, with `range_mapped(a, 64)`).

Different env vars, different log tags, different data, both read-only. Nothing decides
between them.

**VERDICT: BOTH-ADDITIVE** — keep ee59673d once (spurs = lego = ssx, identical), keep
gta's `call_opd` OPD guard, and keep **both** probe blocks.

---

## 9. `runtime/src/spu/thread.cpp`

| branch | commits |
|---|---|
| spurs-rc2 | 30780e27, 1478ce19, 490610cc, 819d001e (per-line PUTLLC journal, tag `putllcline`), 2f90dbdc (journal **all** atomics, tag `atomline`), 03715e54 |
| ssx-rt | 30780e27, 1478ce19, 490610cc, **819d001e** (same SHA), + 8eb0ff88 (queue GET coherence check), 70ba8e49 (move helper before dma) — **misses 2f90dbdc** |
| lego-rt | 30780e27*, 1478ce19*, 490610cc*, 819d001e* (cherry-picks, different SHAs), **20606f60 (= 2f90dbdc, `atomline`)**, b54e3987*, c4b1be66* |
| gta-* | 0 commits |

Conflict: ssx vs lego, **1 hunk**, and it is the same code under two log tags:

| | tag | occurrences |
|---|---|---|
| ssx-rt | `LOG_INFO("putllcline", …)` | 1 |
| spurs-rc2 / lego-rt | `LOG_INFO("atomline", …)` | 3 |

The block is identical (same `PS3BASE_PUTLLC_LINE` parsing, same `memcmp`, same
`rsv::version(line)`); lego has the later generalisation 2f90dbdc that reuses it for
GETLLAR/PUTLLUC as well, ssx stopped one commit earlier. spurs vs lego: no conflict;
ssx vs lego is the only one.

**VERDICT: BOTH-ADDITIVE** — take lego's/spurs' three `atomline` sites (the later
generalisation) rather than ssx's single `putllcline` site, and keep ssx's two unique
commits (8eb0ff88 coherence check, 70ba8e49 helper move). This is a tag clash, not a
behavioural disagreement.

---

## Summary of verdicts

| file | verdict |
|---|---|
| `runtime/src/hle/np.cpp` | **BOTH-ADDITIVE** |
| `runtime/src/hle/cellSpurs.cpp` | **NEEDS-KNOB** |
| `runtime/src/hle/cellSaveData.cpp` | **NEEDS-KNOB** |
| `runtime/src/hle/savedata_hle.h` | **KEEP-A** (hle-conformite) |
| `tests/savedata.cpp` | **KEEP-A** (hle-conformite) |
| `runtime/src/hle/cellGame.cpp` | **NEEDS-KNOB** |
| `runtime/src/lv2/fs.cpp` | **KEEP-B** (gta) |
| `runtime/src/thread.cpp` | **BOTH-ADDITIVE** |
| `runtime/src/spu/thread.cpp` | **BOTH-ADDITIVE** |

Ordering hazards that git will not report (both are silent-duplicate / build-break cases):

1. `sceNpTrophy.cpp` auto-merges while containing **two definitions** of
   `sceNpTrophyGetTrophyUnlockState` and `sceNpTrophyGetGameProgress` (gta-sa's stubs and
   conformite's implementations). Take conformite's, drop gta-sa's.
2. `gta-xbox-runtime` never took b2224a14, so its `np.cpp` still registers all 10 trophy
   keys. Merging gta-xbox after gta-sa reinstates last-wins.

---

## Claims I could not verify

1. **RPCS3 source is not readable in this checkout.** `refs` is a symlink to
   `/root/Dev/ps3base/refs` and `readlink -f` resolves nothing (dangling); `ls refs/`
   fails. Every RPCS3 citation below is therefore what the branch *says*, not something I
   confirmed: `cellGame.cpp:1639-1680` (SizeKB shape, sleep, per-file align),
   `File.cpp:2851-2870` (`get_dir_size` with 1024 alignment), `cellGame.cpp:1697-1707`
   (only 1 ends funcStat), `cellGame.cpp:1251-1257` (result word cleared before funcDone),
   `sceNp.cpp:634-737` (`npDrmIsAvailable`), `cellSaveData.cpp:1688-1701` / `1694`
   (ListAutoLoad delivers funcStat), `:1230-1257` (delete per fixed entry).
   The `sizekb-review.md` audit quotes look precise and self-consistent, but the citations
   are unverified.
2. **`sys_fs_access` RPCS3 behaviour** (does it return `CELL_EACCES` for a write bit on an
   existing path, or `CELL_OK`?). gta's commit asserts EACCES; I could not read RPCS3, and
   `console-map.json` has no entry for `sys_fs_access` (it is a syscall, not an HLE
   module), so I have no NID either. This is the one place in the fs.cpp verdict where the
   "which matches RPCS3" question is genuinely open — the *fake-success* argument against
   ssx stands regardless.
3. **Whether the spurs/ssx/lego `cellSpurs` event-flag regression is reachable in practice.**
   hle-conformite's 10a48c62 asserts all 149 `cellSpurs` exports resolve to libsre for
   rc2/ssx/lego, but that was measured by that branch, not by me, and it is false for any
   port that does not lift libsre.
4. **The 200 ms `cellGameGetSizeKB` sleep** — whether any current title notices it, and
   whether the console really spends the budget rather than an exact constant. Only the
   audit's reading of RPCS3 supports it.
5. **`2aff66eb` (lego's `22e4f768` source) belongs to no branch** — `git branch -a
   --contains 2aff66eb` is empty; it is a dangling commit, so I could not see its review
   or test evidence beyond the cherry-pick message ("Measured on LEGO Marvel's Avengers…
   SIGSEGV at guest 0x8 … 45 s, no crash").
6. **Whether gta's `cellSaveData` guard commits apply cleanly** onto conformite's
   restructured handlers — that is a real merge task, not a hunk count; I did not attempt
   it (no builds, no writes).
7. **The 22 broken `cellSpurs` lines were not run through a compiler or a test.** The
   conclusion is from the source and `common.h:17` only; the branch commit claims
   measurements for the LFQueue path, not for the event flags.
