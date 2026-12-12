# Preuve de chargement Linux — `perf/base76` (`14cb550a`)

Sandbox `perf-alloc` (GPU partagée RX 6600 RADV, `DISPLAY=:0`), tous
mesurés le 2026-12-12 UTC. Binaire `ps3base-base76` = `perf/base76`
`14cb550a` (« combination v3 + loadfix sur la base prouvee 76ae9448 »).
Script : `timeout 260`, capture draws min 1000, 2 frames ; autopad
`start@8,cross@11..35,ly-@120:60`.

## base76 (combinaison)

- Log `/workspace/base76-world.log` — 1 821 284 o, 20 343 lignes,
  horodatage relatif 0,000 s → 259,983 s (début inféré ≈11:26:54Z,
  fin 11:31:14Z). Session > 200 s : **oui (260 s, timeout propre)**.
- **Aucune** ligne `crash: signal` ni `blackbox: capture … crash`
  (0 occurrence du mot `crash`). Fin normale : `gpu: window closed, exiting`.
- Flips : somme des fenêtres `vblank sonde` = **2 829 flips** (> 2000).
- Frames wgpu : compteur `frame` max **84** (> 60), 2 856
  `submit(frame): enter`, derniers compteurs draws 1 360 000 / frame 84.
- Capture : `capture: kept frame 3228: 1032 draws` à 67,19 s et
  `frame 3230: 1156 draws` à 67,60 s — ≥1000 draws, conforme.
  `/workspace/base76.gta` 249 988 896 o, sha256
  `9dd6c596ea645fd132206ad5f55cc1241e3c5112ce74c8b5db6387fe00ba206b`.

## Comparaison

| run | durée rel. | crash | flips cumulés | frame wgpu max |
|---|---|---|---|---|
| v3 (`v3-world.log`, 512 675 o) | 57,87 s | signal 11 à **57,080 s**, `blackbox: capture #0: crash` | 1 156 (statut) | 11 |
| v3+cache (`v3-cache-world.log`) | 46,39 s | signal 11 à **42,113 s**, `blackbox: capture #0: crash` | 1 330 (statut) | 13 |
| loadfix seul (`loadfix-world.log`, 1 379 180 o) | 200,02 s | aucun | 2 451 (sondes) | 62 |
| **base76** | **259,98 s** | **aucun** | **2 829** | **84** |

Les deux crashs v3 sont identiques (`_Rb_tree_increment` dans
`wgpu::draw`, thread RSX FIFO). charge + draw combinés seuls passent
le cap des 200 s sans crash, là où v3 seul plantait à 42 s puis 57 s.

## Captures (non noires)

ImageMagick, originaux 1208×673 :

| fichier | heure UTC (offset session) | taille | sha256 (12 car.) | couleurs uniques | moyenne |
|---|---|---|---|---|---|
| `base76-shot.png` | 11:28:30 (~96 s) | 604 455 o | `0db7f6684ae5` | 56 350 | R77,7 G79,7 B77,4 |
| `base76-shot2.png` | 11:28:45 (~111 s) | 496 450 o | `5867f205121c` | 54 894 | R109,3 G123,6 B123,5 |
| `base76-shot3.png` | 11:29:39 (~165 s) | 741 770 o | `466f67d4e7dc` | 74 634 | R90,2 G79,6 B66,6 |
| `loadfix-shot.png` | 11:24:26 | 780 973 o | `8eb360d8ac89` | 59 704 | R86,3 G65,7 B47,3 |

Aucune n'est noire : moyennes 47–124, écarts-types 42–87, dizaines de
milliers de couleurs. `loadfix-shot.png` sha256
`8eb360d8ac895c8d09c6755aad8ef67d88accb4f1ba3a050014c172e0d6cde58`.

Copies réduites jointes (640×357, JPEG q75) :
`base76-before-ly-640.jpg` (22 933 o,
`771c93c1190c…`, = `base76-shot2.png`) et `base76-after-ly-640.jpg`
(33 211 o, `51d648e30bf4…`, = `base76-shot3.png`).

## CJ a-t-il bougé après `ly-@120:60` ?

Oui. `ly-` injecté à 120,0 s (log). Avant (shot2, ~111 s) : CJ en
gros plan face caméra, bras levé, policiers de chaque côté, enseigne
« LIQUOR MART ». Après (shot3, ~165 s) : plan rue différent —
LSPD au centre, « ATTICA BAR », CJ n'est plus en gros plan et les
sous-titres ont changé (« Nothing. I live in Liberty City now… »).
Différence mesurée `compare -metric AE` : toutes les paires
avant/après diffèrent sur >95 % des pixels (RMSE ≈0,30–0,32) —
la caméra a bougé, ce n'est pas une image figée. Aucun run base76 ne
tournant plus au moment du contrôle (2026-12-12T11:32:39Z,
`xwininfo` : aucune fenêtre de jeu), aucune capture « maintenant »
n'a été prise ; les heures ci-dessus sont celles des fichiers.

## Conclusion

La combinaison `perf/base76` (`14cb550a`) atteint le monde ouvert
sous Linux (RADV wgpu) et y reste 260 s sans aucun crash, avec
2 829 flips, frame wgpu 84 et deux frames capturées >1000 draws —
conforme aux critères (>2000 flips, >60 frames, ≥1000 draws,
session >200 s, captures non noires).
