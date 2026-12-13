# BILAN — 13 décembre, GTA Xbox

Une journée de mesures, aucune console. Ce qui est mesuré tient ; ce qui ne s'arme pas ne compte pas.

| Levier | Mesure | Lecture |
|---|---|---|
| `lwmux-wake1` | p50 42,7 ms, 58 pics/min, 68 réveils/s pour 2 attendeurs | aucun gain |
| verrou (`lwmutex`) | 886 ms d'attente sur 480 s = 0,18 % | hors de cause |
| `schedfix` | 11,9 % de pics ≥50 ms (réf. ~3,3 %) | dégrade |
| `storefast` | `flips=1`, jeu gelé | faux : course |
| `storefast2` | monde atteint, pas de gel ; p50 **49,9 ms** (base 42,6), ≥50 ms **587/min** (48), ≥60 ms **41/min** (11) | **rejeté** : régression médiane et pics ; famille chemin mémoire close |
| `fps30` | porte `PS3BASE_GAME_HOOKS` fermée | inerte |
| `MainThread` | 84–94 % d'un cœur | le moteur calcule |
| `-O3` | p50 42,6 → **39,1 ms** (≈3,5 ms, 8 %), ≥50 ms 48 → 21/min, **≥60 ms 11 → 11/min**, 25,3 img/s, images identiques | **conservé dans la base, non validé** : la médiane gagne 8 %, les pics ≥60 ms ne bougent pas |

## Ce que ça change

La famille attente/flip/verrou/ordonnancement est éliminée par la mesure. Le chemin mémoire est **clos** : `storefast-1810` gèle, `storefast2-2045` régresse (p50 49,9 ms contre 42,6 / 39,1 ; 587 et 41 pics ≥50/≥60 ms par minute contre 48/21 et 11/11), et `stackos-2500` (O3+mémoire) comme `stack3-2700` (O3+GPR+mémoire) sont **condamnées par construction** — ne jamais les soumettre. Reste un seul chemin image identique : réduire le travail par instruction **hors mémoire** (GPR en locaux, en mesure). `-O3` est mesuré : ≈3,5 ms de médiane (8 %), images identiques, mais pics ≥60 ms strictement inchangés — il reste dans la base, il n'est pas une victoire. Règle de validation : **un levier est validé quand l'OSD de fin de run est meilleur et que les pics baissent ; un écart de médiane seul ne valide rien** (intervalles entre `wgpu: submit(frame): enter`, 180 dernières secondes). Cumul validé : 0 ms ; il manque ≈5,7 ms pour p50 ≤ 33,4 ms.

## Bloqué

La forge est saturée par LEGO : 4 runs priorité 2 devant les nôtres. Chaque itération GTA coûte ≈1 h.

## Ensuite

`opt3b` fait — `-O3` mesuré, non validé (pics ≥60 ms inchangés) ; `storefast2` rejeté, chemin mémoire clos ; `ppureg2-2400` **mesurée** (médiane −3,9 ms, pics ≥60 ms 9,3 vs 11/min, non validée, `PPUREG2-RESULT`) ; restent `stackop-2600` (prête non soumise, pour l'additivité avec `-O3`), `frameprobe-2900` (en préparation), `ppuprof-1903` (top 30 nommé) et `fncount-2130` (mesures).

## Probabilité

Avec ces seuls leviers : ≈1 chance sur 3 d'atteindre 33,4 ms. Le budget manque d'un facteur ≈3 et les gains restants sont estimés, pas mesurés. Il faudra en plus réduire le nombre de draws — donc assumer un écart visuel — ou réviser la cible.
