# PERFRAME-REGRESSION — `gap` par image, seuils ≥50 ms (analyse, aucun run)

`scripts/xbox-perframe-regression.py` (stdlib). Session `pipecache-disk-2350`, fenêtre `ly-`, GFRM1 (n=1324/1372/1419). Aucune `framebudget` : `wait/submit/top1` non jointables (jointure testée). `resid=gap−draw` : diagnostic seul.

Poolé : `draws` seul a=16,0 ms, b=24,8 µs, R²=0,09 (DRAWS-MODEL `b2a17c81`) ; scène R²=0,11 ; +`draw` : R²=0,71 (`draw` 0,98, σ=7,0 ms). Quantile p90 scène+draw : pseudo-R²=0,33, `draw` 1,28. Aucun seuil scène ne prédit les ≥50 ms.

| Bras | R² scène+draw | Règle simple (F1 ; préc./rapp.) | TP/FP/FN/TN |
|---|---:|---|---|
| A1 | 0,84 | `draw ≥33,7 ms` (0,56 ; 53 %/59 %) | 70/61/49/1144 |
| B1 | 0,52 | `draw ≥33,1 ms` (0,31 ; 61 %/21 %) | 14/9/52/1297 |
| B2 | 0,53 | `draw ≥27,6 ms` (0,52 ; 47 %/58 %) | 98/112/72/1137 |
| Poolé | 0,71 | `draw ≥29,7 ms` (0,38 ; 36 %/41 %) | 146/259/209/3501 |

Racine arbre `draw` 3/3 bras, seuils instables (27,6–33,7 ms) : signature de variable, effet de scène sur le seuil. AND poolées sans gain (F1 0,35/0,28). Diagnostic `resid ≥24,6 ms` F1=0,72 (83 %/63 %) : désigne le hors-`draw`, pas un levier.

**Meilleure règle : `draw ≥29,7 ms`.** Levier : baisser `draw` sur les grosses images, puis session `framebudget` pour le résidu.
