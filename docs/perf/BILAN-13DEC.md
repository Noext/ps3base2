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
| `-O3` | 24,0 → 24,8 fps, p50 41,4 → 39,5 ms, pics 3,3 → 2,06 % | une session, `opt3b` en file |

## Ce que ça change

La famille attente/flip/verrou/ordonnancement est éliminée par la mesure. Reste un seul chemin : réduire le travail par instruction (`storefast2`, GPR en locaux, inline mémoire). Il manque ≈5,5 ms de CPU PPU pour 33,4 ms ; `-O3` en donne ≈1,9.

## Bloqué

La forge est saturée par LEGO : 4 runs priorité 2 devant les nôtres. Chaque itération GTA coûte ≈1 h.

## Ensuite

`opt3b` (confirmation), `ppureg2` (après correctifs d'audit), `storefast2` (monde atteint d'abord), `ppuprof-1903` (top 30 nommé).

## Probabilité

Avec ces seuls leviers : ≈1 chance sur 3 d'atteindre 33,4 ms. Le budget manque d'un facteur ≈3 et les gains restants sont estimés, pas mesurés. Il faudra en plus réduire le nombre de draws — donc assumer un écart visuel — ou réviser la cible.
