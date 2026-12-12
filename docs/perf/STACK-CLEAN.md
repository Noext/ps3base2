# Empilement propre sur B — stack-clean vs B vs base76 (D3D12)

`perf/stack-clean` (`32af7018`) depuis B propre `6613a56c` (base76
`0db9c388`) : `units e9d94bc1`, `mirror2 e26bc13b`, `submitbatch
9005c73d/0a134d65/0ecad0fd`, dans cet ordre — pas l'ancien
`perf/stack1` contaminé (`4ac42364`). Exe `perf-replay-stackclean.exe`
md5 `58413a2a…` (mingw + harnais `PS3BASE_WINREPLAY` grafté, imports
`wgpu_native`+`KERNEL32`+`msvcrt`), même capture/DLL que le paquet
winreplay. VM `RYZEN9-VM`, backend 4, `WGPU=1 BG_CACHE=1
LEDGER_PROBE=1 CALL_PERF=1`, 3 470 draws, 3 reps (rep 0 jetée),
rotation A-B-C/C-B-A/A-B-C même minute, 0 erreur wgpu, rc 0 partout.

## Conflits (2, deux logiques gardées)

1. `units` × bindlayout (`wgpu_backend.cpp`) : bilan ns + histo
   `perf/units` **et** `bg_entries` bindlayout, cumulés au même
   point avant le retour hit.
2. PPM × bindlayout (`draw_capture.cpp`) : CSV bindlayout
   (`bgcreate`/`bgentries`/layouts) **et** dump PPM hors temps
   mesuré. `mirror2` : aucun conflit. Vérifié : `lv2/` 0 ligne,
   `object.h` = B, `uwp_entry.cpp` = `76ae9448` (= `c36ba73b`).

## Résultats (médianes chaudes µs/draw ; Δ apparié n=6)

| | A base76 | B propre | C stack-clean | C−B |
|---|---|---|---|---|
| p50 / p95 | 12,0 / 25,5 | 5,0 / 13,5 | 5,0 / 13,0 | 0,0 / −1,0 |
| `stage_draw` | 21,72 | 13,75 | 12,30 | −1,52 (5/6) |
| `stage_bind` | 5,90 | 2,91 | 2,91 | +0,06 (2/6) |
| `uniform/units/upload/key/set` | 2,17/4,57/0,48/0,44/0,20 | 1,63/2,12/0,14/0,20/0,19 | 1,60/2,13/0,14/0,19/0,18 | +0,02/+0,10/0/−0,02/−0,01 |

B−A : p50 −7,0 (6/6), `draw` −8,05, `bind` −2,99, `units` −2,45.
C−A p50 −7,0 aussi. Détails C : `submit/trame` 15, `subcalls=
subbufs=60` (1 buffer/flush : rien à fusionner), `wbuf` 224 vs 345
(mirror2 réutilise l'offset), `set_bind` 11 576 vs 13 880 (skip
memo 2 304), `create_bind` chaud 0, `miss` 961 partout.

## Additivité : non. Recommandation : B seul

C−B est du bruit (±0,1 µs, signes irréguliers) hors `stage_draw`
(−1,52, 5/6) et `set` (−0,01) — l'effet du skip `units`, pas un
gain `bind`/`uniform`. `mirror2` coupe des écritures sans bouger
le CPU ; `submitbatch` neutre ici. Double compte déjà vu sur RADV
(`STACK1.md`) : `units` et bindlayout partagent `bind_for`.

**Retenir B propre seul** (`6613a56c`, `1d33c005…`), ne pas porter
l'empilement sur Xbox (cache uniform désactivé en 0.8.142 pour
écran noir). Levier restant : `stage_bind` résiduel (~2,9 µs) et
`present` D3D12, pas cet empilement.
