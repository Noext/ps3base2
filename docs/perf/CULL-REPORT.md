# CULL-REPORT — run « cull 25 % »

`python3 scripts/xbox-cull-report.py CULL.log --ref-log REF.log`
(défauts : cull **712–862**, référence **950–1150**, fenêtre 180 s ;
`--json`, `--selftest`). Le build CULL25 écrit `cull: cull: skipped=…`
(canal doublé) : les deux formes sont lues.

Sortie : p10/p50/p90 de `skipped=N`, `of=M`, `M−N` (draws/image après
culling), pourcentage réel (contrôle ±2 pts) ; p50 brut et bande pour les
deux ; écart mesuré contre l'écart prédit par le modèle
(`−0,0199 ms/draw`, −5,7 ms à −25 %).

**Règle de lecture** : la bande cull vaut 0,75 × celle de la référence.
Comparer 712–862 à 950–1150, jamais deux bandes identiques. Verdict `modèle
confirmé` si l'écart mesuré est à ±1,5 ms de la prédiction, `modèle faux`
au-delà, `ininterprétable` si la bande garde <20 % des images.

Coût visuel : `verts=` donne les sommets retirés par image ; le journal ne
donne pas le total. Le pourcentage exige `verts_total=` ou `--verts-total` ;
sinon borne `≤ N/M`.
