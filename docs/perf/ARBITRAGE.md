# Arbitrage performance

Objectif (cible officielle révisée par Maxime le 13/12, matin) : **30 images par seconde stables, au plus 20 % d'images trop lentes** (`% ≥3 vb ≤ 20 %` à charge appariée, sur 2 sessions valides, **sans aucun changement d'image**). L'ancien jalon « ≤5 % » (11,6 ms/img à charge fixe) est **abandonné et hors périmètre** ; `smallcull` et tout retrait de draws sont **exclus** ; `frustumcull` est **reporté** (inutile pour cette cible).

**La leçon des chiffres.** Baisser le coût du dessin ne comble pas le manque. `mirror-lite` enlève 4,29 ms de dessin, mais 1,95 ms d'image seulement. Pour le jalon, il faudrait environ 25 ms de dessin enlevé — plus que le dessin moyen (23,5 ms). Cette voie est close à elle seule.

**Acquis prouvé.** `mirror-lite` seul (draw −4,29 ms, gap −1,95 ms ; ≥3 vb apparié 26,0→12,7 %) : gain réel, insuffisant seul. `pipecache` fonctionne mécaniquement (préchargement, ~0 création en jeu) mais son effet n'a pas été démontré à charge égale en poolé (`PIPECACHE-REVISED` : Δgap apparié −0,25 ms nul, ajusté @1000 dégradé à ≥20 s — à refaire) : livrable sans risque, 0 ms compté au budget. Le « 581→180 ms » publié compare A poolé à B1 seul (B poolé 198 ms, pic A1 isolé). Sans promesse de jalon.

**Où sont les images lentes ?** 61 % attendent l'affichage (attente médiane 39,1 ms), 39 % travaillent trop. 84 % sont des pics isolés, sans dérive. Le démarrage ne coûte presque rien.

## Décision (13/12, matin — Maxime)

Cible révisée appliquée : `% ≥3 vb ≤ 20 %` apparié/ajusté @1000, 2 sessions valides, image identique (`JALON-CRITERIA.md`). Plus d'option « retrait visuel » : `smallcull` et tout retrait de draws sont **exclus**, `frustumcull` est **reporté**. L'ancien objectif ≤5 % est abandonné.

- [ ] Verrouiller la cible révisée : session propre `mirror-lite`, 2 sessions valides
- [ ] Garder `mirror-lite` (prouvé) dans tous les cas ; `pipecache` livrable sans risque mais 0 ms compté au budget (à refaire)
