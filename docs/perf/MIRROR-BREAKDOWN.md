# Mirror — breakdown sonde (86,9–148,9 s)

`ps3base.log`, `probe-critpath-1151`. Deltas cumulatifs ÷ 1,615 M draws.
Mirror `drawprof2` fenêtre ≈ **17,4 µs/draw** (16,1–18,6 ; cumulé lu 19,9).

| poste | µs/draw | % | source |
|---|---|---|---|
| bind_for uniforms | 2,30 | 13,2 | bind_for detail 86,9896 |
| units pures (lu 3,48, double comptage) | 1,18 | 6,8 | idem |
| dont upload 0,97/draw | 0,19 | 1,1 | idem |
| cachekey / set | 0,26 / 0,10 | 1,5 / 0,6 | idem |
| bind cost create/set/poll/scope | 0,016/0/0/0 | ~0 | bind cost 86,9896 |
| pipeline (régime ; pics 1,29) | 0,11 | 0,6 | drawprof 88,5241 |
| bind+vert | 1,40 | 8,0 | idem |
| index/blend/enc | 0/0/0 | 0 | idem |
| ledger in_draw (prof+tail) | 7,11 | 40,9 | ledger 86,9211 |
| chunkpost (dans outside) | 6,66 | 38,3 | idem |
| non couvert | ≈3,6 | 20,8 | écart mirror |

Cohérence : drawprof 8,76 ≈ ledger 8,40 (pics inclus) ; tail-bind
6,04 ≈ bind_for lu 6,1. Fenêtre 37,0 = in_draw + outside 29,84.
`appels/trame` : wtex 3,28, bgcrea 2,0, texcrea 0,57/trame, reste 0.
`before mirror` : 7,0 µs/draw (drawprof2 86,9283) — lecture cumulée tronquée
depuis draw 0, mesurée dans `rsx_renderer` `_rd_t0`→`_rd_t1` (pas le backend) ;
ventilation en régime : `BEFORE-BREAKDOWN.md` (bind textures 3,19 + vertices
1,73 µs/draw réf., Σ 6,21).

Sans sonde : 16–17 µs/draw. Surcoût ledger ≈ +0,4 à +2,9 µs/draw
(timers/draw), non ventilable par poste dans ce log.

**Priorités.** 1) uniforms+units ≈3,5 µs/draw. 2) chunkpost 6,66 —
`chunk detail` affiche 0,00, à ventiler. 3) bind+vert 1,40.
Pipeline/index/blend/enc/créations négligeables.
