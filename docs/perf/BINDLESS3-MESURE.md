> **Périmé : voir `BINDLESS3B.md`** (records de 256 o dans le staging unique,
> repli sans saut de draw). Conservé comme état de `bed3032a`.

# BINDLESS3-MESURE — firstInstance + flat varying, un bind group par passe

Date : 14/12. Branche `perf/bindless3` (base `perf/ssbo`, ae0168ec). **Aucun run forge,
aucune console.** Prototype : `tools/bindless3/`.

## 1. Support de la cible (vérifié dans les sources, pas supposé)

- **`INDIRECT_FIRST_INSTANCE`** : `WGPUFeatureName_IndirectFirstInstance = 0x0A`
  (`webgpu/webgpu.h:651`, DLL 29.0.1.1 / naga 29.0.3). `wgpu-hal 29.0.3`
  `dx12/adapter.rs:458-485` l'ajoute à la liste **inconditionnelle** (« these should always
  be available on d3d12 »), donc la Series X l'a. Pour un draw **direct**, wgpu-core 29 ne
  vérifie même pas la feature (`command/render.rs:2676-2704`) ; elle n'est exigée que pour
  l'indirect (`indirect_validation/draw.rs:119`). On la demande quand même (multi-draw).
- **Tableaux de textures** : `WGPUNativeFeature_TextureBindingArray = 0x00030006`,
  `PartiallyBoundBindingArray = 0x0003000A`,
  `SampledTextureAndStorageBufferArrayNonUniformIndexing = 0x00030007`
  (`wgpu.h:191/215/261`). `dx12/adapter.rs:497-511` ne les pose que si
  `shader_model >= V5_1 && ResourceBindingTier >= T3`. Series X = SM 6.x, RBT 3.
- **Le tier n'est pas exposé** par WebGPU. Le proxy fiable est la présence de
  `TextureBindingArray` : wgpu-hal ne l'annonce que sous T3 ∧ SM5.1. Vérification au
  démarrage, **journalisée** :
  ```c
  WGPUAdapterInfo ai = WGPU_ADAPTER_INFO_INIT; wgpuAdapterGetInfo(adapter, &ai);
  bool first = wgpuAdapterHasFeature(adapter, WGPUFeatureName_IndirectFirstInstance);
  bool texarr = wgpuAdapterHasFeature(adapter, (WGPUFeatureName)WGPUNativeFeature_TextureBindingArray);
  bool nonuni = wgpuAdapterHasFeature(adapter, (WGPUFeatureName)WGPUNativeFeature_SampledTextureAndStorageBufferArrayNonUniformIndexing);
  LOG_INFO("wgpu", "bindless3: first_instance=%d texture_array=%d non_uniform=%d backend=%d device=%s",
           first, texarr, nonuni, (int)ai.backendType, ai.device.data);
  ```
  Les trois dans `dd.requiredFeatures` **seulement si** `first && texarr && nonuni` ;
  sinon le chemin actuel reste actif (aucun échec de device au boot).
- Limites à chaîner dans `requiredLimits` via `WGPUNativeLimits` :
  `maxBindingArrayElementsPerShaderStage`, `maxBindingArraySamplerElementsPerShaderStage`,
  `maxNonSamplerBindings` (défaut 1e6 sur D3D12). Piège confirmé : 29.0.1.1 **ignore**
  `bindingArraySize` ; il faut `WGPUBindGroupLayoutEntryExtras.count` et
  `WGPUBindGroupEntryExtras.textureViews/samplers`.

## 2. Le changement

**Un groupe stable par passe**, sans offset dynamique :

| binding | contenu |
|---|---|
| 0 | `readonly buffer Recs { DrawRecord rec[]; }` — 80 o/draw |
| 1 | `readonly buffer Consts { vec4 cc[]; }` — l'arène SSBO de l'étape 1 |
| 16..19 / 48..51 | tableaux `texture*` et `sampler` vertex, un par unité |
| 32..35 / 64..67 | idem fragment (une unité garde sa dimension : 7 = 1D) |

`DrawRecord` : `uoff[4]` (octets, 16 alignés), `t[2][4]`, `s[2][4]` (slots dans les
tableaux). Par draw : écrire 80 o, puis `DrawIndexed(ic, 1, fi, bv, firstInstance = id)`.
Les tableaux sont remplis par append (clé = vue + sampler) ; le groupe est reconstruit
**seulement** quand une nouvelle vue apparaît, pas par draw.

**Shader.** Le vertex lit `uint did = gl_InstanceIndex;` et l'écrit en
`layout(location = 0) flat out uint v_draw_id;` ; le fragment le relit en `flat in` et
indexe `rec[did]`. Les deux décompilateurs utilisent déjà locations 1..15 : location 0 est
libre, total 16/16 (limite WebGPU `maxInterStageShaderVariables`). Vérifié sur glslang :
`OpDecorate %v_draw_id Flat` + `Location 0`, SPIR-V valide (`spirv-val`), et
l'histogramme arithmétique est **inchangé** : `OpFAdd` 4→4, `OpFMul` 4→4,
`OpCompositeConstruct` 1→1 ; seuls `OpAccessChain` (5→39), `OpLoad` (13→27), `OpIAdd`
(0→5), `OpUDiv` (0→5) s'ajoutent (`tools/bindless3/shader/`).

**Sans effet sur l'image** : mêmes octets de constantes aux mêmes offsets 16 alignés
(les 4 blocs sont 100 % `vec4`/`uvec4`, donc std140 ≡ std430 ; en pratique on lit un
`vec4 cc[]` plat, aucun layout de struct en jeu), mêmes vues de texture, mêmes samplers,
même géométrie, même arithmétique. `firstInstance` n'est pas un paramètre de rastérisation :
avec `instanceCount = 1`, `gl_InstanceIndex` valait 0 et vaut `draw_id` ; il n'alimente que
l'index.

**Où une différence peut se glisser** :
1. `gl_InstanceID` au lieu de `gl_InstanceIndex` : naga HLSL mappe le premier sur
   `SV_InstanceID` **sans** `first_instance`, le second sur
   `_NagaConstants.first_instance + SV_InstanceID` (`naga/back/hlsl/writer.rs:2984` ;
   root constant 1 = first_instance dans `dx12/command.rs:227`). Tous les draws liraient
   l'enregistrement 0.
2. `flat` manquant d'un côté (erreur de link, pas image fausse), ou `noperspective`/lissage
   (index interpolé → mauvais draw).
3. Décalage d'offset/stride (constantes d'un autre draw) — couvert par l'empreinte.
4. Index non uniforme : l'index vient d'un varying/SSBO, naga le marquera `NonUniform` ;
   la feature `…NonUniformIndexing` est requise (T3, donc gratuite ici).

## 3. Prototype hors console

`tools/bindless3/proto_bindless3.cpp` rejoue les deux schémas sur le mock WebGPU du projet
(`mock_webgpu.cpp`, compteurs + flux), 4 trames × 3 passes × 300 draws, 4 unités, 300 jeux
de textures, 600 textures, mêmes constantes que `replay_tex`. Mesuré (`4 900`) :

| trame | SetBindGroup baseline | SetBindGroup bindless3 | CreateBindGroup baseline / bindless |
|---|---|---|---|
| 0 | 900 | **151** (3 passes + 148 appends) | 300 / 151 |
| 1..3 | 900 | **3** | 0 / 3 |

Les 148 reconstructions de la première trame sont une par **nouveau jeu de textures** ; la
table persiste ensuite (vues stables). Coût opérationnel : si le backend recrée les vues à
chaque trame, les reconstructions reviennent — c'est le seul risque de régression.

**Équivalence** : pour chaque draw, les deux jambes émettent les octets que le shader lit
(4 blocs de 8160 o, contenu + dimensions + sampler des 8 unités, index, vertex, paramètres
de draw **sans** firstInstance). Les flux sont identiques :

```
frame 0 sha256 875257feeed805305964ccd10ff5d36d4b0df35105ed3607d997e54c1662221c
frame 1 sha256 0f855c8678fedeb679716d69baffb68cb81d9ce0fc5c7e2b2164eb31c62d93d0
frame 2 sha256 b67e91a7f20a96b88093209426ed0d5949ad3e2612d7bfb98fc446905c563c76
frame 3 sha256 f17368d4ab5ffb2eb29a84c74d738ad09ab363a9e065e456a19c21065b89ed0e
```

Les quatre empreintes diffèrent entre trames (les constantes changent) : le test n'est pas
un hash constant. Le résolveur bindless relit l'enregistrement et la table, il ne rejoue
pas la liste des draws ; une erreur d'index ou de slot serait détectée (assertions
`resolves tex… instead of tex…`).

**PPM : non concluant, et il faut le dire.** Le mock ne compile ni ne rastérise : son
readback est noir (0 pixel non nul sur 12288), d'où `sha256 = 3cf730e8…` pour toutes les
trames et toutes les variantes, y compris `PS3BASE_SSBO=0`. L'identité du PPM est donc
triviale et ne prouve rien ; la preuve est l'inspection du flux ci-dessus plus l'audit du
delta shader. La baseline réelle reste mesurée sur le backend (`/workspace/replay` :
`setbg=900`, `bgcrea=150` trame 0 puis 0).

## 4. Chiffre

- **SetBindGroup** : 900 → 3 par image, soit 897 × 2,9 µs ≈ **2,6 ms** (3,2 ms à
  1100 draws). C'est le gain de l'étape.
- **SetVertexBuffer / SetIndexBuffer / DrawIndexed** : inchangés (900 chacun dans le
  rejeu). Le même `firstInstance` les rend regroupables en multi-draw indirect
  (`MULTI_DRAW_INDIRECT_COUNT`, inconditionnel sur D3D12), mais c'est une étape séparée :
  ≈ 3,2 ms pour les seuls `SetVertexBuffer` à 1100 draws, davantage en cumulant les trois,
  à condition que les données vertex d'une plage soient contiguës dans le ring.
- **Reste** : ~22,6 Mo d'upload d'uniformes par trame, 900 draws, submit/poll, PPU. Le
  passage des constantes en SSBO ajoute une indirection côté GPU (même octets, latence de
  chargement supérieure à un UBO) : à surveiller à la première mesure console, sans effet
  sur l'image.

## 5. Recette

```
# sandbox ps3-build-gta
cd tools/bindless3            # ou /workspace/b3tools
g++ -O1 -std=c++17 -I /w/deps/wgpu-native/include \
    proto_bindless3.cpp mock_webgpu.cpp -o proto_bindless3
./proto_bindless3 4 900
# shader : glslangValidator -V --target-env vulkan1.1 shader/new.frag -o new.spv
#          spirv-val new.spv && spirv-dis new.spv
```

## 6. Implémentation et rejeu du VRAI backend (14/12, aucun run forge/console)

Le chemin est câblé dans `runtime/src/gpu/wgpu_backend.cpp` :

- **Boot** : `wgpuAdapterHasFeature(IndirectFirstInstance)`, `TextureBindingArray`,
  `PartiallyBoundBindingArray`, `SampledTextureAndStorageBufferArrayNonUniformIndexing`
  sont journalisés et posés dans `requiredFeatures` **seulement** s'ils sont tous là.
  `WGPUNativeLimits` (chaîné dans `WGPULimits`) demande explicitement
  `maxBindingArrayElementsPerShaderStage` / `…Sampler…` (8192, borné par
  `wgpuAdapterGetLimits`). Sinon : `bindless: unavailable (<raison>)`.
- **Layout** : binding 0 = records SSBO, 1 = arena de constantes, 16..19 / 32..47 =
  tableaux `texture*` (512, `WGPUBindGroupLayoutEntryExtras.count` **et**
  `bindingArraySize`), 80..83 / 96..111 = tableaux `sampler` (512).
- **Smoke test au boot** : la paire `shader/smoke_bindless.{vert,frag}` (mêmes
  constructions que les décompileurs : SSBO indexé par `gl_InstanceIndex`, flat
  varying location 0, tableaux indexés dynamiquement) est compilée par glslang,
  puis un pipeline est créé avec le layout bindless. Échec ⇒ layout actuel conservé
  et ligne `bindless: unavailable (boot smoke test)`. C'est la seule preuve naga/HLSL
  possible hors console ; le mock ne compile pas de shader.
- **Par draw** : 4 blocs alloués dans l'arena existante (mêmes octets), record de
  160 o (`uoff[4]`, `usize[4]` pour le vérificateur, `t[0][16]`, `t[1][16]`) écrit
  dans le ring, `DrawIndexed(…, firstInstance = draw_id)`. Le groupe n'est
  reconstruit que sur nouvelle paire (vue, sampler) ; le span de records est
  réalloué par trame et déborde sur un second span si besoin (jamais de repli vers
  un layout que les pipelines ne connaissent plus).

**Rejeu** (`tools/bindless3/replay/`, backend réel compilé avec `mock_webgpu.cpp`) :
4 trames × 900 draws, 600 textures, 4 unités, mêmes entrées pour les deux jambes.

| trame | setbg base | setbg bindless | bgcrea base / bindless | errors | lost |
|---|---|---|---|---|---|
| 0 | 900 | **150** | 150 / 150 | 0 / 0 | 0 / 0 |
| 1..3 | 900 | **1** | 0 / 0 | 0 / 0 | 0 / 0 |

**Équivalence par draw** : pour chaque draw des 4 trames, l'empreinte canonique
(4 blocs de constantes par taille + contenu, vue et sampler des 20 unités résolus
par le record côté bindless, ordre/géométrie) est **identique** :

```
frame 0 9d411408425c4d25ba9b327b69b796f747279854d8d3d8f26866e3f8ef6f37b7
frame 1 f13e727ecf78a5cdefb1b8fffcc90f37e73413403f1b89644ee5a5917616e42f
frame 2 2603943a600edcc952dbd787f2307a3f55da302fa6d95808f8894ae39e101961
frame 3 7178c302e759fdb7add377f30849787dca3107080733cc2e15646e5b69615e95
```

(Les quatre diffèrent entre trames : le test n'est pas un hash constant.)
`compare.py` exige aussi l'égalité des `reads` de géométrie (ordre des draws,
index, vertex) après retrait du champ `firstInstance`, qui diffère par conception.

**Vérification statique** (`tools/bindless3/static_layout_check.py`, PASS) : le
writer, les deux lecteurs GLSL et le résolveur du mock s'accordent sur le stride
(10 uvec4 = 160 o), les offsets (`uoff` 0..3, `usize` 4..7, `t[0]` 8..23, `t[1]`
24..39), les bases shader (vertex +2, fragment +6 uvec4) et les bindings
(16+u/32+u, 80+u/96+u). `shader/smoke_bindless.*` passe `glslangValidator` +
`spirv-val` (SPIR-V 1.5, `Flat` présent, 1 seul `OpImageSampleImplicitLod`).

**Ce que le mock ne peut pas prouver** : il ne rastérise pas (PPM = noir,
sha256 `3cf730e8…` sur les 8 fichiers) et ne compile pas les shaders du jeu. Il
prouve le flux (quelles textures, quels octets, quel ordre), pas le pixel. Le
risque résiduel est l'index : si le varying n'est pas `flat`, si
`gl_InstanceID` est utilisé au lieu de `gl_InstanceIndex`, ou si un offset dérive,
un draw lit la texture d'un autre objet, **sans erreur de validation** — à voir
sur capture.
