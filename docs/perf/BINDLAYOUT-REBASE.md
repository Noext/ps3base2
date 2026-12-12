# bindlayout sur `unifie` — test cherry-pick scratch

Cible : `unifie` `67f12e07` ; source : `6613a56c` (1 commit sur `perf/base76` `0db9c388`). Base commune `5afa2221`, divergence 38/4. Aucun merge ni push sur `unifie`.

## Conflits

Cherry-pick sur `scratch/bindlayout-rebase`, aborté : 15 hunks (`wgpu_backend.cpp`) + 2 modify/delete (`draw_capture.*` absent d'`unifie`). Cause : layout par mot `texture_dims` (`unifie`) contre masque SPIR-V (legacy 44, bindlayout) ; infra rejeu base76 jamais portée.

## Résolution scratch (jetable)

`82efa71a` + stub `87d1eb3a`, non poussés : dimensions `unifie` priment, élagage masque (`bind_for`), `PipeKey+masque+dims`, `replay_counters[15]`, `draw_capture.*` verbatim (orphelins). Abandonnés : fold, double memo, `BgKey`, `uniform_stats()`.

## Vérification Harbor

Build RelWithDebInfo `ninja -j8` : stub verte, toutes cibles ; WebGPU réelle : `wgpu_backend.cpp` compile (`<unordered_map>` + guards Windows, défauts `unifie`), `ps3base` lié, `spu_live` KO (ne lie pas wgpu-native, corrigé base76 `0db9c388`). ctest stub : **142, 140 passés, 0 échec, 1 skip**, 1 timeout (`lwmutex_contention`). WebGPU : 139 passés, 1 échec env. (`export_coverage`), 1 skip. `check_no_game_conditions` clean, 0 `lv2/`.

## Ordre recommandé

Fort chevauchement `perf/units`, `perf/mirror2`, `perf/bind` (38/4, `wgpu_backend.cpp`) ; `perf/crossflush` = même tip, `perf/bgmiss` divergent. **Bindlayout en dernier**, après port de `draw_capture` et du lien `spu_live`, jamais en premier ; refaire la résolution, pas le patch scratch.
