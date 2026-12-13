# SLEEP-CALLERS — qui dort dans le run #266

Le journal échantillonne **1 appel sur 500** (`nprobe % 500`, `lv2/process.cpp`) : 8 269 lignes = les 4 120 000 `usleep` de `usleepprof`. Les comptes réels sont donc ×500 — « 87 × 10 ms » = ~109 appels/s, pas 13/min. Résolution : `scripts/xbox-fn-map.py` sur `out-gta/ppu` (tout est `gta`, code à `0x10000`).

`f_0001a6f4` = `sys_ppu_thread_yield(43)` puis `usleep(r3+100)` : d'où 30→130, 250→350, 5000→**5100**. 5,1 ms n'est pas une durée de buffer, c'est 5 ms + 100 µs.

| adresse | fonction | µs | éch.→réel/s | ce que fait l'appel | conséquence |
|---|---|---|---|---|---|
| `0x191a4` | `f_00019184+0x20` | 10000 | 87 → ~109 | `cellSysutilCheckCallback()` + `usleep(10 ms)` **tant que `[0x7ccd5c]==0`**, puis `sys_ppu_thread_exit(0)` ; tid 13108 dédié | **attente d'événement**, pas limiteur : espacer le poll à 20–30 ms ne touche pas le pacing |
| `0x57268` | `f_000570d4+0x194` | 130 | 4884 → ~6100 | backoff d'inactivité du worker de file (`f_00056eec()==0` → `usleep(30)`) | gros du sommeil (~317 s cumulés/400 s), multithread : levier réel |
| `0x103c8` | `f_000102a0+0x128` | 350 | 2343 → ~2900 | slot audio : `(compteur+1)&0xf == slot`, sinon `usleep(250)` | attente de buffer audio |
| `0x19028` | `f_00018f7c+0xac` | 30 | 464 → ~580 | flip/GPU : `[0x7cbe98]-[[0x7cbea0]] > 1` → `usleep(30)`, après `cellGcmResetFlipStatus` | attente GPU, ~7 s |
| `0x6297b0` | `f_006296f0+0xc0` | 5100 | 156 → ~195 | join d'un thread auxiliaire, période 5 ms | tick de service 200 Hz |
| `0x2e0ae8` | `f_002e0a3c+0xac` | 5100 | 148 → ~185 | pompe de tâches : `usleep((5−écoulé)×1000)` | tick 200 Hz auto-cadencé |
| `0x1a044` | `f_00019cc0+0x384` | 200 | 85 → ~106 | poll d'état (100+100) d'une machine à états | attente |
| `0x62888c` | `f_00628348+0x544` | 200 | 51 → ~64 | marge si `écoulé ≤ période` (100+100) | seul site de cadence, une fois/image, 0,2 ms |

**Réponse.** `0x191a4` n'est pas le limiteur de frame (aucun `usleep` ne l'est : run à `GOWA_FPS_UNLOCK=1`). Inversement `USLEEP-CALLSITES.md` annonce « tant que ≠0 » : c'est `== 0`.
