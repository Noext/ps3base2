# SENSITIVITY — pts ≥3 vb/ms : non linéaire, charge-dépendant

Analyse seule. Archives `sessions/*` + `mirror-lite-hist-0452` (`verdict-all`) et 27 manches (`vb-saving-sim`, `round(gap'/16,667)`) ; doublon `pipecache-disk` exclu.

**3,0 pts/ms n'est pas une constante.** Pentes médianes gap : 6,1 [3,8 ; 8,1] pts/ms (0→2 ms), 4,4 (2→5), 2,5 (5→8), 1,1 [0,7 ; 1,6] (8→12). À 950–1050 draws : ≈2,9 pts/ms (0→6,3) ; à 1050–1200 : ≈6,9. Seuls `mirror-lite`/`finishgate` ont un Δ≥3 vb propre : ratio empirique (n≈2), pas de distribution.

| Levier (base) | Δdraw ms | Δ≥3 vb pts | pts/ms | Charge |
|---|---:|---:|---:|---|
| `mirror-lite` (apparié) | −4,37 | −13,3 [−17,6 ; −9,0] | +3,05 | tardive n/a |
| `counterbatch` (apparié) | +0,89 | +2,9 [−4,5 ; +10,2] | +3,28 | n/a |
| `finishgate` (ajusté) | −6,60* | +17,0 [13,4 ; 20,8] | −2,58 | 1019→1164 |
| `pipecache` (ajusté) | −2,29 | +3,2 [0,6 ; 5,8] | −1,41 | 1143→1019 |
| `nopace` (ajusté) | +2,88 | −3,4 [−7,9 ; 0,8] | −1,18 | 976→1252 |

*`finishgate` : draw ↓, gap +4,06 ms. Ratio par ms de **draw**, physique par ms de **gap** (Δgap/Δdraw : `pipecache` 1,03, `mirror-lite` 0,16). Convertir en Δgap avant extrapolation.

**Charge 1000** : 33,3 % → (−6,3 ms) 12,4 % → (−9,8 ms) 6,7 %. 2ᵉ palier : 1,6 pt/ms contre 3,3 au 1ᵉʳ — **courbe aplatie** (franchissement 33,3 unique, reste = queues). Linéaire 3,0 : 3,9 % prédit, optimiste. À 1150 : 56,6 % → 14,5 % → 6,4 %.

**Jalon ≤5 %** : **11,6 ms de gap** [6,3 ; 17,2]. Prouvé : ≈−3,1 ms. Réduire les draws = même budget ms, sans catégorie image-identique (≈0,01 %). **Coût seul insuffisant** : leviers additionnels mesurés en Δgap ou arbitrage visuel.

```
%≥3 vb médian (modèle gap)   k=0    2     4     6.3    8    9.8    12
charge ~1000 (950-1050)      33.3% 24.3  18.7  12.4   8.4   6.7   4.8
charge ~1150 (1050-1200)     56.6% 40.5  25.5  14.5   9.2   6.4   4.4
jalon ≤5% : k≈11-12 ms ; pente 6.3→9.8 ms ≈1.6-2.5 pts/ms (aplatie)
# = 10 %
charge 1000 : ###.........
charge 1150 : ######......
```
