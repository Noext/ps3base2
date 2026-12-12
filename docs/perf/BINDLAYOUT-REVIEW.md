# bindlayout `4ac42364` — audit pré-A/B Xbox

Parent `b410ec28` ; diff 3 fichiers ≡ `b410ec28..adcdfdcb`. Exclus :
`CMakeLists`, `pipekey_roundtrip`, `RAPPORT-FINAL`.

## Hunks réels (`wgpu_backend.cpp`)

- L621 layouts par masque, `curr_layout`, compteurs.
- L652,683,694 `PipeKey.layout_mask` (padding queue, 96 o).
- L2348–2395 réflexion SPIR-V : `OpDecorate` 33/34 + `OpVariable` 59,
  masque 20 b (VS 16–19/80–83, FS 32–47/96–111) ; illisible → legacy.
- L2410 `make_mask_layouts` : 4 uniforms + paires déclarées (FS7 1D).
- L2569,2509 masque dans `PipeKey`+fold ; L2595,2976 pose partout.
- L5366 `bind_for` saute non-déclarées ; L5485 masque en clé BG ;
  L417 `BgKey v[56]` (50 ≤ 56). `draw_capture` : compteurs `[10..14]`.

## 44 → 14,8

Restent 4 uniforms + paires déclarées. Partent : dummy tex+sampler par
unité non déclarée, jamais lue. Vues conservées identiques.

## Cas limites

Échantillonnée hors masque (morte éliminée, `DescriptorSet≠0`, sybil) →
magenta silencieux : seul risque. Déclarée non alimentée → dummy legacy,
sûr. Cube/3D : 2D sauf FS7, comme legacy. `BG_CACHE` OFF : frais, sûr ;
ON : clé inclut masque. Pipeplan `b410` → legacy ; purger.

## D3D12 vs RADV

wgpu-hal D3D12 `create_bind_group` : copie handles SRV, buffer d'index
samplers alloué/mappé par groupe, upload heap — ∝ entrées. Vulkan :
`vkUpdateDescriptorSets` sur handles existants. Chaud D3D12 (961 misses/
10 000) : gain `units/upload` ; RADV : gain `create`.

Paquet vs `0db9c388` : `guard_sampled_before_draw` restauré pré-fix
(invalidation en itération) — exclure du binaire Xbox.

**Xbox** : 0 erreur, FNV identique, `bgentries≈14,8`, layouts stables.

**Verdict : sûr pour A/B** ; avant déploiement, retirer `guard_*`.
