# La vérité, sans détour

## Le raccourci du rendu est épuisé

Rendre chaque dessin un peu moins cher ne rend pas l'image autant plus rapide. `mirror-lite` enlève 4,29 ms de dessin, mais seulement 1,95 ms par image — la moitié (ratio 0,46). Le jalon demande 11,6 ms gagnées par image, à charge fixe. Pour y arriver par le seul dessin, il faudrait en enlever environ 25 ms : plus que le dessin moyen (23,5 ms). C'est impossible.

Les acquis restent bons, ils ne suffisent pas. `mirror-lite` est un vrai gain. `pipecache`, lui, agit sur les pires cas — le pic maximal passe de 581 à 180 ms — pas sur la moyenne.

## Où sont vraiment les images lentes ?

Sur des mesures exactes : 61 % des images lentes attendent l'affichage (attente médiane 39,1 ms), 39 % travaillent trop. La plupart sont des pics isolés (84 %), sans dérive dans le temps. Le démarrage ne coûte presque rien (échauffement ≈ 0).

## La suite

Le coût par dessin est **clos comme voie vers le jalon**. La cible change : les pics isolés et les attentes à l'affichage. C'est là qu'il faut chercher maintenant.
