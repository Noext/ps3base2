# Brief performance — pour le réveil

**Objectif.** 30 images par seconde stables sur Xbox, sans à-coup ; jalon : au plus 5 % d'images trop lentes (≥3 vb). Aujourd'hui, environ 45 images par seconde en moyenne, mais irrégulières.

**Ce qui vient de changer.**

- `mirror-lite` est **confirmé : −4,5 ms/image**. Notre verdict précédent (« aucun gain », 15–16 µs/draw contre 14,3) était une erreur de mesure : comparer un cumul contaminé par l'initialisation à une référence d'une autre session. Le `drawprof2 mirror` dans la même session, post-init, donne le vrai gain. La clé marchait (`hash_hit_pct` 99, `memo_hits` 11 %).
- `pipecache` reste prouvé (−1,83 ms). Restent à confirmer : `stageu-lite` (1–2 ms espérés) et `frustumcull` (1–2 ms nets).

**Le calcul.** Prouvé à ce jour : `pipecache` −1,8 + `mirror-lite` −4,5 = **−6,3 ms**. Avec `stageu-lite` et `frustumcull` : **8,3–10,3 ms**, dans le bas de la fourchette 9–16 ms requise. Le jalon est **à portée si `frustumcull` confirme et si la pile `spikestack3` tient** en mesure ABBA.

**Décision attendue.** Autoriser la validation complète de la pile `spikestack3` — et trancher jusqu'où la livrer. Retirer des dessins visibles ou réviser la cible ne sont plus que des plans B, si la pile ne tient pas.
