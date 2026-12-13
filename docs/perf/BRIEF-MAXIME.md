# Brief performance — pour le réveil

**Objectif.** 30 images par seconde stables sur Xbox, sans à-coup. Aujourd'hui, environ 45 images par seconde en moyenne, mais irrégulières.

**Ce qui vient de changer.**

- `mirror-lite` : mesuré, **aucun gain** sur Xbox (15–16 µs/draw contre 14,3 de référence, alors que la clé marchait : `hash_hit_pct` 99, `memo_hits` 11 %). Le gain du banc RADV ne s'est pas transféré — `MIRROR-TRANSFER-PROBABILITY` l'avait annoncé. **Clos-neutre.**
- Restent `stageu-lite` (1–2 µs/draw espérés, en build) et retirer les dessins hors champ (`frustumcull`) : 5 à 15 % des dessins, soit 1 à 2 millisecondes nettes. `pipecache`, lui, est prouvé (−1,83 ms).
- `ringmap` : hors jeu. Le code est corrompu, il est à refaire.

**Le calcul, sans enjoliver.** Total réaliste : 4 à 6 millisecondes (`pipecache` 1,83 + `stageu-lite` 1–2 + `frustumcull` 1–2). Il en faudrait 9 à 16 pour tenir le jalon (au plus 5 % d'images trop lentes). **Aucun levier à image identique restant ne peut l'atteindre** : l'objectif strict est inatteignable sans retirer des dessins visibles ou changer d'architecture — ce qu'on ne fera pas sans votre accord.

**Ce qu'on livre quand même.** `pipecache`, déjà prouvé et sans risque, plus `stageu-lite` / `frustumcull` si la mesure les confirme. Gain réel, mais partiel. Et on vous pose l'arbitrage maintenant, plutôt que de continuer à mesurer.

**Deux décisions attendues.**

1. Autoriser un retrait visuel : lequel, et combien retirer ?
2. Ou réviser la cible du jalon.
