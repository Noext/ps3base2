# MIRROR-LITE-EXPECTATIONS — avant lancement (aucun run)

B `mirror-lite-hist-0452` (NAS, md5 `e9844786ee6b70f277859a64b62103d0`, 63 610 368 o, ARMABLE) vs A `frames-hist-2332`. Critères fixés avant la session ; commande : `MIRROR-LITE-LAUNCH.md`.

## 1. Attendu si le banc se reproduit

`mirror` : 14,3 µs/draw → 8,4, soit Δ draw ≈ −6 à −8,5 ms/image.
`≥3 vb` à charge 1000 : 33 % → ~3–6 % (jalon ≤5 % atteint) ; à 1150 : 53 % → ~8–14 %.

## 2. Comment on juge

- Δ µs/draw (mécanisme) : franchement négatif, cohérent avec 8,4 µs/draw visé.
- Δ draw ms ; `% ≥3 vb` et `% ≥4 vb` ajustés à 1000 draws, jamais bruts.
- Pixel : aucune différence tolérée (divergent = rejet).
- `DEVICE_LOST` = 0.

## 3. Trois issues

(a) **Gain confirmé** : on empile `ringmap`, puis `frustumcull`.
(b) **Gain partiel** (2–4 ms) : on garde et on complète ; jalon plus loin.
(c) **Aucun gain Xbox** : le banc RADV ne transfère pas ; instrumenter ce qui diffère (clé BG, `StageU`, sondes) et le dire clairement.

## 4. Piège

Si `mirrorlite: hash_hit_pct` est faible, l'allègement de la clé BG ne sert à rien et le gain s'effondre. Vérifier ce compteur **avant** de conclure.
