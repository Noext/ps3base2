# SPIKE-BOUND — pics `draw>2×médiane` : borne supérieure `≥3 vb`

Analyse seule (archives, aucun run). Fenêtre marche `ly-`,
`frames.bin` GFRM1, `vb=round(gap/16,667)` estimé ; 9 manches saines,
n=8 350 (base ≥3 vb poolée 48,4 %). Pic = `draw > 2× médiane(manche)` ;
tous les 57 pics sont ≥3 vb. Gains en pts de ≥3 vb si **tout** pic
retombe à la médiane : (a) excès `draw` retranché 1:1 au `gap` ;
(b) idem relevé au tick (grille) ; (c) `gap→médiane(gap)` ;
(d) plafond absolu (57/57 converties).

| Archive (manches) | n | pics | (a) 1:1 | (b) grille | (c) gap→méd. | (d) max |
|---|---|---|---|---|---|---|
| `framebudget-hist` (A,B) | 2519 | 11 | 0,28 | 0,00 | 0,00 | 0,44 |
| `mirror-lite` (A1,A2,B1,B2) | 1797 | 25 | 1,06 | 0,50 | 1,39 | 1,39 |
| `aa-abba` (A1,B1,B2) | 4034 | 21 | 0,42 | 0,05 | 0,20 | 0,52 |
| **Poolé** | **8350** | **57** | **0,51** | **0,13** | **0,40** | **0,68** |

**Grille vs draw (Q2).** (c) < (a) : 33/57 seulement. Médiane gap
42–44 ms (`framebudget`, `aa-A1/B1`) ⇒ 3 vb estimés : ramener le
`gap` à sa médiane laisse ≥3 vb. Le résidu `gap−draw` des pics
(méd. 8,7–15,1 ms) ≤ reste (11,4–19,3 ms) : nul stall associé ;
`fb/B` (log) : `top1` 57–90 % aux extrêmes, `submit` 0,2–0,9 ms.

**Verdict : marginal, ≪2 pts.** Borne réaliste **0,13 pt**,
optimiste 1:1 **0,51 pt**, absolue **0,68 pt** (×1,5 : 0,75 pt).
Arrêter la piste pics comme levier ≥3 vb ; `slowdraw` étendu
seulement en garde-fou p99. Aucun seuil/mécanisme rentable :
57 images/8350 ne paient ni pré-chauffe ni découpage.
