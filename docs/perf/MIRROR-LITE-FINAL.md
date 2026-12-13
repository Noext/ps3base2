# MIRROR-LITE-FINAL — mécanisme lisible malgré l'invalidation (aucun run)

ABBA `fair-session-mirror-lite-hist-0452` (06:21–06:33), invalidée par le
contrôle de charge tardif (`n=66–98` ; correctif `CHARGE-WINDOW-FIX`,
tardifs 880–984, équité rejouée comparable). Lus : 4×`ps3base.log`.
`avg`=`ml_draw_us_sum/draws` tous les 5000 draws (`p50`=médiane 64 samples,
écarté) ; `drawprof2 mirror` = même scope sur A. Taux=`Δ(avg×draws)/Δdraws`
(`MIRROR-IN-LOGS`) ; quantification ±0,5 propage ±(N₀+N₁)/2ΔN.

| Manche | cumul final | post-init 50k→fin | fenêtre marche* |
|---|---:|---:|---:|
| A1/A2 | 20/19 | 15,37/14,06 | 14,65/13,48±3,2 |
| B1/B2 | 15/16 | **10,02/10,13**±0,53 | 9,19/8,51±3,2 |

B poolé **10,08** (init 0–250k ≈43, puis 9–13 stables) vs A poolé **14,70**
(réf. 19 manches : 14,3) : **Δ=−4,6±1,0 µs/draw** (quantification pire cas
+ écart A1–A2 1,3), IC excluant 0. Verdict : **`gain`**. Le 15/16 vs 14,3
était un cumul contaminé par l'init (175–367 µs/50k) vs un taux fenêtré.

vb bruts estimés `gap`, **invalides**, mémoire : ≥3 vb 36,3→31,0 %,
Δ−5,2 [−9,6;−0,9] ; ≥4 vb 3,0→4,7 %, Δ+1,7 [−0,1;+3,5] ; ajustés@1000
`indéterminée` (ancien outil). Δdraw −4,37 ms, Δdrawcost −15,6 % :
concordants, non probants.

**`mirror-lite` est un levier Xbox (−4,6 µs/draw ≈ −4,5 ms/img@1000).**
Corriger `MIRROR-LITE-RESULT` (« clos-neutre » erroné), rejouer le vb formel.
