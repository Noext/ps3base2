# Pass-count Xbox — réel vs proxy « ~18 »

> **Note réalignement (12/12)** : les structures décrites ici (`LivePass`,
> `PendingClear`, `guard_sampled_before_draw`, `live_flush_pass`, passes
> multiples par cible) sont celles de `perf/base76` (`0db9c388`),
> **absentes de `76ae9448` (`c36ba73b`, référence Xbox)** — voir
> `ARCH-ALIGNMENT.md`. Ne pas appliquer les devis ci-dessous à la référence.


`precreate/bindlayout A|B` + `smoke-203426`, fenêtre `ly+5,2..+65,2 s` :

| /flip | `ly` | hors fenêtre |
|---|---:|---:|
| `BEGINPASS` | 0 | 6,0–6,1 (B : 5,0) |
| `submit(frame)` | 1,00 | 1,00 |
| chunks réels (log 1/4) | 2,7–3,2 | 2,7 |
| passes estimées | 6–7 | 6–7 |

`ENDPASS`/`live_flush`/`chunkpost`/`ledger` : 0 ligne. Zéro en fenêtre = artefact : `passtrace` plafonné (4 000, `:1963`) s'éteint ~55 s, avant `ly-` (~88 s). Hors fenêtre : `BEGINPASS` direct, blocs de 60 flips.

Modèle : `begin_pass:1861` n'ouvre que si la PassKey (couleur,depth) n'est pas vivante — switch = pointeur. `flush_all_live:1608` aux chunks de 400 (`:6306`) et au present (`:6645`). Ouvertures/segment chaud : 2,28 (B : 1,91) → ~6–7 passes/flip à 1 088–1 291 draws, ~6–8 submits + forcés partagés non journalisés.

Coût : `chunkpost` 6,66 µs/draw ≈ 7,3–8,6 ms/flip / ~5 submits → ~1,2–1,5 ms/submit (Finish ~76 %). Proxy 18 passes de `PASSES.md` faux sur Xbox. Une passe en moins ≈ 0,35–1,0 µs/draw. Clears déjà en `loadOp` (B : −16 %) ; `clearless` ≤ 0,5 ms/flip.

Reco : batcher `flush_all_live` en **1 `QueueSubmit`** (ordre conservé), borne 0–1,9 µs/draw. Au-delà : minimum structurel.
