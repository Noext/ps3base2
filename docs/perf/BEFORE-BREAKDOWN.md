# Before mirror — breakdown (86,9–148,9 s)

`drawprof2` : `rsx_renderer.cpp::draw()` `_rd_t0` (:3543) → `_rd_t1` (:4928) ; mirror = `wgpu::draw(win)` (:4930) → `_rd_t2` (:4931), division entière cumulée (:4938) : « 6 » = [6,7) µs/draw depuis draw 0, warmup inclus. `t0..t3` wgpu (:5814/:5959/:6156/:6175) = intérieur mirror (pipeline, uploads vertex/index), gatés `ledger_probe_on`, sonde seule — hors `before`.

Phases (reset/60 presents, :6067) ÷ draws/present (draws/s `counters` ÷ presents/s des logs) : 1035 réf., 1249 sonde, 1211 base76. Σ p0..p5 = 6,21 µs/draw réf. (~6,4 ms/trame, ~17 % de 37,9 ms), 7,71 base76 ; écart aux bornes = record pré-mirror non isolé.

| poste (code, `rsx_renderer.cpp`) | réf. µs/draw | base76 µs/draw | % before réf./base76 | source |
|---|---|---|---|---|
| programs p0 — vp/fp, cibles (:3579→3613) | 0,46 | 0,38 | 7,5 / 4,9 | phases réf. `L23752` 86,927 ; base76 `L21572` 88,567 |
| indices p1 — build fusionné, scissor (:3614→3692) | 0,18 | 0,21 | 2,9 / 2,7 | idem |
| textures+ubo p2 (:3693→3909) | 3,80 | 3,71 | 61,2 / 48,1 | idem |
| └ bind p7 — `bind_texture` ×16 (:3705→3740) | 3,19 | 3,07 | 51,4 / 39,8 | idem |
| └ ubo hors bind (uploads `:3903`) | 0,61 | 0,64 | 9,9 / 8,3 | p2 − p7 |
| vertices p3 — décodage attributs (:3910→4198) | 1,73 | 3,38 | 27,8 / 43,8 | idem |
| misc p4 — `PipelineKey` (:4199→4232) | 0,03 | 0,02 | 0,4 / 0,3 | idem |
| pipeline p5 — lookup Vulkan (:4233→4308) | 0,01 | 0,01 | 0,2 / 0,1 | idem |
| record pré-mirror — `begin_pass`, vkCmd*, `DrawInputs win` (:4309→4928, win :4498) | non isolé | non isolé | — | écart bornes ci-dessous |
| Σ p0..p5 (régime) | 6,21 | 7,71 | 100 | sonde : 5,97 (`L26644` 88,238) |
| before cumulé lu (`drawprof2`) | [6,7) | [9,10) | — | réf. `L23761` 86,939 ; base76 `L21220` 86,923 ; sonde [7,8) `L26233` 86,928 |
| before marginal fenêtre | [5,29–7,71) | [8,32–10,68) | — | deltas cumulatifs sur la fenêtre |

**Régression base76.** Σ +1,50 µs/draw, vertices +1,65 (1,73→3,38) ; programs −0,09, textures+ubo −0,09. Cumulé lu (+3) inclut warmup (1res lignes 37 vs 23 µs). `vtxcache` (base76 seul) : 3,29 hits/draw, copy 0,88, decode 0,03, hash 0,000 µs/draw (`L21575`) — < +1,65 mesuré ; `find`/LRU non timer. Probable, non prouvé.

**Anomalies.**
- `bind_for detail` = 0 en réf./base76 : timers gatés (`wgpu_backend.cpp:3093`) → non mesuré. Sonde 6,15 µs/draw (uniform 2,30, units 3,48 dont upload 0,19, cachekey 0,26, set 0,10 ; `L26248`), mais tail mirror (après `t3`, :6208) — hors `before`.
- `appels/trame` médianes 0 partout (`L23774`/`L26246`/`L21239`) : créations wgpu ≈0/draw ; coût `before` = CPU renderer.
- Troncature : marges ±1,2 µs ; `phases` reset/60 presents = instrument régime.
