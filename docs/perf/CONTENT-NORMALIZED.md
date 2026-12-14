# CONTENT-NORMALIZED — comparer à contenu égal

> **Corrigé le 14/12 — voir `CANON.md`.** Tableau produit par l'outil **antérieur** à `a9c133c5` (sélection par fenêtres de 8 images) : ses p50 « en bande » (40,8 / 37,0 / 41,7 / 38,5 / 40,5 / 43,1) sont **invalides** comme bande. Les p50 bruts restent valides ; utiliser `CONTENT-NORMALIZED-V2`.

`scripts/xbox-verdict.py` normalise par le contenu (`METHODE-MESURE.md`). À DLL
identique, `gta_walk` visite 8 lieux en 12 runs : le p50 brut compare des décors.

- **`--content-band LOW-HIGH`** (défaut `950-1150`, `off`) : cumul
  `drawprof2 … per draw, N draws` interpolé aux `submit(frame)`, fenêtres de
  8 images (une image seule n'a pas de `draws` fiable).
  p50/p95/≥50/min/≥60/min sur les seules fenêtres en bande ; débits ramenés au
  temps passé sur ces images.
- **Coût par draw** : médiane des `chunk`, ms/400 draws.
- **`--selftest`** : même code, 1 000 vs 1 450 draws → p50 brut 20,0/25,4 ms,
  bande 20,0/20,0, coût 8,0, `rc=0`.

## Avant / après (180 dernières s)

| run | build | draws/img | % gardé | p50 ms | p95 ms | ≥50/min | ≥60/min | ms/400 | µs/draw |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| base A | `76ae9448` | 1 124 | 57,9 | 41,4 → **40,8** | 50,7 → 47,2 | 78,0 → 38,3 | 29,3 → 11,8 | 8,0 | 20,0 |
| base B | `f882bc03` | 1 512 | 11,1 | 48,9 → **43,1** | 59,7 → 49,5 | 520,8 → 55,3 | 56,0 → 10,4 | 7,0 | 17,5 |
| `stackop` | `stackop-2600` | 1 146 | 52,2 | 38,3 → **37,0** | 44,7 → 42,6 | 19,0 → 10,0 | 10,0 → 2,7 | 7,5 | 18,8 |
| `drawfast` | `5f88d226` | 1 192 | 19,5 | 42,6 → **41,7** | 48,2 → 46,7 | 29,3 → 15,8 | 5,0 → 5,3 | 8,0 | 20,0 |
| `ffifast` | `ff21b89e` | 1 289 | 20,6 | 44,9 → **38,5** | 56,0 → 45,4 | 286,0 → 20,9 | 25,3 → 7,6 | 7,3 | 18,2 |
| `audiooff` | `ea91273a` | 1 060 | 91,3 | 40,6 → **40,5** | 47,2 → 47,1 | 29,3 → 26,4 | 6,0 → 3,3 | 8,6 | 21,5 |

**Lecture.** Le p50 brut mesurait la scène : `base B` (11 % retenu) perd 5,8 ms,
`ffifast` 6,4 ms. Le coût par draw ne suit pas le p50 : `base B` 17,5 µs bat
`base A` 20,0 µs malgré un p50 brut 7,5 ms pire ; `audiooff` 21,5 µs, le plus
cher, est à 40,5 ms. Bande 900-1200 ou 3→20 images : p50 bouge ≤ 1,7 ms.
