# DRAWSAVING-SIM — simulation sur données réelles (analyse, aucun run)

`scripts/xbox-drawsaving-sim.py` : `gap−k` uniforme et
`gap−k·draws/draws_méd` proportionnel, k=0..10 ms/0,5, sur A1
`20261213-0016` (`frames-hist-2155`, `ly-`, n=1324, draws/img moy
1086, méd 1049). Aucune session `frames-hist-2332` : candidat seul,
non mesuré.

| k ms | ≤33,4 % uni/prop | ≥50 uni/prop | max uni | p99.9 uni/prop |
|---:|---:|---:|---:|---:|
| 0,0 | 5,4 / 5,4 | 119 / 119 | 580,8 | 172,4 / 172,4 |
| 2,5 | 16,7 / 16,8 | 94 / 94 | 578,3 | 169,9 / 169,4 |
| 5,0 | 32,4 / 31,5 | 80 / 76 | 575,8 | 167,4 / 166,4 |
| 7,5 | 49,0 / 49,2 | 65 / 64 | 573,3 | 164,9 / 163,4 |
| 10,0 | 65,1 / 66,9 | 61 / 61 | 570,8 | 162,4 / 160,4 |

k requis exacts uni/prop : (a) 0 ≥50 ms : **530,8 / 440,5** ;
(b) 100 % ≤33,4 ms : **547,4 / 454,3** ; (c) p99.9<50 : **122,4 / 103,0 ms**.
Proportionnel peu utile (≥50 ms : 1205 draws moy, +11 %) : ni l'ordre ni le verdict ne changent.

Leviers (`SPIKE-MARGIN`, borne×1086) : `finishgate` 7,23 ms → 47,1 %,
67 ≥50, p99.9 165,2 ; `unifone` 2,50 → 16,7 %, 94 ; `texmemo2` 1,28 →
10,1 %, 103 ; `bindmemo` 0,39 → 6,5 %, 112 ; cumul 10,50 µs/draw
(11,40 ms) → 73,1 %, 59 ≥50, p99.9 161,0.

**Verdict : la pile ne suffit pas, d'un ordre de grandeur.**
Le déficit médian (+7,67 ms = 7,1 µs/draw) est à portée du cumul, pas
les seuils : (c) exige 113 µs/draw (×10,7), (a)/(b) 489–504 (×47–48).
À 11,4 ms il reste 59 ≥50 ms : la queue survit à l'additivité parfaite.
Il faut un levier queue (pipelines/`precreate`, résiduel `gap−draw`).
