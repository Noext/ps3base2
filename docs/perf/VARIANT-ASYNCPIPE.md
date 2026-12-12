# V9 — création asynchrone des pipelines

Base `76ae9448`, branche `perf/asyncpipe`, Harbor `asyncpipe-1837`,
aucun run. NAS `_candidates/gta/asyncpipe-1837.dll` (64 486 400 o),
md5 `28d1a0b6…`, préflight OK. Seul diff : `wgpu_backend.cpp`
(+113 l., aucun `lv2/`).

`wgpuDeviceCreateRenderPipelineAsync` existe (wgpu-native v29,
`webgpu.h:6313`) ; `PipelineCache` DX12 toujours absent (V4). Dans
`pipeline_for`, un pipeline manquant part en async
(`AllowProcessEvents`) ; récolte en tête via
`wgpuInstanceProcessEvents` (`WaitAny` panique ici, mesuré). En
attendant : dernier pipeline compatible (mêmes formats, topologie,
entrées vertex) ou draw sauté comme avant. `PS3BASE_ASYNC_PIPE=0`
restaure le synchrone.

À voir : 0 blocage >50 ms sur pipeline, spikes famille 1 ↓, aucune
image qui saute un draw. Risque : repli visuellement faux tant que le
pipeline n'est pas prêt ; callback jamais reçu = jamais caché.
