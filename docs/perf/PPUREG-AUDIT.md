# PPUREG audit — 6fc13e9c

`ppureg.py` as committed (md5 `7f2a1011…`).
Tree `out-gta/ppu`: 22 703 bodies, 20 646 rewritten (43 loop, 1 141 gated), 67 771 boundary sites.

**Boundaries.** Routes from a body to `ctx.gpr[]`: `call_import`, `call_indirect`
(bctrl, bclrl, bc+lk, switch default), direct `f_xxx(ctx, base)`, `syscall`, `trap`,
`unimplemented`, `hook_inline`. Right on 67 491 sites.
`lwarx/stwcx` keep the reservation in `ctx.raddr/rdata`; `mftb` is a plain expression;
CR/XER/LR/CTR/FPR never leave the Context; no body takes `&ctx.gpr[i]`.

Three defects (BUILD_RC=0):

1. **Tail call loses the return value.** 270 sites, 174 with r3 in the local set
   (60 in the game image). `call(...); goto ppu_epi;` runs the epilogue, which writes the
   *pre-call* locals back over what the callee left in r3 — `gta_062.cpp`, `f_0062fe54`.
2. **Conditional trap always fires.** 14 sites (libvdec 11, libsmvd2 2, libsre 1). The
   write-back is spliced unbraced before `ppu::trap`: `if (c) ctx.gpr[0] = g0; … ppu::trap(…)`
   guards only the first store, the trap is unconditional → `std::abort()`.
3. **Call ending a braced block.** 10 sites, the reload after the call is skipped.

**Verdict: too risky for a run.** Expected symptom: no clean crash — wrong r3 returns
propagate (pointers, sizes, IDs), corrupted image, death far from the cause; plus a hard
`[ppu] trap at 0x…` if libvdec/libsmvd2 execute.

`PS3BASE_PPUREG=0`: identical output (20/20 functions, emitter check, 20-file CLI md5
unchanged).
