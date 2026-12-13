# Leviers gelés

**Ne pas réintroduire sans nouvelle preuve.** Un levier clos ne revient que si la méthode change : nouvelle mesure, nouvelle base.

| Levier | Statut | Raison |
|---|---|---|
| `finishgate` | Rejeté/mesure | +4,06 ms |
| `nopace` | Rejeté/mesure | +37 pts brut, neutre ajusté |
| `pollless` | Rejeté/mesure | invalide + perte |
| `vslots2` | Rejeté/mesure | BA défavorable |
| `unifone` | Rejeté/mesure | Δ nul |
| `counterbatch` | Rejeté/mesure | neutre |
| bundles | Fermé/analyse | offsets ring |
| command buffers rejouables | Fermé/analyse | stabilité 0 |
| `statememo` | Fermé/analyse | saved=0 |
| `pipememo` | Fermé/analyse | base déjà élaguée |
| `gridanchor` | Fermé/analyse | grille précise |
| `fifospin` | Fermé/analyse | code mort |
| `lodcull` | Gelé/décision | étude seule |
| `smallcull` | Gelé/décision | visuel, hors périmètre sans accord |
| `drawbatch` | Gelé/décision | crash, fix à valider |
| `mirror-lite` | Actif (coût prouvé, cadence à prouver) | Δdraw −4,4 ms [−5,2 ; −3,5] prouvé (`MIRROR-ROBUSTNESS`) ; ≥3 vb borné ≈ −6 pts, session propre requise. L'ancien « clos-neutre » (06:21–06:37 ABBA, cumul contaminé 15 vs 14,3 µs/draw) est **révoqué** — ne pas réintroduire |
| `ringmap` | Gelé/décision | `ringmap-0455` corrompu (re-map impossible), `ringmap-fix` à livrer |
| `frustumcull` | Actif | — |
| `pipecache` | Actif | à confirmer deux-boots |
| `texmemo2`/`bindmemo`/`ringbatch` | Actifs | compléments sous le seuil |
