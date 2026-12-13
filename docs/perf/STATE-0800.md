# État consolidé — 08h00

Budget : 11,6 ms de gap à charge 1 000. Acquis : 3,78 ms (33 %). Avec `smallcull` : ≈5,7 ms (49 %). Jalon ≤5 % non atteint. Coût-seul insuffisant : ratio gap/draw 0,46 ; ≈25 ms de draw nécessaires pour 11,6 ms de gap.

## Acquis mesurés

- `mirror-lite` : draw −4,29 ms, gap −1,95 ms ; ≥3 vb apparié −13,3 pts.
- `pipecache` : queue max 581→180 ; effet moyen nul en apparié. Verdict en révision — non compté comme acquis gap.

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
| `pipecache` | — | nul (apparié) | Queue 581→180, révision |
| `finishgate` | −7,7 ms | +3,8 ms | Rejeté |
| `smallcull` (est.) | — | ≈−1,9 ms | Ouvert, retrait visuel |
| `frustumcull-guards` | — | — | Manche ON à faire |
