# LWMUX-AUDIT — réveil de l'élu (perf/lwmux-wake1, e5819d92)

Patch lu dans le bac `witness-posix` (`/workspace/lw1`, HEAD e5819d92) ; aucun run.

**1. Perte de réveil — non.** Le jeton est `w.woken` : `release()` dépile, marque, puis notifie (lwmutex.cpp:331-335). Un nouveau venu ne vole pas : `lock` ne consomme que `signaled` (l.424-428), sinon il s'endort (l.430). L'élu relit le prédicat sous `m.m` (l.318), donc un timeout concurrent rend `CELL_OK`, pas un abandon. Le jeton vit sur la pile de l'élu (l.429) : une annulation future le perdrait ; aucun chemin actuel ne le fait.

**2. Handoff — réservé.** Zéro réveil inutile (au plus un si le timeout précède la reprise). Contrepartie : élu déschedulé = verrou logiquement tenu par un thread qui ne tourne pas ; convoy.

**3. Timeout — propre.** lwmutex.cpp:319-321 retire le dormeur ; lwcond.cpp:65-68 retire des deux files. Pas de slot fantôme.

**4. lwcond — cohérent.** queue_wait attend `wait_cv(w)` (l.63), signal notifie l'élu (l.94), signal_all collecte puis notifie (l.106-118) ; en mode 1, c'est `release()` qui réveille (l.331-335). Réserve : à 0, le `notify_all` de signal_all mode 1 a aussi disparu — inoffensif (prédicat faux), mais pas « à l'identique ».

**5. Verdict — sûr.** Ni blocage ni gel. Risque de non-gain : convoy si l'élu est déschedulé ; abandon si `waiters<=1` ou `syscall_hist[97]` ne baisse pas. `wakes` compte les notifications, pas les dormeurs (sous-compte à 0).
