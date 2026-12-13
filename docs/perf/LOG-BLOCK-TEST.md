# LOG-BLOCK-TEST — la ligne de journal bloque-t-elle la frame ?

Run `frameprobe-2900` (#269, `fp-269.log` : 85 093 lignes / 369,7 s = 230 l/s) et témoin
`ppureg2-266` (91 781 lignes / 399,3 s = 230 l/s). Frames bornées par `submit(frame): exit`
(9 339 ; P(lent ≥50 ms) = 8,46 %, médiane 39,3 ms). Par type de ligne : P(frame suivante
≥50 ms | ligne) / P(lent), et excès médian du gap suivant **à durée égale** (déciles).

| ligne | n | ×P(lent suivante) | excès médian |
|---|---|---|---|
| `frameprobe` | 710 | 1,65 | +0,8 ms |
| `drawprof2` | 7 348 | 1,22 | +0,5 ms |
| `chunk` | 5 512 | 1,30 | +0,4 ms |
| `final bind occ` | 8 814 | 1,17 | +0,3 ms |
| `lv2 usleep` | 7 617 | 1,13 | −0,1 ms |
| `status` | 4 934 | 1,28 | −0,4 ms |
| `stacks` | 2 082 | 1,31 | −0,5 ms |
| rafale ≥40 lignes | 162 | 1,17 | −1,0 ms |

`rsvfast` : absent des deux journaux. La ligne `frameprobe` est écrite **après** le
gap qu'elle décrit (2–37 ms après le `submit` qui le clôture) : elle ne peut pas le fabriquer.
ρ(#lignes frame k, gap k+1) = +0,36 brut, **−0,08** à gap k contrôlé ; ρ lag 2 = −0,10 : aucun
report. Volume : 148 o/ligne, 3 écritures synchrones/ligne (`fflush` ×2 + `stderr`), soit
0,1–1 ms/écriture sur eMMC UWP (≤12 % d'un cœur).

**Verdict : non.** À volume identique (230 l/s, 34 Ko/s), le témoin fait 3,84 % de frames lentes contre 8,46 % : le journal n'explique pas l'écart. À durée égale, 40 lignes écrites ne
coûtent rien (médiane −1,0 ms). La piste est fermée.
