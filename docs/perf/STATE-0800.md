# État consolidé — 08h00

Budget : 11,6 ms de gap à charge 1 000. Acquis prouvé : `mirror-lite` seul = 1,95 ms de gap (17 %) — l'ancien total 3,78 ms additionnait `pipecache` (−1,83 ms), révisé à 0 ms prouvé en poolé (`PIPECACHE-REVISED`, à refaire). Avec `smallcull` estimé : ≈3,9 ms (34 %). Jalon ≤5 % non atteint. Coût-seul insuffisant : ratio gap/draw 0,46 ; ≈25 ms de draw nécessaires pour 11,6 ms de gap.

## Acquis mesurés

- `mirror-lite` : draw −4,29 ms, gap −1,95 ms ; ≥3 vb apparié −13,3 pts.
- `pipecache` : **à refaire** (`PIPECACHE-REVISED`, poolé ABBA) : Δgap apparié −0,25 ms [−1,27 ; +0,79] nul ; Δ≥3 vb apparié −9,2 pts mais couverture 49 % (non concluant) ; ajusté @1000 +3,2 pts (dégradation) à ≥20 s, neutre à mi-fenêtre. Mécanisme OK (préchargement, ~0 création en jeu), effet non démontré à charge égale : livrable sans risque, 0 ms compté. « 581→180 » = A poolé vs B1 seul (B poolé 198 ms, pic A1 isolé).

## Clos par mesure

- Pics `record` : 0,68 % des images, ≤0,68 pt.
- `presentq3` : réfuté — `flip_wait` p50 4,16 ms, pas de file pleine.
- Warm-up ≈0 ; `stageu-lite` inclus dans `mirror-lite`.
- `unifone`, `counterbatch`, `nopace` : sans gain jalon.
- `finishgate` : draw −7,7 ms, gap +3,8 ms — rejeté.

## Reste ouvert

1. `frustumcull-guards` : réduire les draws ; manche ON à faire.
2. `smallcull` : retrait visuel ≈20 % des objets ; ≈1,9 ms de gap, ≈8 pts. Décision produit.
3. Architecture : non chiffrée sérieusement.
4. Cible révisée : à décider (jalon ≤5 % hors portée).

| Levier | Draw | Gap | Statut |
|---|---|---|---|
| `mirror-lite` | −4,29 ms | −1,95 ms | Acquis |
| `pipecache` | — | nul en poolé (apparié) | À refaire ; mécanisme OK, 0 ms compté ; « 581→180 » = A poolé vs B1 seul |
| `finishgate` | −7,7 ms | +3,8 ms | Rejeté |
| `smallcull` (est.) | — | ≈−1,9 ms | Ouvert, retrait visuel |
| `frustumcull-guards` | — | — | Manche ON à faire |
