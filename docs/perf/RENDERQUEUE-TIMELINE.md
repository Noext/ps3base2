# RenderQueue — timeline par flip (86,9–148,9 s, 1 278 intervalles)

`critpath.bin` CPATH3, 1,7455 GHz. Trame moy. 48,48 ms, méd. 46,52
(p10 36,46, p90 58,40). Usleep par chevauchement.

| ms/trame moy. (p50) | RenderQueue | audiops3 | main/Stream |
|---|---|---|---|
| usleep | 36,08 (34,02) 74% | 39,15 (37,23) 81% | 47,97/47,38 ~99% |
| `0x57268` req.130µs | 34,72 (34,01) 72% | — | — |
| `0x19028` req.30µs | 1,36 (0) 3% | — | — |
| hors-usleep p10/p50/p90 | 9,11/12,39/15,61 | 6,55/8,95/11,64 | 0,37/0,48/0,63 · 0,55/0,80/1,86 |
| appels/trame | 42,7 | 41,5 | 9,5/9,6 |

`0x57268` : 52 861 appels, méd. 960µs (p10 459, p90 1010), overshoot
méd. +830µs — tick hôte ~1 ms, pas la demande. Couverture p10/p50/p90 :
68,8/73,3/79,1%.

**Corrélation/phase.** Σ usleep vs durée : Pearson 0,995, Spearman
0,954. Autocorr. inter-trames ≤0,10 ; durées consécutives 0,25.
Départs uniformes dans la trame ; R vs vblank 0,001, vs 1 ms 0,60 :
cadence propre ~1 ms, non verrouillée. Dérive : phase/trame vs temps
0,63, pente +0,15 ms/s.

**Réveils manqués.** Aucun usleep >16,7 ms (max 2,08) : aucun vblank
perdu *dans* un usleep. Cumul >46 ms : 95 trames (7%).

**Quantification.** 88% des trames finissent pendant un usleep
(dépassement méd. 0,47 ms). Dernier départ : méd. 0,53 ms avant flip ;
dernière fin ≥1 ms avant : 35 trames. **Gain réaliste ≈0,5 ms/trame
médian, ≥1 ms sur ≤35 trames** ; 84 trames à <1 ms sous un seuil vblank.

**Cohérence.** Sites+hors = trame à 0,001 ms près. Hors-usleep =
travail entre appels (méd. 0,34 ms). Seuil `g_sys_min` 20µs
(`critpath.cpp:465`) : fragments ≤20µs invisibles (0,25 ms/trame) —
couverture = borne inférieure. Pic : trame 772 ms.
