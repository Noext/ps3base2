# BINDLESS40 — table de textures en fenêtres de 32

**Limite confirmée.** `Binding index 40 is greater than the maximum number 40`
est `CreateBindGroupLayoutError::InvalidBindingIndex` (wgpu-core 29) :
`binding >= limits.maxBindingsPerBindGroup`. Ce 40 était **demandé par le
build** alors que le layout monte au binding 111 — le layout legacy (44 entrées)
cassait aussi, d'où le monde jamais atteint. L'adaptateur annonce
`maxBindingsPerBindGroup = u32::MAX` et
`maxBindingArrayElementsPerShaderStage = 2^20` (DX12 T3) ; le build demande
désormais ces valeurs.

**Fragmentation.** Un groupe par **fenêtre de 32 entrées** par tableau (31 paires
+ le dummy en index 0), construit à la demande, clé (fenêtre vertex, fenêtre
fragment), reconstruit quand sa fenêtre se remplit. Paires sur deux fenêtres ⇒
repli par draw (même layout, aucun draw sauté).

**Gain.** 900 → **10** `SetBindGroup` par image (155 la première), ≈2,5 ms de FIFO
à 2,9 µs. Coût : +256 o/draw de record (+1,0 % de `write_bytes`).

**Rejet définitif** : toute erreur de validation en console ferme le bindless.
