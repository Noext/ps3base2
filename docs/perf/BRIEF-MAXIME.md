# Brief performance — pour le réveil

**Objectif.** 30 images par seconde stables, sans à-coups. Jalon : au plus 5 % d'images trop lentes. Aujourd'hui, environ 45 images par seconde en moyenne, mais irrégulières.

**Ce que deux analyses changent.** Rendre chaque dessin moins cher ne suffit plus. `mirror-lite` fait gagner 4,29 ms de dessin, mais seulement 1,95 ms par image. Le jalon demande 11,6 ms par image : il faudrait enlever environ 25 ms de dessin, plus que le dessin moyen (23,5 ms). Impossible.

Les images lentes sont surtout des attentes. Sur mesures exactes, 61 % attendent l'affichage (39,1 ms au cas médian), 39 % travaillent trop. Ce sont des pics isolés (84 %), sans dérive. Le démarrage ne coûte presque rien.

**Ce que ça veut dire pour toi.** On ne rattrapera pas les 30 fps stables avec des micro-optimisations du rendu. `mirror-lite` reste le seul gain prouvé (dessin −4,29 ms, image −1,95 ms, images lentes appariées 26,0→12,7 %), et il ne suffit pas. `pipecache` fonctionne (il précharge les pipelines, ~0 création en jeu) mais, une fois les sessions combinées à charge égale, aucun effet mesurable : nul à mi-fenêtre, même une légère dégradation plus tard (`PIPECACHE-REVISED`, à refaire). Le « 581→180 ms » comparait la référence combinée à une seule session avec pipecache (198 ms en combiné) : il reste livrable sans risque, mais avec 0 ms compté au budget.

**Il reste trois choix.**

1. Attaquer les attentes d'affichage et les pics isolés : piste nouvelle, espoir réel mais non prouvé.
2. Retirer des éléments visibles : gain possible, écart visuel à assumer.
3. Réviser la cible.
