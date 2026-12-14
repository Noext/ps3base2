# RÉANALYSE ARCHIVES — 38 runs `gta_walk` xbox

> **Corrigé le 14/12 — voir `CANON.md`.** Recalcul à `2721daa6`, **antérieur** à `a9c133c5` : les p50 « bande » (37,0 / 38,9 / 38,3 / 38,5 / 38,6 / 40,1 / 40,8 / 43,1) sont **invalides** comme bande. Valeurs post-fix : `stackop` 36,6, repl1 38,3, `opt3b` 37,7, `ffifast` 38,4, `ppureg2` 37,9, base A 39,5, `76ae` 40,1, base B 42,2.

`xbox-verdict.py --content-band 950-1150` (2721daa6), 180 s, coût par `chunk` : 38 runs
`done`, 30 builds. p50 brut écarté (contenu 848–1 512 draws/image).

Bruit même code : Δp50 1,9–3,0 ms (base A/B 3,0 ; opt3/opt3b 2,2 ; stackop/réplique 1,9 ;
mêmes binaires 0,7–0,8), Δcoût 0,15–0,40 ms/400 (sauf mirror 178, 62 s → 10,70).

p50 bande : stackop 37,0 (réplique 38,9), opt3b 38,3, ffifast 38,5, ppureg2 38,6 ; base A
40,1, vanilla `76ae9448` 40,8, base B 43,1. Rien ne franchit 3 ms ; stackop (deux runs)
moyenne 38,0.

Coût/draw : 7,0–8,4 partout (vanilla 7,0–8,0), hostprio 11,1. Le coût ne bouge pas : le p50
varie côté hôte.

Pièges : hostprio (17 % retenu, 909 draws/image, 31 s), ffifast (21 %, 31 s), stackop
réplique (17 %) portent sur peu d'images ; `plafond`, `fphost`, `censuson2`, `audioopt`,
`memmove` sans run ; « hostprio » d'`ETAT-MINUIT` = `gta-523aa5cf`, pas `hostprio-3000` ;
`76ae9448` `.text` ≠ base A/B ; base A contaminée (p95 65,9).

**Aucun levier hors bruit.** Seule voie : 3 runs/bras, même créneau.

| build | rôle | n | p50 bande (ms) | ms/400 | retenu % | draws/img | ≥50/min | ≥60/min |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| `stackop-2600` | stackop | 1 | 37,0 | 7,50 | 52 | 1146 | 10,0 | 2,7 |
| `gta-40f20841` | stackop répl1 | 1 | 38,9 | 7,10 | 17 | 1266 | 13,4 | 6,7 |
| `hostprio-3000` | hostprio | 1 | 38,2 | 11,10 | 17 | 909 | 27,0 | 17,3 |
| `opt3b-2200` | opt3b (-O3) | 1 | 38,3 | 7,75 | 66 | 1110 | 13,9 | 6,2 |
| `gta-ff21b89e` | ffifast | 1 | 38,5 | 7,30 | 21 | 1289 | 20,9 | 7,6 |
| `ppureg2-2400` | ppureg2 | 1 | 38,6 | 8,40 | 95 | 1084 | 16,6 | 4,2 |
| `opt3-2100` | opt3 (-O3) | 1 | 40,5 | 7,90 | 90 | 1067 | 13,0 | 5,2 |
| `gta-d2bac1f3` | base A (vanilla) | 1 | 40,1 | 7,20 | 46 | 1157 | 349,3 | 149,2 |
| `gta-76ae9448` | vanilla 76ae | 1 | 40,8 | 8,00 | 58 | 1124 | 38,3 | 11,8 |
| `gta-f882bc03` | base B (vanilla) | 1 | 43,1 | 7,00 | 11 | 1512 | 55,3 | 10,4 |
| `gta-ea91273a` | audiooff | 1 | 40,5 | 8,60 | 91 | 1060 | 26,4 | 3,3 |
| `gta-f8838a4e` | audiofast2 | 1 | 41,0 | 7,50 | 48 | 1157 | 20,0 | 5,2 |
| `gta-5f88d226` | drawfast | 1 | 41,7 | 8,00 | 20 | 1192 | 15,8 | 5,3 |
| `gta-1f2a1d7b` | audioprio | 1 | 41,2 | 7,80 | 36 | 1188 | 17,6 | 3,9 |
| `gta-047ee618` | audiofast | 1 | 42,1 | 8,20 | 66 | 1100 | 29,9 | 7,7 |
| `frameprobe-2900` | frameprobe | 1 | 40,5 | 7,30 | 34 | 1211 | 21,0 | 8,4 |
| `mirror-vb2-0902` | bruit : ×4 même binaire | 4 | 40,7 [40,3–41,1] | 7,88 [5,90–10,70] | 38 | 1206 | 24,4 | 10,6 |
| `frames-hist-0838` | bruit : ×2 même binaire | 2 | 40,5 [40,1–40,8] | 7,95 [7,80–8,10] | 43 | 1100 | 31,2 | 12,6 |
