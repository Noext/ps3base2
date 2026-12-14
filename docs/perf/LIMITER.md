# LIMITER — qui fixe la trame

Deux runs de 400 s, même scénario : `stackop-2600`
(`evening/stackop.log`) et `stackppu` (`gta-76c510789414`,
`run-1797203120719845119-384897.log`). Les % sont la part du temps mural
du thread `RSX FIFO`, comptée en TSC autour des gestionnaires de paquets
(`rsx.cpp:571`) : du **CPU réel**, pas de l'attente.

| | stackop | stackppu |
|---|---:|---:|
| images/s | 26,30 | 25,85 |
| intervalle (moyenne) | 38,1 ms | 38,7 ms |
| draws/image | 945 | 948 |
| FIFO occupé | 84,1 % = 32,0 ms | 77,7 % = 30,0 ms |
| — dont `draw` | 68,9 % = **26,2 ms** | 63,3 % = 24,5 ms |
| — dont `flip` | 11,6 % = 4,4 ms | 10,9 % = 4,2 ms |
| — hors paquets | 2,4 % | 2,2 % |
| FIFO affamé (idle) | 15,9 % = 6,1 ms | 22,3 % = 8,6 ms |
| attente sémaphore | 0,0 % | 0,0 % |
| µs/draw | 27,8 | 25,8 |

## Verdict

Aucun thread n'est saturé. Le FIFO est le plus gros consommateur (83 %),
le `MainThread` tourne à 84–94 % d'un cœur. L'affichage ne borne pas :
38 ms n'est pas un multiple de 16,67 ; le `semaphore wait` est nul et les
7–29 % de `f_0001b000` sont la cadence de flip, pas une attente du FIFO.

`stackppu` retire **1,9 ms de CPU au FIFO** (ringfast) **et 2,7 ms au PPU**
(memmove HLE : 72,7 M appels, **0 repli**) : trame +0,6 ms. Le gain
réapparaît en famine (+2,5 ms). Les deux étages sont à ±2 ms l'un de
l'autre ; **libérer un seul côté déplace le mou vers l'autre**. Toute la
soirée est cette absorption.

## Implication

Un levier monolatéral ne peut pas raccourcir la trame. Seul ce qui allège
**les deux** étages compte : moins de draws par image (le PPU émet moins
de paquets, le FIFO en encode moins), ou un coût par draw réduit des deux
côtés. `bindless`/multi-draw seul plafonne à ≈4 ms.
