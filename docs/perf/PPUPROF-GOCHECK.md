# PPUPROF-GOCHECK — ppuprof-1903

**GO.** La DLL `ca89c8af…` armé le sampler sur `MainThread` seul : `claim()`
exige `name.size()==10` puis compare `MainThre` + `ad` en ligne, donc
`main_thread` (11) est refusé — le défaut de 1901 est bien corrigé.

- Échantillonnage 1 ms (`timeBeginPeriod(1)` résolu dans `WINMM.dll`) ;
  4096 slots × 4 voies, 4096 couples, 1024 syscalls ; top 30, rapport 60 s
  + `atexit`.
- `emit` passe par `LOG_INFO("ppuprof", "%s")` : ligne journal
  `… ppuprof: ppuprof: samples=… top=…` (préfixe doublé, le parseur le gère),
  plus `PS3BASE_PPUPROF_LOG` si posé. Plus de stdout seul.
- Clés = `cia` PPU (`f_<hex>` → `enter(0x<hex>)`), traduisibles par
  `xbox-fn-map.py`.
- Borné : 3 lignes/60 s, `vsnprintf` 2048 o (top 30 ≈ 540 o). Inerte si
  `PS3BASE_PPUPROF=0`.
- Réserve : `moteur/ppuprof.cpp` est en retard (`%.2f`, accepte
  `main_thread`, pas de `log.h`) — ne pas reconstruire depuis elle.

Lecture : `scripts/xbox-ppuprof-report.py --top 30 --module-map docs/perf/FN-MAP.md`
(`--selftest` rc=0). Prévoir ≥60 s de jeu après l'armement.
