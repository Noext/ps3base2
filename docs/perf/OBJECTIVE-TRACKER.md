# OBJECTIVE-TRACKER — distance à l'objectif, toutes archives

Outil : `scripts/xbox-objective-tracker.py` (durable :
`xbox-proof/scripts/`), lecture seule. Découverte `sessions/` +
racine (≤2, signature frames.bin, racines fusionnées).

```sh
xbox-objective-tracker.py [--archives R…] [--reference-load N] [--json]
                          [--cumul-ms F]
```

Par session : date, levier, charge tardive (≥20 s `ly-` ; 2e moitié
signalée si ≤20 s), `% ≥3/≥4 vb` ajustés @1000, `Δdraw` B−A, statut.

Ajustement `brut+pente·(réf−charge)` ; pente LOAD-CURVE = bras A
(charge→% brut), bornée [−0,004 ; 0,40], repli 0,153. Courbe ASCII
(suivi `B`, repli `A` ; `-`=33 %, `=`=5 %).

Budget (dernière exploitable) : pts = ajusté−5 ; draws = pts/pente ;
ms = draws×ms/draw poolé — linéaire optimiste vs `VB-SAVING-SIM`.

Coût par draw (auxiliaire) : `mirrorlite:` (`avg` cumulatif entier,
taux post-init ≥50k draws, jamais le `p50`) puis `drawprof2 mirror`
(même scope, cumulatif /1200 draws), lus dans le log de chaque manche.
Colonne `Δ coût µs/draw (ms/img @réf)` = B−A poolé ; `ms/draw` de
référence = GFRM1 poolé, repli log si GFRM1 absent.

Projection (`--cumul-ms`, défaut 6,2 = pipecache −1,83 + mirror-lite
−4,37, leviers prouvés) : linéaire LOAD-CURVE (`τ=pente/ms_par_draw`,
optimiste, saturation signalée) et `VB-SAVING-SIM` retenu (`k`=cumul,
requis 9,0–15,6 ms pour ≤5 %) → `% ≥3 vb` attendu @référence et reste
à gagner (pts et ms). `0` désactive.

Statuts : `exploitable`, `partiel` (estimée `round(gap/16,667)`, bras
unique), `non exploitable` (frames.bin absent, n<100, charge n/a).
Test : `scripts/test_xbox_objective_tracker.py` (8 cas, dont sessions
réelles mirror-lite-0452 et vslots2-0334).

`mirror-lite` (prouvé 2 plans) : mécanisme −4,6 µs/draw, Δdraw
−4,37 ms ; vb apparié ±10 % ≥3 vb 26,0 % → 12,7 %, Δ −13,3 pts
[−17,6 ; −9,0] (attendu −14,4 = 3,3 pts/ms × −4,37 ms). Brut
Δ −5,2 pts contaminé par la composition (médianes draws 1004
vs 944) : seul l'apparié fait foi. ≥4 vb : +1,7 pt brut, neutre
apparié (+0,5 [−1,3 ; +2,2]) — pas de dégradation de queue.
Leçon : cumul µs/draw (init) ≠ taux fenêtré post-init.
