# Chaîne mirror Linux — 100 % (RADV, rejeu)

Base `0db9c388`, instrument `5f862751`. Rejeu `capture-cutscene.gta`,
3 reps, 10 410 draws régime/rep, `LEDGER_PROBE=1`, `BG_CACHE=1`.
Médianes ; `residual_ns=0` partout.

| phase | µs/draw | % | o/draw | appels/draw |
|---|---:|---:|---:|---:|
| pre | 0,47 | 3,1 | — | — |
| pipeline | 0,24 | 1,6 | — | look. 1,00 hit 0,23 |
| guard | 8,61 | 56,9 | — | flush producteurs |
| begin | 0,23 | 1,5 | — | ouverture/bascule |
| vert | 1,67 | 11,0 | 5 000 | ring_up 2,00 res 4,00 |
| index | 0,45 | 3,0 | 1 379 | — |
| units* | 2,44 | 16,1 | 7 685 | wbuf 0,013 tex-hit 0,85 |
| bindgrp | 0,80 | 5,3 | — | créa. 0,000 hit 1,00 |
| draw | 0,04 | 0,3 | — | `DrawIndexed` 1,00 |
| tail | 0,25 | 1,6 | — | chunk 0,00 |

\* dans `units` : uniformes 1,56, upload 0,17. Hors draw :
`frame_flush` 1 610 µs/rep. Total médian 15,14 µs/draw.

**Résidu Xbox 3,6 µs.** Attribué à `guard` (scans ×16 + flushes
producteurs) et `begin` (ouverture + flushes partageantes).
`DrawIndexed` seul : 0,04 µs/draw — le coût différé des `Set*` se
paie en `guard`/`begin`.

**Anomalies.** 1) `guard` 56,9 %, sans doute amplifié par la charge
du bac (~30–50) ; à re-mesurer à vide. 2) `chunk_flush=0` :
`CHUNK_DRAWS` absent des runs. 3) FNV/PPM non émis par le rejeu ;
preuve pixel à refaire. Monde non rejoué : disque absent du bac.
