# MIRROR-ROBUSTNESS — fenêtre maximale

Fenêtre `[t_inj+5,20 ; +17,66 s]` (`--fix-suggest`). vb estimés.
Appariement [850 ; 1038] (A 66,8 %/B 74,6 %).

| Δ B−A poolé | Δ [IC95] |
|---|---:|
| draw brut / apparié | −4,42 [−5,2 ; −3,6] / −4,38 [−5,2 ; −3,5] ms |
| gap brut / apparié | −0,65 [−1,7 ; +0,4] / −1,95 [−3,0 ; −0,9] ms |
| ≥3 vb brut / apparié | −5,1 [−9,6 ; −0,6] / −13,7 [−18,1 ; −9,3] pts |
| ≥4 vb brut / apparié | +1,6 [−0,2 ; +3,4] / +0,3 [−1,4 ; +1,9] pts |

Paires (gap app./≥3 app./≥4 app.) : A1/B1 −1,0/−3,7/−1,8 ; A1/B2 −2,1/−10,0/+0,4 ;
A2/B1 −1,9/−18,0/+0,4 ; A2/B2 −3,0/−24,3/+2,5 [+0,2 ; +5,4].
Δdraw app. −2,7…−5,8 ms : toujours < 0.

Sans A1/A2/B1/B2 (app.) : ≥3 −20,7/−6,4/−17,3/−11,0 ; gap −2,4/−1,5/−2,6/−1,5 ;
Δdraw −4,1/−4,7/−3,0/−5,4. Signe jamais inversé ; amplitude ≥3 ×3.

Symétrie partielle : spans/n OK, mais ≥3 app. A2 33,2 % vs A1 18,9 %
(+14,3 [+7,1 ; +21,3]). Résidu de charge (0,18 pts/draw) ≈ −7 pts du
−13,7 ⇒ corrigé ≈ −6,5 : **≈ moitié du gain ≥3 = biais d'ordre
possible**. Δdraw tient (`mirror` A 13,3–14,5 vs B 8,3–9,1 µs/draw).

Queue : ≥4 poolé +0,3 (IC ∋ 0) — **neutre confirmé** ; max 156 < 177 ms.

Devant Maxime : Δdraw **−4,4 ms [−5,2 ; −3,5]**, gap app. −1,95 ms ; ≥3
−13,7 borné ≈ −6, réserve A2. Casse si session fraîche sans asymétrie
A1/A2, vb exactes (±6 pts) ou B2 moins chargée. Rejouer avant livraison.
