# VERDICT-NUIT — 14/12, bilan définitif

> `a9c133c5`, `gta_walk` 180 s, bande 950–1 150 `draws/image`. Critère : p50 ≤ 39 bande,
> < 5 ≥ 50 ms/min, 0 ≥ 60 ; cible 33,4.

## (a) Mesuré et solide

| build | p50 brut | p50 bande | ≥ 50/min | ≥ 60/min |
|---|---:|---:|---:|---:|
| base vanilla `76ae9448` | 41,4 | 40,1 | 28,9 | 7,1 |
| **`stackop`** (O3+GPR) | **38,3** | **36,6** | 19,0 brut (4,5) | 10,0 (2,2) |
| `bindless40` (prédit) | — | ≈35,8 | — | — |
| `stacksave` (prédit) | — | **≈35,5** | — | — |
| + pipeline 2 trames (prédit) | — | **≈32,6** | — | — |

Trame de **38,99 ms** = **33,90 ms de producteur** (PPU) + **2,91 ms de rendez-vous**
`cellSync2SemaphoreAcquire` (`RenderQueue`, flip, **déjà au plus tôt**) +
**2,18 ms de `usleep`** MainThread à 200 µs, rendus à 0,93× : **gain réel 0,3 ms**.

`stackop` = meilleur fidèle. File : `bindless40` (900 → 10 `SetBindGroup`, ≈2,5 ms)
puis `stacksave` (≈35,5).

## (b) Tombé

- **Quantum FIFO 200 µs** : famine 9,0 vs 6,1, sommeils ×5, queue inchangée :
  le sommeil est l'effet d'un PPU tardif, pas la cause.
- **`fifoevent`** : pire (38,4 ; 54,6 ≥ 50/min), deux `mprotect`/transition.
- **`renderqueue`** : batching fait, sans levier.
- **Cull aval** +3,9 ms ; **amont impossible** (0 import `cellGcmSetDraw*`).
- **`SSBO`** 5× plus lent, **`ringmap`** validation, **`bindless3`** layout demandé
  par le build, **`chunk200`** faux gain (856 draws), **audio** non fidèle ou nul,
  **`hostprio`** négatif.

## (c) Seule voie restante

**Pipeline à deux trames** : présenter N en produisant N+1 retire 2,91 → ≈32,6.
Prérequis non prouvé : **deux buffers de flip** déclarés. Les 162 flips n'utilisent
que le buffer 0 : sinon tearing, ou impossible. Un agent vérifie ;
**aucun run avant sa réponse**.

## Recommandation

Deux buffers : **`stacksave` puis pipeline**, dernière chance fidèle (≈32,6).
Sinon **cible à 35 ms verrouillés** : 33,4 exige **~28 % de draws en moins**
(700/1 049) ou **modifier le jeu**, hors fidélité.
