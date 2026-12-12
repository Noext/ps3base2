# V7 texthreads — 8 threads de décodage textures

Base `76ae9448` (`c36ba73b`). Un seul changement : `uwp_entry.cpp` pose
`GOWA_TEXTURE_THREADS=8` (préinit + main) au-dessus du défaut code 3
(`rsx_renderer.cpp`, `texture_pool`, cap 8). Kill-switch : valeur d'env
avant chargement, écrasée par 8 sur console (forcé, sans sentinelle).

Hypothèse : les spikes du début de marche (94–108 s) incluent du
streaming/décodage ; 8 threads réduisent l'attente `sync_decodes` du FIFO.

À voir en session : spikes début de marche ↓, `tex`/uploads stables,
0 erreur, CPU hôte (risque : 8 threads sur 8 cœurs → contention).

Livraison : `texthreads-1811`, md5 `fdb55195c3cbd639c460f99cfc096162`,
63 621 120 o, NAS `_candidates/gta/texthreads-1811.dll` (+ `.json`),
préflight OK, exports identiques à `c36ba73b`. Aucun run.
