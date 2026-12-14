# CONTENT NORMALIZED V2 — sélection par image

> **Corrigé le 14/12 — voir `CANON.md`.** « base A » y désigne `gta-76ae9448` (lift 63,6 Mo) ; la base appareillable des variantes est `gta-d2bac1f3` (39,5 en bande, lift 72,0 Mo).

**Le tableau initial de BILAN-0030 était invalide** : la bande 950–1 150 portait
sur la moyenne de 8 intervalles — 900/1 300 alternés donnaient 1 100, donc tout
était retenu alors qu'aucune ne l'était. Corrigé (`scripts/xbox-verdict.py`,
39 cas de test) ; BILAN-0030 porte désormais ce tableau-ci.

`draws_i = cum(t_i) − cum(t_{i−1})`, courbe `drawprof2` interpolée à chaque
`submit(frame)` ; p50, p95 et ≥50/≥60 par minute sur les seules images
retenues. Un seul `ps3base.log` par run ; `newest_artifact` retient le plus
récent.

| run | draws/img | % img | p50 brut | p50 bande | ≥50/min | ≥60/min | ms/400 |
|---|---:|---:|---:|---:|---:|---:|---:|
| base A | 1 130 | 49,2 | 41,4 | **40,1** | 28,9 | 7,1 | 8,0 |
| base B | 1 460 | 11,4 | 48,9 | **42,2** | 17,2 | 3,4 | 7,0 |
| stackop | 1 145 | 47,1 | 38,3 | **36,6** | 4,5 | 2,2 | 7,5 |
| stackop repl1 | 1 253 | 19,8 | 43,4 | **38,3** | 9,6 | 3,8 | 7,1 |
| drawfast | 1 189 | 28,5 | 42,6 | **40,7** | 19,5 | 3,7 | 8,0 |
| ffifast | 1 285 | 19,6 | 44,9 | **38,4** | 10,0 | 2,0 | 7,3 |
| audiooff | 1 067 | 68,2 | 40,6 | **39,7** | 12,5 | 0,5 | 8,6 |

Classement inchangé : `stackop` 36,6 < repl1 38,3 ≈ `ffifast` 38,4 < `audiooff`
39,7 < base A 40,1 < `drawfast` 40,7 < base B 42,2 ; tout baisse de 0,1 à 1,0 ms ;
repl1 dépasse `ffifast` de 0,1 ms. Aucun levier prouvé : base A/B, même
build, diffèrent de 2,1 ms.

**Rétention minimale : 20 %** ; en dessous, l'échantillon est trop petit : base B 11,4 %, `ffifast` 19,6 %, repl1 19,8 %. Les colonnes ≥50/≥60
exigent ≥30 événements : seuls base A (41) et `audiooff` (25) s'en approchent,
≥60 en a 1 à 10 partout. Rien n'approche −9,3/−14,9 ms.
