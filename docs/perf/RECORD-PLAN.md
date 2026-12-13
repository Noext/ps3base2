# RECORD-PLAN — couper le `record` (17,7/24,6 ms de `draw` ; médianes `frames.bin` sur `76ae9448`, `GUEST-TIME-LEDGER@b8bc7f92` — cf. `RECORD-CLAIMS-AUDIT.md`)

**Objectif** : **≥3 vb ≈ 0 en marche** (56,0 % = 29,2 % à 3 vb + 26,8 % à ≥4 vb). **Jalon** : 0 ≥4 vb (26,8 %) — pas l'objectif : à 0 ≥4 vb, les 29,2 % à 3 vb restent des spikes visibles ; **30 fps sans spike exige ≥3 vb ≈ 0**. `RECORD-BREAKDOWN` en cours ; ce plan cadre la campagne (image identique, un changement/variante). Verdict par variante : `% ≥3 vb`, `% ≥4 vb` (fenêtre, n) + `Δ draw ms` mécanisme.

| Poste `record` | Levier existant (gain attendu) | Sans levier : variante à construire (1 phrase) |
|---|---|---|
| `SetPipeline` | `pipememo-2128` : sauter l'appel si pipeline inchangé (**non sourcé, à chiffrer** ; `SetPipeline` déjà élagué en base `76ae9448` 0.8.262.0 `g_cur_pipeline` — gain attendu ≈0, cf. `RECORD-CLAIMS-AUDIT.md`) | — |
| `SetBindGroup` | `bindmemo-2142` (borne 0,36 µs/draw ≈0,38 ms/img, `DRAW-COST@ec0b1939` sur `76ae9448`) ; `texmemo2-2134` (borne 1,18 µs/draw ≈1,24 ms/img, idem) ; ~~`statememo-2023`~~ **écarté (inopérant)** : offsets du ring strictement croissants par draw ⇒ `saved=0` par construction, et le « poste 16,5 ms/img » était le total du `record` base76 mal attribué — cf. `STATEMEMO-DEAD.md` | — |
| `SetVertexBuffer`/`IndexBuffer` | `vslots2-2156` : 1 buffer entrelacé/draw (borne ~1,40 µs/draw ≈1,47 ms/img, `DRAW-COST@ec0b1939` sur `76ae9448`) | — |
| `DrawIndexed` | — | `drawbatch` : coalescer les draws contigus de même état en un `DrawIndexed` à offset index recalé (aucun state change entre eux ⇒ dessin identique). |
| Uniforms / uploads ring | `unifone-2206` (ring unique ≈1 reserve/draw ; borne 2,30 µs/draw ≈2,41 ms/img, `DRAW-COST@ec0b1939` sur `76ae9448`) ; `ringbatch-2137` (batch emits, poste non isolé — **non sourcé**) | — |
| Clear | `clearless-2011` : ≤0,5 ms/img (borne 0,3–0,5 ms/img, `RECORD-COMPOSITION@8bac65ae` **base76** — à re-mesurer sur `76ae9448`) | — |
| Compteurs, verrous, poll | — (`pollless-2120` rejeté : 226 vs 48 spikes/min) | `counterbatch` : émettre compteurs/verrous en fin de chunk seulement (aucun poll retiré). |

| Ordre | Variante | Gain/risque | Verdict exigé |
|---|---|---|---|
| 1 | `pipememo-2128`, `bindmemo-2142` | déjà bâtis, jamais testés ; risque invalidation (P1) | `skipped/emitted`, puis les 2 % vb + `Δ draw` (IC95 exclut 0, ≥1 ms/img) |
| 2 | `unifone-2206`, `texmemo2-2134` | déjà bâtis ; classe c (P2 avant verdict) | idem + P2 |
| 3 | `vslots2-2156`, `ringbatch-2137` | déjà bâtis ; préflight `vslots2` à rejouer, classe c | idem + P2, 1 buffer/draw |
| 4 | `drawbatch` (à construire) | gros si contigus nombreux ; risque ordre/states | idem + draws/img inchangés, P2 |
| 5 | `counterbatch` (à construire) | faible, borné au breakdown ; risque faible | idem, compteurs finaux identiques |

**Déjà bâti, jamais testé** (`ARTIFACTS-INDEX`) : `bindmemo-2142`, `pipememo-2128`, `vslots2-2156`, `unifone-2206`, `texmemo2-2134`, `ringbatch-2137` — gain immédiat potentiel. Un mémo à la fois, validé solo contre A contemporaine ; sans `frames.bin`, session invalide. `statememo` **écarté (inopérant)** — cf. `STATEMEMO-DEAD.md`. **Règle mémo** : tout levier qui mémoïse un état doit prouver que des draws consécutifs partagent cet état sur la base cible — sinon `saved=0` dès la conception.
