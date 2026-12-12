# Budget mirror pour 30/60 fps (Xbox)

Modèle validé (réf. `c36ba73b`) : 26,37 fps, 37,9 ms ; `draw` 23,5 ms à
1 041 draws/flip = mirror 16,7–17,7 ms (16,0–17,0 µs/draw) + `before` 6,2 ms
(6,0 µs/draw) ; autres RSX ≈7 ms **hors** `draw`, absorbés dans
`frame=ceil((draw+6,3)/16,68)×16,68`. Le « before fixe 6 µs » ci-dessous est la
lecture cumulée tronquée `[6,7)` ; en régime, phases `rsx_renderer`
(`_rd_t0`→`_rd_t1`) : Σ 6,21 µs/draw réf. (bind textures 3,19 + vertices 1,73)
— `BEFORE-BREAKDOWN.md`. Plafonds : 30 fps (2 vblanks)
`draw<26,5 ms` ; 60 fps (1 vblank) `draw≤10,3 ms`. « Stable » = plafond −2 ms.

| draws/flip | scénario | budget `draw` | µs/draw total | mirror cible, before fixe (6 µs) | mirror, before÷2 | mirror, before=0 |
|---|---|---|---|---|---|---|
| 1 041 (réf.) | 30 nominal | <26,5 ms | 25,5 | ≤19,5 µs | ≤22,5 µs | ≤25,5 µs |
| 1 041 | 30 stable | ≤24,5 ms | 23,5 | ≤17,6 µs | ≤20,6 µs | ≤23,5 µs |
| 1 041 | 60 nominal | ≤10,3 ms | 9,9 | ≤3,9 µs | ≤6,9 µs | ≤9,9 µs |
| 1 041 | 60 stable | ≤8,3 ms | 8,0 | ≤2,0 µs | ≤5,0 µs | ≤8,0 µs |
| 1 207 (base76) | 30 nominal | <26,5 ms | 22,0 | ≤16,0 µs | ≤19,0 µs | ≤22,0 µs |
| 1 207 | 30 stable | ≤24,5 ms | 20,3 | ≤14,3 µs | ≤17,3 µs | ≤20,3 µs |
| 1 207 | 60 nominal | ≤10,3 ms | 8,5 | ≤2,6 µs | ≤5,6 µs | ≤8,5 µs |
| 1 207 | 60 stable | ≤8,3 ms | 6,9 | ≤0,9 µs | ≤3,9 µs | ≤6,9 µs |

**Seuils.** À 1 041 draws, 30 fps stable est déjà tenu (mirror actuel
16,0–17,0 ≤17,6 µs). À 1 207, il suffit de −1,7 à −2,7 µs/draw sur le mirror
(→14,3 µs, before fixe), soit −2,3 µs/draw au total. Pour 60 fps nominal à
1 041, il faut −12,7 µs/draw au total (22,6→9,9) : mirror seul 16,5→3,9 µs
(−76 %) ; before÷2 ne relève la cible qu'à 6,9 µs. À 1 207 : −14,0 µs/draw,
mirror →2,6 µs.

**Conclusion.** 30 fps stable = mirror ≤14,3 µs/draw à 1 207 draws (déjà
presque atteint). 60 fps exige de diviser le mirror par ~4 (≤3,9 µs, before
fixe) ou le total par ~2,3 — aucun gain partiel (`before`÷2 inclus) ne
suffit ; la cible réaliste intermédiaire est le mirror seul, en visant
≤10 µs/draw.
