# PRECREATE-REVIEW

Verdict : corrections requises avant build de test (statique, aucun run).
Base 76ae9448 (= c36ba73b annoncé, objet absent) + b5ec04d4 + bd0c6b3d.

Bloquants :

1. `wgpu_backend.cpp:1467` : range-for sur `g_pipeplan`, `p` gardée pendant
   `pipeline_for`→`pipeplan_add:1928` (push_back/réalloc si clé dérivée ≠ plan,
   ex. format corrompu=0) : invalidation. Snapshot avant boucle.
2. `:1460-1493` synchrone non bornée, log final seul (`:1494`) : blocage init
   minutes possible. Thread = appelant `init` (`main.cpp:288` ;
   `rsx_renderer.cpp:1695`, thread RSX au 1er draw) : « RSX has not drawn yet »
   (`:3478`) faux ici.
3. `runtime/include/runtime/poll_wait.h`, identique à base76, requis par
   `rsx_renderer.cpp:2`, absent de 76ae9448 : dépendance base76 formelle.

Non bloquants : `wgpu-words.bin` sans version — SPIR-V périmé réutilisé
(first-wins `:1332`, jamais rafraîchi `:1504`) ⇒ rendu possiblement différent ;
kill pendant append (`:1364`) : loader stoppe (`:1316`), suite perdue, fallback
sain. Dedup O(n²) (`:1183`) ; `ensure_dir` statique jamais retenté (`:1147`) ;
`<` memcmp (`:245`) vs `==` flottant (`:251`) diverge sur -0.0f.

OK : clé complète `:217-228`, reconstruction fidèle `:1471-1488`→`:1521-1555`,
`bound_*`=0 ⇒ formats du plan ; SPIR-V absent ⇒ skip + on-demand (`:1470`),
fallback inchangé. Gardes device/layout (`:1461`), aucun wgpuThread concurrent,
kill-switch `PS3BASE_PRECREATE=0` (`:1282,1462`) ; pipeplan mkdir/logs/rename
Windows, validation taille (`:1146,1223,1246,1163`), padding canonisé (`:1177`).
base76/vtxcache non ancêtres, `uwp_entry.cpp` intact, stub sans nouvelle API,
libération shutdown (`:5968`).
