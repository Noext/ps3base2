# VARIANCE-TARGET — ≥3 vb : ni travail seul, ni attente seule

Fenêtre marche `ly-` +5→for ; `gap>50 ms` = ≥3 vb estimé (26 % mal classés vs tick, `VB-DIST`). Poolé : 20 manches (`sessions/*` + `mirror-lite`), n=19 818, lentes 1 936 (9,8 %). Exact `framebudget-hist/B` (n=1 187) : 665 lentes (56,0 %). `critpath.bin` vide partout.

| | n | % lentes | draw méd | attente méd |
|---|---:|---:|---:|---:|
| Travail-dominantes (poolé) | 1 023 | 52,8 | 33,8 | 21,2 |
| Attente-dominantes (poolé) | 913 | 47,2 | 23,9 | 34,0 |
| `framebudget` : travail / attente | 259 / 406 | 39 / 61 | — | — |
| `framebudget` : 3 vb / ≥4 vb | 347 / 318 | — | 24,5 / 24,3 | 20,4 / 45,9 |

**911/1 936 (47 %) : ni draw ni attente >33,4 ms** — deux moitiés qui s'additionnent. Partage instable par manche (6,7 % à 87,0 % travail ; mirror B 19,6 % vs A 60,3 %).

**Travail : pics `record` isolés, pas compilation/upload.** 84 % de runs=1, pas de dérive (32,9→35,0 ms). Top 10 % = 65 % de l'excès `draw−33,4` ; extrêmes 114–178 ms à 89 µs/draw (vs 25,7 normal), phase `record` méd. 80,7 ms. `tex>1 ms` : 3,0 % ; pipelines : 0/1 023 ; uploads méd. 26 Ko.

**Attente : stall `flip_wait`, pas la grille.** Timeline walk-like (152 attente-dominantes) : `flip_wait` méd. 39,1 ms (95 % >16,7), `present_tail` 36,2, `stageu` 12,4 ; arrivée <3 ms après tick : 17 % seulement.

| Levier | Borne mesurée | Espoir |
|---|---|---|
| Warm-up | `tex`/pipelines ≈0 | ≈0 |
| Travail −5 ms | poolé 9,8→6,7 % ; exact : 17/259 | faible |
| Présentation (`free`≤16,7) | 9,8→3,1 % | **fort en borne**, gain réel = part non-grille |

**Verdict : présentation d'abord, puis pics `record` ; warm-up sans cible.**
