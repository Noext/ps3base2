# Empilement perf — stack1 (+ bindlayout) : mesure Linux RADV

Bac `chunk-policy-linux` (RX 6600 RADV partagée, charge 28–33),
capture `capture-cutscene-good.gta` (4 frames, 3470 draws),
`PS3BASE_WGPU=1 PS3BASE_WGPU_BG_CACHE=1 PS3BASE_LEDGER_PROBE=1
PS3BASE_CALL_PERF=1`, 3 reps (rep 0 jetée), 8 cycles ABBA alternés,
même bac/même minute. Seuls les Δ appariés par cycle comptent ;
l’absolu est gonflé par la charge.

## Branche

`perf/stack1` (`081399c5`) depuis `perf/base76` (`0db9c388`) :
cherry-picks sans conflit — units (`e9db8fa9`), mirror2 uniform-reuse
ON (`da9bcfa7`), submitbatch (`e2374c0b`/`cc10c34b`/`081399c5`,
preuve PPM + un seul `QueueSubmit`/flush + compteurs subcalls).
Audit rendu : aucun hunk de soumission modifié hors batching
(`wgpuQueueSubmit(N buffers)`, ordre préservé).

`perf/stack1-bl-test` (`a6c816ec`) = stack1 + delta bindlayout
`4ac42364` (parent divergent `b410ec28` : appliqué, pas mergé).
2 conflits résolus en conservant les deux logiques : compteur
`replay_counters[10..14]` côté `draw_capture.cpp` (CSV aligné) et
bloc unités + `bg_entries` côté `wgpu_backend.cpp`.
`perf/bl76-bindlayout` (`4ac42364`) inchangée.

Binaires (sha256) : base76 `21bedb38…`, stack1 `4448ac4e…`,
bl76 `b7bface3…`, stack1bl `814b537c…` — builds clang RelWithDebInfo,
`EXPORT_GATE=OFF`.

## Rejeu — médianes chaudes (µs/draw)

| config | total | stage_draw | bind | uniform | units | present | p50 | p95 |
|---|---|---|---|---|---|---|---|---|
| base76 | 18,61 | 16,40 | 3,12 | 1,26 | 2,26 | 1,48 | 6,58 | 16,36 |
| stack1 | 18,16 | 15,76 | 3,01 | 1,07 | 2,13 | 1,61 | 6,76 | 16,96 |
| bl76 seul | 16,76 | 15,48 | 2,66 | 1,18 | 1,94 | 0,63 | 6,19 | 15,91 |
| stack1+bl | 17,53 | 16,22 | 2,82 | 1,05 | 1,89 | 0,55 | 6,84 | 17,83 |
| ledger `prof` (mirror) | 12,82 | 11,90 | 12,15 | 11,93 | — | — | — | — |

Δ appariés (médiane des 8 cycles, signe ×/8) :

| comparaison | total | draw | bind | uniform | units | present |
|---|---|---|---|---|---|---|
| base76→stack1 | −0,20 (5/8) | −0,50 (5/8) | −0,13 (5/8) | **−0,19 (8/8)** | −0,11 (5/8) | +0,17 (2/8) |
| base76→bl76 | **−1,95 (6/8)** | −1,01 (6/8) | −0,37 (5/8) | −0,02 (4/8) | −0,26 (7/8) | **−0,84 (8/8)** |
| base76→stack1+bl | −2,38 (5/8) | −1,31 (5/8) | −0,37 (5/8) | −0,16 (7/8) | −0,29 (6/8) | **−0,90 (8/8)** |
| stack1→stack1+bl | −1,06 (5/8) | +0,01 (4/8) | +0,01 (4/8) | +0,02 (3/8) | −0,20 (5/8) | **−1,07 (8/8)** |
| bl76→stack1+bl | −0,13 (4/8) | −0,11 (4/8) | −0,10 (5/8) | −0,20 (6/8) | −0,11 (6/8) | +0,03 (3/8) |

Robustesse : seul `uniform` (stack1) et `present` (bindlayout) sont
unanimes 8/8. Les gains `stage_draw`/`bind` se recouvrent (units
remplace déjà les lookups `bind_for` ; bindlayout touche le même
chemin) : additif espérable −0,20 + −1,95 ≈ −2,2, mesuré −2,38 en
médiane mais signes irréguliers — **double compte probable, pas
d’additivité prouvée**. Sous charge 28–33, 8 cycles ne tranchent pas
mieux ; la mesure calme antérieure (charge 29–36, 12 cycles) donnait
bindlayout seul −6,16 total : l’écart souligne le bruit absolu.

## Chunk draws (stack1 et stack1+bl, 1 passage × 4 réglages)

| réglage | stack1 total | stack1+bl total | chunkpost stack1+bl |
|---|---|---|---|
| unset | 18,11 | 20,75 | 0,00 ms/1k |
| 150 | 16,61 | **13,25** | 5,70 ms/1k |
| 400 | 15,46 | 14,43 | 5,80 ms/1k |
| 1600 | 18,60 | 14,17 | 0,90 ms/1k |

`in_draw + outside = window` vérifié (13/13 fenêtres par run).
1 passage sans appariement : 150 minimal ici, **contraire** au
balayage antérieur (1600 minimisait, 150 +53 %) — non concluant,
à re-mesurer apparié. Le monde ci-dessous tourne en 150.

## Preuves

- PPM : 8/8 fichiers `8917d025…`, FNV `6b085c4656fedda4`,
  `ppm_diff.py` IDENTICAL (0 pixel différent) entre stack1 et
  stack1+bl ; 0 erreur wgpu, 0 panic sur les 32 runs ABBA.
- Monde (meilleure config apparente stack1+bl, chunk 150, 270 s) :
  atteint, 0 crash, frames `wgpu_000000…003000.ppm`, FIFO busy 100 %.
- Parcours monde complet : voir `stack1-world/progress.log` (bac).

## Projection Xbox

Base Xbox mesurée : draw 23,5–23,7 ms, ~1 041 draws/frame
(`XBOX-FRAME-DECOMP.md`). Falaise 2→3 vblanks à draw ≈26,5–27 ms ;
cible paliers : <27 ms = 2 vblanks (~33 ms image), <20 ms = marge.

| config | Δ total robuste µs/draw | draw projeté (×1041) | sous 27 ms ? | sous 20 ms ? |
|---|---|---|---|---|
| stack1 | −0,2 (uniform seul 8/8) | ~23,3 ms | oui (déjà) | non (−0,2 ms) |
| bl76 seul | −1,95 (6/8) | ~21,5 ms | oui | non (−2,0 ms) |
| stack1+bl | −2,4 médiane, non robuste | ~21,0 ms | oui | non (~−2,5 ms) |

Même en prenant les médianes appariées les plus favorables, le draw
resterait ~21 ms : **loin des 20 ms**. La falaise 27 ms est déjà
franchie par base76 sur Xbox calme (23,5 ms) ; le risque réel est la
dérive à 26,2 ms (base76 mesurée, draws/frame +12 %).

Reste à prouver sur console : (1) le Δ `present` de bindlayout sur
D3D12 (absent du rejeu Linux) ; (2) l’additivité stack1+bl en mesure
appariée Xbox ; (3) chunk 150 vs 1600 sur D3D12 (divergence RADV
non tranchée) ; (4) parcours monde Xbox 0 crash avec la config
retenue.

Branches : `perf/stack1` et `perf/stack1-bl-test` poussées ;
`perf/bl76-bindlayout` et `perf/base76` intactes.
