# BINDLESS2-MESURE — pourquoi l'étape 2 seule ne paie pas

Date : 14/12. Branche `perf/ssbo` (base 59672c8d). **Aucun code du lift modifié.**

## 1. Chiffre de départ (hors console)

Harnais déterministe existant (`/workspace/replay`), backend réel
(`runtime/src/gpu/wgpu_backend.cpp`) contre le mock WebGPU : 4 trames × 900 draws,
4 unités texture réelles (2 samplers distincts), 150 jeux de textures distincts,
600 textures de contenu différent. Compteurs par trame :

| variante | bgcrea | setbg | write_bytes | errors |
|---|---|---|---|---|
| `PS3BASE_SSBO=0` (avant étape 1) | 900, 900, … | 900 | 29 951 968 | 0 |
| `PS3BASE_SSBO=1` (état actuel) | 150, 0, 0, 0 | 900 | 22 587 160 | 0 |

Ce que l'étape 1 a supprimé : les **créations** de groupe (900/trame → 0 en régime).
Ce qui reste : **900 `SetBindGroup`/trame**, soit 1 par draw, incompressible dans cette
architecture. À 2,9 µs l'appel : 2,6 ms/trame (3,2 ms à 1100 draws).

Note : `PS3BASE_SSBO=1` active aussi le cache de bind groups (`uniform_dyn_enabled()`
= `ssbo_enabled() || bg_cache_enabled()`). Avec SSBO, `PS3BASE_WGPU_BG_CACHE` ne change
plus rien (150 créations dans les deux cas).

## 2. Support de la cible (vérifié)

Headers réellement compilés : `third_party/wgpu-native/include/webgpu/{webgpu.h,wgpu.h}`
(v29.0.1.1, wgpu-types 29.0.3).

- `WGPUNativeFeature_TextureBindingArray = 0x00030006` (`wgpu.h:191`) — tableaux de
  textures indexés par une valeur **dynamiquement uniforme**. Pas de
  « SAMPLED_TEXTURE_BINDING_ARRAY » : le non-uniforme est une feature séparée
  (`…_NonUniformIndexing = 0x00030007`, inutile ici).
- `WGPUNativeFeature_PartiallyBoundBindingArray = 0x0003000A` — table partiellement liée.
- Limites : **absentes de `WGPULimits`**, présentes dans `WGPUNativeLimits`
  (`wgpu.h:1193`) : `maxBindingArrayElementsPerShaderStage`,
  `maxBindingArraySamplerElementsPerShaderStage`, à chaîner dans `requiredLimits`.
- **DX12 : supporté**, mais tout-ou-rien et conditionnel : `wgpu-hal 29.0.3`
  `dx12/adapter.rs` pose les 5 features (dont `TEXTURE_BINDING_ARRAY` et
  `PARTIALLY_BOUND_BINDING_ARRAY`) si `ResourceBindingTier ≥ T3` **et** SM ≥ 5.1.
  Tier 1/2 ⇒ feature absente ⇒ repli obligatoire sur la console.
- C API : `WGPUBindGroupLayoutEntryExtras.count` pour la taille du tableau (le champ
  `bindingArraySize` de `webgpu.h` est **ignoré** par 29.0.1.1 : `conv.rs` ne lit que
  les extras) et `WGPUBindGroupEntryExtras.textureViews/samplers` pour les éléments.
- naga 29 : `binding_array` géré en SPIR-V et en HLSL (`textures[idx]`, `NonUniform`
  seulement si l'index ne l'est pas).

## 3. Le blocage

Message présent dans la bibliothèque (wgpu-core 29) :

> Bind groups may not contain both a binding array and a dynamically offset buffer
> Bind groups may not contain both a binding array and a uniform buffer

Or l'étape 1 a mis les quatre blocs uniformes du draw dans une arène lue par des
**offsets dynamiques** (`hasDynamicOffset = true`, `SetBindGroup(pass, 0, bg, 4, dyn)`).
Conséquences :

1. les offsets font partie de l'appel `SetBindGroup` : changer d'uniforme par draw
   **impose** un appel par draw, même si l'objet groupe est identique ;
2. la table de textures ne peut pas vivre dans ce groupe (interdit), donc elle ne peut
   pas « emporter » le `SetBindGroup` avec elle.

Une table bindless parfaite (0 création, 0 rebuild) laisserait donc
**900 → 900** `SetBindGroup`. Le chiffre « setbg 1100→≈1/trame » du document de design
supposait `draw_id` (uniforms indexés), pas des offsets dynamiques.

## 4. Condition pour que le levier paie

Il faut un canal d'index par draw **sans appel FFI** :

- `draw_id = firstInstance` du `DrawIndexed` (feature `INDIRECT_FIRST_INSTANCE`), porté au
  fragment par un flat varying. Vérifié : l'interface miroir ne déclare que **15 variables**
  (locations 1..15), la limite est 16 et location 0 est libre — le varying passe sans retirer
  quoi que ce soit, contrairement à ce que supposait le document de design. Réserve : sur
  DX12 `gl_InstanceID`/`gl_InstanceIndex` sont fusionnés, donc pas de `firstInstance` par
  soustraction ; un draw instancié (instanceCount > 1) doit rester sur le chemin actuel ;
- uniforms dans un SSBO indexé par `draw_id` (adresse de lecture seule qui change),
  groupe 0 sans offset dynamique ⇒ bindé une fois par passe ;
- la table de textures (arrays 2D/1D/cube/3D + samplers, `PARTIALLY_BOUND`) peut alors
  vivre dans ce même groupe ou dans un second, et n'est reconstruite qu'à l'apparition
  d'une vue (append), pas par draw.

Gain alors : ~1100 appels supprimés × 2,9 µs ≈ **3,2 ms/trame**, plus 1 appel `SetImmediates`
si l'on préfère les push constants au varying. Étape 3 (multi-draw par plage d'état) ajoute
la suppression des `SetVertexBuffer`/`SetIndexBuffer`/`DrawIndexed` : même arithmétique
par appel supprimé, mais elle exige le même `draw_id` et `INDIRECT_FIRST_INSTANCE`.

## 5. Conclusion

Étape 2 non implémentée : dans la forme actuelle de l'étape 1, elle ne réduit aucun appel
FFI et ajoute deux surfaces de risque (feature absente en Tier < 3 sur console ; layout
shader à deux sets non validable hors console — le mock ne compile pas le SPIR-V).
La dépense utile est le canal `draw_id`, à faire avant (ou avec) la table.

## 6. Recette de reproduction

```
# sandbox ps3-build-gta, harnais /workspace/texprobe (copies de /workspace/replay)
g++ -O1 -std=c++17 -DPS3BASE_HAVE_WGPU=1 \
    -include /workspace/replay/win_shim.h -include climits -include mutex \
    -I runtime/include -I third_party/wgpu-native/include -I runtime/src/gpu \
    -c wgpu_backend.cpp replay_tex.cpp mock_webgpu.cpp stubs.cpp
PS3BASE_WGPU=1 ./replay_tex out 4 900 300      # état actuel
PS3BASE_WGPU=1 PS3BASE_SSBO=0 ./replay_tex out 4 900 300   # avant étape 1
```
