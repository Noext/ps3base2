# bindlayout-clean — menus + 2 zones (Harbor RX 6600, measure claim)

Machine : **Harbor RX 6600 (measure claim)** `perf-prof`, claim
`mw_5cdil5vdx6` pris/libéré. A=`base76 0db9c388` (`1552a3c1…`),
B=`bindlayout-clean 6613a56c` (`4deb42cc…`). Script monde éprouvé
+`start@172/circle@183/rx+/ly-192:58` ; caps m1/m2/t0/t30/t60/pause/z2.
rc=0 ×2, 0 crash, 0 erreur wgpu. Aucune texture noire/magenta relue
hors t0-B.

| | base76 | bindlayout-clean |
|---|---|---|
| m1/m2 | cutscene Grove, pas de menu titre | idem, plans ≠ |
| zone A | t0 libre, cutscene figée t30=t60 | t0 noir 581 o, cutscene animée |
| pause→B | carte puis rue libre | noir puis rue/taxi libre |
| fps sonde / draws | 3,0 / 490k, 175,8 µs | 5,8–8,4 / 1 105k, 76,6 µs |

RMSE A/B 0,20–0,43 : manches désync., pas d'appariement pixel.
Écart net : frame noire B à t0, rattrapée ; pause non franche
(carte A / noire B), retour libre prouvé ×2. `evidence/bls-*.jpg`.

**Verdict : sans régression bloquante** monde + 2 zones, menus
navigables. Réserve : t0 noir B à confirmer. Aucun merge.
