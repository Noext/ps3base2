# PLAN-B-PROFILE — si `ppuprof-1902` échoue

**Constat.** `ppuprof-1900` et `-1901` (`xbox-proof/forge-runs/ppuprof*.log`) n'ont
émis **aucune** ligne `ppuprof: samples=` en 380 s ; `cpu_main_ms` tombe de 406 ms
à 0 dès 20 s (sampler accroché à `main_thread`). `-1902` garde l'architecture.

**Déjà disponible, sans sonde.** `status:` + `top syscalls` par thread (1705 dumps GTA) : MainThread 43×21 822, 141×21 572, 818×6 353. `stallprobe2`
(`sp2/log.bin`) : 250/295 fins d'image à `pc=0x300054ec` (stub runtime),
14 bloqués. `drawprof2` et `methodprof-1325` (0x1808 = 60 %) ne couvrent que le
FIFO ; `slowdraw2-0649` jamais lancé. `census:` jamais capturé ; pourtant `GOWA_THREAD_CPU` est dans les DLL déployées. `frametimeline.csv`
risque le périmé.

**Plan B — build `fncount`.** Zéro thread hôte : `ppuprof::enter()` incrémente un
compteur par fonction (4096 slots, 4 voies) ; autour de chaque syscall, appels et
cycles par numéro. Émission toutes les 10 s par le tick existant, jamais
`atexit` (console arrêtée = tué). Coût estimé 8–20 cycles/entrée,
≈0,3–1 % d'un cœur à 1–2 M entrées/s.

**Dit :** classement des entrées MainThread, paires appelant→appelé, part invité
vs HLE, µs/s par syscall (±1 µs, TSC 1 GHz). **Ne dit pas :** le temps par
fonction (une fonction rare et chère reste invisible), les lignes chaudes, les
attentes internes ; collisions et `dropped` à déclarer.
