# DRAWS-VS-CPU — la voie « moins de draws », chiffrée (aucun run)

Base `drawgroups-0152` (53 fenêtres × 60 images, `DRAWGROUPS-VERDICT`) : **512 draws/image**, 14,608 ms/image de CPU de draw. `MainThread` = 84–94 % d'un cœur (`NEXT-LEVERS-PPU`) : **le CPU PPU est le limiteur**, donc **1 ms de CPU PPU en moins ≈ 1 ms d'intervalle** (le 0,46 de `GAP-VS-DRAW` valait quand le draw GPU bornait).

| Classe (sommets) | draws/img | µs/draw | ms/img | part du temps |
|---|---:|---:|---:|---:|
| v1, <16 | 100 (19,6 %) | 25,2 | 2,53 | 17,3 % |
| v2, 16–63 | 205 (40,0 %) | 23,6 | 4,82 | 33,0 % |
| v3–v5, ≥64 | 207 (40,4 %) | 35,1 | 7,26 | 49,7 % |

Retrait des plus petits d'abord, à **1000 draws/image** (scène jouable : 1061 mesurés ; mix supposé identique à 0152) :

| Retiré | draws | ms CPU PPU | = ms d'intervalle |
|---|---:|---:|---:|
| 10 % | 100 (v1) | 2,5 | 2,5 |
| 20 % | 200 (v1 + 4 v2) | 5,0 | 5,0 |
| 30 % | 300 (v1 + 104 v2) | 7,4 | 7,4 |

Les 5,5 ms manquants = **≈22 % des draws** (~220/image : tout `v1`, ~25 `v2`). À 512 draws/image, il en faudrait 44 %. À l'écran : débris, petits props, particules opaques, géométrie fine lointaine, puis mobilier fin, panneaux, végétation basse — **pas image identique**, popping inclus.

| Critère | Travail par instruction | Moins de draws |
|---|---|---|
| Gain | `-O3` 1,9 acquis ; `storefast2` 2–4,5 ; `ppufast` 1–3 ; GPR en locaux 3–7 | 2,5 / 5,0 / 7,4 ms, arithmétique mesurée |
| Succès | ≈50 % : deux leviers à empiler, aucun ne suffit seul | ≈90 % sur les ms ; 0 % image identique |
| Sessions | 4–6 (build + AB par levier) | 2 (build, preuve pixel) |
| Risque visuel | nul | certain, arbitrage de Maxime |

**Décision.** Image identique : la seule voie est l'instruction, une chance sur deux en 4–6 sessions. Moins de draws : 22 % suffisent, deux sessions, mais l'image change — c'est un choix de Maxime, pas un réglage.
