# FOUR-VB-RISK — garde-fou `≥4 vb` sous `spikestack3` (analyse, aucun run)

`≥4 vb` estimé (`round(gap/16,67)` ; ni GVBS1 apparié ni `vb=` au log ici) ~2–3 % : stalls d'attente (image prête, tick manqué ; attente 43–118 ms), non franchissement par le draw comme à 3 vb (draw 13,8→21,5 ms, attente ~21 ms inchangée). Un gain translate le draw à gauche : seuil 3→2 vb (3,3 pts/ms ; pente `≥4 vb` 0,020 pt/draw, ~10× moindre), tick manqué inchangé. Δ≥4 attendu ≈ 0. Risque seul : gain irrégulier (moyenne ↓, variance ↑) désynchronisant la phase face à la grille vblank → ticks manqués ↑.

Recomptage fenêtre marche A1/A2/B1/B2 : brut B plus nombreux, sévérité égale ou moindre ; écart effacé à charge appariée — composition (médianes draws 1004 vs 944), pas queue dégradée.

**Alerte `spikestack3`** : `≥4 vb` B > 5 % à charge comparable, Δ≥4 apparié/ajusté dont l'IC95 exclut 0 en positif, ou max gap B > A. Alors : jalon non déclaré, aucun empilement `frustumcull` ; isoler `pipecache` vs `mirror-lite`, p50/p99/max et `gap−draw` des ≥4, seconde ABBA. Max isolé sans IC dégradé : signal seulement.

| ≥4 vb (gap estimé) | A | B | Δ [IC95] |
|---|---:|---:|---|
| Brut (n=888/909) | 3,0 % (27) | 4,7 % (43) | +1,7 [−0,1 ; +3,5] |
| Apparié draws [850 ; 1038] | 2,2 % (13/603) | 2,6 % (18/685) | +0,5 [−1,3 ; +2,2] |
| ≥4 : gap méd. brut/apparié (ms) | 80,9 / 80,9 | 67,6 / 79,8 | — |
| ≥4 : draw méd. brut/apparié (ms) | 30,0 / 56,0 | 23,7 / 45,2 | n=13/18, bruité |
| ≥4 : `gap−draw` moy. apparié (ms) | 32,6 | 33,4 | attente inchangée |
| Max gap fenêtre (ms) | 176,9 | 156,1 | B non pire |
