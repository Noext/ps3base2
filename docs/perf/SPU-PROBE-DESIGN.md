# Sonde SPU minimale — pourquoi EV_JOB est vide sur GTA, et quoi mesurer

Base : `76ae9448`. Aucun build, aucun run dans ce document.

## 1. Où EV_JOB est émis, et pourquoi GTA en produit 0

`EV_JOB` (type 5) n'a que **deux** émetteurs :

| Émetteur | Chemin | Gardes |
|---|---|---|
| `critpath::spu_job_end()` (`runtime/src/critpath.cpp:510-530`), appelé par `spu_block()` (header inline) depuis `thread.cpp:2549` à chaque début de bloc | **Threads SPU guest génériques**, hors `job_mode` | `cp_on = g_on && !job_mode` (`thread.cpp:2530`). Détection heuristique : job ouvert si `pc>=0x3000` (ou `>=0x4000` si signature WWS au mot `ls+0xa00`), fermé si retour `pc<0x3000`/`0xa00`. `g_pm_sig` hardcodé aux EA `0x7a7b00`/`0x7aab00`. |
| `emit_job()` (`runtime/src/jobsys/edge_consumer.cpp:315-324`), appelé dans `run_claimed()` après `Executor::run_edge()` | **Edge consumer uniquement** : listes SPURS **wid 19-21** (`kFirstWid=19`, `kLists=3`, `kSpurs=0x3001ad00` codés en dur), vSPUs `job_mode=true` | `critpath::g_on` seulement. |

Conséquences pour GTA :

- **Le chemin natif guest ne produit pas d'EV_JOB.** `spu_block` n'ouvre un job que sur la signature précise ci-dessus ; un thread SPU qui exécute du code SPURS natif avec `pc<0x3000`, ou dont le mot `ls+0xa00` ne matche pas les deux signatures figées, ou qui est intercepté en HLE (`hle::any_at`, `thread.cpp:2576` — le host_handler saute le bloc et `cp.declined++` sans jamais appeler `spu_job_begin`), reste invisible. Les compteurs `lr_wait/blk_wait` sont accumulés mais **jetés** si aucun job ne s'ouvre : `spu_job_end` est le seul consommateur.
- **`job_mode=true` exclut tout** : les exécuteurs `exec.cpp` (`make_spu`, `kJobReturn`), `edge_exec.cpp` (vSPU, `kJobRet`) et le shadow sandbox ont `cp_on=false` par construction. Seul `emit_job` (Edge) compense, et seulement pour les listes wid 19-21 du Edge consumer.
- **GTA n'utilise pas ce Edge consumer** (ou il est en handback/désactivé) : son travail SPU passe par les threads guest natifs SPURS, émulés via AOT/interprète/HLE — donc ni `run_edge` ni job heuristique ouvert. D'où **0 EV_JOB sur 373 225 événements** : ce n'est pas « pas de SPU », c'est « pas d'émetteur sur ce chemin ».
- À noter : l'agrégateur writer (`critpath.cpp:173-179`) ne somme que `EV_WAIT`/`EV_SYSCALL` du thread **main** ; même présents, les EV_JOB n'apparaissent pas dans le log 5 s, seulement dans le binaire relu par `tools/critpath_report.py`.

## 2. Les threads SPU guest existent — preuve

- `lv2/spu.cpp` : `sys_spu_thread_group_create` (170), `_initialize` (172), `_group_start` (173) créent des `spu::SpuThread` partagés par groupe (`g_groups`, `find_thread`), démarrés par `t->start()` → `SpuThread::run()` → `exec()` (`thread.cpp:2361/2400`).
- `register_thread()` + `status_dump()` (`thread.cpp:2958-3010`) listent chaque thread : `id`, nom, `pc`, `insns`, `event_mask/events`, `raddr`, `running`. `brief()` donne `[id pc wid ra]` (wid lu en `ls+0x1dc`).
- L'occupancy sampler existant (`GOWA_SPU_OCC`, `thread.cpp:2800+`) échantillonne déjà `pc`/`wid`/`src` (`line_src[pc>>7]`), `waiting`, et les cycles CPU par thread (`host::thread_cycles`, `insns`) toutes les 500 µs — mais il ne parle **pas** au format critpath et n'est pas par-trame.

**Ce qu'il faut mesurer** (par thread SPU guest, pas par job heuristique) :

1. **Occupation** : cycles CPU hôte du thread (`thread_cycles(native)` déjà utilisé) et/ou `insns` avancer entre deux flips → % d'occupation par slot sur la fenêtre trame.
2. **Attente SPU** : temps passé en `waiting` (LR/block/TM déjà comptés dans `SpuState.lr_wait/blk_wait/idle_*` via `spu_waited`, `thread.cpp:146,636,2043`) — à émettre **même sans job ouvert**.
3. **Attente PPU sur SPU** : aujourd'hui invisible côté critpath. Les points sont `sys_spu_thread_group_join` (178, `cv.wait` sur `g->m`), les event queues SPURS (`push_event`/event ring), et les `in_mbox`/`out_mbox` (`push_in_mbox`/`pop_out_mbox`). Le PPU qui attend un signal SPU se voit déjà partiellement en `EV_SYSCALL` (seuil 20 µs, `g_sys_min`) mais sans attribution « SPU ».
4. **Jobs natifs SPURS** : plutôt que l'heuristique `pc≥0x3000`, un job = tour de boucle du kernel SPURS, borné par le mailbox d'entrée / le `stop_and_signal(0)` de fin. C'est le signal le plus fidèle, mais le plus intrusif à instrumenter.

## 3. Sonde minimale proposée (sans changer le rendu)

**Principe** : ne pas réparer l'heuristique ; instrumenter le thread, pas le job.

- **Activation** : sentinelle existante `GOWA_CRITPATH` (+ `GOWA_CRITPATH_FILE`), lue une fois (`static const bool`). Aucun nouvel env requis ; chemin désactivé = un seul test de branche par point d'entrée.
- **Points d'entrée** (3, tous dans `thread.cpp`/`lv2/spu.cpp`, aucun dans le chemin de rendu) :
  1. `SpuThread::run()` entrée/sortie + `register_thread` : émettre un `EV_JOB`-like une fois par thread au démarrage (slot, nom, id) pour nommer les rings — réutilise le format `name` existant de `critpath`.
  2. Boucle `exec()` : à chaque franchissement de bloc **ou toutes les 1024 instructions** (le compteur `n` existe déjà), accumuler dans `SpuState` existant : `insns`, `lr_wait`, `blk_wait` (déjà alimentés par `spu_waited`). Ne rien émettre par instruction.
  3. `critpath::flip(count)` (déjà appelé depuis `rsx.cpp:185`) : le writer vide et **agrège par trame** — somme par slot des cycles/insns/attentes sur la fenêtre, une ligne CSV par slot et par trame. Plus d'heuristique de job : la trame est l'unité, le thread est l'identité.
- **Attente PPU** (optionnel, phase 2) : entourer le `cv.wait` de `sys_spu_thread_group_join` d'un `__rdtsc()` paire → émettre un `EV_WAIT` avec un nouveau `kind` `K_SPU_JOIN`. Même patron que `emit_wait` existant (`wws.cpp:186`, `jobs_graph.cpp:153`). Ne pas toucher aux event queues en v1.
- **Sortie** : réutiliser le writer existant (ring 32k/thread, thread dédié, flush 5 s) ; nouveau type `EV_SPU_STAT` (premier libre après 9) portant `{slot, insns_delta, cpu_cycles_delta, lr_wait, blk_wait, pc_sample}`. `tools/critpath_report.py` : parser à ajouter, somme par trame → `% occupation = cpu_cycles / (TSC fenêtre)`, `% attente LR/block`.
- **Ne pas faire** : émettre par instruction/channel/MFC (explosion du ring, perturbant) ; dépendre des signatures `g_pm_sig`/EA codées en dur ; instrumenter les vSPU `job_mode` (déjà couverts par `emit_job`).

**Overhead estimé** : un `__rdtsc` + quelques additions par 1024 insns et par attente déjà chronométrée — négligeable (<0,1 % ; le `spu_waited` existe déjà). Le coût réel est l'écriture du ring : 1 événement/thread/trame ≈ 6 slots × 60 fps = 360 ev/s, sans commune mesure avec les 373 k événements actuels. Avec sonde éteinte : un booléen lu par bloc, coût nul mesurable.

**Coût de build** : 1 TU modifié (`thread.cpp`, + ~80 lignes), 1 enum ajouté, `critpath_report.py` +~40 lignes. Aucune dépendance nouvelle. Livrable : un run GTA avec `GOWA_CRITPATH=1` → CSV par-trame lisible, occupation SPU enfin visible.

## 4. Hors périmètre

Aucun build, aucun run, aucun déploiement console dans cette conception. La validation (run GTA + relecture du CSV) est l'étape suivante, séparée.
