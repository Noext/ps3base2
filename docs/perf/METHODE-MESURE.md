# METHODE-MESURE — comparer des runs, pas des binaires

**Règle.** La soirée du 13/12 (`gta_walk`, 12 runs) a buté sur la mesure, pas sur la performance. Une comparaison n'existe que si : **contenu apparié** (`draws/image` dans une bande, ou coût par draw), **même lift** (`.text` identique vérifié, pas le nom du build), **même durée de fenêtre**, **≥3 runs par bras**. Jamais un run unique.

## Trois pièges mesurés

| Piège | Ampleur |
|---|---|
| Contenu | 8 lieux distincts à t=120 s sur 12 runs, à DLL identique ; `draws/image` 848→1 471 (CV intra-build 19,5 % vs 5,4 % inter) |
| Lift | « répliques » base 63,6 Mo vs 72,0 Mo : `.text` identiques, lift régénéré ⇒ binaire différent |
| Rampe | coût `renderer per frame` monte pendant le run : draw 23→37 ms, FIFO 98 %, `≥60/min` suit |

Contamination LEGO écartée (aucun chevauchement, aucune trace de processus tiers).

## Procédure minimale

3 runs appariés par bras ; bande `draws/image` (950–1 150) ; métrique = **coût par draw** ; appliquer le critère (0 image ≥60 ms, <5 images ≥50 ms/min, p50 ≤ 39 ms) **dans la bande**. Hors bande : ne rien conclure.

## Conséquence pour le scénario

Soit **fixer la trajectoire** (vpad déterministe, même point de départ, même durée), soit **accepter la normalisation par le coût par draw** comme seule métrique comparable.

**Ce soir, aucun run n'atteint le critère ; le meilleur chiffre brut (`stackop` 38,3 / 19 / 10) n'est pas démontrable sans appariement.**
