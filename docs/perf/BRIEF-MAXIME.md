# Brief performance — pour le réveil

**Objectif.** 30 images par seconde stables sur Xbox, sans à-coup. Aujourd'hui : environ 45 images par seconde en moyenne, mais irrégulières — 56 % des images sont trop lentes.

**Ce qu'on sait.** C'est le nombre d'éléments dessinés dans chaque image qui décide de presque tout. Le temps part dans le dessin lui-même. Les mises en réserve de données et les réglages envoyés à la carte graphique comptent pour presque rien.

**Ce qu'on a testé.** Sept leviers : un confirmé (`pipecache`), quatre fermés, deux à refaire. Restent à instruire :

- `mirror-lite` : probablement 1 à 2 millisecondes gagnées (seul `_STAGEU` transfère), pas 8 comme espéré ;
- `ringmap` : **corrompu** (re-map impossible, repli invalide) — hors jeu jusqu'à réparation ;
- `frustumcull` : 3,7 à 6,2 millisecondes, image annoncée identique, preuve pas encore faite.

**Ce qui est réaliste.** Sans enjoliver : `mirror-lite` + `frustumcull` = 4,7 à 8,2 millisecondes, contre 9 à 16 requises pour le **jalon** (au plus 5 % d'images trop lentes). Le jalon n'est plus atteignable en gardant une image identique, sauf si `frustumcull` dépasse son plafond. Il faut donc retirer des dessins visibles (sous accord) ou changer d'architecture ; l'objectif strict reste hors de portée dans tous les cas.

**Deux décisions demandées.**

1. Autoriser la campagne de preuve sur 200 images pour `frustumcull`, pour vérifier que l'image finale est bien identique et combien de dessins sont réellement hors champ.
2. Choisir la voie restante : autoriser `smallcull` (retirer certains dessins visibles, sous accord), ou financer le changement d'architecture (encodage multi-thread, 2 à 5 millisecondes), ou revoir la cible du jalon.
