# BINDLESS3 — un bind group par passe, draw_id par firstInstance

**Faisable, Series X.** wgpu-native v29 : `INDIRECT_FIRST_INSTANCE` est annoncé sans
condition par wgpu-hal dx12 (`dx12/adapter.rs:462`) ; `TEXTURE_BINDING_ARRAY`,
`PARTIALLY_BOUND_BINDING_ARRAY` et l'indexation non uniforme exigent SM ≥ 5.1 et
ResourceBindingTier ≥ T3 (`:504`). Le tier n'est pas exposé : sa présence se lit dans la
feature `TextureBindingArray`. Journaliser au démarrage
`wgpuAdapterHasFeature(…IndirectFirstInstance)` et `WGPUNativeFeature_TextureBindingArray`
(+ `…NonUniformIndexing`) avec `WGPUAdapterInfo` ; repli si absent.

**Changement.** Un groupe stable par passe : binding 0 = SSBO des enregistrements (offsets
des 4 blocs, index texture/sampler), binding 1 = arène des constantes, tableaux de
textures/samplers par unité. `DrawIndexed(…, firstInstance = draw_id)` ; le shader lit
`gl_InstanceIndex` (naga HLSL = `first_instance + SV_InstanceID`, pas `gl_InstanceID`) et le
porte en `flat out/in uint` à location 0 (15/16 utilisées). Mêmes octets de constantes
(blocs 100 % vec4, offsets 16 alignés), mêmes textures, même arithmétique. Risque : `flat`
d'un seul côté, index `noperspective`, `gl_InstanceID` — image fausse.

**Preuve** (mock, 3 × 900 draws) : 900 → 3 `SetBindGroup` par image (151 la première) ;
empreinte par draw identique (sha256 875257fe…, 0f855c86…). Le mock ne rastérise pas (PPM
constant 3cf730e8…).

**Gain** 2,6 ms (900 × 2,9 µs ; 3,2 ms à 1100). Restent 900 SetVertexBuffer, 900
SetIndexBuffer, 900 DrawIndexed.
