# Politique chunk Linux/RADV — mesure (rejeu + monde)

Bac GPU RX 6600 RADV, `perf/base76`, charge haute : seuls les écarts ABBA comptent.

## Rejeu (453 draws, 3 cycles × 6 reps entrelacés, médianes chaudes)

| réglage | total µs/draw | p50/p95 | chunkpost µs/draw |
|---|---|---|---|
| unset (0) | 18,5 | 5,5 / 15,4 | 0,00 |
| 150 | 28,3 | 6,9 / 23,8 | 16,65 |
| 400 | 18,9 | 5,3 / 17,6 | 4,75 |
| 800 | 19,5 | 5,6 / 18,4 | 2,00 |
| **1600** | **17,0** | **5,3 / 15,1** | **0,85** |

`in_draw + outside = window` vérifié ; `chunkpost` ⊂ `outside` (1re fenêtre fausse). Submits/frame 6,07 → 7,57 (150).

## Monde (1600 / 400 / unset, 270 s)

Monde atteint, 0 crash. `wall/1000` médian : 183,1 / 179,1 / 180,6 ms (≤2 %). PPM frame 0 identique (`5ae1b906…`) ; suivantes divergent (runs non synchrones).

## Verdict

RADV : **1600 minimise le total** (rejeu) ; monde indiscernable. 150 mauvais (+53 %). Divergence D3D12 non tranchée : capture tronquée (453/3470), charge, GPU partagé — écart hors bruit.

**Xbox : poser 150, remesurer apparié** ; défaut 400/800 sûr en attendant.
