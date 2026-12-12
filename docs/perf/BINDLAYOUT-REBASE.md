# bindlayout sur `unifie` — test cherry-pick scratch

Cible : `unifie` `67f12e07` ; source : `6613a56c` (1 commit sur `perf/base76` `0db9c388`). Base commune `5afa2221`, divergence 38/4. Aucun merge ni push sur `unifie`.

## Conflits

Cherry-pick sur `scratch/bindlayout-rebase`, puis aborté : 15 hunks (`wgpu_backend.cpp`) + 2 modify/delete (`draw_capture.*` absents d'`unifie`). Cause : `unifie` choisit le layout par mot `texture_dims`, bindlayout par masque SPIR-V réfléchi (legacy 44, unité 7 en 1D) ; l'infra rejeu base76 n'a jamais été portée.

## Résolution scratch (jetable)

`82efa71a` + stub `87d1eb3a`, non poussés : les dimensions `unifie` priment, élagage par masque dans `bind_for`, `PipeKey+layout_mask+texture_dims`, `replay_counters[15]`, `draw_capture.*` restaurés verbatim (orphelins). Abandonnés : fold pipeline, double memo, `BgKey`, `uniform_stats()`.

## Vérification Harbor

Build RelWithDebInfo `ninja -j8`, toutes cibles OK (WebGPU stub, gate d'export OFF faute de lift complet). ctest : **Total 142, Passed 140, Failed 0, Skipped 1** (`error_codes_ref`), **Timeout 1** (`lwmutex_contention`, hang isolé >60 s). `check_no_game_conditions.py` : clean (297 fichiers). 0 fichier `lv2/`.

## Ordre recommandé

Fort chevauchement `perf/units`, `perf/mirror2`, `perf/bind` (38/4, `wgpu_backend.cpp`) ; `perf/crossflush` = même tip, `perf/bgmiss` divergent. **Bindlayout en dernier**, après port de `draw_capture`, jamais en premier ; refaire la résolution, pas le patch scratch.
