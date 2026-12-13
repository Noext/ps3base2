# SESSION-0621-MIRROR — mirror-lite ABBA 13/12 06:21

### Déroulé

A1/B1/B2 monde oui, sonde armée. A2 monde oui via retry deux, sonde armée. Restauration prouvée chaque manche. Retries : aucun A1/B1/B2 ; A2 figée : retry un monde non, retry deux restart monde oui.

### Visible dans les logs

`mirrorlite:` : B seulement (B1/B2 avg 15/16 µs/draw, hash_hits ≈99 % ; A : zéro ligne). Gardes OK ; tardifs : A1 1083,4 n=66 ; B1 860,3 n=91 ; B2 963,0 n=98 ; A2 924,9 n=93. `CHARGE POST-MANCHE` : A1 INAJUSTABLE, B1 HORS DOMAINE, B2 INAJUSTABLE, A2 HORS DOMAINE — 4/4 invalides.

### Manquant

Δ B−A µs/draw + IC95 ; pixel A/B.

### À remplir

| Δ | IC95 | hash_hits | Pixel | Issue |
|---|---|---|---|---|
| | | | | |

Verdict : 1) Δ ___ IC ___ exclut/inclut 0. 2) Pixel ___. 3) Issue ___ → action ___ ; Maxime : ___.

### Grille (`MIRROR-LITE-DECISION.md`)

IC excluant 0 && gain ≥1,5 → `_STAGEU` ; ≥6 → `_BGKEY` aussi ; IC incluant 0 → rien prouvé. (a) Fort ≥6 : garder+empiler `ringmap`. (b) Modéré 1–2 : complément, jalon `frustumcull`. (c) Nul <1/IC incluant 0 : abandonner, `ringmap`+`frustumcull`. Pixel obligatoire : écart invalide gain.
