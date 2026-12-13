# Brief performance — pour le réveil

**Objectif.** 30 images par seconde stables, sans à-coups. Jalon : au plus 5 % d'images trop lentes. Aujourd'hui, environ 45 images par seconde en moyenne, mais irrégulières.

**Ce que deux analyses changent.** Rendre chaque dessin moins cher ne suffit plus. `mirror-lite` fait gagner 4,29 ms de dessin, mais seulement 1,95 ms par image. Le jalon demande 11,6 ms par image : il faudrait enlever environ 25 ms de dessin, plus que le dessin moyen (23,5 ms). Impossible.

Les images lentes sont surtout des attentes. Sur mesures exactes, 61 % attendent l'affichage (39,1 ms au cas médian), 39 % travaillent trop. Ce sont des pics isolés (84 %), sans dérive. Le démarrage ne coûte presque rien.

**Ce que ça veut dire pour toi.** On ne rattrapera pas les 30 fps stables avec des micro-optimisations du rendu. `mirror-lite` et `pipecache` restent bons — `pipecache` coupe les pires pics, de 581 à 180 ms — mais ils ne suffisent pas.

**Il reste trois choix.**

1. Attaquer les attentes d'affichage et les pics isolés : piste nouvelle, espoir réel mais non prouvé.
2. Retirer des éléments visibles : gain possible, écart visuel à assumer.
3. Réviser la cible.
