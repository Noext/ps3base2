# La vérité, sans détour — `mirror-lite` confirmé

## Le jalon redevient atteignable

Correction : `mirror-lite` est **prouvé (−4,5 ms/image)**. L'erreur corrigée : on avait comparé un cumul µs/draw contaminé par l'initialisation (15–16 vs 14,3) à une référence inter-sessions, au lieu du `drawprof2 mirror` dans la même session, qui mesure le coût post-init du levier. `hash_hit_pct` 99 et `memo_hits` 11 % confirment le mécanisme.

Cumul réaliste prouvé : `pipecache` −1,8 + `mirror-lite` −4,5 = **−6,3 ms**. Avec `stageu-lite` (1–2) et `frustumcull` (1–2) : **8,3–10,3 ms** — dans le bas de la fourchette 9–16 ms requise pour ≤5 % d'images ≥3 vb. Le jalon `≥3 vb ≤5 %` redevient **atteignable**, si la pile `spikestack3` tient en ABBA et si `frustumcull` confirme.

## Ce qui est prouvé

`pipecache` (−1,83 ms de gap ; max 581→180, p99,9 172→139) et `mirror-lite` (−4,5 ms, même session). Restent à confirmer : `stageu-lite`, `frustumcull`. Deux voies fermées par l'analyse : bundles et replay.

## Recommandation

Valider la pile `spikestack3` en ABBA à charge fixée, et trancher jusqu'où la livrer. Retrait de dessins visibles ou changement d'architecture ne sont plus que le plan B si la pile ne tient pas.
