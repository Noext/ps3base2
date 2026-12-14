# METHODE-MESURE — comparer des runs, pas des binaires

> **Corrigé le 14/12 — voir `CANON.md`.** Le piège « lift » ci-dessous se lit avec des `.text` **différents** : `e2cc63e7` (63,6 Mo) ≠ `90ae4461` (72,0 Mo).

**Règle.** La soirée du 13/12 (`gta_walk`, 12 runs) a buté sur la mesure, pas sur la performance. Une comparaison n'existe que si : **contenu apparié** (`draws/image` dans une bande, ou coût par draw), **même lift** (`.text` identique vérifié, pas le nom du build), **même durée de fenêtre**, **≥3 runs par bras**. Jamais un run unique.

## Contrainte dure : rien ne peut être posé à l'exécution

**Une variable d'environnement ne peut pas être transmise à un run Xbox.** `uwp_entry` pose l'environnement après le chargement de la DLL (aucun héritage), aucun `env.txt` n'est lu dans cet arbre, `settings.ini` ne transporte que les options déclarées, et le POST Forge n'a pas de champ `env`. **Chaque DLL agit donc avec ses défauts cuits.**

Deux règles en découlent, non négociables :

1. **Tout réglage doit être cuit dans le build.** Un levier armé par variable n'existe pas en console : il faut un binaire où le défaut *est* la valeur testée, et un build-id par valeur. Un run sur un build dont le réglage n'est pas cuit mesure la base, pas la variante.
2. **Un run se lit avec la ligne `features`.** Au démarrage, le binaire imprime la valeur **effective** de toutes les options et un `features_hash` (`FEATURES-LINE.md`). Sans cette ligne, on ne sait pas ce qui a tourné : le levier est *indéterminé* — ni actif, ni neutre — et le run ne sert à rien. Tout build de référence doit la porter.

**Effet sur les runs de la nuit.** Plusieurs comparaisons « variante vs base » ont pu rendre nul **sans que le levier soit en cause** : un build étiqueté « cull 25 % » (`gta-86e8c6e38838`) avait `fraction=0` cuit et a produit un run identique à la base (corrigé par `gta-2118a1502fdd`, `skipped=275/1100`). Un Δ nul sans ligne `features` n'est pas une preuve de nullité : c'est une absence de mesure.

## Quatre pièges mesurés

| Piège | Ampleur |
|---|---|
| Contenu | 8 lieux distincts à t=120 s sur 12 runs, à DLL identique ; `draws/image` 848→1 471 (CV intra-build 19,5 % vs 5,4 % inter) |
| Lift | « répliques » base 63,6 Mo vs 72,0 Mo : `.text` **différents** (`e2cc63e7` vs `90ae4461`), lift régénéré ⇒ binaire différent |
| Rampe | coût `renderer per frame` monte pendant le run : draw 23→37 ms, FIFO 98 %, `≥60/min` suit |
| Réglage non cuit | un build « cull 25 % » à `fraction=0` cuit rend un run **identique à la base** ; sans ligne `features`, l'écart nul est imputé à tort au levier |

Contamination LEGO écartée (aucun chevauchement, aucune trace de processus tiers).

## Procédure minimale

3 runs appariés par bras ; bande `draws/image` (950–1 150) ; métrique = **coût par draw** ; appliquer le critère (0 image ≥60 ms, <5 images ≥50 ms/min, p50 ≤ 39 ms) **dans la bande**. Hors bande : ne rien conclure.

## Conséquence pour le scénario

Soit **fixer la trajectoire** (vpad déterministe, même point de départ, même durée), soit **accepter la normalisation par le coût par draw** comme seule métrique comparable.

**Ce soir, aucun run n'atteint le critère ; le meilleur chiffre brut (`stackop` 38,3 / 19 / 10) n'est pas démontrable sans appariement.**
