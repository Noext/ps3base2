# SMALLCULL-VISUAL — ce que le joueur verrait (`smallcull-0502`, aucun run)

Base `drawgroups-0152` : 512 draws/img, 14,608 ms/img de draw CPU ; `v1+v2` (<64 sommets) = 59,6 % des draws, 50,3 % du temps, **7,345 ms/img** (≈24 µs/petit draw). Fiche : v1 (<16) ≈19 %, v2 (16–63) ≈36 %.

| Seuil | Retirés (plafond) | @1000 draws/img | `skipped_us`/60 | Gain @512 draws/img | `% ≥3 vb` @1000 (33 % →) |
|---|---|---:|---:|---:|---|
| 16 (1–15) | v1 ≈20 % | ≈205 | ≈152 000 µs | ≈2,5 ms/img | ≈2 %* |
| 32 (1–31) | v1+½v2 ≈40 % | ≈400 | ≈295 000 µs | ≈4,9 ms/img | ≈0 %* |
| 64 (1–63) | v1+v2 59,6 % | ≈596 | ≈441 000 µs | 7,345 ms/img | ≈0 %* |

\* Linéaire `LOAD-ADJUSTED` (0,153 pt/draw), borné à 0 : modèle, pas mesure. `skipped_us` = jusqu'à décision ; net = Δ draw `frames.bin` ≤ plafond (gardes).

**Visuel.** À 16 : micro-objets opaques de scène — débris, petits props, particules opaques, géométrie fine lointaine ; un grand triangle (3 sommets) peut disparaître. Herbe/particules blendées : protégées. À 32 : + objets 16–31 sommets (mobilier fin, panneaux, végétation basse). Gardes : cible principale unique (jamais shadow/réflexion/post), blend opaque, masque plein (pas de prepass), ni alpha-test/stencil/query, triangles seuls, non plein écran, blacklist UI, sans glyphe. Risque résiduel : décals opaques, texte hors atlas.

**Conclusion.** Levier le plus rentable en points/ms, mais **le seul qui change l'image** — jamais image-identique sans preuve. Test borné : une session, même DLL/seed/trajet, 0/16 (32 si 16 passe), ≥200 captures/boot, `xbox-pixel-proof.py` (égalité stricte) + planches côte à côte pour Maxime ; tout `divergent` = rejet.
