# XBOX-SHADER-SPIKES — famille 1 (A/B, lecture seule)

61 dumps A, 62 B (cap code 64) ; mots A≈B (sauf 3661). Médiane 3,9k, max 11,7k.
59/61 et 59/62 à ±1,5 s d'un `slowframe draw≥100 ms`. `pipeline_for enter` :
30 A (sonde), 0 B.

Chemin (`wgpu_backend.cpp:936,984,2790` ; `rsx_renderer.cpp:827,4859`) :
GLSL→SPIR-V wgpu (`compile_glsl_wgpu`, cache `shader_cache/<key^WPGU>.spv`),
puis au 1er draw de la paire, synchrone thread RSX : `module_from_spirv`
(dump ≤64) → `CreateShaderModule` → `CreateRenderPipeline`. Modules cachés
RAM par hash, jamais persistés : naga recompile à chaque lancement.
`GOWA_ASYNC_SHADERS=1` n'asynchronise que décompilation+glslang.
Pipeplan (`PPK2`, `wgpu-pipeplan.bin`) : logs `0 keys loaded`, 0 écriture —
run Xbox vierge, drain (`precreate_drain_one`, 1/present) inopérant.

Coût : `SLOWCREATE pipeline` médiane 139/144 ms, max 696/741 ms (cap 16
loggés) ; Σdraw 42–55 s : 7,1/7,8 s vs médiane marche ~22 ms, chunk 7,5 ms.
Post-marche : chunks 86–159 ms à Δdump ≤0,07 s (A 90,7/92,4/99,1/100,5 s).

| Fenêtre | Dumps A/B | Créés | Spike |
|---|---|---|---|
| Boot 3,8–5,5 s | 6/6 | 3 | draw 219/321 ms |
| Menu ~39 s | 1/1 | +1 | draw 68/79 ms |
| Rafale 42–54 s | 45/42 | +81/+79 | draw 1,0–2,6 s |
| Marche >55 s | 9/13 | +23/+29 (fin 107/111) | 86–159 ms |

Levier : **pré-compilation au chargement** via pipeplan du run précédent
+ `shader_cache/*.spv` wgpu, hors draw (menu/chargement), fallback on-demand.
Risque : format cible lié différent → sauter la clé (comme `:2279`).
Async (`CreateRenderPipelineAsync`, absent) : secours, plus risqué.
Attendu Xbox v2 : 2e lancement 0 dump en marche, 0 `SLOWCREATE`,
`created` plat dès le menu ; rafale déplacée au boot au 1er lancement.
