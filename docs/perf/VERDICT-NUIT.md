# VERDICT-NUIT — 14/12, 04 h

> Outil `a9c133c5`, `gta_walk` 180 s, bande `draws/image` 950–1 150. Critère :
> p50 ≤ 39 ms, < 5 images ≥ 50 ms/min, 0 ≥ 60 ms. Voir `CANON.md`,
> `METHODE-MESURE.md`.

## (a) Mesuré et solide

| build | p50 bande | Δ / base 40,1 | statut |
|---|---:|---:|---|
| base vanilla `76ae9448` | 40,1 | — | référence |
| `stackop` | **36,6** | −3,5 | meilleur fidèle ; répliques 38,3 / 36,3 |
| `stackppu` | 36,3 | −3,8 | absorbé (nul contre `stackop`) |
| `fifofast` (`idle_us=200`) | 37,3 | −2,8 | famine 9,0 ms → mort |
| `chunk200` | 37,1 | −3,0 | 856 draws/image → faux gain |
| `fifoevent` | 38,4 | −1,7 | queue pire que la base → mort |
| `SSBO2` | 39,8 | −0,3 | nul |
| `drawfast` | 40,7 | +0,6 | nul |
| `ffifast` | 38,4 | −1,7 | nul |
| `audiooff` | 39,7 | −0,4 | non fidèle |

Distribution en bande (p50 / images ≥ 50 ms / ≥ 60 ms, par minute) :

| build | p50 | ≥50 | ≥60 |
|---|---:|---:|---:|
| `stackop` | 36,6 | 4,5 | 2,2 |
| `fifofast` | 37,3 | 4,3 | 1,7 |
| `fifoevent` | 38,4 | **54,6** | 6,9 |
| base `76ae9448` | 40,1 | 28,9 | 7,1 |

`fifofast` est **dans** la distribution de `stackop`, pas au-dessus d'elle.
`fifoevent` double la base sur les images ≥ 50 ms (brut 40,1 / 86,7 / 29,3).

## (b) Ce qui est tombé

- **Le paramètre FIFO (`fifofast`, `gta-7a675f445a89`).** Appliqué — la ligne
  `rsx: fifo: idle_us=200` est imprimée au démarrage — et **sans effet** : la
  famine monte à **9,0 ms contre 6,1** pour `stackop`, les sommeils passent de
  **185 à 998/s**, et la queue en bande (4,3 / 1,7) reste celle de `stackop`
  (4,5 / 2,2). Réveiller le thread cinq fois plus souvent ne change rien.
- **Le réveil événementiel (`fifoevent`, `gta-a52f2ba08c6b`).** **Pire** : p50
  bande **38,4**, ≥ 50 ms **54,6/min**, ≥ 60 ms **6,9/min** (brut 40,1 / 86,7 /
  29,3). Le mécanisme est audité sûr — réveil sur futex à 4–5 µs, 0 paquet perdu
  sur 10 000 tours, producteur mort rendu en 5,06 ms — mais chaque transition
  paie deux `mprotect` et un défaut de page, et l'attente structurelle demeure.
- **La thèse « le sommeil explique la famine ».** `F = 0,9 + 0,99 × sommeils`
  était une **tautologie** : les sommeils mesurent l'attente, ils ne la causent
  pas. **Le FIFO attend parce que le PPU produit en retard.** Le sommeil n'est
  pas le levier ; les deux bras armables testés le montrent.
- **Blocage plutôt que quantum (`bindless3b`).** Échec au test de fumée :
  `Binding index 40 is greater than the maximum number 40`. La table de textures
  dépasse la limite matérielle et le backend retombe sur un bind group par draw.
  Fragmentation en **paquets de 32** en cours d'évaluation.
- **`chunk200`.** p50 **brut** 34,2 et OSD à 30 fps, mais **856 draws/image
  contre 1 100** : en bande 37,1, soit **+0,5 contre `stackop`** (36,6). Faux
  gain dû au contenu, pas à la découpe des chunks.
- **Coût par draw** (~20 µs) **interne au backend** : copies (`mirrorlite` 0,0),
  soumissions (`drawfast` 0), appels FFI (`SSBO2` 5,013 → 3,016) ne le changent pas.
- **Cull aval** : +3,9 ms (1 060 draws émis, 790 consommés). Cull **amont**
  impossible (0 import `cellGcmSetDraw*`).

## (c) Où est le temps

Trame = **33 ms de PPU pur** + **~5 ms de recouvrement perdu** (attente de fin de
trame dans `f_0001b000`). Le PPU est la logique du jeu : la voie instruction est
épuisée à −3,5 ms. L'attente du FIFO est **l'effet** de cette production tardive,
pas une horloge indépendante qu'on raccourcirait : réduire le quantum n'a rien
rendu, réveiller sur événement a empiré.
Le recouvrement exigerait un pipeline à deux profondeurs ; la file de flip est à
profondeur 1 — piste en évaluation.

## Deux options

1. **Pipeline à deux trames** : fidèle, mais **+40 ms de latence d'entrée** ;
   profondeur de ring à vérifier.
2. **Réviser la cible.**

**Aucun levier mesuré cette nuit n'atteint le critère ; le meilleur fidèle est
`stackop` à 36,6 ms en bande, avec ≥ 50 ms/min dans la distribution de la base.
Le quantum et le réveil événementiel sont morts : le sommeil n'est pas la cause.**
