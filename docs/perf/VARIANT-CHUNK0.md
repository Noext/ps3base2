# chunk0 — chunk de submit 400 → 0 (`chunk0-2050`)

DLL : `//192.168.100.100/xbox-dev/_candidates/gta/chunk0-2050.dll`
(+ `.json`), md5 `a7711871dc2873d8ab34ca0522ea057b`, 63 578 624 o.
Branche `perf/chunk0`, commit `1db0c3f7` sur `76ae9448` (= `c36ba73b`).

**Ce qui change** (un seul changement vs `c36ba73b`) :
`PS3BASE_WGPU_CHUNK_DRAWS` forcé à 0 dans `ps3base_uwp_main`
(chemin actif) et `ps3base_uwp_gpu_preinit` ; une valeur d'env
préexistante reste prioritaire (kill-switch). Sémantique vérifiée
dans `wgpu_backend.cpp` : `chunk=0` saute le flush périodique
(`if (chunk)`), `present_frame()` conserve l'unique
`End/Finish/Submit` de fin de trame. Seul fichier touché :
`runtime/src/platform/uwp_entry.cpp` (+15/−5, aucun `lv2/`).

**Ce qu'on doit voir sur Xbox** : `chunkpost` → 0 (le poste
6,66 µs/draw disparaît), 1 submit/trame, histogramme
≤33,4 / 33,4–50 / ≥50 ms vs `c36ba73b` et vs chunk800/chunk1600
(courbe 0/400/800/1600). Risque symétrique : `tail`/`record` en
hausse dans une liste longue et pic de fin de trame (le
`Finish+Submit` unique concentre toute la trame) — `chunk800`
a déjà été rejeté (3 vb 13 %→57 %) malgré un `record` en baisse,
le gain prédit ici est donc négatif : cette DLL clôt la courbe,
elle ne vise pas un gain. Kill-switch :
`PS3BASE_WGPU_CHUNK_DRAWS=400` avant le premier draw ramène la
référence sans rebuild.

Préflight : VERDICT OK (profil gta, delta PE 0, KERNEL32=77,
12 DLL identiques à `c36ba73b`, 6 exports, build-id `chunk0-2050`
lu dans la DLL ; taille = chunk800-1807, `.text 0x39dee40`).
Build bac neuf `chunk0-uwp-posix`, GCC 14-posix explicite,
`RelWithDebInfo`, `EXPORT_GATE=OFF`, strip. Aucun run.
