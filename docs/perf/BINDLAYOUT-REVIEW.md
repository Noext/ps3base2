# bindlayout `4ac42364` — audit pré-A/B Xbox

Parent `b410ec28` ; diff 3 fichiers ≡ `b410ec28..adcdfdcb`. Exclus :
`CMakeLists`, `pipekey_roundtrip` (copie `PipeKey` périmée), `RAPPORT-FINAL`.

## Hunks réels (`wgpu_backend.cpp`)

- L621–628 `Device` : layouts par masque, `curr_layout`, compteurs.
- L652,683,694 `PipeKey.layout_mask` (padding queue, 96 o) ; `==`/fold/`canon`.
- L2348–2395 réflexion SPIR-V : `OpDecorate` 33/34 + `OpVariable` 59,
  masque 20 b (VS 16–19/80–83, FS 32–47/96–111) ; illisible → legacy.
- L2410–2486 `make_mask_layouts` : 4 uniforms + paires déclarées (FS7 1D),
  cache/masque, repli legacy si refus.
- L2569–2580,2509 masque dans `PipeKey`+fold (cache par hash).
- L2595,2602,2621,2976 pose `curr_layout` partout ; `rp.layout` variante.
- L5366 `bind_for` saute les paires non déclarées ; L5485 mot masque
  dans clé BG ; L417 `BgKey v[56]` (50 ≤ 56).
- `draw_capture` : compteurs `[10..14]`.

## 44 → 14,8

Restent 4 uniforms + paires déclarées. Disparaissent : dummy tex+sampler
par unité non déclarée, jamais lue (`used_tex_`). Vues conservées identiques.

## Cas limites

Échantillonnée hors masque (morte éliminée, `DescriptorSet≠0`, sybil) →
magenta silencieux : seul risque. Déclarée non alimentée → dummy legacy,
sûr. Cube/3D : 2D sauf FS7, comme legacy. `BG_CACHE` OFF : frais, sûr ;
ON : clé inclut masque. Pipeplan `b410` → masque 0 legacy ; purger.

## D3D12 vs RADV

wgpu-hal D3D12 `create_bind_group` : copie handles SRV, buffer d'index
samplers alloué/mappé par groupe, upload heap GPU — ∝ entrées. Vulkan :
`vkUpdateDescriptorSets` sur handles existants. Chaud D3D12 (961 misses/
10 000) : gain `units/upload` ; RADV : gain `create`.

Paquet vs `0db9c388` : `guard_sampled_before_draw` restauré pré-fix
(invalidation de map en itération) — à exclure du binaire Xbox.

**Xbox** : 0 erreur, FNV/PPM identique, `bgentries≈14,8`, layouts stables.

**Verdict : sûr pour A/B** ; avant déploiement, retirer `guard_*`.
