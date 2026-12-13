# La vérité, sans détour

## La cible n'est pas atteignable à image identique

Pour tenir ≤5 % d'images lentes, il manque 9–16 ms. `mirror-lite` est mesuré : **aucun gain** sur Xbox (15–16 µs/draw contre 14,3 ; `hash_hit_pct` 99 — la clé marchait —, `memo_hits` 11 %). Le banc RADV n'a pas transféré, comme `MIRROR-TRANSFER-PROBABILITY` l'annonçait : **clos-neutre**. Restent `stageu-lite` (1–2 µs/draw espérés, en build), `frustumcull` (5–15 % de draws hors champ → 1–2 ms nets) et `pipecache` (prouvé). Cumul réaliste : `pipecache` −1,83 ms + `stageu-lite` 1–2 + `frustumcull` 1–2 = **4–6 ms**, contre 9–16 requis. **Aucun levier à image identique restant ne peut atteindre le jalon** : objectif strict inatteignable sans changer d'architecture ou retirer des draws visibles.

## Ce qui a été prouvé

`pipecache` fonctionne : maximum 581→180, p99.9 172→139, Δgap −1,83 ms ; `mirror-lite` clos-neutre, sans gain. La mesure tient : charge, biais d'ordre, équité et sondes établis. Deux voies fermées par l'analyse : bundles et replay.

## Les deux seules sorties

(a) Retirer 10–30 % de dessins visibles : un écart visuel à assumer, pas une optimisation. (b) Changer d'architecture — mais même là, `record` (17,7 ms) reste sous les 35–50 ms qu'exige l'objectif strict.

## Recommandation

Livrer `pipecache` + ce qui se confirme : gain réel, sans risque. Poser l'arbitrage à Maxime **maintenant** plutôt que de continuer à mesurer : écart visuel accepté, cible révisée, ou changement d'architecture.

Conséquence pour « 30 fps sans spike » : hors d'atteinte cette nuit, quel que soit le nombre de sessions — les leviers, simplement, n'existent pas.
