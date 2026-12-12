# Détail par run (RYZEN9-VM, 12/12/2026, runs consécutifs 11:26x)

| run | binaire | rep | p50 | p95 | wall/frame µs | draw | bind | uniform | units |
|---|---|---|---|---|---|---|---|---|---|
| repro-base-1 | base | 0 | 24 | 46 | 35385,0 | 27,89 | 17,30 | 6,99 | 11,87 |
| repro-base-1 | base | 1 | 25 | 47 | 40859,3 | 27,81 | 17,54 | 7,01 | 12,06 |
| repro-base-1 | base | 2 | 22 | 39 | 29466,8 | 24,39 | 15,56 | 6,30 | 10,73 |
| repro-base-2 | base | 0 | 26 | 53 | 36996,5 | 29,27 | 18,33 | 7,43 | 12,67 |
| repro-base-2 | base | 1 | 26 | 46 | 41664,8 | 28,41 | 17,92 | 7,17 | 12,38 |
| repro-base-2 | base | 2 | 25 | 47 | 34154,0 | 28,15 | 17,75 | 7,19 | 12,28 |
| repro-v3-1 | v3 | 0 | 12 | 28 | 18991,0 | 21,00 | 5,95 | 2,24 | 4,70 |
| repro-v3-1 | v3 | 1 | 11 | 26 | 18267,3 | 20,09 | 5,61 | 2,01 | 4,38 |
| repro-v3-1 | v3 | 2 | 11 | 24 | 17502,3 | 19,39 | 5,47 | 1,95 | 4,30 |
| repro-v3-2 | v3 | 0 | 12 | 27 | 18798,5 | 20,78 | 5,96 | 2,35 | 4,73 |
| repro-v3-2 | v3 | 1 | 12 | 28 | 19559,5 | 21,00 | 6,12 | 2,40 | 4,86 |
| repro-v3-2 | v3 | 2 | 11 | 26 | 18302,3 | 20,19 | 5,79 | 2,21 | 4,58 |

wall/frame = `draw_us_total / frames`. Stages en µs/draw (moyennes du binaire).

## Compteurs d'appels v3 (identiques aux 2 runs)

`trames 16 draws 13880 | set_bind 13880 (hit 12919, miss 961) set_pipe 5684 (sautés 8196) create_bind 961 set_vb 13880 set_ib 13880 drawidx 13880 passes begin/end 181/181 submit 181 poll 127 wtex 1569 wbuf 345`

- passes par trame pleine = 15 (181 = 15×12 + 1 trame d'amorçage).
- appels/draw = (set_bind + create_bind + set_pipe + set_vb + set_ib + drawidx) / draws = 62 165 / 13 880 = **4,479** (sans drawidx : 3,479).
- create_bind 961 = 319+321+321 : uniquement la 1ʳᵉ passe de chaque contenu de trame distinct, puis 0 → cache de bind groups effectif.
- Cohérence `somme(trames) == globaux` : OK. Aucun ECART, aucun DEVICE LOST, « 0 errors so far ».

## Hashes vérifiés

- perf-replay-base.exe : 4b76ee0bf194dcb6e842cba15bd81e4e
- perf-replay-v3.exe : cc6fd1aff68ce2705f4763eb2b04fcf1
- capture-cutscene.gta : b672331bbd4f67fd43fab9970e081783
- repro-v3-1.csv == repro-v3-2.csv : d590d708606b29c196428b2bdfb98d0c
