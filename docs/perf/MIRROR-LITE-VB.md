# MIRROR-LITE-VB — verdict vb recalculé (analyse, aucun run)

`fair-session-mirror-lite-hist-0452`, fenêtre marche, source `gap` estimée A/B.

**Fenêtre non exploitable formellement** : couverture KO ×4 (t_last rel 17,66–18,89 s < 20 s), mais n 430–458, n_tardif (rel ≥10 s) 199–232, bras comparables (Δspan 0,55 %, Δn 2,37 %). Commune exploitable à +17,66 s (`--fix-suggest`).

**Ajusté@1000 indéterminée** : pente intra-manche ≥3 vb 0,206 pts/draw [0,195 ; 0,218], mais charge tardive ≥20 s vide (fenêtre tronquée) → ajustés refusés. Contrôle charge concluant : appariement ±10 %.

**Cohérence** : −4,37 ms × 3,3 pts/ms ≈ −14,4 pts attendus. Brut −5,2 [−9,6 ; −0,9] sous-estime (composition : médianes draws A 1004 vs B 944 ; B2 35,7 % → 9,7 % apparié). Apparié −13,3 [−17,6 ; −9,0] contient −14,4 : **cohérent avec −4,6 µs/draw**. ≥4 vb neutre partout.

| Métrique | A | B | Δ [IC95] |
|---|---|---|---|
| ≥3 vb brut | 36,3 % [33,2 ; 39,5] | 31,0 % [28,1 ; 34,1] | −5,2 [−9,6 ; −0,9] |
| ≥3 vb apparié [850 ; 1038] | 26,0 % [22,7 ; 29,7] | 12,7 % [10,4 ; 15,4] | −13,3 [−17,6 ; −9,0] |
| ≥4 vb brut | 3,0 % [2,1 ; 4,4] | 4,7 % [3,5 ; 6,3] | +1,7 [−0,1 ; +3,5] |
| ≥4 vb apparié | 2,2 % [1,3 ; 3,7] | 2,6 % [1,7 ; 4,1] | +0,5 [−1,3 ; +2,2] |
| Ajusté@1000 | n/a | n/a | indéterminée |

Verdict apparié : **amélioration** (couverture 67,9 %/75,4 %), concordant mécanisme ; non formel (fenêtre, vb estimés).
