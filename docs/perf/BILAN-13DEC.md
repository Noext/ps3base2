# BILAN — 13 décembre, GTA Xbox

Une journée de mesures, aucune console. Ce qui est mesuré tient ; ce qui ne s'arme pas ne compte pas.

| Levier | Mesure | Lecture |
|---|---|---|
| `lwmux-wake1` | p50 42,7 ms, 58 pics/min, 68 réveils/s pour 2 attendeurs | aucun gain |
| verrou (`lwmutex`) | 886 ms d'attente sur 480 s = 0,18 % | hors de cause |
| `schedfix` | 11,9 % de pics ≥50 ms (réf. ~3,3 %) | dégrade |
| `storefast` | `flips=1`, jeu gelé | faux : course |
| `storefast2` | course corrigée (CAS par ligne), audit « sûr » | à juger en jeu |
| `fps30` | porte `PS3BASE_GAME_HOOKS` fermée | inerte |
| `MainThread` | 84–94 % d'un cœur | le moteur calcule |
| `-O3` | p50 41,4 → 39,46 → **36,74 ms**, pics 3,3 → 2,06 → 2,28 %, 25,72 img/s (n=10 864) | **acquis**, image identique, deux sessions (`opt3-2100`, `opt3b-2200`) |

## Ce que ça change

La famille attente/flip/verrou/ordonnancement est éliminée par la mesure. Reste un seul chemin : réduire le travail par instruction (`storefast2`, GPR en locaux, inline mémoire). Cumul image identique : **`-O3` ≈ 4,7 ms de p50 (mesuré) + `storefast2` et GPR en locaux (en file)**. `-O3` est le premier levier image identique validé sur deux sessions depuis le début ; il reste ~2,7 ms à gagner pour p50 ≤ 33,4 ms.

## Bloqué

La forge est saturée par LEGO : 4 runs priorité 2 devant les nôtres. Chaque itération GTA coûte ≈1 h.

## Ensuite

`opt3b` fait — `-O3` confirmé ; restent `storefast2` (monde atteint d'abord), `ppureg2` (après correctifs d'audit), `ppuprof-1903` (top 30 nommé).

## Probabilité

Avec ces seuls leviers : ≈1 chance sur 3 d'atteindre 33,4 ms. Le budget manque d'un facteur ≈3 et les gains restants sont estimés, pas mesurés. Il faudra en plus réduire le nombre de draws — donc assumer un écart visuel — ou réviser la cible.
