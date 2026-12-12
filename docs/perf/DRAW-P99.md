# DRAW-P99 — draw Xbox A/B

Sources : `bindlayout-session`, marche 60 s, 1 440 flips/manche ; analyse seule.

Méthode : aucune distribution/image complète. `renderer per frame` = moyenne sur 60 presents (`rsx_renderer.cpp:6067`) ; `slowframe` = par image, gap ≥ 50 ms seulement (`:6035`) ; `drawprof2` = moyenne cumulée/draw (`:4937`) ; `frames.bin` absent Xbox. Le p99/image ≥ p99 des moyennes ; les dépassements sont des bornes inférieures.

| Métrique | A | B |
|---|---:|---:|
| Moy.60 présents, méd./p90/p95/p99/max (ms) | 22,3/26,3/28,0/31,8/34,1 | 22,2/25,8/26,7/30,6/32,2 |
| `slowframe` n ; draw >27 ; ≥50 | 58 ; 23 ; 10 | 75 ; 33 ; 15 |
| >27 près d'un dump (±1,5 s) | 9/23 | 14/33 |
| `drawprof2` établi, µs/draw | 6+17 | 9+14 |
| Record médian (moy.60) | 15,8 ms | 13,7 ms |

Cohérence : ~22 ms = régime établi (≈23 µs/draw × ~1 050 draws). Les pics 50–180 ms portent la création synchrone de pipeline wgpu dans `draw()` ; le compteur `pipelines` Vulkan (`:3205`) reste à 0 côté wgpu. Parmi les ≥50 ms, 7/10 (A) et 11/15 (B) touchent un dump ; uploads/tex secondaires.

Cible : p99 < 27 ms ⇒ ≤14 images >27/1 440. Bornes inférieures 23/33, excès médians 21,8/15,8 ms. Supprimer les ≥50 ms laisse 13/18 dépassements en 27–50 ms : insuffisant seul, le draw des gaps <50 ms n'étant pas journalisé.

Attaque : 1) pré-compiler shaders/pipelines au chargement (pipeplan, cache SPIR-V persisté) ; 2) réduire record/chunk pour abaisser le régime et tasser la bande 27–50 ms ; 3) journaliser le draw par image, gaps <50 ms inclus, pour mesurer le vrai p99.
