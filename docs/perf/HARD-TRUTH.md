# La vérité, sans détour

## Le raccourci du rendu est épuisé

Rendre chaque dessin un peu moins cher ne rend pas l'image autant plus rapide. `mirror-lite` enlève 4,29 ms de dessin, mais seulement 1,95 ms par image — la moitié (ratio 0,46). Le jalon demande 11,6 ms gagnées par image, à charge fixe. Pour y arriver par le seul dessin, il faudrait en enlever environ 25 ms : plus que le dessin moyen (23,5 ms). C'est impossible.

L'acquis prouvé reste bon, il ne suffit pas : `mirror-lite` seul (draw −4,29 ms, gap −1,95 ms, ≥3 vb apparié 26,0→12,7 %). `pipecache` fonctionne mécaniquement (préchargement, ~0 création de pipeline en jeu) mais n'a pas démontré d'effet mesurable à charge égale : en poolé ABBA, Δgap apparié −0,25 ms [−1,27 ; +0,79] (nul), ajusté @1000 +3,2 pts à ≥20 s (dégradation) et neutre à mi-fenêtre (`PIPECACHE-REVISED`, à refaire). Le « 581→180 » publié compare A poolé à B1 seul (B poolé : 198 ms, pic A1 isolé) : il reste livrable sans risque, mais 0 ms compté au budget.

## Où sont vraiment les images lentes ?

Sur des mesures exactes : 61 % des images lentes attendent l'affichage (attente médiane 39,1 ms), 39 % travaillent trop. La plupart sont des pics isolés (84 %), sans dérive dans le temps. Le démarrage ne coûte presque rien (échauffement ≈ 0).

## La suite

Le coût par dessin est **clos comme voie vers le jalon**. La cible change : les pics isolés et les attentes à l'affichage. C'est là qu'il faut chercher maintenant.
