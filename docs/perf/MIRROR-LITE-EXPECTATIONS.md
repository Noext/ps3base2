# MIRROR-LITE-EXPECTATIONS — avant lancement (aucun run)

B `mirror-lite-hist-0452` (NAS, md5 `e9844786ee6b70f277859a64b62103d0`, 63 610 368 o, ARMABLE) vs A `frames-hist-2332`. Critères fixés avant la session ; commande : `MIRROR-LITE-LAUNCH.md`. Attente révisée par `MIRROR-TRANSFER-PROBABILITY.md` (`02fcec7a`).

## 1. Attendu révisé

Ne plus annoncer −8,15 µs/draw (≈ −8 ms/image) sur Xbox. Seul `_STAGEU` (zero-fill supprimé, span exact) a une probabilité élevée de transférer : probablement **1–2 ms/image**, peut-être plus si `_BGKEY` transfère. `_BE` incertain, `_PROBES` nul (déjà éteint sur la base Xbox).

À 1000 draws : 1–2 ms ≈ −1 à −2 µs/draw, soit `mirrorlite: us_per_draw` ~14,3 → ~12,3–13,3 (pas 8,4). La baisse `% ≥3 vb` (33 % de référence) sera partielle (~8 pts/ms en linéaire optimiste), sans atteindre le jalon ≤5 % à elle seule.

## 2. Comment on juge

- Δ µs/draw (mécanisme) : franchement négatif, de l'ordre de 1–2 µs/draw — signature attendue de `_STAGEU` seul, pas les −5,9 µs/draw du banc.
- Δ draw ms ; `% ≥3 vb` et `% ≥4 vb` ajustés à 1000 draws, jamais bruts.
- Pixel : aucune différence tolérée (divergent = rejet).
- `DEVICE_LOST` = 0.

## 3. Trois issues

(a) **`_STAGEU` confirmé** (1–2 ms) : on garde, on empile `ringmap`, puis `frustumcull` — le trio devient indispensable, le jalon n'étant atteignable que si `frustumcull` prouve `skipped ≥20 %` (voir `GAP-TO-JALON`).
(b) **Gain étendu** (nettement >2 ms) : `_BGKEY` (et/ou `_BE`) transfère aussi ; le prouver par `hash_hit_pct`/`memo_hits` avant toute révision à la hausse.
(c) **Aucun gain Xbox** : le banc RADV ne transfère pas ; instrumenter ce qui diffère (`stageu`, clé BG) et le dire clairement.

## 4. Compteurs à lire avant le vb

- `_STAGEU` seul validé : Δ µs/draw ≈ −1 à −2 µs/draw (IC95 < 0), colonne `stageu` (timeline) en baisse, `candidates` ≈ `draws`.
- `_BGKEY` ne transfère pas : `hash_hit_pct` bas ou `memo_hits` nul (≈0) — l'allègement de clé ne sert alors à rien, ne pas l'attribuer au gain.
- **Maxime** : retirer l'annonce de −8 ms (−8,15 µs/draw) de tout document destiné à Maxime ; annoncer « probablement 1–2 ms, peut-être plus si `_BGKEY` transfère ».
