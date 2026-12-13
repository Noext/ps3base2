# STALL-CRITERIA — proposition : juger aux gels, pas au `% ≥3 vb`

**Proposition, pas une décision.** Ne remplace pas `JALON-CRITERIA.md`
(`% ≥3 vb ≤ 20 %`), sans rapport avec le ressenti : trois runs joués
« même performance » à l'œil.

**Base (3 runs joués, log seul).** ≈21 fps ; ≥8 gels >500 ms
(7–10) ; cumul ≈10 s (9,3–12,3 s) ; pire ≈2,5 s ; p90 du `worst`
par bloc 547–710 ms. Futurs runs jugés en Δ vs cette base.

**Seuils.** Succès : ≥2 gels en moins **et** ≥1 s de cumul en moins
(≤6 gels, ≤~9 s), **ou** fps moyen ≥ +3 (≈24 fps). Échec sinon.
Invalide si run non joué, `DEVICE_LOST`, ou blocs absents.

**Pourquoi.** `% ≥3 vb` compte toute frame ≥50 ms à égalité : une
image figée 2,5 s y vaut une frame ordinaire, diluée. La perception
est le nombre et la durée des gels — p90/max du pire bloc et compte
des >500 ms disent ce que voit Maxime : l'écran qui se fige.

**Mesure, `ps3base.log` uniquement** (CSV périmés, refusés). Lignes
`flip N (buffer B) worst X ms, >50ms A, >100ms C` (1 bloc / 60 flips) :
gel = `worst > 500 ms` ; compter ces lignes, sommer leurs `worst`.
`>50ms`/`>100ms` se somment mais ne sont pas des durées.

Maxime, acceptes-tu ce critère comme juge, en plus de ton œil ?
