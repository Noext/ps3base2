# GPU files: per-file, per-hunk decision table

Read-only analysis. No branch, tree or file outside `/tmp/unif` was modified.

## Refs actually used (verified with `git rev-parse --short`)

| branch | sha | note |
|---|---|---|
| main | `78853439` | |
| spurs-rc2 | `183a2adc` | **A** in every table below |
| ssx-rt | `5512bae0` | `819d001e` is its merge-base with spurs-rc2 (confirmed ancestor) |
| lego-rt | `8aa57444` | merge-base with spurs-rc2 is `78853439` = **main**: lego never contained spurs |
| gta-xbox-runtime | `3516f21f` | **B** — prompt said `412a3c2a`, the branch has moved |
| gta-sa-runtime | `4a9894d0` | merge-base with gta-xbox is `d0ca90dd` |
| hle-conformite | `cd1ac201` | prompt said `1bec8f58`; **touches no GPU file** (0 commits on all five files) |
| banc-rt | `a9091359` | only used for the presenter env-var inventory |

Convention: **A** = spurs-rc2 (and its copies in ssx-rt/lego-rt), **B** = gta-xbox-runtime.

Method: `git diff main...<b> -- <file>`, `git diff A B -- <file>`, `git log --oneline main..<b> -- <file>`,
`git patch-id --stable` on each commit to tell "same change, rebased" from "same idea, different code",
and `git merge-tree --write-tree A B` + reading the conflicted blob to count and locate the real hunks.

---

# 1. `runtime/src/gpu/rsx_renderer.cpp`

## What each branch changed

| branch | commits on this file | blob | what it is |
|---|---|---|---|
| spurs-rc2 | 20 | `577c1ba7` | immediate-vertex submission (NV4097 `SET_VERTEX_DATA*_M` → push buffer), 2× AA surface matching, plus env-gated diagnostics |
| ssx-rt | 14 | `98811e6c` | **older prefix of spurs**: everything up to `819d001e`, i.e. immediate-vertex submission *without* the 6 format commits, plus its own `5512bae0 presentdiag` |
| lego-rt | 8 | `ac21e1c2` | **same patches, cherry-picked onto main with new shas** (see patch-id table) — no diagnostics |
| gta-xbox-runtime | 50 | `53246a3c` | wgpu/WGPU backend, per-surface render targets, texture hash cache, polygon-offset bake, shadow probes, D3D12 window. **No immediate-vertex code at all** |
| gta-sa-runtime | 1 | `dddbc981` | `28d41068` — deletes the 44-line `dump_presented()` |
| hle-conformite | 0 | — | — |

### Are the lego commits the same changes as spurs'?

`git show <c> -- <files> | git patch-id --stable`:

| spurs | lego | patch-id |
|---|---|---|
| `4f7844f5` immediate-vertex submission draws | `3e98a535` | **IDENTICAL** |
| `25cd9fef` immediate draws ignore disabled array format | `f53eeb52` | **IDENTICAL** |
| `27585d18` 2S/4S/4UB/SCALED/1F → push buffer | `d81065d5` | **IDENTICAL** |
| `220acc9c` 2S/4S host order | `c123359b` | **IDENTICAL** |
| `b0d18900` default (0,0,0,1) | `8bcdbe9e` | **IDENTICAL** |
| `47c16476` 2S_M lo/hi order | `bb498f61` | **IDENTICAL** |
| `ce38c1e9` AA-wide texture matches clip surface | `4582377d` | **IDENTICAL** |
| `b908f36b` AA match requires memw == rect width | `2a04439e` | *patch-id differs* (context moved) — **final file content identical**: `git diff spurs-rc2 lego-rt` has no hunk in that region |

`git diff spurs-rc2 lego-rt -- runtime/src/gpu/rsx_renderer.cpp` = **5 insertions, 120 deletions**, and every
deletion is one of spurs' diagnostics (`PS3BASE_BIND_DEBUG` enter probe, `PS3BASE_TEMPDUMP`,
`PS3BASE_DRAW_TEX` ×3, `PS3BASE_SCENE_DUMP_*`, `GOWA_SNAP_*` under `GOWA_SHOW_SURFACE`). The 5 insertions are
the `snap_*` statics moved back below the `GOWA_SHOW_SURFACE` branch (spurs' `1b49be39` moved them above it so
the forced-presentation path also produces a capture). So **lego ⊂ spurs**, strictly.

`git diff spurs-rc2 ssx-rt` = 29 insertions / 42 deletions: ssx lacks `25cd9fef` (`constant = !size && !imv_draw`),
`27585d18`+`220acc9c`+`b0d18900`+`47c16476` (the ImmVertex defaults ctor and the 2S/4S/4UB/SCALED push path), and
has an older `PS3BASE_TEXIMG` filter. So **ssx ⊂ spurs** for this file.

## Conflict hunks (from the merge trees)

| pair | hunks | location | kind |
|---|---|---|---|
| spurs vs lego | 1 | `draw()`, right after the `g_imv`→`raw` synthesis: spurs' `PS3BASE_DRAW_TEX` imv-vertex dump vs nothing | (a) additive-on-one-side only |
| ssx vs lego | 2 | `ImmVertex` struct; the same imv region | (b) ssx is the older copy of the same code |
| spurs vs gta-xbox | 2 | see below | (a) independent diagnostics in the same two places |
| ssx vs gta-xbox | 2 | same two places | (a) |
| lego vs gta-xbox | reported by merge-tree | same | (a) |

### spurs vs gta-xbox, hunk 1 — `draw()` prologue

| side | content | behaviour when the env var is unset |
|---|---|---|
| spurs | `PS3BASE_DRAW_REGS`: histogram of methods written between BEGIN/END (`g_begin_reg_hist[0x2000]`), 6 dumps | nothing |
| gta | `_rd_t0` timer + `PS3BASE_DRAW_LOG` "draw entered #n" + wgpu mirror timing counters | nothing (a `steady_clock::now()` per draw) |

### spurs vs gta-xbox, hunk 2 — texture unit loop, before `bind_texture()`

| side | content | behaviour |
|---|---|---|
| spurs | `PS3BASE_DRAW_TEX`: prints the sampled EA, the first two words of it, and the colour-target EA | read-only diagnostic |
| gta | `g_last_bound_texture = nullptr;` | **functional**: `bind_texture()` records into it, and the next lines read `texture_units[u] = g_last_bound_texture` |

Hunk 2 is not a either/or: gta's reset must sit immediately before `bind_texture(...)`; spurs' block only
reads `texture_regs(u)` and can precede it unchanged.

## Specific question 2 — is gta's `command_ring.cpp` the same feature as spurs' immediate vertices?

**No. They are unrelated mechanisms.**

- `runtime/src/gpu/command_ring.cpp` exists in **main** already (`git cat-file -e main:runtime/src/gpu/command_ring.cpp`
  → present). It is a host-side **SPSC byte ring** (`CommandRing::push/peek/advance`, `runtime/command_ring.h`)
  used to pass commands between the guest thread and the renderer thread. gta's only commit on it is
  `98ecf710 gpu: fix a heap-buffer-overflow in CommandRing::push` (33/18) — the padding marker written into a
  4-byte gap of a 64-byte ring, measured under ASan: `WRITE of size 8 ... 0 bytes after 64-byte region`.
- The immediate-vertex path is `NV4097_SET_VERTEX_DATA{3F,2F,4F,2S,4S,4UB,SCALED,1F}_M` → `g_imv` → a
  synthesised index list → the normal attribute loop. `git grep -c g_imv gta-xbox-runtime -- runtime` = **0**;
  `git show gta-xbox-runtime:runtime/src/gpu/rsx_renderer.cpp | sed -n '4926,4975p'` is `immediate_method`
  **byte-identical to main's** (per-attribute constant registers only, no push buffer). Its `inline_draw` is the
  pre-existing inline-array path from main, not immediate vertices.

So: **spurs/lego/ssx's implementation is the only one.** It does not depend on UWP or WGPU — it is pure
`rsx_renderer.cpp`, Vulkan-agnostic (it feeds the same per-vertex stream the array path feeds); gta's wgpu work
never touches that path, which is why gta-xbox shows no immediate-vertex feature on the console either.

Evidence it works (A side): `47c16476 "sommets immediats 2S_M ordre lo/hi corrige (police lisible)"` and the
`ImmVertex` comment citing RPCS3 `fetch_attribute` for the (0,0,0,1) default; `docs/findings/f-movie-texture.md`
and `docs/progress.md` carry the R&C 2 film-quad measurements.

## gta-sa's 44-line deletion — is it safe?

`28d41068 gpu: supprime dump_presented, code mort remplace par le dump inline de present()`.
`git grep -n dump_presented main -- runtime` → **one hit, the definition itself** (`rsx_renderer.cpp:4365`).
No caller anywhere. gta-xbox already lacks it too (`git grep` there = empty), which is why
`git merge-tree gta-xbox gta-sa` reports **no conflict**. Safe: it is dead code, not another agent's work.

## VERDICT `runtime/src/gpu/rsx_renderer.cpp`

- **spurs vs lego: KEEP-A.** lego is a strict subset (same patch-ids); only spurs' diagnostics would be lost.
- **spurs/ssx/lego vs gta-xbox: BOTH-ADDITIVE.** Two hunks, both diagnostics, different env vars
  (`PS3BASE_DRAW_REGS` vs `PS3BASE_DRAW_LOG`; `PS3BASE_DRAW_TEX` vs `g_last_bound_texture`), no name collides
  (`comm -12` of the two getenv sets is empty). Merge order in hunk 2: spurs' log block, then
  `g_last_bound_texture = nullptr`, then `bind_texture(...)`.

---

# 2. `runtime/src/gpu/ring.cpp`

| branch | commits | blob | what it does |
|---|---|---|---|
| spurs-rc2 | `2331cac9 gpu: submit and recycle the ring on overflow instead of dropping draws` | `fd3886ce` | on overflow: `ring_recycle_now()` (submit + new frame), re-reads `frame_serial()`, retries; fails only for a request bigger than one slot |
| ssx-rt | same commit `2331cac9` | `fd3886ce` | identical blob |
| lego-rt | `55dab547` (same subject) | `fd3886ce` | identical blob, patch-id **IDENTICAL** |
| gta-xbox-runtime | `dd2087ab`, `b8dab119`, `b5c9a498`, `e297cd64` | `6c9548e2` | adds a **host-memory fallback** (no Vulkan device → `mmap`/`VirtualAlloc`), `HOST_SLOT = 64 MiB`, `g_slot` replaces `RING_SIZE` per slot, `create()` tested on `vk().device` instead of `g_buffer`, **still `return false` on exhaustion** |
| gta-sa-runtime | none | `a10ed968` = main | main's version: 256 MiB slot, drops draws on overflow |

## Question 1 — does any other branch have a different fix for ring exhaustion?

**Yes: gta-xbox, and it is a different remedy for the same symptom, not a different fix of the same defect.**

- spurs (`2331cac9`) **streams**: submit what is recorded, rotate the slot, retry. No draws are lost; the only
  remaining failure is `size > one slot`.
- gta-xbox **enlarges**. `b5c9a498` message: *"Le ring buffer debordait à chaque image : 'ring buffer exhausted
  in one frame' 23 657 fois. […] Porté à 64 Mo par image : 0 occurrence."* and the code comment above
  `HOST_SLOT` says *"Measured on the console: 'ring buffer exhausted in one frame' 23 657 times"*. The code
  **still contains** `LOG_WARN(...); return false;` — every allocation after the threshold in that frame is
  still dropped silently, which is exactly the failure gta's own comment describes ("every later allocation
  (vertex data included) failed silently"). A bigger slot raises the threshold; it does not remove the drop.
- gta's *third* answer is elsewhere: `7b6d817a` point 1 — the frame serial never advanced on the console
  (`end_frame_host()`), so `g_base` never rotated and the ring filled after one slot. That is a real,
  independent bug (it does not exist on the Vulkan path, where `begin_frame()` does `g_frame_serial++`).

**Who copies more data?** Neither: no branch memcpy's the ring. spurs pays one extra `vkQueueSubmit` per
overflowing frame (and `begin_frame()`'s fence wait); gta reserves 128 MiB of address space up front
(64 MiB × 2) instead of 512 MiB (256 MiB × 2).

**Who drops draws?** gta-xbox and gta-sa. spurs/ssx/lego do not.

## The merge is not a union — exact composition required

gta's storage model and spurs' overflow branch must be combined, with two specific corrections that a textual
merge gets wrong:

1. **Liveness test.** spurs keeps `if (!g_buffer && !create())`. On gta's host path `g_buffer` is
   `VK_NULL_HANDLE` **by design**, so this calls `create()` → `create_host()` on **every** `ring_alloc`, i.e. a
   128 MiB `mmap` + `memset` per call. gta already has the fix: `if (!g_ptr && !create())`.
2. **Slot size.** spurs' overflow branch hardcodes `RING_SIZE` (`start + size > RING_SIZE`, `g_base = (serial %
   RING_SLOTS) * RING_SIZE`). Merged with gta it must use `g_slot`.

Resulting body (composition, not a choice):

```cpp
if (!g_ptr && !create()) return false;
...
const VkDeviceSize start = (g_head + align - 1) & ~(align - 1);
if (start + size > g_slot) {
    if (!ring_recycle_now()) { LOG_WARN(...); return false; }
    serial = frame_serial();
    if (serial != g_serial) { g_serial = serial; g_base = (serial % RING_SLOTS) * g_slot; g_head = 0; }
    start = (g_head + align - 1) & ~(align - 1);
    if (start + size > g_slot) { LOG_WARN(...); return false; }
}
```

**Known good on the host path:** `ring_recycle_now()` is `if (!g.recording) return false;` and `g.recording` is
only set by `begin_frame()`, which needs `g.device`; with no Vulkan device it is never true, so the merged code
falls back to gta's current behaviour (drop) instead of crashing. `flush_without_present()` dereferences
`g.device`, `g.cmd`, `g.fence` unconditionally, so this guard is load-bearing.

**Does the recycle actually rotate the slot?** Yes — verified in the source, because this is the one way the
patch could be a silent no-op: `ring_recycle_now()` → `flush_without_present()` → `begin_frame()`, and
`begin_frame()` does `g_frame_serial++` (presenter.cpp:491). So `frame_serial()` differs from `g_serial` on the
retry, `g_base` moves, `g_head` resets. `begin_frame()` also waits on `g.slots[next].fence` before reusing the
slot, so the 2-slot wrap is fenced.

## Risks I could not settle (see "unverified")

- `begin_frame()` also calls `gpu::rsx::frame_complete(full)` → `frame_complete_body()` → `collect_garbage()`
  and `complete_writebacks(g_writebacks[(serial+1)&1])`. So a mid-`draw()` recycle advances the **RSX side**
  frame boundary by one, not just the Vulkan submit boundary (the commit comment says "only the submit
  boundary moves"). `collect_garbage()` only frees at `last_used + 8` / `+240`, so a surface touched this frame
  survives, but the writeback ring alternates one frame early. Plausible, not measured.

## VERDICT `runtime/src/gpu/ring.cpp`

**BOTH-ADDITIVE**, with the composition and the two corrections above (`!g_ptr`, `g_slot`). spurs' overflow
branch is the only one that does not drop draws; gta's host fallback is the only one that works without a
Vulkan device. Neither alone is sufficient.
(ssx and lego need no decision here: same blob `fd3886ce`.)

---

# 3. `runtime/src/gpu/presenter.cpp`

No textual conflict between any pair (confirmed: `git merge-tree --write-tree spurs-rc2 gta-xbox-runtime` →
`grep -c '^<<<<<<<'` on the merged presenter = **0**). The conflicts are semantic.

| branch | commits | lines | content |
|---|---|---|---|
| spurs / ssx / lego | `2331cac9` / `2331cac9` / `55dab547` (same patch) | +11 | appends `ring_recycle_now()` (`flush_without_present(); begin_frame();`) |
| gta-xbox | 11 commits (`9896d1e0` … `510f09a1`) | +165/−7 | wgpu/D3D12 presentation, `install_vk_nops()`, `PS3BASE_NO_VK`, Win32 window under `PS3BASE_NO_VK` (0.8.105.0), `g_enabled = g.device != VK_NULL_HANDLE`, `end_frame_host()`, guard removals in `flip()`/`set_display_buffer()` |
| gta-sa | `02fbc7e7` | +39 | `GOWA_HEADLESS_SURFACE=1` → `VK_EXT_headless_surface` (extension enabled before `vkCreateInstance`, then `vkCreateHeadlessSurfaceEXT`) |
| banc-rt | `423a7001`, `512f818d`, `a9091359` | — | `PS3BASE_PRESENT_SNAP_ONCE`, `GOWA_PRESENT_SNAP_NAMES`, snapshot only for a frame the display took |

## Semantic conflict 1 — `ring_recycle_now()` on the no-Vulkan path

spurs' added function requires `g.recording` and then calls `flush_without_present()`, which uses
`g.device`/`g.cmd`/`g.fence` unconditionally. On gta's `PS3BASE_NO_VK` / no-loader path `g.recording` is never
true, so the merged ring returns `false` and keeps gta's drop behaviour. **Not a conflict — but the host path
gains nothing from the recycle, and that is the correct outcome** (there is nothing to submit).

## Semantic conflict 2 — the removed `id >= 8` guards are an out-of-bounds write/read

`7e427ff0` removed both guards, with the comment *"NOT an early return: see the note above. Only the dump is
guarded."* The storage is **not** widened:

```cpp
DisplayBuffer buffers[8];                                   // presenter.cpp:100
void set_display_buffer(uint32_t id, ...) { g.buffers[id] = {...}; }   // 0..255 -> OOB write
void flip(uint32_t id)            { ... const DisplayBuffer d = g.buffers[id]; }  // OOB read
```

and the id really is wider than 8: `runtime/src/lv2/rsx.cpp:252` (identical in main and gta) calls
`gpu::set_display_buffer(static_cast<uint32_t>(a3) & 0xFF, ...)`. On main the `if (id >= 8) return;` line is the
only thing preventing a 0..247-entry overrun of a 16-byte `DisplayBuffer` inside the presenter's `g` struct.
The comment's own evidence ("killed the host hand-over after eight flips") indicates the title **does** present
ids ≥ 8, so restoring the guard alone would restore the frozen picture.

**What is actually right:** keep gta's no-early-return (the fix they needed), and widen the storage to every id
the guest uses (e.g. `DisplayBuffer buffers[256]`, ~4 KiB, or a `std::map`), so `flip()`'s Vulkan path is
guarded by `display_buffer()` returning false for an unused id instead of by array overflow. The wgpu host path
in `flip()` returns before touching `g.buffers[id]` at all.

The rest of gta's presenter changes are independent and worth keeping: `install_vk_nops()`, the `PS3BASE_NO_VK`
branch that still creates the Win32 window for the wgpu surface, `g_enabled = g.device != VK_NULL_HANDLE`
(comment: without it "exactly ONE frame published in 50 s"), `end_frame_host()`, `window_title_w()` instead of
the hardcoded `L"God of War: Ascension"`, and gta-sa's `GOWA_HEADLESS_SURFACE`.

## Env variables introduced per branch (added lines of each diff, `getenv` scan)

| branch | variables added in presenter.cpp |
|---|---|
| spurs-rc2 / ssx-rt / lego-rt | **none** |
| gta-sa-runtime | `GOWA_HEADLESS_SURFACE` |
| gta-xbox-runtime | `GOWA_HEADLESS_SURFACE`, `PS3BASE_FRAME_DIR`, `PS3BASE_NO_VK`, `PS3BASE_WGPU_PRESENT`, `PS3BASE_WGPU_READBACK` |
| banc-rt | `PS3BASE_PRESENT_SNAP_ONCE`, `GOWA_PRESENT_SNAP_NAMES` |

**No name is defined twice with different meanings.** Checks done:

- `GOWA_HEADLESS_SURFACE` appears in both gta branches with the **same** code (headless swapchain surface) and
  the same `'1'` test — gta-xbox simply contains `02fbc7e7`.
- `PS3BASE_FRAME_DIR` is not new: it already exists in main (`presenter.cpp:526`, `rsx_renderer.cpp:4386`) with
  the same meaning ("frames" output dir). gta's new use in the wgpu readback writes `readback.ppm` into it, and
  `runtime/src/platform/uwp_entry.cpp:321` sets it to a writable dir — consistent.
- `PS3BASE_NO_VK` and main's `GOWA_HEADLESS` are different names for different things (no Vulkan at all vs no
  presenter at all); no collision.
- rsx_renderer.cpp for completeness: spurs adds 14 names, gta 8, and `comm -12` is **empty** — no collision
  there either.

## VERDICT `runtime/src/gpu/presenter.cpp`

**NEEDS-KNOB**: take gta's whole presentation work **and** spurs' `ring_recycle_now()`, but do **not** take the
removal of the `id >= 8` guard as written — widen `g.buffers` (or index by map) in the same commit, otherwise
`set_display_buffer()` writes past a `DisplayBuffer[8]` for any guest id in 8..255, which `lv2/rsx.cpp`
provably produces.

---

# 4. `runtime/src/hooks.cpp`

| branch | commits | lines | content |
|---|---|---|---|
| spurs-rc2 | `a09c7aa7`, `92abbf4c`, `7a9e9648`, `c220b34f` | +85 | `PS3BASE_WAITLOOP_PROBE` on `f_010c9190` and `PS3BASE_AFTERLOOP_PROBE` on `f_010c6988`; two `add_guard` blocks at the end of `init()` |
| gta-xbox | 20 commits (`0d7da70b` … `80354931`) | +410/−5 | `set_hook_flag()` refuses a non-entry address; `impl_inline()` + `hook_inline_impl`; `batch_state()` bounds; `pal_cadence_30_tick()` (`GOWA_PAL_30`); `pal60_guard()` (`GOWA_PAL_60`); 0x1200 spurs range; `list_guard` 64-bit slot computation; `usleep_short_probe`; `PS3BASE_R29_PROBE`; `GOWA_CADENCE_PROBE` |
| ssx-rt | 56 commits | +1048 | unrelated probes; **no textual conflict with spurs or gta** on this file |

## Conflict

One hunk, at the end of `init()` right after the `PS3BASE_LOADPROBE` block: spurs inserts its two probe
installs (63 lines), gta inserts `PS3BASE_R29_PROBE` (116 lines). Different addresses, different env vars,
neither reads the other's state. gta's `GOWA_CADENCE_PROBE` block is inserted earlier in the same function and
does not collide.

**Additive? Yes — with one interaction to check:** gta's new `set_hook_flag()` returns false unless
`lv2::has_code_at(addr)` (or the address is an `image::inline_hook_site`). spurs' two probes call
`set_hook_flag(0x10c9190)` / `set_hook_flag(0x10c6988)`, which the commits describe as function entries
(`f_010c9190`, `f_010c6988`), so they should pass — but they would be refused, not crash, if not, and spurs'
own `LOG_INFO` already prints `flag=%u` so a refusal is visible.

**gta's hooks.cpp is not self-contained.** `git grep -n "inline_hook_site_count\|hook_inline_impl" main --
runtime` → **nothing**. Merging gta's hooks.cpp drags in: `runtime/include/runtime/kernel.h` (`has_code_at`,
already in main), `runtime/include/runtime/image.h`, `runtime/src/image_fallback.cpp`,
`tests/platform_image_table.cpp`, `runtime/src/ppu_runtime.cpp` and — the one that is easy to miss —
**`recomp/ppu/codegen.py`**, which is what emits the per-site flag test that makes a mid-function hook
reachable at all. `git grep -ln inline_hook gta-xbox-runtime` = those six files.

## VERDICT `runtime/src/hooks.cpp`

**BOTH-ADDITIVE** (keep both blocks in `init()`), provided gta's inline-hook infrastructure
(`image.h`, `image_fallback.cpp`, `ppu_runtime.cpp`, `platform_image_table.cpp`, `recomp/ppu/codegen.py`) is
merged in the same change set. Without it `ppu::hook_inline_impl` does not exist and nothing compiles.

---

# 5. `runtime/src/codewatch.cpp` + `runtime/include/runtime/codewatch.h`

| branch | commits | .h | .cpp |
|---|---|---|---|
| spurs-rc2 | `681fe1fa codewatch: check g_note_on inline at the call site (4.2% of main PPU thread)` | +8/−1 | +1/−1 |
| gta-xbox | `4c36dc9a runtime: the codewatch note_hit guard was a call on the hottest path`, `f6a2a3f6 codewatch: remove measure_pattern…`, `9896d1e0 xbox: couche plateforme Windows/UWP…` | +12/−3 | +8/−46 |
| gta-sa | `9896d1e0`, `f6a2a3f6` (same two) | +12/−3 | +2/−21 |

## Same bug? Yes — identical diagnosis, two independent implementations

Both sides write the **same** shape:

```cpp
void note_hit_<X>(...)                 // out of line, body unchanged
inline void note_hit(...) { if (!g_note_on.load(std::memory_order_relaxed)) return; note_hit_<X>(...); }
```

and both delete the now-redundant `if (!g_note_on...)` from the callee body. The **only** difference is the
callee's name: `note_hit_slow` (spurs) vs `note_hit_armed` (gta). Comments say the same thing about the call
being the cost, with different numbers.

| claim | spurs | gta |
|---|---|---|
| motivation | "the call alone was 4.2% of the main PPU thread's samples while the watch was never armed" (commit) | "9.2% of the samples … second-largest entry after libc's sleep" (`docs/dev/codewatch-inline-guard.md`) |
| measured benefit | binary diff: `.text` +64 bytes, `movzx g_note_on; test; je` replaces the `call`, 4 runtime functions grow 14–16 bytes (`docs/findings/f-rc2-measurement-variance.md`) | CPU/frame 19.22 → 16.83 ms over 600 frames (−12.4%), fps **unchanged** 24.0 (`docs/dev/codewatch-inline-guard.md`) |

The two numbers do not contradict each other, but note that spurs' own profile table lists `cw::note_hit` at
**0.24%** on the post-processing thread (`docs/findings/profile-generation.md:28`) while its commit subject says
4.2% of the main thread — the 4.2% figure has no table behind it in `docs/`.

gta's `.cpp` also carries two changes unrelated to the guard, both needed: `dladdr` → `symbols::of()` (POSIX-only
before; `symbols.h`/`symbols.cpp` do not exist in main) and the removal of `measure_pattern()`, which has **no
callers** (`git grep -n measure_pattern main -- runtime tests tools` → declaration + definition only).

## Which implementation

**gta's**, for four reasons: the callee name states the condition instead of the cost; the doc carries the
A/B measurement the project's own rules ask for; the filename is `symbols::of`-portable; and it is the version
that also removes the dead `measure_pattern()`. The inline wrapper is identical, so nothing is lost from spurs
except `note_hit_slow` as a name.

Merge details:
- `.h`: take gta's +12 (wrapper, `note_hit_armed` decl, `measure_pattern` decl dropped) but **keep the trailing
  newline** — gta's version ends `}` with `\ No newline at end of file`.
- `.h` comment: keep spurs' "a load and a branch at the call site, not an out-of-line call" wording *and* gta's
  numbers; they describe the same defect.
- `.cpp`: take gta's file (it also has the `symbols::of` rewrite of `frame()` and `host_stack()`), rename
  nothing else. `note_hit` is called from 5 sites (`reservation.cpp:255,268,279,328`,
  `spu/thread.cpp:1193`) and its address is never taken, so inlining is safe on both sides.

## VERDICT `runtime/src/codewatch.{h,cpp}`

**KEEP-B** (`note_hit_armed` + `symbols::of` + `measure_pattern` removal), keeping spurs' inline-wrapper comment
and trailing newline. Requires `runtime/include/runtime/symbols.h`, `runtime/src/symbols.cpp` and the two
`CMakeLists.txt` lines (`ps3base_ppu_ops` resolves `symbols::of` from the runtime lib; `PS3BASE_PLATFORM_SOURCES`
lists `symbols.cpp` explicitly for the platform-only build).

---

# Cross-file merge order (from the dependencies above)

1. gta's platform layer (`symbols.*`, `image.h`, `image_fallback.cpp`, `ppu_runtime.cpp`,
   `recomp/ppu/codegen.py`, `kernel.h`, `CMakeLists.txt`) — everything else in this list depends on it.
2. `codewatch.{h,cpp}` from gta.
3. `hooks.cpp`: union.
4. `ring.cpp` / `ring.h`: composition described in §2 (needs `ring_recycle_now` from presenter).
5. `presenter.cpp`: gta + `ring_recycle_now()` + the widened `g.buffers`.
6. `rsx_renderer.cpp`: union (spurs' GPU work + gta's wgpu/perf work).

---

# Claims I could not verify with a command

1. **That the title presents ids ≥ 8.** I verified the OOB statically (`buffers[8]`, `a3 & 0xFF`, no guard) and
   that gta's comment reports "one published frame after eight flips", but not the guest's actual id sequence —
   that needs a run.
2. **gta's `g_enabled = g.device != VK_NULL_HANDLE` fixing "exactly ONE frame published in 50 s"** — commit
   comment and code comment only; no docs file in gta-xbox-runtime records that measurement.
3. **gta's `end_frame_host()` / "22 915 ring exhaustions" (`7b6d817a`)** — commit message only.
4. **gta's "0 occurrences at 64 MiB" (`b5c9a498`)** — commit message only.
5. **`docs/perf/0032-seance.md`** cited by the `GOWA_PAL_30` comment does not exist in gta-xbox-runtime
   (`git cat-file -e` fails); "95.5% of 157 counters" is therefore unverified here.
6. **Whether gta's `set_hook_flag()` accepts `0x10c9190`/`0x10c6988`** — `lv2::has_code_at()` is a runtime
   lookup against the lifted image; not answerable from history.
7. **spurs' 4.2%** for `note_hit` — commit subject only; the only table in spurs' docs says 0.24% (`0.24% |
   PPU (4J) Post p | cw::note_hit (codewatch)`), different thread, and I did not find a main-thread figure.
8. **The mid-frame `frame_complete()` risk in `ring_recycle_now()`** — read from code
   (`collect_garbage()`, `complete_writebacks((serial+1)&1)`, `g_complete_all`); no measurement exists either
   way, and no command can settle it without running the title.
9. **Whether the two-slot ring wraps safely when a single guest frame exceeds two slots** — `begin_frame()`
   waits on `g.slots[next].fence`, which I read, but the third recycle's ordering was not measured.
10. **Compilation of the merged composition** — nothing was built (read-only task), so the `!g_ptr`/`g_slot`
    recipe is reasoned from the two diffs, not proven by a compiler.
11. **`banc-rt` presenter vs gta-xbox textual conflict** — only its env-var inventory and commit list were
    examined; its 3 commits were not merged against gta in a merge tree.
