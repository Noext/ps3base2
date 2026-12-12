# VARIANT-PIPECACHE (V4) — ZÉRO

Aucune API wgpu `PipelineCache` exploitable en D3D12 (wgpu-native
v29.0.1.1, headers + lib vérifiés) :

- C : 0 type `WGPUPipelineCache`, 0 `wgpuDeviceCreatePipelineCache`,
  0 champ cache dans `WGPURenderPipelineDescriptor`, 0 symbole exporté.
- Seul `WGPUNativeFeature_PipelineCache` (`wgpu.h:601`) : « Vulkan /
  DX12 unimplemented ». Rust `create_pipeline_cache` : Vulkan seul ;
  DX12 = issue gfx-rs/wgpu #8526 ouverte. Aucun blob D3D12 exposé.
- Branche `perf/pipecache` = `76ae9448` (= `c36ba73b`) + `poll_wait.h`
  seul (requis par `rsx_renderer.cpp:2`, absent de la base). Aucun
  changement de rendu.
- Alternative la plus proche : V1 pré-création au chargement
  (`perf/precreate`). V4 nul = contrôle négatif de file.
