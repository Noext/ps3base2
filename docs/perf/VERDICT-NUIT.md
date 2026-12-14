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
| `fifofast` (`idle_us=200`) | 37,3 | −2,8 | FAMINE 9,0 ms → mort |
| `chunk200` | 37,1 | −3,0 | 856 draws/image, contenu plus léger |
| `SSBO2` | 39,8 | −0,3 | nul |
| `drawfast` | 40,7 | +0,6 | nul |
| `ffifast` | 38,4 | −1,7 | nul |
| `audiooff` | 39,7 | −0,4 | non fidèle |

## (b) Ce qui est tombé

- **Paramètre FIFO.** `fifofast` laisse la famine à **9,0 ms** contre 6,1 pour
  `stackop` — elle monte — et les sommeils passent de 185 à 998/s.
  `F = 0,9 + 0,99 × sommeils` était une tautologie : **le FIFO attend parce que le
  PPU produit en retard.**
- **Coût par draw** (~20 µs) **interne au backend** : copies (`mirrorlite` 0,0),
  soumissions (`drawfast` 0), appels FFI (`SSBO2` 5,013 → 3,016) ne le changent pas.
- **Cull aval** : +3,9 ms (1 060 draws émis, 790 consommés). Cull **amont**
  impossible (0 import `cellGcmSetDraw*`). `bindless` bloqué par le matériel :
  `Binding index 40 > 40`.

## (c) Où est le temps

Trame = **33 ms de PPU pur** + **~5 ms de recouvrement perdu** (attente de fin de
trame dans `f_0001b000`). Le PPU est la logique du jeu : la voie instruction est
épuisée à −3,5 ms. Le recouvrement exigerait un pipeline à deux profondeurs ; la
file de flip est à profondeur 1 — piste en évaluation.

## Deux options

1. **Pipeline à deux trames** : fidèle, mais **+40 ms de latence d'entrée** ;
   profondeur de ring à vérifier.
2. **Réviser la cible.**

**Aucun levier mesuré cette nuit n'atteint le critère ; le meilleur fidèle est
`stackop` à 36,6 ms en bande, avec ≥ 50 ms/min dans la distribution de la base.**
