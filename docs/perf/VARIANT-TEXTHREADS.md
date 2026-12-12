# V7 texthreads — 8 threads de décodage textures

Base `76ae9448` (`c36ba73b`). Un seul changement : `uwp_entry.cpp` pose
`GOWA_TEXTURE_THREADS=8` (préinit + main) au-dessus du défaut code 3
(`rsx_renderer.cpp`, `texture_pool`, cap 8). Kill-switch : valeur d'env
avant chargement, écrasée par 8 sur console (forcé, sans sentinelle).

Hypothèse : les spikes du début de marche (94–108 s) incluent du
streaming/décodage ; 8 threads réduisent l'attente `sync_decodes` du FIFO.

À voir en session : spikes début de marche ↓, `tex`/uploads stables,
0 erreur, CPU hôte (risque : 8 threads sur 8 cœurs → contention).

Livraison (recette flipdec, GCC 14-posix, `poll_wait.h` build-local) :
`texthreads-1919`, md5 `c4aa47fc55e75aee445608e5c4301c1f`, 63 579 136 o,
`.text` `0x39df000`, imports identiques à `flipdecouple-1656`, NAS
`_candidates/gta/` (+ `.json`). `texthreads-1811` (win32) : ne pas tester.
Aucun run.
