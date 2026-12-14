# SYNTHESE-NUIT — 13/12, `gta_walk`, 180 s

> **Corrigé le 14/12 — voir `CANON.md`.** `opt3b` vaut **39,2 brut / 37,7 en bande** (`REGISTRE`) ; le 39,1 cité ici est le relevé de `PPUREG2-RESULT`. Les p50 de ce tableau sont des **bruts** : aucun ne se compare à un 36,6/39,7 « en bande ».

| levier | p50 (ms) | ≥50/min | ≥60/min | confiance |
|---|---:|---:|---:|---|
| base vanilla `76ae9448` | 41,4 | 78,0 | 29,3 | référence appariée |
| `audiooff` `ea91273a` | 40,6 | 29,3 | 6,0 | queue : moyenne (1 paire) |
| `audiofast` `047ee618` | 43,0 | 49,0 | 14,7 | faible (1 run, 64 ms de latence) |
| `hostprio` `523aa5cf` | 47,1 | 312,7 | 17,3 | forte : la médiane empire |
| `hostprio`+`O3` | 40,5 | 26,0 | 9,0 | non interprétable (2 changements) |
| #270 `audiooff`+priorité | 37,5 | 13,7 | 5,3 | non interprétable (2 changements) |
| `-O3` (`opt3b`) | 39,1 | 21,0 | 11,0 | moyenne : médiane seule |
| GPR (`ppureg2`) | 38,7 | 22,7 | 9,3 | faible : recouvre `-O3` |
| `encperf` | — | — | — | non mesuré |

Note : `-O3`/GPR mesurés contre 42,6, pas 41,4.

**Démontré.** L'audio porte la queue : son coupé, ≥60 passe de 29,3 à 6,0/min et ≥50 de 78 à 29,3, à médiane quasi égale (40,6 contre 41,4). `-O3` ne gagne que la médiane (−3,5 ms, 42,6→39,1) et laisse ≥60 à 11/min. La priorité hôte est neutre à négative : +5,7 ms de médiane et 312,7 ≥50/min ; elle sort de la base.

**Indéterminé.** Un run par bras : `audiofast` (14,7 ≥60/min, mais 64 ms de latence, corrigée par `audiofast2`, non mesuré), l'additivité GPR (`stackop`), `encperf`. Sur un même build, p50 va de 39,0 à 46,2 ms et ≥50/min de 34 à 226 : un run seul ne prouve rien ; 9–16 runs/bras pour 3 ms, ≥3 appariés ABAB pour un signe.

**Chemin le plus court.** Pour <5 ≥50/min il faut −9,3 (×0,77) à −14,9 ms de médiane. 79,5 % de la queue ≥50 est le corps 50–60 ms : il faut décaler chaque image, pas éteindre des stalls. Le poste est l'enregistrement des draws : 24–30 µs × ~1 100 = 26–33 ms. Les leviers fidèles valent 3,5 ms (`-O3`), 1,7–2,8 (encperf, non mesuré), peut-être 3,9 (GPR, recouvrant) : ~6 ms réalistes.

**Hors d'atteinte sans changer le rendu.** Les 9–15 ms ne sortiront pas des leviers actuels. Il faut retirer ~22 % des draws (≈5,5 ms, image qui change) ou changer l'architecture. Choix de Maxime, pas un réglage.

| poste image identique | gain | état |
|---|---:|---|
| enregistrement des draws | coût 26–33 ms | 24–30 µs/draw ; seul gros poste |
| `-O3` | 3,5 ms | mesuré, pics inchangés |
| GPR en locaux | 3,9 ms | mesuré, recouvrant |
| `encperf` | 1,7–2,8 ms | non mesuré |
| `audiofast` | 0,8 ms, 23 pics/min | 1 run, 64 ms à corriger |
| **requis** | **9,3–14,9 ms** | **non couvert** |
