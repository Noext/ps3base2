# La vérité, sans détour — `mirror-lite` confirmé

## Le jalon redevient atteignable

Correction : `mirror-lite` est **prouvé sur les deux plans**. Mécanisme : −4,6 µs/draw (`drawprof2 mirror` même session, post-init ; Δdraw −4,37 ms). Effet vb apparié ±10 % : ≥3 vb 26,0 % → 12,7 %, Δ −13,3 pts [−17,6 ; −9,0], cohérent avec les −14,4 pts attendus (sensibilité 3,3 pts/ms × −4,37 ms). `hash_hit_pct` 99 et `memo_hits` 11 % confirment le mécanisme. Leçon méthodologique : un **cumul** µs/draw contaminé par l'initialisation ne se compare jamais à une référence inter-sessions — seul le **taux fenêtré post-init** dans la même session fait foi.

Écart brut/apparié : le brut ≥3 vb (Δ −5,2 pts) est contaminé par la composition (médianes draws 1004 vs 944) ; seul l'apparié ±10 % fait foi. ≥4 vb : +1,7 pt brut mais neutre apparié (+0,5 [−1,3 ; +2,2]) — pas de dégradation de queue.

Cumul réaliste prouvé : `pipecache` −1,83 + `mirror-lite` −4,37 = **−6,2 ms**. Avec `stageu-lite` (1–2) et `frustumcull` (1–2) : **8,2–10,2 ms** — dans le bas de la fourchette 9–16 ms requise pour ≤5 % d'images ≥3 vb. Le jalon `≥3 vb ≤5 %` redevient **atteignable**, si la pile `spikestack3` tient en ABBA et si `frustumcull` confirme.

## Ce qui est prouvé

`pipecache` (−1,83 ms de gap ; max 581→180, p99,9 172→139) et `mirror-lite` (−4,6 µs/draw, Δdraw −4,37 ms ; vb apparié ≥3 vb 26,0 % → 12,7 %, Δ −13,3 pts [−17,6 ; −9,0]). Restent à confirmer : `stageu-lite`, `frustumcull`. Deux voies fermées par l'analyse : bundles et replay.

## Recommandation

Valider la pile `spikestack3` en ABBA à charge fixée, et trancher jusqu'où la livrer. Retrait de dessins visibles ou changement d'architecture ne sont plus que le plan B si la pile ne tient pas.
