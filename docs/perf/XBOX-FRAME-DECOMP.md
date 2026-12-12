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

**Quantification par vblanks.** La référence tient le palier **2 vblanks** :
92 % des trames à 2 vb, 8 % à 3, p50 38,0 ms, p99 49,8 ms, coût par draw
22,7 µs. Le palier passe à 3 vblanks (49,2 ms) dès que `draw` dépasse
**~26,5 ms**.

## `base76` — 22,5 fps, 44,4 ms/image

| étage | mesure |
|---|---|
| Thread RSX `draw()` | **26,2 ms** médian (20,8–35,0) |
| `before mirror` | **9 µs/draw** (+3 µs vs référence) |
| mirror | **16 µs/draw** (inchangé ; médiane 16, 14 en fin de course) |
| draws/frame | 883–1 560, médiane **1 497** |
| FIFO busy | 71 % |
| slowframes (>50 ms, fenêtre) | **231** (réf. 29 ; max 123 ms) |
| trames à 2 / 3 / ≥4 vblanks | **31 / 68 / 1 %** (réf. 92 / 8 / 0) |
| coût par draw | 22,2 µs (réf. 22,7 : identique) |

Le mirror Xbox n'a pas bougé (14–16 vs 16–18) et le coût par draw est identique
(22,2 vs 22,7 µs) ; ce sont **les draws/frame (1 037 → 1 203, +16 %)** qui
portent le `draw` de 23,5 à 26,2 ms et font franchir la falaise des 26,5 ms :
68 % des trames passent à 3 vblanks. Décomposition de l'écart de 6,07 ms :
**+3,24 ms de draw (53 %) + 2,83 ms de vblank (47 %)**. Le gain VM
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

**Modèle et marge.** Le temps de trame suit
`frame = ceil((draw + 6,3) / 16,68) × 16,68` (MAE 0,38 vblank sur 64 fenêtres).
Le seuil 2→3 vblanks est à **26,5–27,0 ms de draw** : la référence a 4,3 ms de
marge, `base76` seulement 1,6 ms (47 % de ses fenêtres ≥ 2,5 vb). Pour sécuriser
30 fps il faut `draw < 26,5 ms` ; pour atteindre 60 fps (1 vblank) il faut
`draw ≤ 10,3 ms`, soit **−12,4 ms sur la référence et −15,1 ms sur base76
(−59 %)**. Le gain à viser est de cet ordre, pas de 3 ms : le mirror (16,7 ms à
lui seul) est la cible.

## Ce qui n'est pas dans les journaux

Le temps PPU calcul vs attente et l'occupation SPU ne sont pas loggés (le
`CPU 295 %` vient de l'overlay, pas du journal) ; ils ne sont pas nécessaires
pour nommer le chemin critique puisque le RSX est occupé 80 % et attend 21 %.
Une session console unique avec une DLL de sonde (`frameprof.csv` : PPU
compute/usleep/flipwait/LV2, SPU busy/idle, RSX before/mirror/submit) reste
possible pour confirmer la marge, sans changer le rendu ; `c36ba73b` reste sur
`gta-unif` (md5 `c36ba73bee…`, 69 076 418 o).
