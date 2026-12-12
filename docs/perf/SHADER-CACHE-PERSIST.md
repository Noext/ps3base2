# SHADER-CACHE-PERSIST — SPIR-V Xbox persiste

**Cache disque** (`shader_compiler.cpp:115-176`, `rsx_renderer.cpp:889`) : sous `shader_cache/` relatif — donc `LocalState\` sur Xbox, persistant entre runs et DLL. Deux `.spv` par programme : SPIR-V 1.6 (Vulkan) et 1.5 (wgpu), clé FNV-1a(stage+source GLSL), wgpu XOR `0x57504755`. Écrit après glslang (tmp+`filesystem::rename`), relu à chaque compilation, **sans log hit/miss**. Aussi : `pipelines.bin` (Vulkan seul) et `wgpu-pipeplan.bin` PPK2. Les 64 `shader_<hash>.spv` dumpsés vivent en racine CWD, hors cache.

**Logs A/B Xbox bindlayout :** 0 `shader_cache|cache hit|cache miss` — rien ne prouve un hit. Les 61/62 `shader dumped` = chaque premier `module_from_spirv` (miss RAM `g.{vs,fs}_modules`), mots venus du disque ou de glslang : modules wgpu, pas des recompilations GLSL prouvées. `pipeplan: 0 keys loaded`, 0 écriture.

**Reste à chaud :** glslang sauté (pool async), mais naga/D3D12 rejoués au 1er usage, thread RSX : `CreateShaderModule` 61–65 ms (seul >40 ms loggé), `CreateRenderPipeline` médiane 139/144 ms, max 696/741 ms.

**Conclusion :** le cache SPIR-V persiste (mkdir+rename corrects) ; seul le pipeplan A/B est gelé — `std::rename` Windows refuse l'écrasement, pas de mkdir côté wgpu (corrigé `b5ec04d4`, branche `perf/precreate`, absent de `perf-final`). Modules et pipelines ne persistent jamais : la pré-création doit rejouer module+pipeline au chargement, depuis plan+mots du run précédent, hors draw.
