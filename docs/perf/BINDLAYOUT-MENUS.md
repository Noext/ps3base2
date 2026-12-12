# bindlayout — frame noire t0 / pause noire : réfutation

Bac Harbor `perf-prof` (RADV), claim exclusif libéré. A=`base76 0db9c388`,
B=`bindlayout-clean 6613a56c`, témoin B-legacy. Même seed/script/minute.
Captures horodatées : wall 0,5 s, dense 0,5 s, m1/m2, chargement,
t0±2/+5 s, pause 0/+2/+4/+6 s, retour — `evidence/blm-*.jpg`.

| capture | A | B | B-legacy |
|---|---|---|---|
| wall 0,5 s | noir vide 237 o | idem | idem |
| t0 (108) | CJ Grove, HUD complet | **idem, non-noir** | idem |
| pause (176) | carte lisible | **carte lisible** | idem |
| pause+2 s | carte zoomée | idem | idem |
| retour | rue libre, HUD | idem | idem |

Pixels PNG : non-noir t0 A 0,987 / B 0,987 ; pause 0,899 / 0,893 ;
magenta 0 partout. RMSE A/B t0 0,120, pause 0,206 (désync. caméra).
Ancien `blscenes` B t0 581 o / pause 577 o noirs : **non reproduit**,
dense B continue non-noire à t0/pause, zéro frame noire isolée.
Logs : 0 crash, 0 erreur wgpu, `variante masque refusee`=0,
`bind_for` hits/miss identiques, fps méd. A 6,4 / B 7,2 (pause
~26–29 fps), aucun gel. Noir wall 0,5 s commun aux trois : fenêtre
non présentée (1er flip ~0,6–0,8 s), pas un draw manquant.

**Verdict : VERT.** Aucune unité manquante prouvée ; ancien noir =
artefact de capture au tournant. Reste : surveiller au 1er A/B Xbox
(pixels, `bgentries≈14,8`). Aucun merge.
