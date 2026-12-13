# MATCHED-VB — contrôle de composition

`xbox-vb-dist.py A B --match-draws [PCT]` (défaut 10) ne retient que les
images `draws` dans médiane commune ±PCT % (ancre : bras le moins chargé),
recalcule % ≥3/≥4 vb + couverture. `draws/img` tardif (≥20 s) toujours
affiché. Couverture < 50 % ⇒ `non concluant (charge non comparable)`.

Manches A (marche, vb estimé) :

| Paire | Brut ≥3 vb | Apparié ≥3 vb | Couverture |
|---|---:|---:|---:|
| nopace (976 tardif) vs framebudget (1150) | 24,2 % vs 57,4 % | 20,1 % vs 33,5 % | 88,5 % / 38,4 % |
| unifone (1001) vs gridanchor (1158) | 26,7 % vs 58,8 % | 20,8 % vs 41,2 % | 34,6 % / 43,9 % |

Écart réduit de moitié à charge égale (≈13–20 pts) : compositionnel en
partie, non concluant à ±10 %.
