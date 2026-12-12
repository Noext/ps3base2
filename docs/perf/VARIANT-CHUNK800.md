# V3 — chunk800 (`chunk800-1807`)

DLL : `//192.168.100.100/xbox-dev/_candidates/gta/chunk800-1807.dll`
(+ `.json`), md5 `1ca387d113fdcf6683f99a5e21b2b0d2`, 63 578 624 o.
Branche `perf/chunk800`, commit `668ebdee` sur `76ae9448` (= `c36ba73b`).

**Ce qui change** : `PS3BASE_WGPU_CHUNK_DRAWS` forcé à 800 dans
`ps3base_uwp_main` (chemin actif) et `ps3base_uwp_gpu_preinit` ;
une valeur d'env préexistante reste prioritaire (kill-switch).
Seul fichier touché : `runtime/src/platform/uwp_entry.cpp`.

**Ce qu'on doit voir sur Xbox** : moins de `submit`/`chunkpost`
(flushs ~divisés par 2), histogramme ≥50 ms en baisse, draw médian
en baisse, 0 erreur wgpu. Kill-switch : `PS3BASE_WGPU_CHUNK_DRAWS=400`
avant le premier draw ramène le comportement de référence.

Préflight : VERDICT OK (profil gta, delta PE 0, KERNEL32=77,
12 DLL, 6 exports, build-id lu dans la DLL).
