# bindlayout-clean 6613a56c — cas limites menus/pause, premier frame

Analyse statique de `0db9c388..6613a56c`. Aucun merge.

## Risques examinés

- **Réflexion fidèle au module.** Elle lit `in.vs_spirv/in.fs_spirv` (wgpu_backend.cpp:2353-2400), les mots exacts de `module_from_spirv` ; le draw est sauté si un `spirv_wgpu` est vide (rsx_renderer.cpp:4859-4869). Drain et replay exigent aussi les mots réels : aucun masque partiel. Une variable éliminée par glslang manque au SPIR-V réfléchi comme au module compilé — paire cohérente. FP/VP déclarent tex+sampler par unité utilisée (fp_decompiler.cpp:286,502-511 ; vp_decompiler.cpp:81-82), unité RSX constante, pas de fetch dynamique.
- **Set≠0, formats.** Sentinelle exclue (l.2370) mais inatteignable : émetteurs toujours `set=0`. Float/2D/FS7=1D identiques au legacy.
- **Échec de création.** Masque posé avant create (l.2981-2993) ; pipeline nul → `draw()` sort avant `bind_for` (l.6030/6405) ; hits memo/table posent toujours le masque (l.2600/2607/2626).
- **Menus.** Composite, NDC, copy : unité 0 seule ; texte/carte, même FP. Blend/attributs absents = état pipeline. Swaps debug `WGSL_VS` (sur-ensemble sûr) et `TRIVIAL_FS` (draw sauté, logué) : jamais en production.
- **Premier frame.** Avant upload, `add_pair` lie dummy2d/dummy1d aux unités déclarées (l.5170-5183), comme legacy ; le masque ne saute que des unités non lues.

## Trous

Aucun atteignable en production ; seule l'hypothèse hash des caches demeure.

## Correctif

Optionnel : OR du masque avec `in.texture_mask` dans `pipeline_for`. Test : A/B Xbox existant, `PS3BASE_WGPU_LEGACY_LAYOUT=1` contre défaut, captures menus/pause/t0.

## Verdict

Aucune unité lue non liée possible sur menus/pause ni premier frame. Le noir t0-B n'a pas de mécanisme dans ce diff — à confirmer sur Xbox, non bloquant.
