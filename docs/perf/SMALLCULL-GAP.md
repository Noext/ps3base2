# SMALLCULL-GAP — draw → gap (analyse, aucun run)

Base `drawgroups-0152` (53×60 img, 14,608 ms/img ; `DRAWGROUPS-VERDICT`, `SMALLCULL-VISUAL`). Seuil strict : 16 saute 1–15, garde 16, sous gardes (`rsx_renderer.cpp:3621`) — plafonds avant gardes.

## 1. v1 (<16 sommets)

| | @512/img | @1000/img |
|---|---|---|
| Draws | ≈100 (19,6 %) | ≈196–205 |
| Temps | **2,53 ms/img** (17,3 %) | ≈4,1 ms/img |
| µs/draw | ≈25,2 | ≈25,2 |

Franchissement vb **non mesuré** (fenêtres de 60, pas l'image) ; le modèle −31 pts (`LOAD-ADJUSTED`) confond retrait et charge.

## 2. Conversion en gap

`GAP-VS-DRAW` : `mirror-lite` −4,29 ms draw → −1,95 ms gap, ratio **0,46 [0,17 ; 0,79]** (`pipecache` 1,03, confondu). Seuil vb = gap 41,67 ms, pas draw : P(≥3|draw) plat 18–26 ms, basculantes à draw égal.

| Ratio | Δgap @1000 | Δ≥3 vb* |
|---|---:|---:|
| ×0,17 | −0,7 ms | −3 pts |
| ×0,46 | **−1,9 ms** | −8 pts |
| ×0,79 | −3,2 ms | −12 pts |
| ×1,0 | −4,1 ms | −15 pts |

\* `SENSITIVITY` @1000 : 33,3 % → 24,3 % (−2 ms) → 12,4 % (−6,3) → 4,8 % (−12). Le linéaire −25…−31 pts suppose conversion totale : surestimé.

## 3. Budget 11,6 ms de gap

| | Δgap | ≥3 vb | ≤5 % |
|---|---:|---:|:---:|
| `smallcull` seul | −1,9 ms (16 %) | ≈25 % | Non |
| Acquis (`mirror-lite`+`pipecache`) | −3,78 ms | ≈20 % | Non |
| + `smallcull` central | **−5,7 ms (49 %)** | ≈14 % | Non |
| + haut / borne | −7,0 / −7,9 ms | ≈11 / 9 % | Non |

Additivité non prouvée ; même au plafond, ≥3,7 ms manquent.

## 4. Chiffre pour Maxime

> Retirer ≤16 vertices (≈20 % des draws) gagne **≈1,9 ms de gap** (−0,7…−3,2) et **≈8 pts de ≥3 vb** (33 % → ≈25 % @1000), au prix d'**≈20 % des objets à l'écran**. Seul insuffisant pour ≤5 % ; avec les acquis ≈−5,7 ms (49 % du budget), toujours pas ≤5 %.
