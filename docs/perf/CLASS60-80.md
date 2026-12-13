# CLASS60-80 — deux vblanks perdues, rien de chargé

`hostprio-3000` (#270, `hp-270.log`), 180 dernières secondes (203,4–383,4 s), image = intervalle `wgpu: submit(frame): enter` ; 14 images en 60–80 ms sur 41 ≥50 ms.

**Verdict : (a), pas (b).** Même mécanisme que 50–60, une vblank de plus. Aucun chargement : `shader`/`pipeline`/`stall`/`texmiss`/`spu` = 0 dans les 14, `fs: open` et `.obb` = 0, `uploads` = 0 sauf une, `tex` 0,2 ms, mêmes vp/fp ; `usleep` à densité égale au témoin (2 350 vs 2 348 /100 s).

Le temps perdu est réel : les voisines restent à 35–38 ms ; `prev+cur+next` = 148,0 ms contre 112,4 au témoin, soit **+35,6 ms ≈ 2 vblanks** (50–60 : 131,0, +18,6 ≈ 1). Le silence du rendu (29,1 vs 18,2) porte l'écart ; `draw` reste à 24,2 ms pour 910 draws. Deux sous-groupes : 4 images à 3,6 vb (60,3–64,0), 10 à 4,4–4,8 vb (73–80) sans `slowframe`.

Réparties sur la fenêtre (209,8–330,1 s), en grappes mêlées aux 50–60. **Mesure suivante** : `frames.bin` par image, puis horodater `end_pass`/`encoderFinish`/`stageu_flush`, où tombe le silence.

## Les 14 images

| t (s) | période | vb | draw | draws | chunk | silence | marqueurs |
|---|---|---|---|---|---|---|---|
| 209,77 | 73,6 | 4,41 | — | — | 8,7 | 32,6 | usleep |
| 224,35 | 79,8 | 4,79 | — | — | 8,6 | 38,6 | usleep |
| 227,58 | 60,8 | 3,64 | 24,5 | 906 | 0,0 | 28,5 | usleep |
| 238,86 | 74,3 | 4,45 | — | — | 12,9 | 24,3 | usleep |
| 240,08 | 73,3 | 4,40 | — | — | 14,7 | 18,4 | usleep |
| 242,24 | 60,3 | 3,61 | 24,1 | 901 | 0,0 | 41,5 | usleep |
| 250,12 | 75,8 | 4,54 | — | — | 14,6 | 18,7 | usleep |
| 280,33 | 60,8 | 3,65 | 33,6 | 952 | 0,0 | 31,2 | usleep, uploads 8 |
| 280,60 | 79,8 | 4,79 | — | — | 8,2 | 38,5 | usleep |
| 285,80 | 64,0 | 3,84 | 19,8 | 915 | 9,8 | 28,6 | usleep |
| 289,94 | 60,4 | 3,62 | 20,8 | 954 | 28,0 | 22,4 | usleep |
| 304,75 | 76,4 | 4,58 | — | — | 11,4 | 29,5 | usleep |
| 308,53 | 78,9 | 4,73 | — | — | 7,2 | 27,6 | usleep |
| 330,08 | 60,6 | 3,63 | 24,4 | 904 | 41,0 | 30,8 | usleep |

`chunk` = somme des `wgpu: chunk` (1 sur 4) ; `silence` = plus long blanc du 21496 ; `—` = pas de `slowframe`.

## Références de classe

| mesure (médiane) | 50–60 (25) | 60–80 (14) | témoin 30–45 (50) |
|---|---|---|---|
| période | 56,0 | 73,5 | 37,4 |
| vblanks | 3,36 | 4,41 | 2,24 |
| prev+cur+next | 131,0 | 148,0 | 112,4 |
| draw / draws | 22,2 / 906 | 24,2 / 910 | — |
| silence rendu | 29,8 | 29,1 | 18,2 |
| shader, pipeline, stall | 0 | 0 | 0 |
