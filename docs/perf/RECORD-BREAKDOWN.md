# record décomposé — 17,7 ms/image (base `76ae9448`, analyse, aucun run)

`phase[6]` (`rsx_renderer.cpp:4074→4711`) : état Vulkan/`DynState`, stub `vk_nop` quasi gratuit, construction de `DrawInputs win`, puis `wgpu::draw(win)` entier. 17,95 ms recalculé sur `frames.bin` A1 (1074 draws) — ledger 17,7. `drawprof2` : 8 µs `before mirror` + 15–20 µs `mirror`/draw : `record` est le chemin wgpu. `bind` (3,8 ms) et `stageu` (5,0 ms) sont hors `record` dans le ledger, même chemin.

Top 3 : (1) encodage wgpu/D3D12 + copies ring vertex/index ~13–17 ms, irréductible sauf bundles (banc ×7, défaut OFF, non mesuré GTA) ; statememo/callelim sans gain. (2) `bind_for` 3,8 ms, réductible. (3) flush chunk `stageu` 5,0 ms, réductible.

| Poste | ms/image (µs/draw) | Réductible ? |
|---|---|---|
| Encodage + copies (`SetVertexBuffer`×slots, `SetIndexBuffer`, `DrawIndexed`) | ~13–17 (12–16) | Partiel : bundles ; statememo sans gain |
| `bind_for` (reserves, copies, 44 entrées, `SetBindGroup`) | 3,8 (3,5) | Oui : unifone, texmemo2, bindmemo |
| Flush chunk (`stageu_flush`, Finish/`QueueSubmit`/400) | 5,0 (4,4) | Oui : ringbatch, submitbatch2 |
| Construction `DrawInputs win` | ~2 (2) | CPU pur, non attaqué |

Leviers sur `76ae9448` : `unifone` = 1 bloc uniforme (borne 2,30 µs/draw) ; `texmemo2` = mémo (vue, sampler)/unité ; `bindmemo` = saute `SetBindGroup` redondant (rare : `dyn` change par draw) ; `pipememo` inexistant — `perf/pipe` = lookup fold+memo, `SetPipeline` déjà élagué (0.8.262.0) ; `ringbatch` = writes par chunk ; `submitbatch2` = 1 `QueueSubmit`/trame (~1,2–1,5 ms/submit supprimé).

Levier nouveau : **mapper le ring**. `ring_upload` copie dans `g_stageu` versé par `QueueWriteBuffer` au chunk ; ring `mappedAtCreation` (sans `COPY_DST`), écriture aux offsets, dé-map avant submit : copie et flush supprimés (fallback existant `wgpu_76.cpp:508`). Aucune branche ne mappe le ring. Gain estimé : 1,5–2,5 ms/image (borne `stageu` 5,0 ms).
