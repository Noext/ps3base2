# Objectif 30 images/s — où on en est

## L'objectif

30 images par seconde, stables, sur Xbox : chaque image en 2 battements d'écran (vblank = battement, 60 par seconde), sans à-coup.

Aujourd'hui, 56 % des images prennent 3 battements ou plus : ~45 images/s irréguliers, avec saccades. Pas 30 stables.

## Ce qu'on a trouvé

Le nombre de dessins par image décide de presque tout.

Le coût d'un dessin vient surtout du dessin lui-même (« mirror » : copier l'objet et le dessiner). Uniformes (réglages envoyés par objet) et caches (réglages gardés) coûtent peu.

## Ce qui a été essayé

Sept leviers testés. Un seul confirmé : `pipecache` (réglages de dessin déjà prêts).

Quatre fermés par l'analyse : rien à gagner, par construction. Deux à refaire proprement.

## Ce qui reste

Trois leviers prêts :

- `mirror-lite` (dessin allégé) : ~8 ms par image. À confirmer sur Xbox.
- `ringmap` (données rangées plus vite) : ~2 ms.
- `frustumcull` (hors écran = pas dessiné) : 3,7–6,2 ms, preuve : 200 images identiques, pixel par pixel.

Décision : retirer des dessins visibles (petits objets, détails lointains), au prix d'un écart visuel ?

## Ce qui est réaliste

Le jalon est atteignable : ≤5 % d'images lentes (≥3 battements). Pas l'objectif strict (zéro image lente), sans changer d'architecture.

## Trois questions fermées

1. Changer d'architecture ? Non : le coût est dans le dessin du jeu.
2. Attaquer où ? Le dessin lui-même. Confirmé.
3. Retirer des dessins visibles ? Encore ouvert, ci-dessus.
