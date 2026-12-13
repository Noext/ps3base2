# RECORD-PLAN — couper le `record` (17,7/24,6 ms de `draw`)

**Objectif** : **≥3 vb ≈ 0 en marche** (56,0 % = 29,2 % à 3 vb + 26,8 % à ≥4 vb). **Jalon** : 0 ≥4 vb (26,8 %) — pas l'objectif : à 0 ≥4 vb, les 29,2 % à 3 vb restent des spikes visibles ; **30 fps sans spike exige ≥3 vb ≈ 0**. `RECORD-BREAKDOWN` en cours ; ce plan cadre la campagne (image identique, un changement/variante). Verdict par variante : `% ≥3 vb`, `% ≥4 vb` (fenêtre, n) + `Δ draw ms` mécanisme.

| Poste `record` | Levier existant (gain attendu) | Sans levier : variante à construire (1 phrase) |
|---|---|---|
| `SetPipeline` | `pipememo-2128` : sauter l'appel si pipeline inchangé (à chiffrer) | — |
| `SetBindGroup` | `bindmemo-2142` ; `texmemo2-2134` (slot tex) ; `statememo-2023` (poste 16,5 ms/img) — un seul mémo en pile | — |
| `SetVertexBuffer`/`IndexBuffer` | `vslots2-2156` : 1 buffer entrelacé/draw | — |
| `DrawIndexed` | — | `drawbatch` : coalescer les draws contigus de même état en un `DrawIndexed` à offset index recalé (aucun state change entre eux ⇒ dessin identique). |
| Uniforms / uploads ring | `unifone-2206` (ring unique ≈1 reserve/draw) ; `ringbatch-2137` (batch emits) | — |
| Clear | `clearless-2011` : ≤0,5 ms/img | — |
| Compteurs, verrous, poll | — (`pollless-2120` rejeté : 226 vs 48 spikes/min) | `counterbatch` : émettre compteurs/verrous en fin de chunk seulement (aucun poll retiré). |

| Ordre | Variante | Gain/risque | Verdict exigé |
|---|---|---|---|
| 1 | `pipememo-2128`, `bindmemo-2142` | déjà bâtis, jamais testés ; risque invalidation (P1) | `skipped/emitted`, puis les 2 % vb + `Δ draw` (IC95 exclut 0, ≥1 ms/img) |
| 2 | `unifone-2206`, `texmemo2-2134` | déjà bâtis ; classe c (P2 avant verdict) | idem + P2 |
| 3 | `vslots2-2156`, `ringbatch-2137` | déjà bâtis ; préflight `vslots2` à rejouer, classe c | idem + P2, 1 buffer/draw |
| 4 | `drawbatch` (à construire) | gros si contigus nombreux ; risque ordre/states | idem + draws/img inchangés, P2 |
| 5 | `counterbatch` (à construire) | faible, borné au breakdown ; risque faible | idem, compteurs finaux identiques |

**Déjà bâti, jamais testé** (`ARTIFACTS-INDEX`) : `bindmemo-2142`, `pipememo-2128`, `vslots2-2156`, `unifone-2206`, `texmemo2-2134`, `ringbatch-2137` — gain immédiat potentiel. Un mémo à la fois, validé solo contre A contemporaine ; sans `frames.bin`, session invalide.
