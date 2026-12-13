# MATCHED-VB — contrôle de composition sur `draws`

`xbox-vb-dist.py A B --match-draws [PCT]` (défaut 10) ne retient que les
images `draws` dans médiane commune ±PCT % (ancre : bras le moins chargé)
et recalcule `% ≥3 vb`/`% ≥4 vb` + couverture. `draws/img` tardif (≥20 s)
est toujours affiché. Couverture < 50 % ⇒ `non concluant (charge non
comparable)`, jamais de conclusion forcée.

Manches A archivées (fenêtre marche, vb estimé `gap`) :

| Paire | Brut ≥3 vb | Apparié ≥3 vb | Couverture |
|---|---:|---:|---:|
| nopace (976 tardif) vs framebudget (1150) | 24,2 % vs 57,4 % | 20,1 % vs 33,5 % | 88,5 % / 38,4 % |
| unifone (1001) vs gridanchor (1158) | 26,7 % vs 58,8 % | 20,8 % vs 41,2 % | 34,6 % / 43,9 % |

L'écart se réduit de moitié à charge égale mais reste ≈13–20 pts :
compositionnelle en partie seulement, et non concluant à ±10 %.
