# Xbox — où partent les 44 ms d'une image de GTA

Source : journaux console `run2-ref/ps3base.log` (référence `c36ba73b`) et
`run-base76/ps3base.log` (combinaison), fenêtre de marche de 60 s
(112,8–169,8 s pour la référence, 86,5–148,5 s pour base76). Chiffres vérifiés
ligne à ligne (horodatages cités dans l'audit) ; aucune optimisation n'est
proposée ici, seul le découpage mesuré.

## Référence `c36ba73b` — 26,09 fps, 38,3 ms/image

| étage | mesure | part |
|---|---|---|
| Thread RSX **occupé** (FIFO busy 79,5 %) | **30,5 ms** | 80 % |
| dont `draw()` complet | **23,5 ms** médian (20,9–25,7, n=25) | 61 % |
| dont `before mirror` | 6 µs/draw × ~1 041 = **6,2 ms** | 16 % |
| dont **mirror wgpu** | 16–17 µs/draw × ~1 041 = **16,7–17,7 ms** | **44 %** |
| dont autres traitements RSX | ~7,0 ms (30,5 − 23,5) | 18 % |
| Thread RSX **inactif** (idle 20,5 %) | **7,9 ms** (attente de travail/flip) | 21 % |
| présentation / fence / submit | **0,00 ms** (`renderer per frame`, `present 0.0`, `fence 0.0`) | 0 % |
| vblank | 2,17–2,54 vblanks/flip, 16,68 ms | flip quantifié |

Les `slowframe` (29 dans la fenêtre) ont un gap médian de 53,7 ms, un `draw`
médian de 23,6 ms et 938 à 1 161 draws. Le mirror est stable à 16–17 µs/draw
(14 en fin de course quand les draws se raréfient).

## `base76` — 22,5 fps, 44,4 ms/image

| étage | mesure |
|---|---|
| Thread RSX `draw()` | **26,2 ms** médian (20,8–35,0) |
| `before mirror` | **9 µs/draw** (+3 µs vs référence) |
| mirror | **16 µs/draw** (inchangé ; médiane 16, 14 en fin de course) |
| draws/frame | 883–1 560, médiane **1 497** |
| FIFO busy | 71 % |
| slowframes (>50 ms, fenêtre) | **231** (réf. 29 ; max 123 ms) |

Le mirror Xbox n'a pas bougé (14–16 vs 16–18) ; le `before mirror` a régressé de
3 µs/draw (~3 ms/image), les draws/frame passent de 1 080 à 1 255 et les
slowframes de 29 à 231 : c'est cette accumulation qui fait perdre 4 fps. Le gain VM
(present/submit 10–19 → 0,25 µs) ne se transpose pas : sur Xbox `present`
valait déjà 0,00 ms.

## Chemin critique et cible

1. **Chemin critique : thread RSX, occupé 30,5 ms sur 38,3 (80 %)** ; à
   l'intérieur, **le mirror wgpu pèse 16,7–17,7 ms (44 %)**, le `before mirror`
   6,2 ms (16 %), les autres traitements RSX ~7,0 ms (18 %) ; le thread est
   inactif 7,9 ms (21 %) en attente de travail/flip.
2. La trame est donc **renderer-bound**, pas limitée par le PPU/SPU : le guest
   tourne en parallèle et le RSX attend 7,9 ms. Le flip est quantifié par le
   vblank (2,2–2,5 × 16,68 ms = 38,3 ms).
3. **Prochaine cible** : les 16 µs/draw du mirror sur Xbox (appels wgpu/D3D12
   par draw), et le `before mirror` qui a regressé de 3 µs/draw ; pas le
   submit/present.

## Ce qui n'est pas dans les journaux

Le temps PPU calcul vs attente et l'occupation SPU ne sont pas loggés (le
`CPU 295 %` vient de l'overlay, pas du journal) ; ils ne sont pas nécessaires
pour nommer le chemin critique puisque le RSX est occupé 80 % et attend 21 %.
Une session console unique avec une DLL de sonde (`frameprof.csv` : PPU
compute/usleep/flipwait/LV2, SPU busy/idle, RSX before/mirror/submit) reste
possible pour confirmer la marge, sans changer le rendu ; `c36ba73b` reste sur
`gta-unif` (md5 `c36ba73bee…`, 69 076 418 o).
