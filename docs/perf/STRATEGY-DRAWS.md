# STRATEGY-DRAWS — réduire le nombre de draws (analyse, aucun run)

## Vérification des chiffres

`DRAWSAVING-SIM` (`b3662e5f`, A1 réel n=1324, méd. 1049 draws/image) : zéro
image ≥50 ms = 530,8 ms de gain requis (440,5 proportionnel), 100 % sous
33,4 ms = 547,4 ms, p99.9<50 ms = 122,4 ms. Cumul des leviers coût/draw
connus : 11,4 ms. Ratios vérifiés : ×10,7 (queue), ×47–48 (corps). Le
déficit médian (+7,67 ms) est dans le cumul ; les seuils non : à 11,4 ms il
reste 59 images ≥50 ms.

`DRAWS-MODEL` (`gap ≈ a + b·draws`, poolé) : a = 16,0 ms, b = 24,8 µs/draw,
R² = 0,09, σ = 12,5 ms — ordre de grandeur. `draw/draws` stable (23,5–24,2
µs). Dans 33,4 ms tiennent ~700 draws (684–789/bras) contre 1049 en
médiane A1, p99 1330 : −27…−35 % (méd.), −44…−51 % (queue). Diviser b par
deux ne suffit pas (a, σ subsistent). Le levier est le nombre de draws.

## Pistes de réduction des draws

| Piste | Gain estimé draws/img | Impact visuel | Effort | Mesurable |
|---|---|---|---|---|
| (a) Culling agressif : distance + occlusion | −20…−40 % si le guest émet du hors-champ | Nul si occlus réel ; pop au seuil | Moyen-élevé (pré-passe occlusion) | draws/img GFRM1, Δgap |
| (b) LOD/batching lointain : fusion petits draws, géométrie simplifiée | −10…−30 % selon part des petits | Perte de détail lointain, pop | Élevé (analyse géométrie) | draws/img, sommets/draw |
| (c) Fréquence réduite objets lointains (1/N, N=2–4) | −part lointaine ×(1−1/N), ex. −25 % | Saccade des distants mobiles | Faible-moyen | draws/img, p99.9 gap |

Préalable : instrumenter draws/image par distance et taille. Gains =
hypothèses chiffrées, pas des mesures.

## Décision produit — superviseur/Maxime

Ces pistes retirent ou dégradent du rendu : arbitrages de qualité
visuelle, pas réglages gratuits comme les leviers coût/draw
bit-identiques. Le superviseur/Maxime tranche : budget visuel acceptable
(seuil de distance, saccade) ou objectif relâché. Aucune piste sans
mesure préalable.
