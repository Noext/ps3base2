# Duplicated corrections and hidden title-specifics across branches

Read-only audit of `/root/Dev/ps3/moteur/ps3base2`. No branch was modified, nothing
was built or run.

Verified heads (`git rev-parse --short`), which differ from the task brief in three cases:

| branch | brief | actual | note |
|---|---|---|---|
| spurs-rc2 | 183a2adc | **183a2adc** | ok |
| ssx-rt | 5512bae0 | **5512bae0** | ok |
| lego-rt | 8aa57444 | **8aa57444** | ok |
| gta-xbox-runtime | 412a3c2a | **3516f21f** | 412a3c2a is 3 commits back |
| gta-sa-runtime | 4a9894d0 | **4a9894d0** | ok |
| hle-conformite | 1bec8f58 | **7eaff6c1** | 1bec8f58 is 48 commits back |
| banc-rt | == main 78853439 | **a9091359** | reflog: 3 cherry-picks, reset to main, reset back |
| main | 78853439 | **78853439** | ok |

Topology that matters for the word "duplicate": `spurs-rc2` and `ssx-rt` share ancestry
up to `819d001e`; `lego-rt`, `hle-conformite`, `gta-sa-runtime`, `gta-xbox-runtime` all
fork from `main`; `gta-xbox-runtime` and `gta-sa-runtime` share up to `d0ca90dd`.

Method: per-branch `patch-id --stable` over `main..<b>`, then every cross-branch
patch-identical pair where neither commit is an ancestor of the other, plus a
subject-level grep and a manual diff of each candidate. 41 patch-identical cross-branch
pairs exist; every one of them involves `lego-rt` (§1.7). The genuinely independent
duplicates are §1.1–§1.6.

---

# DUPLICATES

## 1.1 codewatch: the `note_hit` guard was an out-of-line call — fixed twice, independently

* **A** `4c36dc9a` **gta-sa-runtime** (and inherited by gta-xbox-runtime), 2026-12-05,
  `runtime/include/runtime/codewatch.h:98-108`, `runtime/src/codewatch.cpp:193`,
  plus new `docs/dev/codewatch-inline-guard.md`.
* **B** `681fe1fa` **spurs-rc2**, 2026-12-11,
  `runtime/include/runtime/codewatch.h:98-105`, `runtime/src/codewatch.cpp:193`.

Both: `note_hit` was a real function whose first act was `if (!g_note_on) return;`, called
on every guest store from `rsv::store_range`. Both turn the flag test into an inline
wrapper in the header and rename the out-of-line body.

* Same behaviour: **yes**, identical mechanism. Only the symbol differs
  (`note_hit_armed` on gta vs `note_hit_slow` on spurs).
* One difference of substance: gta's body drops the now-redundant internal guard; spurs'
  `note_hit_slow` keeps `if (!g_note_on) return;` (harmless double test). gta's also
  removed the file's trailing newline (`\ No newline at end of file`), a small regression
  of its own.
* Subsumption: **neither subsumes the other** — they are the same patch written twice with
  different names, so a merge produces a conflict and a "which name survives" decision,
  not a semantic merge. `git show 681fe1fa --stat` vs `git show 4c36dc9a --stat`.

## 1.2 sceNpTrophy: eight handlers registered twice from `np.cpp` — two different remedies

* **A** `b2224a14` **gta-sa-runtime** (also gta-xbox), 2026-12-08:
  moves **all ten** `sceNpTrophy` handlers out of `runtime/src/hle/np.cpp` into
  `runtime/src/hle/sceNpTrophy.cpp`, and adds `tests/hle_unique.cpp` (scans every
  `HLE_FUNC(module,name)` and fails on a repeat).
* **B** `2cee6fbb` **hle-conformite**, 2026-12-11:
  deletes the **eight duplicates** from `runtime/src/hle/np.cpp` (hunk
  `@@ -994,68 +994,19 @@`: 60 lines removed, 11 added), leaving
  `GetTrophyUnlockState`/`GetGameProgress` there; no registry test.

Same defect (last-registration-wins on `module::name`, winner decided by GLOB/link order).

* Same behaviour: **yes for the eight** — after either fix the real `sceNpTrophy.cpp`
  bodies answer. A and B differ on the two non-duplicates: A relocates them, B leaves them
  in `np.cpp` (and only `0e523d1d`, later on the same branch, makes them answer from
  TROPUSR instead of zero).
* Subsumption: **A subsumes B** functionally and adds the guard that prevents the
  recurrence. Merging B after A is a no-op-with-conflict; merging A after B loses the
  test unless it is carried over.
* Note: `lego-rt` carries a cherry-pick of the *hle* variant (`a2f9d4c6`, see §1.7).

## 1.3 `cellGameGetSizeKB` implemented twice, with **different numbers**

* **A** `b639eef1` **gta-sa-runtime**, 2026-12-07 (`runtime/src/hle/cellGame.cpp`,
  body after `cellGameGetParamInt`).
* **B** `6a031dcc` + `7d338824` **hle-conformite**, 2026-12-11
  (`runtime/src/hle/cellGame.cpp`, same slot).

Both exist because the import fell through to the unimplemented branch that writes nothing,
so the title's "is there room" arithmetic went negative
(`cellGameContentErrorDialog(102, -41937664)`).

* Same behaviour: **no**, and the difference is user-visible:
  * A sums raw bytes and divides once (`bytes / 1024`), and resolves the directory as
    `p.temp_host` else `vfs::host_path(p.guest_dir)`.
  * B rounds **each file up to a whole KiB** before summing (`(sz+1023)&~1023`, citing
    `cellGame.cpp:1680`, `File.cpp:2870`), resolves `/dev_hdd0/game/<dir_name>` instead of
    `perm.guest_dir` (because `perm.guest_dir` is `/dev_bdvd/PS3_GAME` in disc mode), and
    reproduces the reference's delayed completion (~200 ms).
  * For 100 files of 1 byte, A reports 0 KB and B reports 100 KB.
* Subsumption: **B subsumes A** — B is the RPCS3-faithful one (§1.3's own audit,
  `docs/conformite/audit/sizekb-review.md`). A merge must take B's body; taking A's would
  keep a wrong answer the title can read.
* Both also add the same "always zero the output first / null pointer → PARAM" prefix, so
  the textual conflict is total.

## 1.4 `cellGameGetParamInt` implemented twice (behaviourally identical)

* **A** `c71d990a` **gta-sa-runtime**, 2026-12-07.
* **B** `ca880504` **hle-conformite**, 2026-12-11.

Both: ids 102/103/104 only, `PARENTAL_LEVEL`/`RESOLUTION`/`SOUND_FORMAT`, absent key → 0,
invalid id → `INVALID_ID`, no Check → `FAILURE`, null out → `PARAM`.

* Same behaviour: **yes**; only the order of the `value_ea`-mapped check vs the id check
  differs, and both are inside the same error code.
* Subsumption: equivalent; either body may be dropped. hle's carries a 76-check test
  (`tests/cellgame.cpp`) that A lacks, so keeping B's is strictly better.
* Same relationship for the pair `b639eef1`/`6a031dcc` above — these two functions are a
  single duplicated unit of work on two branches, five days apart.

## 1.5 "An unimplemented import must not answer CELL_OK" — same principle, two branches, **two different error codes**

* **A** `4b04ce91` **gta-sa-runtime** (2026-12-08): the **import** dispatch
  (`runtime/src/ppu_runtime.cpp:945`) stops writing `r3 = 0` and writes `0x8001003F`.
* **B** `94f2cb80` **hle-conformite** (2026-12-11): the **syscall** dispatch
  (`ppu_runtime.cpp:1025`) stops writing `0x8001003F` and writes `lv2::CELL_ENOSYS`
  (`0x80010003`), with an audit (`docs/conformite/audit/resolve-fallback.md`) stating that
  `0x8001003F` is the last member of the error enumeration and **not** ENOSYS.
* **C** `5924db5d` **hle-conformite**: 19 `cellFiber` exports get explicit `CELL_ENOSYS`
  handlers *because* the import fallback is a fake OK — i.e. it works around the very text
  A changes.

* Same behaviour: **no**. On the merged tree the import path answers `0x8001003F` and the
  syscall path `0x80010003`; the branch that wrote 0x8001003F into the import path is the
  one whose audit declares that constant wrong.
* Subsumption: **none**. C is redundant once A lands (the fallback would answer ENOSYS by
  itself), except for the two exports hle insists must not be refused
  (`HasRunnableFiber`, the attribute initialiser), which must keep their handlers.
  Recommend: keep A's site, with `lv2::CELL_ENOSYS` instead of the literal, then drop C's
  19 handlers to the two real ones.

## 1.6 Ring-slot exhaustion: same symptom, two incompatible answers

* **A** `2331cac9` **spurs-rc2** (also ssx-rt, lego-rt `55dab547`): `runtime/src/gpu/ring.cpp:47-68`
  + `presenter.cpp` `ring_recycle_now()` — on overflow, submit the frame being recorded
  without presenting, recycle the slot, retry once. Draws are **streamed, never dropped**;
  only a request larger than a whole slot still fails.
* **B** `b8dab119` **gta-xbox-runtime** (`runtime/src/gpu/ring.cpp`, `HOST_SLOT`/`g_slot`):
  the overflow is still `LOG_WARN("ring buffer exhausted in one frame")` + `return false`;
  what changed is the slot size (64 MiB per slot on the host path) after measuring
  "ring buffer exhausted in one frame" 23 657 times.

Same defect (a guest frame bigger than its slot loses draws silently), and the console
measurement in B is the missing evidence A never had.

* Same behaviour: **no**. A removes the drop (for the Vulkan ring); B reduces the
  frequency of the drop on the host ring and keeps the drop path.
* Subsumption: **A's mechanism is the fix B lacks**; B's diagnosis (64 MiB is what the
  decoder stages per frame) is the sizing A does not do. The merge should be both, and the
  host ring (`HOST_SLOT`) still has no recycle path today.

## 1.7 The 41 patch-identical cross-branch pairs (mechanical, not independent)

`git cherry -v lego-rt hle-conformite` and `git cherry -v spurs-rc2 lego-rt` show it
directly: **every** patch-identical cross-branch pair involves `lego-rt`, and the author
dates are identical to the second, so these are rebases/cherry-picks, not convergent fixes.

* 19 pairs **spurs-rc2 ↔ lego-rt**: `183a2adc`/`8935674f` (Synchronization.lib pragma),
  `d6b72122`/`ee70f624` (reservation race test), `b0d18900`/`8bcdbe9e`, `220acc9c`/`c123359b`,
  `27585d18`/`d81065d5`, `25cd9fef`/`f53eeb52` (immediate vertices),
  `03715e54`/`b54e3987`, `2f90dbdc`/`20606f60`, `819d001e`/`88620166` (PUTLLC journals),
  `945efc1a`/`620ee960` (identical-bytes store), `426b314b`/`8be49550` (scripted axes),
  `ce38c1e9`/`4582377d` (**AA-wide texture match**), `ee59673d`/`b1e1b063` (wide stack),
  `2331cac9`/`55dab547` (ring recycle), `4f7844f5`/`3e98a535` (**immediate-vertex draws**),
  `23b776de`/`4e9ef047` (NpDrmIsAvailable2), `1478ce19`/`48660bf8`, `30780e27`/`37380272`
  (DMA list resume/refusal), `cfeb916f`/`ab17e7c4` (seed split).
* 20 pairs **ssx-rt ↔ lego-rt**: `819d001e`/`88620166`, `426b314b`/`8be49550`,
  `ce38c1e9`/`4582377d`, `ee59673d`/`b1e1b063`, `2331cac9`/`55dab547`,
  `4f7844f5`/`3e98a535`, `23b776de`/`4e9ef047`, `1478ce19`/`48660bf8`,
  `30780e27`/`37380272`, `cfeb916f`/`ab17e7c4`, `0012a61b`/`42aa4d62` (frag GLSL
  accumulator), `4effec79`/`ee139f60` (host registers on fault), `34fb13f5`/`87219741`
  (frag indent underflow), `bda50c0c`/`67a5775f` (cellMouse), `bbe6e6fa`/`611796db`
  (cellSearch), `bfb1a5ca`/`0642a7f4` (cellMusicDecode), `dd1d1afd`/`aebb4039`,
  `a6dfdb37`/`5b61202e` (cellGame permission state), `017d8589`/`de03137c` (SysCacheMount),
  `ee9bc599`/`5333a770` (argv0 title id from SFO).
* 2 pairs **lego-rt ↔ hle-conformite**: `8aa57444`/`ce5c63c3` (cellNetCtl callback slot
  resolved at queue drain), `a2f9d4c6`/`3939a9c6` (cellSaveData funcStat/funcDone/fixedList).
* `lego-rt` additionally holds `bb498f61`, `bb498f61`'s neighbours `2a04439e`, `87219741`,
  `42aa4d62`, `ee139f60` whose originals are on ssx-rt; i.e. lego-rt is a composite branch
  (hle-conformite + spurs-rc2 + ssx-rt), 36 commits, and is the source of nearly all
  duplication in this tree.

### `docs/findings/f-immediate-vertices.md` — one document, three copies, no second version

Blob is **identical** in all three branches: `f9bff6cc333dd54192f2c60a86c00e3ef4e6224c`.

```
git ls-tree -r spurs-rc2|ssx-rt|lego-rt -- docs/findings/f-immediate-vertices.md
100644 blob f9bff6cc... docs/findings/f-immediate-vertices.md
```

It opens "Date : 2026-12-09. Branche `spurs-rc2`" even on ssx-rt and lego-rt. So it is
one document carried by three branches, not two versions. The branch label inside it is
wrong on two of the three.

## 1.8 Suspected cases I **refute** (with the evidence)

* **AA-wide texture match vs gta-xbox's texture/bind work** — *not* a duplicate.
  `ce38c1e9`+`b908f36b` fix the **bind matching rule** in `rsx_renderer.cpp:2121-2200`
  (accept a colour surface whose pitch-derived memory width equals the rect width; copy at
  surface size) so a 2x-AA composition quad reads the surface instead of never-written
  guest memory. gta-xbox's render fixes are elsewhere and different in kind:
  `733ae135` (0.8.246.0) re-reads `texture_offset`/`texture_main` **at the draw site**
  after the 0.8.207 hoisting produced a magenta image; `aab2b8c8` frontFace/winding;
  `4b4e49fa` `texel_to_float` B8G8R8A8 component naming; `11a4c8ab` a bounded bind-group
  LRU (2048). Shared symptom ("the sampled surface holds nothing / a wrong surface is
  sampled"), unrelated causes, and `grep` for `frontFace|texel_to_float|B8G8R8A8` across
  the other five branches returns **nothing**, so none of the console-validated gta
  render work is duplicated.
* **Immediate-vertex submission vs gta's command_ring path** — *not* a duplicate and not
  two implementations: `grep -c 'imv_\|imm_attr'` over `runtime/src/gpu` is 14/13 on
  spurs, 12/8 on ssx, 13/13 on lego, and **0/0 on both gta branches and on main**. The gta
  titles never use the immediate registers; `command_ring.cpp` is a different mechanism
  (record ring), and gta's only work there is `98ecf710`, a heap-overflow on a record
  straddling the wrap (`usable_` reserved for the padding marker) — a different bug from
  §1.6 and from immediate vertices.
* **spurs "real lock-free queues" vs gta cellSpurs** — *not* a duplicate.
  `4f7844f5` implements `_cellSpursLFQueueInitialize/PushBody/PopBody` by writing the real
  big-endian 128-byte line (`runtime/src/hle/cellSpurs.cpp`, 169 lines). gta's cellSpurs
  work is `spurs_ef.h` field-table bounds: `01b95ce0` (two EventFlag getters read/wrote
  past `EF_GUEST_SIZE`), `1e77aca5` (the seven guards behind the field table, now tested).
  Different functions, different defect class.
* **reservation / rsv store_range (spurs `38006946`, `945efc1a`) vs gta's reservation
  work** — *not* a duplicate. gta's work is `commit_if`: `519c604d` (the 8-byte merge read
  past `size`), `4806a92e` (the test restated the loop; extract `rsv::merge_bytes`, and a
  real `critpath` uint32 index overflow found while doing it), `a4813694`, `3da39aa7`.
  spurs' work is `store_range`: `945efc1a` stops bumping the line version when the store
  rewrites identical bytes (RPCS3 `cmp_rdata`), `38006946` a 1/2/4/8-byte fast path.
  `git show gta-sa-runtime:runtime/src/reservation.cpp` has memcmp only at `:246`
  (`commit_if`) and `:538` (line-differs helper) — no store_range version comparison, so
  the defect spurs fixed is still present on both gta branches.
* **present/flip snapshots** — *not* a duplicate: spurs `1b49be39` moves the
  `GOWA_SNAP_*` statics above `present()`'s `GOWA_SHOW_SURFACE` early return
  (`rsx_renderer.cpp:4786-4813`); gta `3aae2656` (0.8.131.0) is the UWP shell's
  `Present1(1)`, a vsync/frame-hash loop in `platform/uwp_shell/panel_dx.cpp`.
* **ring exhaustion vs gta's `6ce0bb66` "GPU wait before ring reuse"** — related, not the
  same defect: `6ce0bb66` restores a device poll before taking a pooled wgpu ring slot
  (without it, magenta). spurs' `2331cac9` never waits for the GPU at all in
  `ring_recycle_now()`; on the Vulkan ring this is the same class of race gta measured on
  wgpu, and it is worth checking before either is trusted — see UNVERIFIED.

---

# HIDDEN-SPECIFICS

Rule: per-title knowledge lives in `runtime/src/game/` or behind a game profile. Files
below are **not** under `runtime/src/game/`.

## 2.1 `runtime/src/hooks.cpp` carries 1048 lines of SSX-only probes — ssx-rt

* `git diff --stat main...ssx-rt -- runtime/src/hooks.cpp` → `1048 +++`.
* Hardcoded SSX guest state: `runtime/src/hooks.cpp:1177` `u_ptr = rd(0x1ADBF54u);`
  (EA singleton, commit `539c218c`), `:1106`
  `if (ctx.thread_id != 0x1000014u && ctx.thread_id != 0x1000000u) return false;`
  (FGGameSim thread id), plus ~35 blocks named `SSX manche N` keyed on guest function
  addresses (`f_00a6be54`, `f_00a6d2e0`, `f_00d16f64`, `f_0016ec4c`, …).
* Introduced by 56 commits that touch this file between `main` and `ssx-rt`
  (`git log --oneline main..ssx-rt -- runtime/src/hooks.cpp | wc -l` → 56), e.g.
  `504d6efe`, `539c218c`, `1628771b`, `90fd45f4`, `6dcbb1b7`, `2af7c5c1`, `43d023ce`.
  All env-gated (`PS3BASE_*`), so they are inert on another disc, but the addresses and
  thread ids are SSX's alone and live in the shared runtime.

## 2.2 `runtime/src/lv2/sync.cpp` hardcodes the SSX AssetStream cond ids — ssx-rt

* `runtime/src/lv2/sync.cpp:237`: `return id == 0x86004600u || id == 0x86004900u ||
  id == 0x86004b00u || id == 0x8601b100u;` (Load/Translate/Unpack conds), used by the
  `condagg` path (`:29-45`, window hardcoded to 230 s at `:38`).
* Commits `eb1f4517` ("lv2: targeted cond trace on assetstream conds no shared cap"),
  `e3d04df5` ("extend asset condag window to 230s for level load").
* Also `:75` `constexpr uint32_t FLAG_TRACE_ID = 0x98046c00u;` — a compiled-in guest id in
  the LV2 event-flag path (`eb1f4517`/`5a07482e` remove shared caps around it).

## 2.3 `runtime/src/hooks.cpp` hardcodes GTA San Andreas' cadence addresses — gta-sa-runtime **and** gta-xbox-runtime

* `runtime/src/hooks.cpp:646-651` (both branches, identical 410-line addition):
  `PAL30_WRITER = 0x3e0798`, `PAL30_CADENCER = 0x628348`, `PAL30_FLAG = 0xa4e89b`,
  `PAL30_WRITER_HASH`/`PAL30_CADENCER_HASH`; `PAL60_SITE = 0x6287d8` at `:701`;
  `pal_cadence_30_tick()` at `:663`; the 60 fps guard and its install in
  `install_patches()` (`:844`, hook arming at `:863-879`).
* Commits `59dce5d6` (30 fps, hash-guarded), `a996fae0`, `dd821489`, `80354931`
  (`GOWA_CADENCE_PROBE`).
* Mitigation, not a defence: the code hashes make it **refuse** on a foreign image
  (`LOG_WARN("cadence", "cadence 30 refusee…")`), and `GOWA_PAL_30`/`GOWA_PAL_60` are off by
  default. It still belongs in a profile, and `gta-sa-runtime` has **no profile of its
  own** — `git ls-tree -r gta-sa-runtime -- runtime/src/game` returns only
  `profile_gowa.cpp`. So this branch's one title-specific feature has nowhere else to live.

## 2.4 R&C 2 probe addresses in `runtime/src/hooks.cpp:1451-1464` — spurs-rc2

* `add_guard(0x10c9190, waitloop_probe)` / `add_guard(0x10c6988, afterloop_probe)` and the
  matching `set_hook_flag`, plus `0x2eee64/0x2e4120/0x2eeb78/0x2ea564` in the
  `PS3BASE_LOAD_PROBE` block above (`:1440-1450`).
* Commits `a09c7aa7`, `c220b34f`.
* Env-gated and read-only (the probes return `false`), so benign at runtime; still
  R&C 2's addresses in the shared hook table.

## 2.5 gta-xbox's profile is registered **unconditionally**, and it makes the build refuse any other disc

* `runtime/src/game/profile_gta.cpp` (added by `5ba68889`, "xbox: 0.8.102.0 -- profil gta
  enregistre") is the only profile file in the tree with **no `#ifdef`** — its
  `game::Registrar g_registrar(&g_profile);` runs in every build of that branch.
* Consequently `game::profiles_available()` returns **1**, and
  `runtime/src/main.cpp:308-311` takes `first_profile()` when `PS3BASE_PROFILE` is unset.
  `:318` then does `loader::find_image("gta")`; `loader::find_image` returns `-1` for a
  name the manifest does not carry (`runtime/src/loader.cpp:39-44`) and `:320` **returns 1
  before booting**. On any other title's disc this branch exits instead of falling back to
  the first image, which is what every other branch does (`profiles_available()==0` there).
* The file's own comment says the UWP layer forces `PS3BASE_PROFILE=gta`; the
  auto-select is what turns a missing name into a hard failure rather than a generic boot.

## 2.6 The profile mechanism is inert on every branch, and 4 of 6 branches have no profile

* `PS3BASE_PROFILE_GOWA` is referenced (`#ifdef`) in
  `runtime/src/game/profile_gowa.cpp:13` and `runtime/src/spu/hle_builtin.cpp:406`, and is
  **defined by no build file anywhere**: `git grep -n PS3BASE_PROFILE_GOWA` over main,
  spurs-rc2, ssx-rt, lego-rt, hle-conformite, gta-sa, gta-xbox finds only those two files
  (plus gta's CMake comment at `CMakeLists.txt:52`/`:153` saying exactly that).
  So `profile_gowa.cpp` compiles to an **empty translation unit** in every configuration,
  and the GoW profile, its `self_path`, its address hooks and its SPU natives are dead.
  The claim "GoW lives behind `game/profile.*`" is therefore true only in the sense that
  the file exists.
* `git ls-tree -r <b> -- runtime/src/game`:
  * spurs-rc2, ssx-rt, lego-rt, hle-conformite, gta-sa-runtime: `profile_gowa.cpp` only.
  * gta-xbox-runtime: `profile_gowa.cpp`, `profile_gta.cpp`.
  There is **no** `profile_rc2.cpp`, `profile_ssx.cpp`, `profile_lego.cpp`,
  `profile_gta_sa.cpp`. Whatever is title-specific on those branches (2.1–2.4) therefore
  has no legal home and was written into shared files.

## 2.7 Violations already on `main`, still carried by the branches (not introduced by them)

Reported because they are the same rule and because only one branch fixed one of them.

* `runtime/src/gpu/presenter.cpp:617` hardcodes the window title
  `L"God of War: Ascension"` in shared code. Present on main, spurs-rc2, ssx-rt, lego-rt,
  hle-conformite and **gta-sa-runtime** — so those branches show "God of War: Ascension"
  while running R&C 2, SSX or LEGO. Fixed only on gta-xbox-runtime (`9896d1e0`, which
  replaced it with `ps3base::window_title_w()` read from PARAM.SFO).
* `runtime/src/settings.cpp:135` writes `"# God of War Ascension PC settings…"` as the
  settings-file header on **every** branch including gta-xbox.
* `runtime/src/hooks.cpp` `install_patches()` arms four patches at GTA San Andreas guest
  addresses **by default** (`{0x39ea58, skip_repeated_mip_eviction}`,
  `{0x41c480, …}`, `{0x2d0258, …}`, `{0x397540, …}`) unless `GOWA_GAME_PATCHES=0`; the
  guards test guest data shapes, not the image's code, so on a foreign title they can fire
  at those addresses. This is pre-existing on main, and the gta branches inherited it
  rather than moving it behind the (absent) profile.
* `runtime/src/spu/hle_builtin.cpp:402` names the GoW jobs in a shared comment, but the
  body is `#ifdef`-ed, so it is a comment, not code — listed for completeness, not a
  violation.

## 2.8 Comment-only title ids (not violations, listed so they are not re-reported)

`NPUB30892` appears only in comments on ssx-rt/lego-rt (`hle/cellMouse.cpp:1`,
`cellMusicDecode.cpp:1`, `cellSearch.cpp:1`, `cellGame.cpp:198`, `cellSysutil.cpp:501`);
`BLES02219` on gta-sa appears only in `tests/savedata.cpp` fixtures. No hardcoded title id
was found in a code path on any branch (`git diff main...<b> -- 'runtime/**' | grep
'^\+.*BLES|BLUS|NPEB|NPUB'` → comments and tests only).

---

# UNVERIFIED

1. **banc-rt is not at main.** `banc-rt` is `a9091359`, and `git reflog show banc-rt`
   shows `7dac9003 cherry-pick: rsx: immediate-vertex submission draws; spurs: real
   lock-free queues`, `014f53ea … submit and recycle the ring on overflow`,
   `c6ce6beb … match AA-wide textures` — then `reset: moving to 78853439`, then
   `reset: moving to a9091359`. So three spurs fixes exist a **third** time on
   `banc-rt`, and the branch is neither clean-main nor a superset of spurs. What should
   happen to it is a decision the parent session has to make; I did not evaluate
   `banc-rt`'s own 10 commits.
2. **Two branch heads differ from the brief** (see the table at the top). Everything here
   is measured at the actual heads `3516f21f` (gta-xbox) and `7eaff6c1` (hle-conformite);
   the commits named in the brief, `412a3c2a` and `1bec8f58`, are ancestors.
3. **Whether spurs' `ring_recycle_now()` waits for the GPU.** `presenter.cpp:1129`
   calls `flush_without_present(); begin_frame();` with no fence/poll in the diff
   context I read. gta-xbox measured that reusing a ring slot without a device wait
   produces magenta (`6ce0bb66`). If spurs recycles a slot the GPU still reads, its
   "stream instead of drop" fix would trade dropped draws for a torn frame. Verifying
   needs a run (forbidden here).
4. **Whether `cellGameGetSizeKB`'s rounding difference is observable to a title.** B
   cites `cellGame.cpp:1680` and `File.cpp:2870` for round-up-per-file; I did not read
   RPCS3's source in this session (no `refs/` access from this scope) to confirm, so the
   "B is the faithful one" ranking rests on B's own audit document.
5. **`0x8001003F` vs `CELL_ENOSYS`**: I did not check what `0x8001003F` actually is in
   RPCS3's enum, nor whether any of the four titles distinguishes the two codes. The
   claim that the merged tree would be inconsistent rests on hle's
   `docs/conformite/audit/resolve-fallback.md`, not on an independent read.
6. **ssx's `condagg` gating**: `asset_cond()` is obviously only useful under a trace env,
   but I did not trace which `getenv` reaches `condagg_add()` in every call path, so I
   cannot say the hardcoded ids are unreachable in production — only that they are
   constants of one title in shared LV2 code.
7. **gta-xbox's UWP path and `install_patches()`**: `profile_gta` and the PAL hooks are in
   shared code, but I did not verify whether the UWP build ever calls `install_patches()`
   (the shell may bypass `main`). So the "no misbehaviour on a foreign disc" conclusion
   for §2.3 is based on the hash guards, not on reachability.
8. **The 4 gta-xbox render fixes themselves** (frontFace `aab2b8c8`, `texel_to_float`
   `4b4e49fa`, bounded cache `11a4c8ab`, fullscreen `b7d98419`) were only searched for
   counterparts on the other branches (none found). I did not review their correctness,
   and "Maxime validated them on the console" is taken from the brief, not verified.
9. **`lego-rt`'s provenance.** The 41 patch-identical pairs prove the copies exist; which
   direction they were taken in (and whether `lego-rt` should exist at all as a composite
   of three branches) needs the branch owners, not the log.
