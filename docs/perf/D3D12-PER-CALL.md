# D3D12 par appel — ~7 µs/draw non chiffrés (base76, Xbox)

Mirror 17,4 = chunkpost 6,66 + bind_for 6,04 + bind+vert 1,40 + reste ~3,6
(`MIRROR-BREAKDOWN`) ; copies ~2,6 + hash ~0,5 (`MIRROR-COPIES`).

Mesures régime (`ps3base.log`, diffs 5000 draws) : `SetPipeline` 0,00
(`:5933`, élagué `:5931`), `SetVertexBuffer` 1 entrelacé (`:6058`) ≤0,3,
`SetIndexBuffer` 0,000 (`:6120`), `SetBindGroup` 0,07–0,11 (`:5275`),
`SetBlendConstant`/`DrawIndexed` 0,000 (`:6198`/`:6207`). bind_for :
uniform 2,15 + units 3,10 (upload 0,02) + cachekey 0,25. `callperf` absent
(compteurs à zéro, `CALLCOUNTER-PROBE.md`) : aucun comptage par draw.

Aval wgpu-hal dx12 : `SetPipelineState`/`IASetIndexBuffer`/`OMSetBlendFactor`
immédiats, vertex/root **différés au draw** (`prepare_draw:131`,
`update_root_elements:175`) ; barriers aux seules transitions de passe
(`:452,507,1090`), pas par draw.

| Cause | Action Linux mesurable | Gain borné | Risque |
|---|---|---|---|
| `begin_pass`+`guard_sampled` (`:5927`, scans ×16 `:2024`) non chronométrés = « non couvert » 3,6 + units pures | Chronométrer, court-circuit si aucun partage | 0–3,6 | faible/moyen |
| Rejeu d'état au draw (hal) : les `Set*` ne paient que le dirty-flag | 1 seul `SetVertexBuffer` (déjà `:6058`), élaguer `SetIndexBuffer` identique (`:6120`) | 0–1,5 | faible |
| `SetBindGroup` : set prouvé 0,1 ; offsets dynamiques mesurés 0,52→10,1 ms (`:407`) | Ne pas toucher ; mesurer avant tout | 0–0,1 prouvé | élevé si tenté |

Non mesurable sans sonde : ventilation des 3,6 µs ; validation wgpu-core
désactivée (nd `:4358`).
