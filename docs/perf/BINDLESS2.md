# BINDLESS2 — table de textures : cible OK, levier nul dans la forme actuelle

**Faisable côté cible.** wgpu-native v29 expose `WGPUNativeFeature_TextureBindingArray`
(DX12 si ResourceBindingTier ≥ T3 et SM ≥ 5.1 ; Vulkan 1.2+), `PartiallyBoundBindingArray`,
et les limites `maxBindingArrayElementsPerShaderStage` / `…Sampler…` via `WGPUNativeLimits`
chaînée dans `WGPULimits`. Piège vérifié : 29.0.1.1 **ignore** `bindingArraySize` ; il faut
`WGPUBindGroupLayoutEntryExtras.count` et `WGPUBindGroupEntryExtras.textureViews`.

**Mais le gain est nul tel que l'étape 1 est construite.** wgpu interdit une binding array
dans un groupe qui porte un buffer à offset dynamique. Les quatre uniformes du draw sont dans
l'arène SSBO, bindée avec offsets dynamiques : chaque draw exige donc son `SetBindGroup`,
quel que soit le sort des textures.

Mesure hors console (4 × 900 draws, 4 unités, 150 jeux distincts, mock) : `SetBindGroup`
900/trame avant **et** après ; `CreateBindGroup` 900 → 150 → 0 dès l'étape 1. Les 3,2 ms
(1100 × 2,9 µs) restent inaccessibles sans canal `draw_id`.

**Suite** : `draw_id = firstInstance` + flat varying — l'interface n'utilise que 15/16 variables,
location 0 est libre, donc rien à retirer — uniforms indexés dans le SSBO, groupe 0 stable,
`setbg` 1100 → ≈1 ; le multi-draw supprime en plus les draw calls.
