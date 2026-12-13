# MIRROR-LITE-RESULT — session `mirror-lite` (ABBA, 06:21–06:37)

À compléter après A2 (`xbox-verdict-all`) : les deux chiffres vb et `Δ draw`. La conclusion mécanisme ci-dessous n'en dépend pas.

## Compteurs connus (bras B)

| Compteur | Valeur |
|---|---|
| `avg` | 15 µs/draw (référence 14,3) |
| `hash_hit_pct` | 99 % |
| `memo_hits` / `hash_hits` | 187 k / 1,65 M |

## Interprétation

Pas de gain : 15 contre 14,3 µs/draw. Le gain de banc RADV ne transfère pas sur D3D12, conformément à `MIRROR-TRANSFER-PROBABILITY` : seul `_STAGEU` devait transférer (1–2 µs/draw) ; l'écart suggère même une légère perte. La clé hachée matche (99 %), le mécanisme tourne, il ne paie pas.

## À remplir (après A2)

- `% ≥3 vb` / `% ≥4 vb` ajustés @1000 : à remplir (`xbox-verdict-all`).
- `Δ draw` (ms, IC95) : à remplir.

Sans `Δ µs/draw` négatif, il n'y a pas de levier, quels que soient les vb.

## Décision

Clore `mirror-lite`. Passer à `stageu-lite` (lot isolé `_STAGEU`, 1–2 µs/draw attendus) et à la campagne pixel `frustumcull`.
