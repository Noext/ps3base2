# SESSION-0621-MIRROR — mirror-lite ABBA 13/12 06:21

### Déroulé

ABBA A1/B1/B2/A2, navigation atteinte partout (un retry de navigation sur A2). Restauration `c36ba73b` prouvée quatre fois. Sonde `sessionframes armed` confirmée ×4.

### Chiffres — `drawprof2 mirror`, même session

A1 20 / A2 19 µs/draw ; B1 15 / B2 16 → **−4,6 µs/draw**. `Δdraw` −4,37 ms, IC excluant 0 ; `Δdrawcost` −15,6 %. Compteurs B : `hash_hit_pct` 99 %, `memo_hits` 11 %.

### vb

≥3 vb : 36,3 % (A) → 31,0 % (B), Δ −5,2 pts [−9,6 ; −0,9]. ≥4 vb : 3,0 % → 4,7 % (à surveiller).

### Leçon

Ne jamais comparer un cumul `avg` contaminé par l'init à un taux fenêtré d'une autre session : la lecture « 15/16 vs 14,3, aucun gain » (`MIRROR-COUNTERS-0621`) est invalide. Comparer `drawprof2 mirror` dans la même session.

### Verdict

Mécanisme prouvé : −4,6 µs/draw, `Δdraw` −4,37 ms, IC excluant 0.
vb cohérent : ≥3 vb −5,2 pts ; ≥4 vb à surveiller.
Levier à empiler.
