# V9 — création asynchrone des pipelines

Base `76ae9448` (= `c36ba73b`), branche `perf/asyncpipe` reprise,
commit code `698af0d8`, Harbor neuf `asyncpipe-posix` (`sbx_5ompwalzh2`),
aucun run. NAS `_candidates/gta/asyncpipe-posix-2043.dll` (63 584 768 o,
`.text` brute `0x39e0400` au même octet que `asyncpipe-1931`), md5
`1b8589ed8f81c2b7c1e4d85fc75d8854`, préflight OK. Seul diff code vs
`76ae9448` : `runtime/src/gpu/wgpu_backend.cpp` (+113 l., aucun
`lv2/object.h`) ; `poll_wait.h` (+42 l.) requis par `rsx_renderer.cpp`
de la base, absent de `76ae9448`, présent en build-local seulement.
Recette corrigée POSIX : `cmake/toolchain-posix.cmake` explicite
(`x86_64-w64-mingw32-g++-posix`, GCC 14-posix), `RelWithDebInfo`,
`PS3BASE_EXPORT_GATE=OFF`, `PS3BASE_BUILD_ID=asyncpipe-posix-2043`,
strip `--strip-all` : 12/12 DLL (KERNEL32=77, `libwinpthread-1.dll`
présente, aucun TLS/CondVar interdit), seul ajout fonction
`wgpu_native.dll: wgpuDeviceCreateRenderPipelineAsync` (52 fonctions
wgpu), exports identiques (6). Imports + exports identiques à
`asyncpipe-1931.dll` (même code), seul le build-id change.
`asyncpipe-1837` (win32) refusée au préflight : ne pas tester.

Note build-id : la chaîne `asyncpipe-posix-2043` est présente dans le
binaire (1 occurrence, adjacente à `unversioned`/`-dirty`) mais
l'extracteur `dll-preflight.py` lit « unversioned (explicite) » ;
verdict préflight OK, le build-id utile est celui du nom de fichier.
Les fichiers NAS sont prouvés en flux (md5 relu `1b8589ed…`).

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
