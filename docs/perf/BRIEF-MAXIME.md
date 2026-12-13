# Brief performance — pour le réveil

**Objectif.** 30 images par seconde stables sur Xbox, sans à-coup. Aujourd'hui, environ 45 images par seconde en moyenne, mais irrégulières.

**Ce qui vient de changer.**

- `mirror-lite` : on attendait 8 millisecondes gagnées, on en attend 1 à 2. Un seul des quatre allègements devrait vraiment porter.
- `ringmap` : hors jeu. Le code est corrompu, il est à refaire.
- Retirer les dessins hors champ (`frustumcull`) : le moteur les retire déjà en amont pour l'essentiel. Il ne resterait que 5 à 15 % des dessins à retirer, soit 1 à 2 millisecondes nettes.

**Le calcul, sans enjoliver.** Total réaliste : 3 à 6 millisecondes. Il en faudrait 9 à 16 pour tenir le jalon (au plus 5 % d'images trop lentes). Le jalon n'est donc pas atteignable cette nuit sans retirer des éléments visibles, ou changer d'architecture — ce qu'on ne fera pas sans votre accord.

**Ce qu'on livre quand même.** `pipecache`, déjà prouvé et sans risque. Et `mirror-lite` / `stageu-lite`, si la mesure les confirme. Gain réel, mais partiel.

**Deux décisions attendues.**

1. Autoriser un retrait visuel : lequel, et combien retirer ?
2. Ou réviser la cible du jalon.
