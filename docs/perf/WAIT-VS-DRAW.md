# WAIT-VS-DRAW

Session `framebudget-hist-0117` (manche B, 4 173 images). Moyennes ms draw/wait/submit/total.

| vb | n | draw | wait | submit | total |
|---:|---:|---:|---:|---:|---:|
| 0 | 283 | 0,5 | 10,5 | — | 11,1 |
| 1 | 689 | 1,9 | 15,6 | — | 17,6 |
| 2 | 2 054 | 13,8 | 20,2 | — | 34,4 |
| 3 | 762 | 21,5 | 21,0 | 0,58 | 43,1 |
| 4 | 226 | 22,8 | 43,3 | — | 66,7 |
| 5 | 105 | 25,8 | 52,7 | — | 79,1 |
| 6–8 | 28 | 18–45 | 57–118 | — | 96–136 |

**3 vb (762, 18 %) : draw.** 13,8→21,5 ms ; wait ~21 ms inchangée (cadence).

**≥4 vb (359, 8,6 %) : stalls d'attente.** Wait 43–118 ms.

**Submit négligeable** : 0,1–0,8 ms.

**Seuil critique.** À 2 vb : 34,4 ms > 33,4 ms ; 2 vblanks valent 33,37 ms. « 100 % ≤33,4 ms » est donc limite même sans défaut. Proposition mesurable : « 0 image ≥3 vb » ou « ≤2 vb + X ms ».

**Leviers.** 3 vb : unifone/texmemo2/pipecache. ≥4 vb : fifoprio/fifospin/gridanchor/timeres/presentmode. Prioritaire en nombre : draw (762 vs 359).
