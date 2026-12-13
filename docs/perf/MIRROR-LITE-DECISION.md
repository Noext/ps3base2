# MIRROR-LITE-DECISION — session `mirror-lite`

Attentes révisées : **1–2 ms probables via `_STAGEU`** (CPU pur, transférable), **jusqu'à 8 ms si `_BGKEY` transfère**.

## 1. Seuils de lecture — Δ µs/draw (B − A), IC

- IC excluant 0 **et** gain ≥ 1,5 µs/draw → `_STAGEU` a transféré.
- IC excluant 0 **et** gain ≥ 6 µs/draw → `_BGKEY` a transféré aussi.
- IC incluant 0 → rien de prouvé.

## 2. Trois issues

| Issue | Critère | Suite + message à Maxime |
|---|---|---|
| (a) Fort | ≥ 6 µs/draw, IC excluant 0 | Garder, **empiler `ringmap`**. À Maxime : les deux mécanismes paient, `ringmap` s'empile. |
| (b) Modéré | 1–2 µs/draw, IC excluant 0 | Garder comme **complément** ; le jalon dépend de `frustumcull`. À Maxime : `_STAGEU` seul (~1–2 ms), jalon via `frustumcull`. |
| (c) Nul | < 1 µs/draw ou IC incluant 0 | **Abandonner `mirror-lite`** ; passer à `ringmap` + `frustumcull`. À Maxime : rien ne transfère, on bascule sur ces deux leviers. |

## 3. Vérification pixel — obligatoire, trois cas

`_STAGEU` supprime un zero-fill : un trou laisserait des **octets périmés**. Comparer pixel à pixel A vs B avant toute décision ; un écart invalide le gain.
