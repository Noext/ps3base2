# Xbox — prédiction A/B bindlayout

Réf. `c36ba73b` : 37,9 ms, 26,37 fps, `draw` 23,5 ms (mirror 16–17, `before` 6,2 µs/draw), 2,3 vb/flip, 1 041 draws/flip (1 249 sonde) ; falaise 2→3 vb à 26,5–27,0 ms ; `chunkpost` 6,66 µs/draw. Δ D3D12 propre : −6 µs/draw p50.

## Modèle

`draw=23,5−g·N/1000` ms ; `frame=ceil((draw+6,3)/16,68)·16,68` ; `fps=1000/frame`. Reste 6,3 ⇒ falaise 27,06 ms (1 vb : 10,38 ms). Médiane réf. 2 vb (33,4 ms) ; 37,9 ms = 73 % à 2 vb + 27 % à 3 vb. E[frame] via P3=P(`draw`>27,06), calibré 27 % en réf.

## Scénarios (N=1 041 ; parenthèse N=1 249)

|Δ|draw ms|E[vb]|E[fps]|%2vb|
|-|-|-|-|-|
|0|23,50|2,27|26,4|73|
|−1|22,46 (22,25)|2,22|27,0 (27,2)|78|
|−3|20,38 (19,75)|2,13|28,2 (28,5)|87|
|−6|17,25 (16,01)|2,05|29,3 (29,5)|95|
|−9|14,13 (12,26)|2,01|29,8 (29,9)|99|

Incertitude : N ±20 % sur le gain ; reste ±0,5 ms sur les seuils.

## Seuils, signatures

**2,0 vb stable** (≥95 % à 2 vb) : `draw`≤17,4 ms, gain ≥6,1 ms ⇒ **g≥5,9 µs/draw** (4,9 à 1 249). **60 fps** : `draw`≤10,4 ms, gain ≥13,1 ms ⇒ **g≥12,6** (10,5) : hors portée seule. Quantification : Δframe ∈{0,−16,68 ms}/trame ; à 2 vb gain nul, une trame 28→22 ms gagne 16,7 ms pour 6 ms de `draw` ; moyenne 16,68·ΔP3 (−6 : 37,9→34,1 ms).

Confirment : Δmirror≈−6 µs/draw, Δdraw −6,2 ms (1 249 : −7,5), vb 2,3→2,0, Δbefore≈0, `bgentries` 44→14,8, `chunkpost` inchangé. Réfutent : Δdraw≈0, fps-bruit sans Δdraw, crash/`DEVICE LOST`, captures cassées. `--paired` : **adopte** si fps ≥+2 % ou `draw`≤−0,5 ms sans crash ; **rejete** si `DEVICE LOST`/dégradation ; **neutre** sous seuils ; **invalide** si build-id égaux. À g=6 : adopte attendu.
