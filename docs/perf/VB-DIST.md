# VB-DIST — fraction ≥3 vb

`xbox-vb-dist.py SESSION|MANCHE [--window marche|conduite|all] [--source gvbs|log|gap|csv] [--json]` donne, par manche et par bras, la distribution des vb/image, les fractions 2 vb / 3 vb / ≥4 vb / ≥3 vb avec IC95 de Wilson, le Δ(B−A) de ≥3 vb (Newcombe, test z) et le verdict. Les `hist_*` déclarés sont revérifiés par recount des gaps GFRM1.

À 2 vb, la moyenne mesurée (34,4 ms) dépasse 33,4 ms : « 100 % ≤33,4 ms » échoue même sans défaut (référence : 37,0 % / 29,2 % / 26,8 %). La fraction ≥3 vb sépare la cadence tenue (≤2 vb) de l'image en retard (draw long ou tick manqué), lisible au tick exact. Seuil calculé, sans règle fixe : verdict si l'IC95 de Newcombe exclut 0 (≈ ±4 pts à n≈1 200/bras, p̂≈0,56). Exact contre estimé (`round(gap/16,67)`, 26 % d'images mal classées sur la référence) : `indéterminée`.
