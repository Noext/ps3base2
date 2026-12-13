# PERFRAME-REGRESSION — `gap` par image : OLS, quantiles, seuils ≥50 ms (analyse, aucun run)

Outil : `scripts/xbox-perframe-regression.py` (stdlib). Session `fair-session-pipecache-disk-2350`, fenêtre `ly-` +5,2→+62,2 s, GFRM1 seul (n=1324/1372/1419 ; lentes 119/66/170). Aucune `framebudget` ici : `wait/submit/top1` non jointables (jointure testée sur synthétique). `resid = gap−draw` : diagnostic seul, jamais candidat (tautologique).

Poolé : `draws` seul a=16,0 ms, b=24,8 µs, R²=0,09, σ=12,5 ms (reproduit DRAWS-MODEL `b2a17c81`) ; scène R²=0,11 ; scène+`draw` : R²=0,71, `draw` 0,98, σ=7,0 ms, coefs scène effondrés. Quantile scène+draw : médiane pseudo-R²=0,24 (`draw` 0,93), p90 0,33 (`draw` 1,28) : la queue vient de `draw`, pas de la scène.

| Bras | R² draws | R² scène | R² scène+draw | Meilleure règle simple (F1 ; préc./rapp.) | TP/FP/FN/TN | Racine |
|---|---:|---:|---:|---|---|---|
| A1 | 0,04 | 0,06 | 0,84 | `draw ≥ 33,7 ms` (0,56 ; 53 %/59 %) | 70/61/49/1144 | `draw ≥ 33,8` |
| B1 | 0,14 | 0,24 | 0,52 | `draw ≥ 33,1 ms` (0,31 ; 61 %/21 %) | 14/9/52/1297 | `draw ≥ 32,3` |
| B2 | 0,16 | 0,18 | 0,53 | `draw ≥ 27,6 ms` (0,52 ; 47 %/58 %) | 98/112/72/1137 | `draw ≥ 27,6` |
| Poolé | 0,09 | 0,11 | 0,71 | `draw ≥ 29,7 ms` (0,38 ; 36 %/41 %) | 146/259/209/3501 | `draw ≥ 32,5` |

AND poolées sans gain : 2 cond. (`draws ≥ 1146 ET draw ≥ 29,7`) F1=0,35 ; 3 cond. (+`tex ≥ 0,29`) F1=0,28. Diagnostic `resid ≥ 24,6 ms` : préc. 83 %, rappel 63 %, F1=0,72 — sépare mieux, mais désigne le hors-`draw`, pas un levier.

Stabilité : racine `draw` dans les 3 bras (signature), seuils instables (27,6–33,7 ms), règle poolée dégradée par bras (F1 0,50/0,24/0,37) : signature de variable, effet de scène sur le seuil.

**Meilleure règle simple : `draw ≥ 29,7 ms`.** Aucun seuil de scène ne prédit les ≥50 ms ; le levier est une baisse de `draw` sur les grosses images, puis une session `framebudget` pour attaquer le résidu (`wait/submit`).
