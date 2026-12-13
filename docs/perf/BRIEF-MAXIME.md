# Brief performance — pour le réveil

**Objectif.** 30 images par seconde stables sur Xbox, sans à-coup. Aujourd'hui : environ 45 images par seconde en moyenne, mais irrégulières — 56 % des images sont trop lentes.

**Ce qu'on sait.** C'est le nombre d'éléments dessinés dans chaque image qui décide de presque tout. Le temps part dans le dessin lui-même. Les mises en réserve de données et les réglages envoyés à la carte graphique comptent pour presque rien.

**Ce qu'on a testé.** Sept leviers : un confirmé (`pipecache`), quatre fermés, deux à refaire. Restent à instruire :

- `mirror-lite` : peut-être 1 à 2 millisecondes gagnées, pas 8 comme espéré ;
- `ringmap` : environ 2 millisecondes ;
- `frustumcull` : 3,7 à 6,2 millisecondes, image annoncée identique, preuve pas encore faite.

**Ce qui est réaliste.** Avec les leviers restants, viser le **jalon** : au plus 5 % d'images trop lentes. L'objectif strict n'est pas atteignable ainsi. Il faudrait changer d'architecture.

**Deux décisions demandées.**

1. Autoriser la campagne de preuve sur 200 images pour `frustumcull`, pour vérifier que l'image finale est bien identique.
2. Dire si retirer certains dessins visibles est envisageable.
