# bindlayout vs base76 — mesure A/B (RADV)

Bac `perf-alloc` RADV partagée, `capture-cutscene.gta` 3470 draws,
`WGPU=1 BG_CACHE=1 LEDGER_PROBE=1`, 3 reps (rep 0 jetée), 12 cycles
ABBA alternés. A = `perf/base76` `0db9c388`, B =
`perf/bl76-bindlayout` `4ac42364`. Charge 29–36 : Δ appariés seuls
valides. Builds séparés, sha256 `60d325ed…` / `dfe608fe…`. PPM
identiques (`8917d025…`). 0 erreur wgpu, rc 0.

Écart : parent de `4ac42364` = `b410ec28` (base `76ae9448`).
Diff 7 fichiers : bindlayout + divergences (`CMakeLists`,
`object.h`, docs). Paquet, pas bindlayout seul.

| métrique µs/draw | A | B | Δ apparié |
|---|---|---|---|
| p50 / p95 | 7,35 / 17,20 | 5,55 / 13,85 | −1,80 / −3,35 |
| total | 20,49 | 14,33 | −6,16 (×0,76, 23/24) |
| `stage_draw` | 18,14 | 13,56 | −4,58 |
| `stage_bind` | 3,60 | 2,44 | −1,16 (×0,79, 22/24) |
| `present` | 1,71 | 0,18 | −1,53 |

`bind_for` (10 000 draws) : `create` 13 741 → 7 366 µs, `set`
24 → 29 µs, miss 321 → 961. `bgentries/draw` B = 14,797.
`drawprof` : 0 impression.

Windows D3D12 non mesuré (aucun exe `bl76`, pas de `clang-cl`).
Xbox : gain borné −1,8 µs/draw (p50) ; ne pas extrapoler `stage_draw` seul.
