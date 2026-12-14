# tools/bindless3 — prototype hors console

Mesure de l'étape 3 bindless : **un bind group par passe** + `draw_id = firstInstance`
+ flat varying à location 0, avec la table de textures et le SSBO des constantes dans ce
groupe unique.

- `proto_bindless3.cpp` — rejoue les deux schémas (900 SetBindGroup/trame vs 1/passe) sur
  le mock et compare, draw par draw, les octets exacts que le shader lit (constantes,
  textures, samplers, index, vertex) par sha256.
- `mock_webgpu.cpp` / `mock_webgpu.h` — le mock WebGPU du projet (compteurs + flux).
- `shader/old.frag`, `shader/new.frag` — paire minimale qui isole le delta shader
  (`flat in uint` location 0, tableaux, SSBO) ; mêmes opcodes arithmétiques.

Voir `docs/perf/BINDLESS3.md` (fiche) et `docs/perf/BINDLESS3-MESURE.md` (détail).

```
g++ -O1 -std=c++17 -I <wgpu-native>/include proto_bindless3.cpp mock_webgpu.cpp -o proto_bindless3
./proto_bindless3 4 900
glslangValidator -V --target-env vulkan1.1 shader/new.frag -o new.spv && spirv-val new.spv
```

## `replay/` — le VRAI backend contre le mock

`replay/build.sh` compile `runtime/src/gpu/wgpu_backend.cpp` tel quel avec
`PS3BASE_WGPU_MOCK` (le smoke glslang est sauté) ; le mock **lit** la fenêtre de
staging en attente (`wgpu_mock_peek_staging`, delta overlay) au lieu de la
flusher, donc `wbuf`/`write_bytes` restent les compteurs de production. `replay/run.sh`
exécute la même passe quatre fois — `PS3BASE_BINDLESS=0` (un groupe par draw),
défaut (un groupe par passe), repli par draw forcé (`PS3BASE_BINDLESS_PERDRAW=1`)
et chunk 400 — et `compare.py` exige des empreintes par draw identiques :
constantes (taille + contenu), vue/sampler des 20 unités résolues par le record,
ordre des draws et géométrie. `static_layout_check.py` vérifie en plus, sans GPU,
que le writer, les deux décompileurs et le résolveur du mock s'accordent sur le
layout du record (16 uvec4 = 256 o, index = offset/256).

Ce que le mock ne prouve pas : le pixel (readback noir constant) ni la compilation
des shaders du jeu. Ces deux points sont couverts par le smoke test au boot sur le
device réel et par `glslangValidator`/`spirv-val` sur `shader/smoke_bindless.*`.
