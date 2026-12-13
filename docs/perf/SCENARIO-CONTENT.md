# SCENARIO-CONTENT — `gta_walk` ne rejoue pas la même scène

**Non comparables.** Douze journaux (13/12). Départ commun (captures t=0 identiques, minicarte ≤ 13/255), puis divergence avant 30 s : à t=120 s, 8 lieux distincts pour 12 runs. Même DLL (`mirror-vb2` ×4) : `179`/`183` au même endroit, `177`/`178` chacun ailleurs ; `draws/image` 848→1 471 (×1,7), textures 694→1 571 (×2,3), durées 276→526 s, horloge jeu 09:10/09:21/09:22.

Le vocabulaire de pipelines ne voit rien : Jaccard vp·fp 0,86–0,97 intra-build, 0,76–1,00 inter. Seule la position (minicarte) discrimine. Pas de durée fixe : `vpad` identique (sept appuis, `ly-` 62 s) relu toutes les 12,25 s, mais 7–9 relectures et 276–526 s.

**Écart inter / intra** sur `draws/image` : intra σ = 200 (CV 19,5 %), inter σ = 56 (CV 5,4 %) — **3,6×**. La dispersion inter-builds est du bruit de contenu : les 1 469 draws de `ffifast` expliquent son p50, pas son code. Le `draws/image` tiré des `slowframe` est biaisé (941→1 747 sur un même build).

**Normalisation.** Comparer le coût par draw (`chunk` 400 draws : 18–20 µs partout) ou le p50 restreint aux images appariées (bande 950–1 150 draws/image) ; ≥3 runs/bras, durée ±10 %, porte de contenu : minicarte MAE < 20 aux offsets communs.

| run | build | journal (s) | textures | draws/image | paires vp·fp | même lieu que |
|---|---|---:|---:|---:|---:|---|
| `177` | `mirror-vb2` | 526 | 1 571 | 1 471 | 71 | seul |
| `178` | `mirror-vb2` | 276 | 1 061 | 848 | 66 | seul |
| `179` | `mirror-vb2` | 276 | 694 | 954 | 63 | `179·183·189·A·B` |
| `183` | `mirror-vb2` | 288 | 1 165 | 942 | 61 | `179·183·189·A·B` |
| `189` | `frames-vb2` | 274 | 728 | 960 | 61 | `179·183·189·A·B` |
| `196` | `frames-vb2` | 277 | 1 133 | 917 | 74 | seul |
| `302` | base 21:03 | 401 | 1 053 | 1 010 | 63 | seul |
| `310` | `stackop-2600` | 402 | 1 263 | 1 008 | 68 | seul |
| `318` | `drawfast` | 382 | 1 133 | 1 030 | 61 | seul |
| `321` | `ffifast` | 406 | 1 624 | 1 109 | 73 | seul |
| `323` | base A | 402 | 1 179 | 1 036 | 60 | `179·183·189·A·B` |
| `324` | base B | 383 | 1 135 | 1 060 | 68 | `179·183·189·A·B` |
