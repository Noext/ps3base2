# ÉTAT MINUIT — 14/12, 00 h 30

**Critère** `gta_walk` 3 min, 180 dernières s : p50 ≤ 39 ms, < 5 images ≥ 50 ms/min,
0 ≥ 60 ms, `device_lost=0`. Chiffres : `scripts/xbox-verdict.py` (intervalles
`submit(frame): enter`, OSD tesseract).

| heure UTC | run | build | p50 | ≥50/min | ≥60/min | max | OSD fps/min/avg/max |
|---|---|---:|---:|---:|---:|---:|---|
| 20:36 | `hostprio` | `gta-523aa5cf` | 47,1 | 312,7 | 17,3 | 135,3 | 22/34/46/72 |
| 21:07 | base vanilla | `gta-76ae9448` | 41,4 | 78,0 | 29,3 | 110,3 | 27/34/38/71 |
| 21:07 | `audiooff` | `gta-ea91273a` | 40,6 | 29,3 | 6,0 | 80,5 | 24/34/40/73 |
| 21:28 | `audiofast` | `047ee618` | 43,0 | 49,0 | 14,7 | 120,8 | 23/35/42/72 |
| 21:28 | `audioprio` | `1f2a1d7b` | 43,3 | 84,0 | 12,0 | 105,1 | 23/34/43/72 |
| 21:28 | `stackop` | `stackop-2600` | **38,3** | 19,0 | 10,0 | 312,2 | 28/34/39/76 |
| 21:58 | `audiofast2` | `f8838a4e` | 42,1 | 152,7 | 89,7 | 115,0 | 19/34/53/81 |
| 22:09 | `drawfast` | `gta-5f88d226` | 42,6 | 29,3 | 5,0 | 102,4 | 23/34/43/72 |
| 22:23 | `ffifast` | `gta-ff21b89e` | 44,9 | 286,0 | 25,3 | 742,8 | 18/34/55/107 |
| 22:36 | base A | `gta-d2bac1f3` | 43,7 | 380,5 | 249,4 | 161,7 | 24/34/46/76 |
| 22:49 | base B | `gta-f882bc03` | en cours | — | — | — | — |

Base A chevauche deux `lego` abandonnés ; le pic `ffifast` est un pipeline.

## Démontré

`audiooff` coupe la queue (≥50 29,3 vs 78,0 ; ≥60 6,0 vs 29,3) mais coupe le son : non
fidèle.

`drawfast` (1 submit/image, ≈7 ms de `chunkpost` retirés) : p50 42,6 vs 41,4 (+1,2 ms, dans
le bruit), ≥60 5,0 vs 29,3, ≥50 29,3 vs 78,0 — la classe 60–80 tombe, pas la médiane :
`chunkpost` hors chemin critique.

23 µs/draw (`before` 7 + `mirror` 16) dont 3,8 µs de copies (memcpy 2,1 + WriteBuffer
1,7) : le coût est le FFI (4,14 appels × ≈2,9 µs), pas la copie.

Top 30 PPU 46,1 % : memmove 6,7 % (2,7 ms), anneau RAGE 5,5 % (3,3+2,2).

## Rejeté

`audiofast2` 42,1/152,7/89,7 (`Pacer` saute des blocs) ; `hostprio` 47,1/312,7/17,3 ;
`mirrorlite` 0 ms.

## En file ou en build

`memmove` `gta-2dc2ca3f` (file n°4) ; `ringfast` `gta-1d820cf7`/`gta-a0af9756` (staged,
−1,4 ms) ; `stackop` repl1 `gta-40f20841` (file n°2) ; `stackppu`, `stackfull`,
`drawffi` : aucun build-id ni place en file.

## Écart au critère

Meilleur fidèle `stackop` 38,3/19/10 : p50 passe ; il manque 19 → < 5 ≥ 50/min et
10 → 0 ≥ 60/min.

**Risque.** Avec un bruit de ±3,6 ms sur un même build, aucun de ces écarts n'est encore
prouvé en ABAB ; 3 runs par bras minimum.
