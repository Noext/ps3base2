# Preuves horodatées — découpage de la trame Xbox

Journaux : `run2-ref/ps3base.log` (référence `c36ba73b`) et
`run-base76/ps3base.log` (combinaison). Fenêtres demandées : **112,8–169,8 s**
(référence) et **86,5–148,5 s** (base76). Horodatages en secondes, tels quels
dans le journal. Les chiffres agrégés sont signalés comme tels ; le calcul est
donné à côté de la ligne.

## Référence `c36ba73b`

| chiffre | t (s) | ligne (extrait) |
|---|---|---|
| renderer draw **23,5 ms** | 125.285 / 122.841 | `renderer per frame: draw 23.46 ms` / `draw 23.68 ms` |
| | agrégat | 25 relevés 112,8–169,8 : médiane 23,68 ; 30 relevés 108,9–168,7 : moyenne 23,48 |
| before mirror **6 µs** | 160.017 | `drawprof2: renderer draw: before mirror 6 us, mirror 17 us` |
| mirror **16–17 µs** | 164.339 / 160.017 | `before mirror 6 us, mirror 16 us` / `... mirror 17 us` |
| **1 041 draws** | 113.196 | `slowframe: ... draw 23.5 ..., draws 1041` |
| **38,3 ms**/image | 108.901 / 168.693 | `rsx: flip 3301 (buffer 0)` / `rsx: flip 4861 (buffer 0)` |
| | calcul | 1 560 flips / 59,792 s = 26,09 fps ; 1000/26,09 = 38,33 ms |
| **2,3 vb** | 118.147 / 143.172 | `vblank sonde ... flips=131 vblanks/flip=2.29` / `flips=129 vblanks/flip=2.33` |
| FIFO **79,5 %** | 145.465 / 150.466 | `fifo 5s: busy 79.3%, idle 20.7%` / `busy 79.7%, idle 20.3%` |
| coût/draw **22,7 µs** | 124.330 | `slowframe: ... draw 23.5 ..., draws 1034` → 23,5×1000/1034 = 22,7 |

## `base76`

| chiffre | t (s) | ligne (extrait) |
|---|---|---|
| draw **26,2 ms** | 145.113 | `renderer per frame: draw 26.22 ms (textures 0.26 ms), present 0.00 ms` |
| | agrégat | 23 relevés 86,5–148,5 : médiane 26,22 |
| before mirror **9 µs** | 144.431 | `drawprof2: renderer draw: before mirror 9 us, mirror 14 us` |
| mirror **14–16 µs** | 144.431 / 111.027 | `... mirror 14 us` / `... mirror 16 us` |
| **44,4 ms**/image | 86.490 / 147.788 | `rsx: flip 2761 (buffer 0)` / `rsx: flip 4141 (buffer 0)` |
| | calcul | 1 380 flips / 61,298 s = 22,51 fps ; 1000/22,51 = 44,4 ms |
| **2,66 vb** | calcul | 44,4 / 16,68 = 2,66 ; sondes 97.653 (2.63) et 147.703 (2.61) |
| **231 slowframes** | 91.642–147.788 | 231 lignes `slowframe` comptées ; ex. 92.524 `draw 25.4`, 141.496 `draw 26.7` |
| coût/draw **22,2 µs** | 141.496 | `slowframe: ... draw 26.7 ..., draws 1205` → 26,7×1000/1205 = 22,2 |

## Vérification des fenêtres

- **112,8–169,8 s** : les 25 `renderer per frame`, les `drawprof2` cités,
  `draws 1041` (113,196), les sondes 2,29/2,33 et les FIFO 79,3/79,7 sont
  dedans. Deux exceptions : la ligne `flip 3301` (108,901) précède la fenêtre
  de 3,9 s — dedans, 3 421→4 861 flips donnent 37,9 ms ; aucun relevé FIFO
  n'affiche 79,5 % littéralement (79,3 et 79,7 encadrent).
- **86,5–148,5 s** : toutes les lignes citées sont dedans, sauf `flip 2761`
  à 86,490 (10 ms avant le bord). Le comptage 231 est fait sur la
  sous-fenêtre 91,642–147,788, incluse.
