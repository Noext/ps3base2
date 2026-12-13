# VARIANCE-TARGET — ≥3 vb : ni travail seul, ni attente seule

Marche `ly-` +5→for ; `gap>50 ms` = ≥3 vb estimé (26 % mal classés vs tick).
Poolé : 20 manches, n=19 818, lentes 1 936 (9,8 %). Exact `framebudget/B`
(n=1 187) : 665 lentes. `critpath.bin` vide partout.

| | n | % | draw | attente |
|---|---:|---:|---:|---:|
| Travail-dominantes | 1 023 | 52,8 | 33,8 | 21,2 |
| Attente-dominantes | 913 | 47,2 | 23,9 | 34,0 |
| FB exact : travail/attente | 259/406 | 39/61 | — | — |
| FB : 3 vb / ≥4 vb | 347/318 | — | 24,5/24,3 | 20,4/45,9 |

**911/1 936 (47 %) : draw et attente <33,4 ms** — deux moitiés additionnées.
Partage instable par manche (6,7–87,0 % travail).

**Travail : pics `record` isolés.** 84 % runs=1, sans dérive. Top 10 % =
65 % de l'excès `draw−33,4` ; extrêmes 114–178 ms, 89 µs/draw (vs 25,7),
`record` méd. 80,7 ms. `tex>1 ms` 3,0 % ; pipelines 0/1 023 ; uploads 26 Ko.

**Attente : stall `flip_wait`, pas la grille.** 152 attente-dominantes
timeline : `flip_wait` 39,1 ms (95 % >16,7), arrivée <3 ms après tick : 17 %.

| Levier | Borne | Espoir |
|---|---|---|
| Warm-up | tex/pipelines ≈0 | ≈0 |
| Travail −5 ms | 9,8→6,7 % ; exact 17/259 | faible |
| Présentation | 9,8→3,1 % si `free`≤16,7 | **fort**, gain réel = non-grille |

**Verdict : présentation d'abord, puis pics `record` ; warm-up sans cible.**
