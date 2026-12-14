# MODÈLE DE TRAME — ce qui raccourcit réellement les 40 ms

42 runs GTA (fenêtre 180 s, ≥600 draws/image), blocs lus dans les journaux :
`chunk`, `drawprof2`, `fifo 5s packets`, `slowframe`.

**Équation** : `frame = a + b·draws + c·µs_draw + famine`
a = **5,4 ms**, b = **19,9 µs/draw**, c = 0,70 ms/µs ; famine = FIFO inoccupé.
r² = 0,51, RMSE = 2,0 ms, |résidu| médian 0,9 ms (29/42 < 2 ms), validation
croisée MAE 1,6 ms. Forme identifiée `frame = 5,9 + 1,2·(draws·µs_draw/1000) +
famine` (r² 0,52) ; à lift constant, 19,9 + 18,5 µs/draw (r² 0,82). Identité
fermée : `frame = busy + famine`, `flip` 4,5 ms, sémaphore 0,0 %.

**Validation 848 → 1 471 draws** : prédit +11,5 à +13,0 ms, mesuré **+7,9 ms**
(21 runs, 4,0–23,3). Erreur +3,6 à +5,1 ms : la famine mange l'écart.

| levier | calcul | gain | p50 |
|---|---|---:|---:|
| draws −10 % | 114 × 19,9 µs | −2,3 ms | 36,0 |
| draws −25 % | 286 × 19,9 µs | −5,7 ms | 32,6 |
| draws −50 % | 572 × 19,9 µs | −11,4 ms | 26,9 |
| FIFO seul −20 % (bindless) | draw 26,3→21,0 ; famine 6,1→11,4 | **≈0** | 38,3 |
| 40 → 33,4 par les draws | −316 draws = −28 % | −6,6 ms | 33,4 |
| 40 → 33,4 par les deux étages | −20 % FIFO **et** −20 % PPU | −6,6 ms | 33,4 |

**Conclusion** : seul « moins de commandes » raccourcit — draws coupés ou
fusionnés (multi-draw) ; un étage accéléré seul déplace le mou dans la famine.
−28 % de draws vaut 6,6 ms : la cible 33,4 ms se paie en popping, pas en code.
