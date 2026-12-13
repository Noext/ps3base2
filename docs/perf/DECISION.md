# DECISION — le plafond est mesuré, 14/12

## Où on en est

Meilleur fidèle : **36,6 ms** (`stackop` = `-O3` + GPR), bande `draws/image`
950–1 150 par image, outil `a9c133c5`. Trois sessions, un run par bras, aucune
réplique : base A 40,1, base B 42,2 sur le même build (2,1 ms), réplique 38,3,
`ffifast` 38,4, `audiooff` 39,7 (non fidèle), `drawfast` 40,7. Rien n'est prouvé.

## Démontré, épuisé

`-O3` 37,7 (−2,4), GPR 37,9 (−2,2), les deux 36,6 (−3,5, additif à ±1,1) :
3,5 ms pris sur ~4,6. `memmove` 42,0, **19,8 µs/draw contre 20,0 en base :
aucun gain**. `drawfast` 0 sur la médiane. Le coût par draw est le **FFI**
(4,14 appels × 2,9 µs), les copies 3,8 µs. Il faut −3,2 ms pour p50 33,4 et
−5,8 à −11,4 de plus pour le critère ; 79,5 % de la queue est la classe
50–60 ms, le corps, pas des stalls.

## Trois options

| option | gain | reste à faire | coût / chance |
|---|---:|---|---|
| continuer le code compilé | ≤ 1,1 ms → 35,5 | −2,1 sur p50 33,4 ; −4,7 sur le critère | ~5 %, ne passe pas la cible p50 |
| réduire les draws | −2,5 / −5,0 / −7,4 à 10/20/30 % | 22 % → 31,1 (0,3 du critère) ; 25–30 % pour passer | popping : débris, petits props, particules, géométrie fine lointaine |
| réviser la cible | 0 | p50 ≤ 39 atteint (36,6), ≥ 50/min ≤ 20 | renonce au critère, garde le rendu |

## Recommandation

Trancher l'esthétique, pas le code : **retirer ~25 % des draws et le mesurer**
si le popping est acceptable, sinon **réviser la cible**. « Aucun levier fidèle
mesuré ne rapproche du critère ; les 6 derniers ms ne sont pas dans le code
compilé, ils sont dans le nombre de commandes envoyées au GPU. »

## Protocole minimal

3 runs/bras (commit vide ⇒ build-id neuf), bande **par image**, rétention
≥ 20 %, **coût par draw** en second, `boot_menu` 240 s pour le contenu fixe,
IC 95 % par `xbox-abab.py`, critère sur le run complet.
