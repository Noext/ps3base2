# GAP-VS-DRAW — le draw ne devient pas du gap

Analyse seule. Δ apparié ±10 % draws, brut sinon ; IC95 bootstrap-blocs ; vb estimé `round(gap/16,667)`.

| Levier | Δdraw ms [IC] | Δgap ms [IC] | gap/draw |
|---|---|---|---|
| mirror-lite | −4,29 [−5,25;−3,41] | −1,95 [−3,52;−0,72] | 0,46 |
| pipecache\* | −2,29 [−3,13;−1,50] | −2,37 [−3,31;−1,48] | 1,03 |
| finishgate | −6,60 [−7,13;−6,03] | +4,06 [+2,99;+4,98] | −0,62 |
| nopace\* | +2,88 [+2,12;+3,62] | +4,29 [+3,14;+5,50] | 1,49 |
| counterbatch | +1,32 [+0,52;+2,38] | +1,26 [−0,69;+3,58] | 0,96 |
| unifone | −0,03 [−1,00;+0,88] | +2,27 [+1,36;+3,14] | — |
| gridanchor | −0,29 [−0,83;+0,20] | −1,25 [−2,34;−0,25] | — |
| vslots2† | +0,54 [−0,97;+1,77] | +4,18 [+1,98;+6,22] | — |

\*charge confondue. †non concluant. Témoin aa : 0,18. Sonde : 1,20 [1,04;1,38].

**Mécanisme.** Seuil : gap 41,67 ms, pas draw 33,3 ms. P(≥3|draw) plat 18–26 ms (21–27 %), saute ≥26 ms. Basculantes mirror : draw méd. 23,0 = non-basculantes 23,5 ms ; gap 43,6 vs 57,6 ms. vb2 +10,7 pts, vb3 −13,8 pts, ≥4 vb +0,4 pt. Reste +2,3 ms : absorbé.

**Budget.** Jalon : 11,6 ms de gap (`SENSITIVITY`). mirror : 1,95 ms (17 %), ratio 0,46 [0,17;0,79]. Il faudrait ≈25 ms de draw — plus que sa moyenne (23,5 ms). Levier ≤6 ms ⇒ ≤3 ms de gap, ≈25 % du budget.

**Décision.** Coût-seul clos comme voie jalon ; acquis conservés. Cibles : variance (pics `record`) et stalls `flip_wait`. Juger en Δgap apparié.
