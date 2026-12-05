# The GoWA SPU job rewrites: an option, and what it actually costs

## What was claimed before

`docs/perf/0001-baseline.md` §8.3 named the SPU subsystem (14,561 lines, 20%) as the only large
unreachable block and said a build-time exclusion "is the one worth doing properly and it is not done
here". This is that attempt, and it corrects the number.

## What is actually unreachable

Not the SPU subsystem. `jobsys` constructs `spu::SpuThread` and runs the interpreter, and the renderer
calls `edge::gpu`. What is unreachable is narrower: the **God of War job rewrites**, registered only by
`spu::install_gowa_natives()`, whose entire body sits inside `#ifdef PS3BASE_PROFILE_GOWA` -- and **no
build in this tree defines that macro**. On every configuration here the function is empty, so those
files compile and link and are never called.

Measured volume: **21 translation units, 5,589 lines** (`edge_cull` 824, `edge_softbody` 879,
`edge_vdecomp` 764, `edge_xform` 490, `edge_skin` 490, `edge_vcomp` 339, plus the ten `*_adapters.cpp`
and `edge_ovl`/`edge_native`/`edge_index_fast`).

## What was added

`option(PS3BASE_GOWA_SPU_NATIVES ... ON)` in `CMakeLists.txt`. OFF removes those 21 files from the
runtime glob. ON is the default: turning code off by default is a decision for whoever ships the other
title, not for this build. Files with an external reference (`edge_gpu`, `renjob`, `pm`, the adapters
the job system calls) are always kept.

## What it costs: measured, and small

Paired clean builds of `ps3base_runtime`, `-j 8`, alternating ON/OFF:

| run | ON | OFF | saving |
|---|---|---|---|
| 1 | 20.09 s | 19.35 s | 0.74 s (3.7%) |
| 2 | 21.09 s | 20.91 s | 0.18 s (0.9%) |

Both runs favour OFF, which the HLE exclusion did not do -- but 0.2-0.7 s on a 20 s library build is
**under 4%**, and the full build also compiles 22,000 lifted functions and glslang. It does not make the
build fast; it makes it slightly less slow.

## What could not be verified here

The **full `ps3base` link fails in this worktree for both ON and OFF**, with 80 identical errors in
`out/ppu/libgcm_sys_000.cpp` and `libfs_000.cpp`: `no member named 'bc_cond_at' in namespace 'ppu'`. The
generated PPU tree is older than `ppu/ops.h`. That is a stale-input problem, not this change -- the
control build with the option ON fails the same way -- but it means **the game was not run with this
option**, and no frame-rate claim is made for it.

## What this says about objective 2

Deleting half the code is still not reachable. The mass is in code this title runs (22,000 lifted
functions) or in code another title runs (the SPU interpreter, the job system). What is genuinely dead
is 5,589 lines -- 8% of the runtime, 2% of the build -- and it is now a switch rather than a deletion.
