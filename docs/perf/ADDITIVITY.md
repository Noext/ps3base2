# ADDITIVITÉ — `-O3` + GPR en locales (14/12, 01 h)

> **Corrigé le 14/12 — voir `CANON.md`.** Ici « base A » = `gta-d2bac1f32b5f` ; `BILAN-0030` appelle « base A » le `76ae` (lift 63,6 Mo, non appareillable). Base A = `d2bac1f3`, base B = `f882bc03`.

`xbox-verdict.py --content-band 950-1150`, commit `a9c133c5`, sélection par image, 180 s de `gta_walk`.

| build (run) | n | draws/img | % gardé | p50 brut | **p50 bande** | ≥50/min | ≥60/min | ms/400 (µs/draw) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| base `gta-76ae94483762` | 4 278 | 1 130 | 49,2 | 41,4 | **40,1** | 28,9 | 7,1 | 8,0 (20,0) |
| base A `gta-d2bac1f32b5f` † | 3 836 | 1 163 | 34,3 | 43,7 | 39,5 | 221,1 | 55,6 | 7,2 (18,0) |
| base B `gta-f882bc03603b` ‡ | 3 620 | 1 460 | 11,4 | 48,9 | 42,2 | 17,2 | 3,4 | 7,0 (17,5) |
| `opt3b-2200` | 4 549 | 1 117 | 54,5 | 39,2 | **37,7** | 3,8 | 1,3 | 7,8 (19,4) |
| `ppureg2-2400` | 4 597 | 1 085 | 71,7 | 38,7 | **37,9** | 3,8 | 0,5 | 8,4 (21,0) |
| `stackop-2600` | 4 642 | 1 145 | 47,1 | 38,3 | **36,6** | 4,5 | 2,2 | 7,5 (18,8) |
| `stackop` repl1 `gta-40f2084188d6` ‡ | 4 116 | 1 253 | 19,8 | 43,4 | 38,3 | 9,6 | 3,8 | 7,1 (17,8) |

† 22:36, chevauché par deux `lego` (221 ≥50/min) : écarté.
‡ rétention < 20 % : non retenu. `memmove` `gta-2dc2ca3fef68` en cours,
`stackppu` `gta-76c510789414` en file : rien à mesurer.

**Calcul.** Base 40,1 ; `-O3` −2,4 ; GPR −2,2 ; somme prédite **35,5**.
`stackop` 36,6 : **+1,1 ms** (3,5 des 4,6 ms réalisés, 24 % recouvrés). La
réplique donne 38,3 (+2,8), mais l'écart entre runs `stackop`
(1,7 ms) dépasse le résidu. Bruit intra-build 1,9–3,0 ms ⇒ IC 95 % ≈
[−2,5 ; +4,7] : **additifs aux erreurs de mesure près**, additivité stricte
non prouvée.

**Pas de troisième effet.** L'arbre `stackop` `6d3a4002` contre `76ae9448` ne
touche que `CMakeLists.txt` (+6/−2 : `-O3`, `-fno-plt`), `codegen.py`
(+15/−7) et `ppureg.py` (+243), plus trois docs.

**Conséquence.** Voie épuisée : 3,5 ms pris, 0 restant. p50 36,6 laisse
**−3,2 ms** jusqu'à 33,4 et **−5,8 à −11,4 ms** pour < 5 ≥50/min : hors de
cette voie.
