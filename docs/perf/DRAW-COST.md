# DRAW-COST — coût CPU/draw sur 76ae9448 (analyse, aucun run)

`record` 15,48 ms (`phase[6]`, `rsx_renderer.cpp:4711`) : lookup → `wgpu::draw` (`wgpu_backend.cpp:4092`) + chunk. 1 048 draws/image ≈ 14,8 µs/draw. Le `before` (bind 3,19 ; vertices 1,73) est hors `record` : l’attente seule ne suffit pas.

Chemin : gardes/target (:4104,:4228), `pipeline_for` (:1243), `SetPipeline` élidé (:4426), vertex/index ring (:4500,:4508), `bind_for` (:3320), blend élidé (:4585), `DrawIndexed` (:4594), sondes (:4538,:4781). Sonde ledger `c36ba73b` : mirror 17,4 µs/draw (+15 %).

Pollless-2052 : mirror 17/16, before 6, record 15,6/16,3 ms, BG 2,92 M hits/2128 miss, uploads 3,02 M ; timers à 0, `drawprof` absent, CSV vide. Les 15,48 ms n’existent qu’en sonde.

Retenue seule : `texmemo2` — (vue,sampler) par unité resservis si clé complète identique (pixels, hash, format, mapping, surface, sampler, passe), génération aux évictions, succès seuls. Plafond 1,18 µs/draw. Preuve : `texmemo saved/emitted`, `bind_for units`, mirror, readback identique.

| # | Poste (`wgpu_backend.cpp:`) | µs/draw | Variante |
|---|---|---:|---|
| 1 | chunkpost End+Finish+Submit/400 (:4691) | 6,66 | `submitbatch2`* |
| 2 | uniforms 4×reserve+memcpy (:3475) | 2,30 | `unifone` |
| 3 | unités upload+views+sampler (:3567) | 1,18 | `texmemo2` |
| 4 | vertex/slot SetVertexBuffer (:4500) | ~1,40 | `vslots2` |
| 5 | clé BG+SetBindGroup hit (:3770) | 0,36 | `bindmemo`† |
| 6 | flushs stage parasites (:3427) | n.i. | `ringbatch` |
| 7 | pipeline count+find (:1247) | 0,11 | manquante |
| 8 | sondes/re-lookups (:4538) | ~3,6‡ | `constmemo` : manquante |

\* Submit seul ; Finish non adressé. † `perf/bind`, non portée. ‡ Résidu non couvert.
