# La vérité, sans détour

## Le raccourci du rendu est épuisé

Rendre chaque dessin un peu moins cher ne rend pas l'image autant plus rapide. `mirror-lite` enlève 4,4 ms de dessin, mesuré −1,5 à −2,6 ms par image selon la manche — environ la moitié (ratio 0,46), sans que le gain de cadence soit prouvé (voir ci-dessous). Le jalon demande 11,6 ms gagnées par image, à charge fixe. Pour y arriver par le seul dessin, il faudrait en enlever environ 25 ms : plus que le dessin moyen (23,5 ms). C'est impossible.

L'acquis prouvé sur le **coût** reste bon, il ne suffit pas : `mirror-lite` seul retire **4,4 ms par draw [−5,2 ; −3,5], prouvé** — signe jamais inversé, tient au retrait de chaque manche (`MIRROR-ROBUSTNESS`). Sur la **cadence**, rien n'est encore prouvé : Δgap apparié négatif (−1,5 à −2,6 ms) mais tautologie aucune — le ≥3 vb −13,7 pts apparié brut est entaché du biais d'ordre A2 et se borne à ≈ −6 pts tant qu'une session propre n'a pas eu lieu ; 0 ms de gap compté au budget cadence. **Un levier peut être prouvé sur le coût et non prouvé sur la cadence ; les deux ne se confondent pas.** `pipecache` fonctionne mécaniquement (préchargement, ~0 création de pipeline en jeu) mais n'a pas démontré d'effet mesurable à charge égale : en poolé ABBA, Δgap apparié −0,25 ms [−1,27 ; +0,79] (nul), ajusté @1000 +3,2 pts à ≥20 s (dégradation) et neutre à mi-fenêtre (`PIPECACHE-REVISED`, à refaire). Le « 581→180 » publié compare A poolé à B1 seul (B poolé : 198 ms, pic A1 isolé) : il reste livrable sans risque, mais 0 ms compté au budget.

## Où sont vraiment les images lentes ?

Sur des mesures exactes : 61 % des images lentes attendent l'affichage (attente médiane 39,1 ms), 39 % travaillent trop. La plupart sont des pics isolés (84 %), sans dérive dans le temps. Le démarrage ne coûte presque rien (échauffement ≈ 0).

## La suite

Le coût par dessin est **clos comme voie vers le jalon** — pas comme levier : `mirror-lite` reste livrable pour son gain de coût prouvé, mais il ne portera pas le jalon à lui seul. La cible change : les pics isolés et les attentes à l'affichage. C'est là qu'il faut chercher maintenant.
