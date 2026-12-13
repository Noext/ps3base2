# Brief performance — pour le réveil

**Objectif.** 30 images par seconde stables sur Xbox, sans à-coup ; jalon : au plus 5 % d'images trop lentes (≥3 vb). Aujourd'hui, environ 45 images par seconde en moyenne, mais irrégulières.

**Ce qui vient de changer.**

- `mirror-lite` est **confirmé sur les deux plans** : mécanisme −4,6 µs/draw (Δdraw −4,37 ms) et vb apparié ±10 % : ≥3 vb 26,0 % → 12,7 %, Δ −13,3 pts [−17,6 ; −9,0], cohérent avec les −14,4 pts attendus (3,3 pts/ms × −4,37 ms). L'erreur initiale comparait un cumul µs/draw contaminé par l'initialisation à une référence d'une autre session ; le taux fenêtré post-init dans la même session (`drawprof2 mirror`) donne le vrai gain. La clé marchait (`hash_hit_pct` 99, `memo_hits` 11 %). ≥4 vb : +1,7 pt brut, neutre apparié (+0,5 [−1,3 ; +2,2]) — pas de dégradation de queue.
- `pipecache` reste prouvé (−1,83 ms). Restent à confirmer : `stageu-lite` (1–2 ms espérés) et `frustumcull` (1–2 ms nets).

**Le calcul.** Prouvé à ce jour : `pipecache` −1,83 + `mirror-lite` −4,37 = **−6,2 ms**. Avec `stageu-lite` et `frustumcull` : **8,2–10,2 ms**, dans le bas de la fourchette 9–16 ms requise. Le jalon est **à portée si `frustumcull` confirme et si la pile `spikestack3` tient** en mesure ABBA.

**Leçon méthodologique.** Le brut ≥3 vb (Δ −5,2 pts) est contaminé par la composition (médianes draws 1004 vs 944) ; seul l'apparié ±10 % fait foi — et un cumul ne se compare jamais à un taux fenêtré autre-session.

**Décision attendue.** Autoriser la validation complète de la pile `spikestack3` — et trancher jusqu'où la livrer. Retirer des dessins visibles ou réviser la cible ne sont plus que des plans B, si la pile ne tient pas.
