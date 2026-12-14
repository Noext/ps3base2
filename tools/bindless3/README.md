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
