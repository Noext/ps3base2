# VBLANK-BUDGET — ce qui manque, en ms

`ppureg2-266.log`, `submit(frame): enter`, 180 s, `xbox-submit-intervals.py`
(p50 38,7, p99 54,6, ≤33,4=3,7 %). Run entier : p50 38,1, ≤33,4=19,8 % (chargement).

**Pas de quantification vblank.** Résidu médian 5,0 ms au multiple de 16,67 ; 18,8 % à ±2,5 ms ;
sonde 2,31 vblanks/flip, non entier. Classes 2/3 vb : étiquettes (`VB-DIST`), pas une horloge.

**Budget, décalage uniforme.** 5,3 ms → 50 % ; 9,9 → 90 ; 21,2 → 99 ; 74,1 → 100. Corps :
14,3 % ≤35,4 ; 46,4 % ≤38,4 ; 95 % ≤45.

**La queue ne suit pas la médiane.** p99 54,7/56,0/55,0 et max 107/115/112 ms pour p50
38,7/39,2/42,4 ; ≥55 ms : 14,7/15,7/14,3 par minute. Seul ≥50/min suit (22,7/22,3/47,0) : le
corps franchit 50, pas plus de pics.

**Conclusion.** 10 ms donnent 90 %, pas 99 % : le reste exige de tuer les pics (~15/min). Le
plancher 2 vb de 34,4 ms (`VB-DIST`) rend ≤33,4 inatteignable sans corriger la présentation.

| tranche ms | % | cumul % |
|---|---:|---:|
| 28–33 | 2,5 | 2,5 |
| 33–34 | 3,1 | 5,6 |
| 34–35 | 5,9 | 11,5 |
| 35–36 | 7,6 | 19,1 |
| 36–37 | 10,1 | 29,2 |
| 37–38 | 12,1 | 41,3 |
| 38–39 | 11,9 | 53,2 |
| 39–40 | 11,8 | 65,0 |
| 40–41 | 9,5 | 74,5 |
| 41–42 | 8,5 | 83,0 |
| 42–43 | 5,9 | 88,9 |
| 43–44 | 3,6 | 92,5 |
| 44–45 | 2,4 | 94,9 |
| 45–48 | 3,1 | 98,0 |
| 48–50 | 0,5 | 98,5 |
| 50–55 | 0,5 | 99,0 |
| 55–60 | 0,4 | 99,4 |
| ≥60 | 0,6 | 100 |

Cumul : ≤33,4=3,7 % · ≤35=11,6 · ≤37=29,3 · ≤40=65,0 · ≤45=95,0 · ≤50=98,5 · >50=1,5.
