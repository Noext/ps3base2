# LWMUTEX-OWNER — ce que coûte un `lock`, et qui bloque

**Coût non contesté.** `get<LwMutex>` (object.h:32-34) = `lock_guard` sur `g_lock` + `std::map::find` (object.cpp:29-34, ~log2 N chargements dépendants, nœuds froids) + `dynamic_pointer_cast` ; puis `unique_lock(m->m)` et `syncwatch::push` (syncwatch.h:51). ≈ **150–250 cycles chaud, jusqu'à ~1000 froid** (50–350 ns).

**Donc 92 % n'est pas du coût d'entrée.** 368 s / 27 223 réveils = **13,5 ms par attente**, soit ~4·10⁷ cycles, quatre ordres au-dessus. Et ppuprof tranche mal : il échantillonne `t->in_syscall != 0` à 1 ms (ppuprof.cpp:235), donc *bloqué* et *tournant* se lisent pareil. Le patch sépare les deux par `slept=`.

**Adresse.** `ctx.gpr[3]` est l'**id**, pas l'adresse. L'adresse du `sys_lwmutex_t` (24 o) est `m->control`, l'arg2 de create — celle que `lwmutex_debug` imprime. Si le lookup échoue, les candidats sont dans r29..r31 (`probe_fail`).

**Détenteur.** Pas de champ : ajouté (`owner`, lwsync.h), écrit au jeton `CELL_OK`, effacé par unlock/unlock2/lwcond_queue_wait. Échantillonné **avant** le sommeil : au réveil le champ nomme déjà le réveillé.

**OFF par défaut** (`PS3BASE_LWMUTEX_TRACE=1` l'active) : hors trace, une static bool et trois stores, aucun `rc` changé. Ligne émise (≤ 1/100 ms, tous les lents comptés) :

```
[info] [lwmutex] wait_us=13421 addr=0x0165afc8 tid=0x32 owner=0x2f waiters=3 id=0x95001a00 rc=0x0 slept=1
```

Diff complet : `docs/perf/lwmutex-trace.patch` (`git apply -p1`).
