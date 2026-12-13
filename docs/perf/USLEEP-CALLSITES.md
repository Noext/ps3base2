# USLEEP-CALLSITES — où dort le titre

Adresses = PC (`cia`) du `syscall 141` dans `out-gta/ppu`, pas des `lr` : à `0x1a71c` le `lr` n'est pas réécrit. Résolution : `grep "ctx.cia = 0x…"` dans les `*_000.cpp`, fonction englobante = `f_*_body` ; imports via `table.cpp`.

| PC | module / fonction | nature |
|---|---|---|
| `0x1a71c` | gta `f_0001a6f4` | **wrapper du titre** : `sys_ppu_thread_yield` (43) puis `usleep(r3+100)` µs ; 35 sites d'appel |
| `0x191b0` | gta `f_00019184` | boucle `cellSysutilCheckCallback()` + `usleep(10000)` tant que `[0x7ccd5c]≠0` → pompe de callbacks, poll 10 ms |
| `0x19050` | gta `f_00018f7c` | attend `[0x7cbe98] ≥ [[0x7cbea0]]` (après `cellGcmResetFlipStatus`) par `usleep(30)` → poll serré flip/GPU |
| `0x30004eac` | liblv2 `f_30004df0` | trampoline : syscall 41 `_sys_ppu_thread_exit` — terminaison, pas attente |
| `0x3300833c` | libgcm_sys `f_330082d8` | `_gcm_intr_thread` : syscall 130 `event_queue_receive`, bloquant — attente légitime |

`0x2a9168` n'existe que dans `out-rdr` : ce n'est pas le wrapper de GTA.

**Implication.** `0x1a71c` : attente voulue, site inconnu (35 candidats) ; `0x19050`/`0x191b0` : poll (30 µs / 10 ms) ; `0x30004eac` : bénin (thread fini). Sonde : au syscall 141, si `cia==0x1a71c` lire l'u64 invité `[r1+144]` (lr sauvegardé = site appelant), sinon le mot-test de la boucle. Non codée.
