# FAST-PATH (≥3 vb ≤5%, aucun run)

**État.** 33 % ≥3 vb à 1000 draws/image, 53 % à 1150. σ=6,8 pts à charge fixée ; verdict si |Δ|>6,1 pts (BA)/4,3 pts (ABBA poolé), |A1−A2|≤5 pts.

**Leviers.** `mirror-lite` (7,7–8,5 ms, l'essentiel), `ringmap` (1,5–2,5) ; compléments : `vslots2`, `texmemo2`, `bindmemo`, `ringbatch`, `drawbatch`, `counterbatch`.

**Plan minimal** (A=frames-hist-2332, fenêtre 20 s, CHARGE_BAND=1000, verdicts ajustés @1000, `--probe frames-hist`) :

1. `mirror-lite`, **BA 8 min** (passage: Δ IC95<0, captures identiques, 0 `DEVICE_LOST` ; sous le seuil, ms/draw).
2. `ringmap`, **ABBA 16 min** (cumul 9,2–11,0 ms, même gate).
3. Compléments, **ABBA 16 min chacun**, si l'écart le justifie.

**Décision.** Après l'étape 2, l'ABBA @1000 tranche : ≤5% projeté dès 9–11 ms, confirmé aux deux charges à l'étape 3. Si `mirror-lite` s'effondre à la `unifone` (2,41→0), cumul ≲8 ms : jalon perdu, ne pas empiler.

**Risques.** (i) `mirror-lite` prouvé au seul banc RADV : 7,7–8,5 ms non garantis sur Xbox/D3D12. (ii) Charge incontrôlée : pente ≈0,153 pts/draw, ±100 draws/image ≈±15 pts — seuils noyés sans bande ni ajustement.

**Hors périmètre.** Retrait de draws (culling/LOD) : aucune catégorie image-identique ≥10–20% prouvée ; LOD-cull −10…−25 % (≈−3…−8 ms) < requis (−27…−35%) et change l'image — accord de Maxime requis. ≈0 strict impossible sans lui (k≥62 ms).
