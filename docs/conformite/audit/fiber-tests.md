# cellFiber — handlers, imports réels des 4 jeux, écarts RPCS3, assertions

Audit demandé après le reproche : *« le commit `5924db5d` a ajouté 19 refus nommés
dans `runtime/src/hle/cellFiber.cpp`, mais aucun test ne les exerce »*.

Verdict du reproche : **exact**, et vérifié.

```
$ cd /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite
$ git log --oneline -3 -- runtime/src/hle/cellFiber.cpp
a1a99478 cellFiber: le commentaire dit la verite sur HasRunnableFiber
5924db5d cellFiber: 19 exports repondent ENOSYS au lieu d'un faux CELL_OK
940b41ee cellFiber: reuse host stacks, stable thread state, and a switch without a syscall

$ rg -n "cellFiber" tests/ CMakeLists.txt
tests/cellfiber_contract.cpp:...   (179 lignes, 4 handlers : Yield, JoinFiber, WaitFlag, CheckStackLimit)
CMakeLists.txt:326-342             (cible cellfiber_contract)
```

Il existe **un** test `cellFiber` (`tests/cellfiber_contract.cpp`, 179 lignes,
cible CMake 326-342). Il n'exerce **aucun** des 19 refus : ses seules assertions
sur des refus sont `!= 0` sur `WaitFlag` et `CheckStackLimit`
(`tests/cellfiber_contract.cpp:163,170,174`). Il n'existe **aucun**
`tests/cellfiber_handlers.cpp`.

Sources lues, aucune transcrite de mémoire :

| Fichier | Lignes | Rôle |
|---|---|---|
| `runtime/src/hle/cellFiber.cpp` (HEAD `a1a99478`) | 804 | sujet |
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellFiber.cpp` | 778 | spécification |
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellFiber.h` | 116 | tailles, alignements, codes |
| `docs/conformite/data/console-map.json` | 47 lignes `modules.cellFiber` | NID |
| `docs/conformite/scan/fiber-exports.json` | — | fiche, 20 absents |
| `docs/conformite/audit/fiber-refusals.md` | 242 | audit antérieur |
| `out-rdr/ppu/table.cpp`, `out-gta/ppu/table.cpp`, `ports/ps3-port-rc2/lift/ppu/table.cpp` | — | tables d'imports générées |
| `tests/mouse_handlers.cpp` | 87 | patron de test |
| `tests/cellfiber_contract.cpp` | 179 | test existant |

---

## 1. Les handlers présents

`HLE_FUNC` en définit 28 (`runtime/src/hle/cellFiber.cpp:320-757`), la macro
`FIBER_REFUSAL` en enregistre 19 de plus (`:786-804`). **Aucun NID n'apparaît
dans le code** : la résolution se fait par `(module, nom)` (`runtime/src/ppu_runtime.cpp:195`,
clé `"cellFiber::<nom>"` construite `:84-86`). Les NID ci-dessous viennent de
`console-map.json modules.cellFiber.rows`, pas du code.

Codes : `OK=0`, `NP=0x80760011`, `ALIGN=0x80760010`, `INVAL=0x80760002`,
`NOMEM=0x80760004`, `PERM=0x80760009`, `NOSYSINIT=0x80760020`,
`ENOSYS=0x80010003` (`cellFiber.h:6-19`, `runtime/include/runtime/kernel.h:14`).

### 1.1 Handlers implémentés (28 `HLE_FUNC`)

« écrit » = mémoire invitée modifiée. Toutes les écritures passent par
`vm::write32/64` (big-endian invité).

| Nom | NID (console) | Signature (args invités r3…) | Ligne | Code rendu | Écrit |
|---|---|---|---|---|---|
| `_cellFiberPpuInitialize` | 55870804 | `()` | 320 | NOSYSINIT si pas de thread, sinon OK | rien |
| `_cellFiberPpuSchedulerAttributeInitialize` | 9E25C72D | `(attr, sdkVersion)` | 329 | NP / ALIGN (&7) / PERM (non mappé) / OK | **256 o à zéro** |
| `_cellFiberPpuAttributeInitialize` | C11F8056 | `(attr, sdkVersion)` | 343 | NP / ALIGN / PERM / OK | **256 o à zéro** (dont `onExitCallback` à 0x30) |
| `_cellFiberPpuContextAttributeInitialize` | 31252EC3 | `(attr, sdkVersion)` | 352 | NP / ALIGN / PERM / OK | **128 o à zéro** (dont `debuggerSupport` à 0x30) |
| `cellFiberPpuInitializeScheduler` | EE3B604D | `(scheduler, attr)` | 361 | NP / ALIGN (&127) / PERM / NOSYSINIT / OK | rien (état interne : `scheduler_ea`) |
| `cellFiberPpuFinalizeScheduler` | 8B6BAA01 | `(scheduler)` | 374 | NP / ALIGN / OK | rien (n'efface **pas** l'état interne) |
| `cellFiberPpuCreateFiber` | 7C2F4034 | `(scheduler, fiber, entry, arg, priority, eaStack, sizeStack, attr)` | 389 | NP / ALIGN (&127) / INVAL (prio>3) / PERM (pile non mappée) / NOMEM (<0x1000) / NOSYSINIT / OK | **4 o à `fiber`** = handle |
| `cellFiberPpuDeleteFiber` | *aucun* | `(fiber)` | 452 | INVAL | rien |
| `cellFiberPpuJoinFiber` | A6004249 | `(fiber, status)` | 534 | NP / ALIGN (&127) / OK ; INVAL si handle inconnu | **4 o à `status`** (même sur le chemin INVAL, :586) |
| `cellFiberPpuYield` | 0C44F441 | `()` | 613 | NOSYSINIT / PERM (hors fibre) / OK | rien (état interne) |
| `cellFiberPpuRunFibers` | 12B1ACF0 | `(scheduler)` | 637 | NP / ALIGN / NOSYSINIT / OK | rien dans `scheduler` |
| `cellFiberPpuExit` | FA8D5F95 | `(status)` | 658 | PERM hors fibre ; sinon **ne revient pas** (`_longjmp`, :670) | rien |
| `cellFiberPpuSelf` | 5D9A7034 | `()` | 674 | **0** (pointeur nul) | rien |
| `cellFiberPpuGetScheduler` | B0594B2D | `(fiber, pScheduler)` | 678 | NP / PERM (sortie non mappée) / OK | **4 o à `pScheduler`** = `scheduler_ea` ou 0 |
| `cellFiberPpuSetPriority` | FBF5FE40 | `(priority)` | 688 | INVAL (>3) / OK | rien |
| `cellFiberPpuCheckStackLimit` | F3E81219 | `()` | 698 | INVAL | rien |
| `cellFiberPpuSendSignal` | 8AFB8356 | `(fiber, numWorker)` | 703 | INVAL (sans valider) | rien |
| `cellFiberPpuWaitSignal` | 6C164B3B | `()` | 707 | INVAL | rien |
| `cellFiberPpuWaitFlag` | A4599CF3 | `(eaFlag, flagValue)` | 712 | NP (null) / INVAL | rien |
| `cellFiberPpuContextInitialize` | 72086315 | `(context, entry, arg, eaStack, sizeStack, attr)` | 722 | INVAL | rien |
| `cellFiberPpuContextFinalize` | B3A48079 | `(context)` | 726 | INVAL | rien |
| `cellFiberPpuContextRun` | ABA1C563 | `(context, cause, fiberFrom, option)` | 730 | INVAL | rien |
| `cellFiberPpuContextSwitch` | D0066B17 | `(context, fiberFrom, option)` | 734 | INVAL | rien |
| `cellFiberPpuContextSelf` | 34A81091 | `()` — **retourne un pointeur** | 738 | INVAL (0x80760002 rendu comme pointeur) | rien |
| `cellFiberPpuContextReturnToThread` | 01036193 | `(cause)` | 742 | INVAL | rien |
| `cellFiberPpuContextCheckStackLimit` | B90C871B | `()` | 746 | INVAL | rien |
| `cellFiberPpuContextRunScheduler` | 081C98BE | `(scheduler, arg0, arg1, cause, fiberFrom, option)` | 750 | INVAL | rien |
| `cellFiberPpuContextEnterScheduler` | 0A25B6C8 | `(scheduler, arg0, arg1, fiberFrom, option)` | 754 | INVAL | rien |

### 1.2 Les 19 refus (`FIBER_REFUSAL`, code unique ENOSYS)

Tous rendent `0x80010003`, **ne valident aucun argument** et **n'écrivent rien**
(macro `:779-784`). Contraste avec RPCS3, qui valide puis rend OK : voir §4.

| Nom | NID (console) | Ligne | RPCS3 (ligne) |
|---|---|---|---|
| `cellFiberPpuUtilWorkerControlRunFibers` | 1E7A247A | 786 | 522-537 |
| `cellFiberPpuUtilWorkerControlInitialize` | 3204B146 | 787 | 539-554 |
| `cellFiberPpuUtilWorkerControlSetPollingMode` | 392C5AA5 | 788 | 556-571 |
| `cellFiberPpuUtilWorkerControlJoinFiber` | 3B417F82 | 789 | 573-588 |
| `cellFiberPpuUtilWorkerControlDisconnectEventQueue` | 4FC86B2C | 790 | 590-595 |
| `cellFiberPpuUtilWorkerControlSendSignal` | 5D3992DD | 791 | 597-612 |
| `cellFiberPpuUtilWorkerControlConnectEventQueueToSpurs` | 62A20F0D | 792 | 614-619 |
| `cellFiberPpuUtilWorkerControlFinalize` | A27C95CA | 793 | 621-636 |
| `cellFiberPpuUtilWorkerControlWakeup` | BABF714B | 794 | 638-653 |
| `cellFiberPpuUtilWorkerControlCreateFiber` | BFCA88D3 | 795 | 655-670 |
| `cellFiberPpuUtilWorkerControlShutdown` | C04E2438 | 796 | 672-687 |
| `cellFiberPpuUtilWorkerControlCheckFlags` | EA6DC1AD | 797 | 689-704 |
| `cellFiberPpuUtilWorkerControlInitializeWithAttribute` | F2CCAD4F | 798 | 706-721 |
| `cellFiberPpuSchedulerTraceInitialize` | BF9CD933 | 799 | 432-447 |
| `cellFiberPpuSchedulerTraceStart` | ADEDBEBF | 800 | 466-481 |
| `cellFiberPpuSchedulerTraceStop` | E665F9A9 | 801 | 483-498 |
| `cellFiberPpuSchedulerTraceFinalize` | 3860A12A | 802 | 449-464 |
| `cellFiberPpuHasRunnableFiber` | E492A675 | 803 | 129-144 |
| `cellFiberPpuCheckFlags` | F6C6900C | 804 | 112-127 |

### 1.3 L'export qui n'a **aucun** handler

| Nom | NID (console) | État dans notre fichier | Ce qui se passe à l'appel |
|---|---|---|---|
| `_cellFiberPpuUtilWorkerControlAttributeInitialize` | 68BA4568 | **absent** (ni `HLE_FUNC`, ni `FIBER_REFUSAL`) | branche non résolue `runtime/src/ppu_runtime.cpp:941-945` : **une** ligne de log pour tout le processus, puis `r3 = 0` (CELL_OK), **buffer de l'appelant intact** |

Conséquence : 47 exports console → 27 `HLE_FUNC` qui sont des exports
(+1 `DeleteFiber` qui n'en est pas) + 19 refus = **46 exports couverts**, 1
manquant. Le commentaire du fichier, `cellFiber.cpp:769-774`, affirme le
contraire :

```
 * defaults, and refusing it would be a lie where the body already exists three
 * times.
```

Il n'existe **pas** de corps : `rg -n "UtilWorkerControlAttributeInitialize" runtime/`
ne renvoie que ce commentaire (lignes 770 et 772). Les trois corps qui existent
sont les trois `*AttributeInitialize` de 256/256/128 octets (`:329,343,352`) ;
aucun n'écrit 384 octets. La phrase « the body already exists three times » est
fausse, et c'est l'export que RPCS3 implémente réellement (il écrit les 384
octets, `rpcs3/cellFiber.cpp:500-520`). C'est le seul faux succès actif de la
famille, et il est protégé par un commentaire qui le déclare absent.

---

## 2. Ce que les 4 jeux importent réellement

Réponse : **aucun export `cellFiber` n'est importé par les EBOOT des quatre
jeux.** Deux exports sont importés par le firmware `libspurs_jq` qu'ils
embarquent (voir §2.2), ce qui n'est pas la même chose et change les priorités.

### 2.1 Méthode et preuves

`console-map.json` porte `modules.cellFiber.imported = 0` et `games = []`, mais
la fiche signale elle-même que les compteurs `ours` de ce module sont périmés :
je ne m'en suis pas servi. Les tables d'imports **générées** sont la preuve, et
elles distinguent l'image (champ `image` de `ImportEntry`,
`runtime/include/runtime/image.h:54-59`) :

```
$ python3 - (extrait) compter les entrées de imports[] par champ image
out-gta/ppu/table.cpp  {0: 116, 2: 18, 3: 32, 4: 11, 5: 15, 6: 131, 7: 17, 8: 21}
out-rdr/ppu/table.cpp  {0: 343, 2: 18, 3: 32, 4: 11, 5: 15, 6: 19, 7: 9}

$ python3 - (extrait) lignes "cellFiber" dans imports[]
out-gta/ppu/table.cpp:23106  {"cellFiber", 0x5D9A7034u, "cellFiberPpuSelf", 8},
out-gta/ppu/table.cpp:23107  {"cellFiber", 0x6C164B3Bu, "cellFiberPpuWaitSignal", 8},
ports/ps3-port-rc2/lift/ppu/table.cpp:56151  {"cellFiber", 0x5D9A7034u, "cellFiberPpuSelf", 8},
ports/ps3-port-rc2/lift/ppu/table.cpp:56152  {"cellFiber", 0x6C164B3Bu, "cellFiberPpuWaitSignal", 8},
out-rdr/ppu/table.cpp:153911-153918          (8 entrées, image 0)
```

Le champ `image` est l'index dans `images[]` : **0 = le jeu lui-même**, **8 =
`libspurs_jq`** (vérifié dans les deux `images[]`, mêmes index pour gta et rc2).
Recoupement : le nombre d'entrées image 0 vaut exactement le nombre de lignes
`games.<jeu>.rows` de `console-map.json` — gta 116/116, rc2 242/242 — donc les
`rows` de la carte sont bien les imports de l'image 0, et leur absence de
`cellFiber` est une information, pas un compteur périmé. Pour gta et rc2, la
table générée est la preuve directe.

Pour ssx et lego, aucune table générée n'existe sur cette machine
(`find /root/Dev/ps3/ports -name table.cpp` → rc2 seulement) : la seule preuve
est `console-map` (336 et 281 lignes, zéro `cellFiber`). Les `strings` des EBOOT
ne concluent pas : leurs noms d'imports n'y figurent pas (rc2 ne contient aucun
nom `cellSpurs*` d'import, seulement des messages d'erreur), donc l'absence de
`cellFiber` dans `strings` ne prouve rien. À re-vérifier le jour où ssx/lego sont
liftés.

### 2.2 Tableau demandé

| Jeu | module | nom | NID | source |
|---|---|---|---|---|
| rc2 | — | *(aucun)* | — | `ports/ps3-port-rc2/lift/ppu/table.cpp`, image 0 = 242 imports, 0 `cellFiber` |
| ssx | — | *(aucun)* | — | `console-map` 336 lignes, 0 `cellFiber` (non recoupé : pas de lift) |
| lego | — | *(aucun)* | — | `console-map` 281 lignes, 0 `cellFiber` (non recoupé) |
| gta | — | *(aucun)* | — | `out-gta/ppu/table.cpp`, image 0 = 116 imports, 0 `cellFiber` |
| rc2, gta | `cellFiber` (via `libspurs_jq`, image 8) | `cellFiberPpuSelf` | 5D9A7034 | table générée, ligne citée |
| rc2, gta | `cellFiber` (via `libspurs_jq`, image 8) | `cellFiberPpuWaitSignal` | 6C164B3B | table générée, ligne citée |
| (hors 4 jeux) RDR | `cellFiber` (image 0) | `_cellFiberPpuInitialize`, `_cellFiberPpuSchedulerAttributeInitialize`, `_cellFiberPpuAttributeInitialize`, `cellFiberPpuInitializeScheduler`, `cellFiberPpuCreateFiber`, `cellFiberPpuJoinFiber`, `cellFiberPpuYield`, `cellFiberPpuRunFibers` | 55870804, 9E25C72D, C11F8056, EE3B604D, 7C2F4034, A6004249, 0C44F441, 12B1ACF0 | `out-rdr/ppu/table.cpp:153911-153918` |

Deux conséquences que la question « quels handlers sont importés » ne voit pas :

1. **`cellFiberPpuWaitSignal` est le seul refus reachable par un jeu du
   périmètre.** `libspurs_jq` l'importe ; avec `ModuleOverride
   g_fiber_override("libfiber.sprx", hle_enabled)` (`cellFiber.cpp:759`) libfiber
   n'est pas chargé LLE, donc l'import de `libspurs_jq` tombe sur notre handler
   `:707-710`, qui répond **INVAL** là où RPCS3 répond **OK**
   (`rpcs3/cellFiber.cpp:244-249`). « Reachable par construction », pas mesuré :
   aucun des quatre jeux n'a été lancé ici.
2. Aucun des 19 refus n'est importé par un EBOOT de jeu. Le test des 19 est donc
   nécessairement un test **synthétique** passant par `hle::find` : il ne peut
   pas être « couvert » par un run.

---

## 3. Conformité à RPCS3, handler par handler

RPCS3 est la spécification (AGENTS.md). Mais pour les huit exports que RDR
importe, RPCS3 est un `todo()` qui rend CELL_OK : la référence réelle est le code
levé de `libfiber`, déjà cité dans les commentaires du fichier. Les deux colonnes
« écart » ci-dessous distinguent donc **divergence délibérée argumentée** et
**écart non justifié**.

### 3.1 Les 8 exports importés par RDR (les seuls qu'un titre appelle vraiment)

| Export | Nous (ligne) | RPCS3 (ligne) | Écart | Verdict |
|---|---|---|---|---|
| `_cellFiberPpuInitialize` | 320-327 : NOSYSINIT si pas de thread, sinon `initialized=true`, OK | 32-37 : `todo`, OK | aucun côté invité ; l'état interne est nécessaire | délibéré, conforme aux écritures (aucune) |
| `_cellFiberPpuSchedulerAttributeInitialize` | 329-341 : NP → ALIGN(&7) → PERM(non mappé) → **256 o zéro** | 39-59 : NP → ALIGN(alignof=8) → `memset(256)` + `autoCheckFlags=false`, `interval=0`, `debuggerSupport=false` | mêmes écritures (le memset couvre 0x10/0x11/0x14) ; **PERM en plus** | conforme sur la mémoire ; refus supplémentaire |
| `_cellFiberPpuAttributeInitialize` | 343-350 : NP → ALIGN → PERM → **256 o zéro** | 146-164 : NP → ALIGN → `memset(256)` + `onExitCallback=null` | idem (`onExitCallback` à 0x30 tombe dans le memset) | conforme sur la mémoire ; PERM en plus |
| `cellFiberPpuInitializeScheduler` | 361-372 : NP → ALIGN(&127) → PERM → NOSYSINIT → OK, mémorise `scheduler_ea` | 61-76 : NP → ALIGN(alignof=128) → OK, n'écrit rien | même validation ; PERM/NOSYSINIT et l'état interne en plus | délibéré |
| `cellFiberPpuCreateFiber` | 389-450 : NP → ALIGN(&127 ×2) → INVAL(prio>3) → **PERM(pile non mappée)** → **NOMEM(<0x1000)** → NOSYSINIT → OK, **écrit le handle à `fiber`** | 166-186 : NP → ALIGN → INVAL(prio>3) → OK, n'écrit rien | deux refus que RPCS3 n'a pas ; **écriture de 4 o dans l'objet de 896 o de l'appelant** | délibéré (le handle est notre conception), mais l'écriture est visible du titre |
| `cellFiberPpuJoinFiber` | 534-589 : NP → ALIGN(&127) → attend en faisant tourner les autres fibres → **écrit `*status`** → OK ; handle inconnu → **écrit 0** puis INVAL | 202-217 : NP → ALIGN → OK, n'écrit rien | attente + écriture : c'est le comportement du code levé (`L_36003704`, cité `:505-533`) ; RPCS3 est un stub | délibéré, sauf l'écriture du chemin d'erreur (§3.3) |
| `cellFiberPpuYield` | 613-633 : NOSYSINIT / PERM / OK | 195-200 : OK | refus selon l'état, conforme au code levé (`f_360033dc`, cité `:591-612`) | délibéré |
| `cellFiberPpuRunFibers` | 637-653 : NP → ALIGN → NOSYSINIT, **exécute** les fibres, OK | 95-110 : NP → ALIGN → OK, ne commute rien | exécution réelle | délibéré |

### 3.2 Écarts non justifiés (à traiter)

| # | Export | Nous (ligne) | RPCS3 (ligne) | Écart observable | Gravité |
|---|---|---|---|---|---|
| E1 | `_cellFiberPpuUtilWorkerControlAttributeInitialize` | **aucun handler** ; commentaire `:769-774` prétend le contraire | 500-520 : NP → ALIGN → `memset(384)` + défauts scheduler | l'appel rend **CELL_OK sans écrire** ; RPCS3 écrit 384 o à zéro. Faux succès actif, et le commentaire le couvre | **haute** — viole « Never a fake success » |
| E2 | `cellFiberPpuWaitSignal` | 707-710 : INVAL | 244-249 : OK | code différent sur le **seul refus importé** par un jeu (via `libspurs_jq`). Un titre qui branche sur `CELL_FIBER_ERROR_*` prend sa branche d'erreur | **haute** (reachable, non mesuré) |
| E3 | `cellFiberPpuGetScheduler` | 678-686 : ne teste **pas** l'alignement de `fiber` | 272-275 : `if (!fiber.aligned()) return ALIGN;` | `fiber` non aligné → nous OK + écriture, RPCS3 ALIGN sans écriture | moyenne |
| E4 | `cellFiberPpuContextSelf` | 738-741 : rend INVAL, l'appelant lit `0xFFFFFFFF80760002` comme **pointeur** | 387-392 : `return vm::null` (r3=0) | un export qui retourne un pointeur répond un code d'erreur ; tout déréférencement fautera à une adresse bidon. `cellFiberPpuSelf` fait déjà correctement 0 (`:674-676`) | moyenne |
| E5 | `cellFiberPpuJoinFiber` | 586 : écrit 0 à `*status` **avant** de rendre INVAL (handle inconnu) | 202-216 : aucune écriture sur ce chemin | un appelant qui ignore le code lit un statut 0 = succès. C'est le motif « faux succès » sous une autre forme | moyenne |
| E6 | `cellFiberPpuSendSignal` | 703-706 : INVAL même pour `fiber = NULL` | 227-234 : NP si `fiber` nul, ALIGN sinon | un argument nul rend « valeur invalide » au lieu de « pointeur nul » | basse |
| E7 | `cellFiberPpuWaitFlag` | 712-717 : NP si nul, sinon INVAL | 251-261 : NP si nul, sinon OK | refus délibéré, mais RPCS3 accepte | basse (aucun import) |
| E8 | `cellFiberPpuCheckStackLimit`, `SendSignal`, `WaitSignal`, `WaitFlag`, 9× `Context*` | 698-757 : **INVAL partout** | 227-430 : OK après validation | 13 refus en `INVAL` (`0x80760002`, « argument invalide » — faux : l'argument est valide) alors que les 19 autres rendent ENOSYS. Politique incohérente dans le même fichier ; la fiche demande déjà E33 | basse (aucun import) sauf E2 |
| E9 | `cellFiberPpuFinalizeScheduler` | 374-379 : ne remet ni `initialized` à false ni `scheduler_ea` à 0 | 78-93 : aucun état | après Finalize, `Yield` rend PERM au lieu de NOSYSINIT. Cohérence interne, pas RPCS3 | basse |
| E10 | constantes `SCHED_ATTR_FLAGS = 0x10`, `SCHED_ATTR_INTERVAL = 0x14` | 88-89 : **jamais utilisées** (le memset fait le travail) | 54-56 : écrites nommément | code mort qui laisse croire que les champs sont posés un par un. Aucun effet | cosmétique |

### 3.3 Le commentaire du bloc de refus est faux sur un point

`cellFiber.cpp:769-774` dit qu'un export n'est pas refusé **parce que son corps
existe** (« the body already exists three times »). Ce corps n'existe pas
(E1). `a1a99478` n'a corrigé que la phrase sur `HasRunnableFiber` ; la phrase sur
`UtilWorkerControlAttributeInitialize` est restée, et elle décrit un handler
absent. Un lecteur qui cherche le faux succès restant ne le trouve pas, parce
qu'on lui dit qu'il n'y en a pas.

À noter aussi : `fiber-exports.json` classe `HasRunnableFiber` « implementable en
dix lignes, à préférer au refus » ; le code le refuse (`:803`). Le commentaire
`:772-774` assume désormais ce choix (« implementing it is the next step »), donc
ce n'est plus une contradiction, seulement un refus sur une fonction dont l'état
existe déjà.

---

## 4. Assertions pour `tests/cellfiber_handlers.cpp`

### 4.1 Ce que le fichier doit pin, en une phrase par cas

Sections A et B : aucun thread invité (`guest::current()` rend `nullptr`), ce qui
est exactement l'état que les handlers testent en premier. Section C : un vrai
`guest::Thread` pour la table de fibres et le trampoline.

`TODO-FAIL` = l'assertion encode le comportement **correct** et **échoue sur le
code actuel** : c'est l'assertion qui prouve l'écart.

#### A. Initialiseurs d'attributs (écritures)

| Cas | Handler | Args | Code attendu | Mémoire invitée |
|---|---|---|---|---|
| A1 | SchedAttrInit | `attr=0` | NP | — |
| A2 | SchedAttrInit | `attr=buf+8` | ALIGN | `buf` intact (graine 0xEE) |
| A3 | SchedAttrInit | `attr=0x20000000` (non mappé) | PERM | — |
| A4 | SchedAttrInit | `attr=buf` | OK | **256 o à 0** ; `buf+0x10`, `+0x11`, `+0x14` = 0 ; `buf+256` = 0xEE (borne exacte) |
| A5 | AttrInit | `attr=0` | NP | — |
| A6 | AttrInit | `attr=buf+8` | ALIGN | `buf` intact |
| A7 | AttrInit | `attr=0x20000000` | PERM | — |
| A8 | AttrInit | `attr=buf` | OK | 256 o à 0 ; `onExitCallback` (0x30..0x37) = 0 ; `buf+256` intact |
| A9 | CtxAttrInit | `attr=0` | NP | — |
| A10 | CtxAttrInit | `attr=buf+8` | ALIGN | `buf` intact |
| A11 | CtxAttrInit | `attr=0x20000000` | PERM | — |
| A12 | CtxAttrInit | `attr=buf` | OK | **128 o à 0** ; `debuggerSupport` (0x30) = 0 ; `buf+128` intact |
| A13 | UtilAttrInit | `attr=0` | NP | — (`TODO-FAIL` : handler absent) |
| A14 | UtilAttrInit | `attr=buf+8` | ALIGN | — (`TODO-FAIL`) |
| A15 | UtilAttrInit | `attr=0x20000000` | PERM | — (`TODO-FAIL`) |
| A16 | UtilAttrInit | `attr=buf` | OK | **384 o à 0** (dont 0x10/0x11/0x14, défauts scheduler) ; `buf+384` intact (`TODO-FAIL`) |

#### B. Scheduler, fibres et refus, sans thread invité

| Cas | Handler | Args | Code attendu | Mémoire invitée |
|---|---|---|---|---|
| B1 | `_cellFiberPpuInitialize` | — | NOSYSINIT | — |
| B2 | InitializeScheduler | `0` | NP | — |
| B3 | InitializeScheduler | `sched+8` | ALIGN | `sched` intact |
| B4 | InitializeScheduler | `0x20000000` | PERM | — |
| B5 | InitializeScheduler | `sched` | NOSYSINIT | `sched` intact (aucune écriture) |
| B6 | FinalizeScheduler | `0` | NP | — |
| B7 | FinalizeScheduler | `sched+8` | ALIGN | — |
| B8 | FinalizeScheduler | `sched` | **OK** (ne dépend pas du thread) | `sched` intact |
| B9 | RunFibers | `0` | NP | — |
| B10 | RunFibers | `sched+8` | ALIGN | — |
| B11 | RunFibers | `sched` | NOSYSINIT | `sched` intact |
| B12 | CreateFiber | tous 0 | NP | `fib` intact |
| B13 | CreateFiber | `sched,0,entry,arg,0,stack,0x2000,0` | NP | — |
| B14 | CreateFiber | `sched,fib,0,…` | NP | — |
| B15 | CreateFiber | `…,eaStack=0` | NP | — |
| B16 | CreateFiber | `…,priority=4,…` | INVAL | `fib` intact |
| B17 | CreateFiber | `sched+8,…` | ALIGN | — |
| B18 | CreateFiber | `sched,fib+8,…` | ALIGN | — |
| B19 | CreateFiber | `…,eaStack=0x20000000,size=0x2000` | PERM | — |
| B20 | CreateFiber | `…,eaStack=stack,size=0xFFF` | NOMEM | — |
| B21 | CreateFiber | `sched,fib,0x1000,0xCAFE,1,stack,0x4000,0` | NOSYSINIT | **`fib` = 0xEEEEEEEE** : le handle n'est pas écrit quand le refus arrive |
| B22 | JoinFiber | `0,0` | NP | — |
| B23 | JoinFiber | `fib+8,out` | ALIGN | `out` intact |
| B24 | JoinFiber | `fib,0` | NP | — |
| B25 | JoinFiber | `fib,out` (pas de thread) | INVAL | `*out = 0` (écriture constatée ; cible = aucune écriture) |
| B26 | Exit | — | PERM | — |
| B27 | Yield | — | NOSYSINIT | — |
| B28 | Self | `r3=0xDEADBEEF` | **0** | — |
| B29 | GetScheduler | `0,out` | NP | — |
| B30 | GetScheduler | `fib,0` | NP | — |
| B31 | GetScheduler | `fib,0x20000000` | PERM | — |
| B32 | GetScheduler | `fib,out` | OK | `*out = 0` (pas de scheduler) |
| B33 | GetScheduler | `fib+8,out` | **ALIGN** | `out` intact | `TODO-FAIL` (E3) |
| B34 | SetPriority | 0,1,2,3 | OK | — |
| B35 | SetPriority | 4, 0xFFFFFFFF | INVAL | — |
| B36 | CheckStackLimit | — | INVAL (politique actuelle) | — |
| B37 | SendSignal | `0,0` | INVAL (actuel ; RPCS3 : NP) | — |
| B38 | WaitSignal | — | **OK** (RPCS3 + `libspurs_jq`) | — | `TODO-FAIL` (E2) |
| B39 | WaitFlag | `0,0` | NP | — |
| B40 | WaitFlag | `buf,1` | INVAL (actuel ; RPCS3 : OK) | `buf` intact |
| B41 | 9× `Context*` | args nuls | INVAL | rien |
| B42 | ContextSelf | — | **0** (c'est un pointeur) | — | `TODO-FAIL` (E4) |
| B43 | les 19 refus | `r3=buf, r4=buf` | **0x80010003** | `buf` **intact** (128 o de 0xEE) |
| B44 | les 19 refus | — | enregistrés sous `cellFiber::<nom>` | — |
| B45 | les 47 exports | — | 47 noms enregistrés (46 aujourd'hui + UtilAttrInit) | — | `TODO-FAIL` sur UtilAttrInit |

#### C. Cycle de vie réel, avec un thread invité

| Cas | Action | Attendu | Mémoire |
|---|---|---|---|
| C1 | CreateFiber(entry=0x1000, arg=0xCAFE, prio=1, pile 0x4000) | OK | `*fib = 0` (handle 0) |
| C2 | JoinFiber(fib,out) sur une fibre Ready | OK, la fibre **tourne** et son retour (7) est écrit | `*out = 7`, entrée appelée 1× |
| C3 | CreateFiber puis RunFibers | OK | entrée appelée 2× |
| C4 | JoinFiber sur la fibre terminée | OK | `*out = 7` |
| C5 | RunFibers une 2e fois (table vide) | OK | entrée appelée 2× (aucune) |
| C6 | fibre qui appelle Yield puis Exit : RunFibers | OK | entrée appelée 3×, aucune boucle (Yield suspend, Exit termine) |
| C7 | JoinFiber sur la fibre terminée par Exit | OK, statut 0 (Exit ne pose pas `exit_status`) | `*out = 0` |
| C8 | Yield hors fibre, avec un scheduler et un thread | **PERM** | — |

### 4.2 Le fichier, prêt à recopier

Patron : `tests/mouse_handlers.cpp` (inclut le `.cpp`, définit `hle::Reg`,
mémoire invitée réelle, macro `CHECK`). Deux stubs supplémentaires sont
nécessaires parce que `cellFiber.cpp` définit un `ModuleOverride` statique
(`:759`) et appelle `guest::current()`/`guest::call_opd` (`:178-183,281`).

```cpp
/* ps3base -- cellFiber : tous les handlers et les 19 refus, exerces.
 *
 * Le sujet est runtime/src/hle/cellFiber.cpp. Chaque code attendu est lu dans
 * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellFiber.{h,cpp} (lignes citees en
 * commentaire) ; les ecritures attendues sont les tailles de la structure
 * reelle : 256 o (SchedulerAttribute), 256 o (Attribute), 128 o
 * (ContextAttribute), 384 o (UtilWorkerControlAttribute), alignements 8/8/8/8
 * et 128 pour Scheduler/Fiber (cellFiber.h:30-116).
 *
 * Sections A et B : pas de thread invite -- guest::current() rend nullptr, ce
 * qui est l'etat que les handlers testent en premier. Section C : un vrai
 * guest::Thread pour la table de fibres et le trampoline.
 *
 * Les assertions marquees TODO-FAIL encodent le comportement CORRECT et
 * echouent sur le code actuel : ce sont les ecarts du rapport
 * (/tmp/opencode/fiches/fiber-tests.md, E1..E4).
 *
 * Run: ./build-rdr/cellfiber_handlers   (exit 0 = tout conforme)
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../runtime/src/hle/cellFiber.cpp"

namespace {
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
}

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
ModuleOverride::ModuleOverride(const char* file, bool (*active)()) {
    (void)file;
    (void)active;
}
}

/* Un thread invite reel, pour la section C. En A et B il reste nullptr. */
static guest::Thread g_thread;
static guest::Thread* g_current_thread = nullptr;
static int g_entry_calls = 0;
static int32_t g_entry_status = 0;
static void (*g_entry_hook)(ppu::Context&) = nullptr;
/* La fibre de C6 : Yield puis Exit. Une lambda ne peut pas se convertir en
 * pointeur de fonction des qu'elle capture, d'ou cette fonction de fichier. */
static void (*g_yield)(ppu::Context&, uint8_t*) = nullptr;
static void yield_then_exit(ppu::Context& c) {
    g_yield(c, nullptr);
    hle_cellFiber_cellFiberPpuExit(c, nullptr);
}

namespace guest {
Thread* current() { return g_current_thread; }
void call_opd(ppu::Context& ctx, uint8_t*, uint32_t) {
    g_entry_calls++;
    if (g_entry_hook) {
        g_entry_hook(ctx);
        return;
    }
    ctx.gpr[3] = static_cast<uint64_t>(static_cast<int64_t>(g_entry_status));
}
}

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {

/* Codes : cellFiber.h:6-19 et kernel.h:14. Recopies ici pour que le test ne
 * puisse pas s'accorder avec une faute de frappe dans le fichier teste. */
constexpr uint32_t OK          = 0u;
constexpr uint32_t INVAL       = 0x80760002u;
constexpr uint32_t NOMEM       = 0x80760004u;
constexpr uint32_t PERM        = 0x80760009u;
constexpr uint32_t ALIGN_ERR   = 0x80760010u;
constexpr uint32_t NULL_PTR    = 0x80760011u;
constexpr uint32_t NOSYSINIT   = 0x80760020u;
constexpr uint32_t ENOSYS      = 0x80010003u;

constexpr uint32_t UNMAPPED = 0x20000000u;   /* hors de toutes les regions */

uint32_t call(void (*fn)(ppu::Context&, uint8_t*), ppu::Context& ctx,
              uint64_t a0 = 0, uint64_t a1 = 0, uint64_t a2 = 0, uint64_t a3 = 0,
              uint64_t a4 = 0, uint64_t a5 = 0, uint64_t a6 = 0, uint64_t a7 = 0) {
    ctx.gpr[3] = a0; ctx.gpr[4] = a1; ctx.gpr[5] = a2; ctx.gpr[6] = a3;
    ctx.gpr[7] = a4; ctx.gpr[8] = a5; ctx.gpr[9] = a6; ctx.gpr[10] = a7;
    ctx.gpr[2] = 0;
    fn(ctx, nullptr);
    return static_cast<uint32_t>(ctx.gpr[3]);
}

void (*find(const char* name))(ppu::Context&, uint8_t*) {
    return hle::find("cellFiber", name);
}

void seed(uint32_t a, uint32_t n) { std::memset(vm::ptr(a), 0xEE, n); }
bool untouched(uint32_t a, uint32_t n) {
    for (uint32_t i = 0; i < n; i++)
        if (vm::ptr(a)[i] != 0xEE) return false;
    return true;
}
bool all_zero(uint32_t a, uint32_t n) {
    for (uint32_t i = 0; i < n; i++)
        if (vm::ptr(a)[i] != 0) return false;
    return true;
}
bool byte_is(uint32_t a, uint8_t v) { return vm::ptr(a)[0] == v; }

/* Les 19 refus, noms exacts de console-map.json modules.cellFiber (regenerer
 * avec: python3 tools/conformite_map.py ... ; verifies aussi par
 * docs/conformite/scan/fiber-exports.json). */
const char* const kRefusals19[] = {
    "cellFiberPpuUtilWorkerControlRunFibers",
    "cellFiberPpuUtilWorkerControlInitialize",
    "cellFiberPpuUtilWorkerControlSetPollingMode",
    "cellFiberPpuUtilWorkerControlJoinFiber",
    "cellFiberPpuUtilWorkerControlDisconnectEventQueue",
    "cellFiberPpuUtilWorkerControlSendSignal",
    "cellFiberPpuUtilWorkerControlConnectEventQueueToSpurs",
    "cellFiberPpuUtilWorkerControlFinalize",
    "cellFiberPpuUtilWorkerControlWakeup",
    "cellFiberPpuUtilWorkerControlCreateFiber",
    "cellFiberPpuUtilWorkerControlShutdown",
    "cellFiberPpuUtilWorkerControlCheckFlags",
    "cellFiberPpuUtilWorkerControlInitializeWithAttribute",
    "cellFiberPpuSchedulerTraceInitialize",
    "cellFiberPpuSchedulerTraceStart",
    "cellFiberPpuSchedulerTraceStop",
    "cellFiberPpuSchedulerTraceFinalize",
    "cellFiberPpuHasRunnableFiber",
    "cellFiberPpuCheckFlags",
};

/* Les 47 exports de console-map.json modules.cellFiber, dans l'ordre du fichier
 * (regenerer, ne pas retaper). Un export non enregistre est un nom qui ne
 * resolv jamais : c'est le seul defaut que la resolution par (module, nom) ne
 * signale pas. */
const char* const kExports47[] = {
    "_cellFiberPpuInitialize",
    "_cellFiberPpuSchedulerAttributeInitialize",
    "cellFiberPpuInitializeScheduler",
    "cellFiberPpuFinalizeScheduler",
    "cellFiberPpuRunFibers",
    "cellFiberPpuCheckFlags",
    "cellFiberPpuHasRunnableFiber",
    "_cellFiberPpuAttributeInitialize",
    "cellFiberPpuCreateFiber",
    "cellFiberPpuExit",
    "cellFiberPpuYield",
    "cellFiberPpuJoinFiber",
    "cellFiberPpuSelf",
    "cellFiberPpuSendSignal",
    "cellFiberPpuWaitSignal",
    "cellFiberPpuWaitFlag",
    "cellFiberPpuGetScheduler",
    "cellFiberPpuSetPriority",
    "cellFiberPpuCheckStackLimit",
    "_cellFiberPpuContextAttributeInitialize",
    "cellFiberPpuContextInitialize",
    "cellFiberPpuContextFinalize",
    "cellFiberPpuContextRun",
    "cellFiberPpuContextSwitch",
    "cellFiberPpuContextSelf",
    "cellFiberPpuContextReturnToThread",
    "cellFiberPpuContextCheckStackLimit",
    "cellFiberPpuContextRunScheduler",
    "cellFiberPpuContextEnterScheduler",
    "cellFiberPpuSchedulerTraceInitialize",
    "cellFiberPpuSchedulerTraceFinalize",
    "cellFiberPpuSchedulerTraceStart",
    "cellFiberPpuSchedulerTraceStop",
    "_cellFiberPpuUtilWorkerControlAttributeInitialize",
    "cellFiberPpuUtilWorkerControlRunFibers",
    "cellFiberPpuUtilWorkerControlInitialize",
    "cellFiberPpuUtilWorkerControlSetPollingMode",
    "cellFiberPpuUtilWorkerControlJoinFiber",
    "cellFiberPpuUtilWorkerControlDisconnectEventQueue",
    "cellFiberPpuUtilWorkerControlSendSignal",
    "cellFiberPpuUtilWorkerControlConnectEventQueueToSpurs",
    "cellFiberPpuUtilWorkerControlFinalize",
    "cellFiberPpuUtilWorkerControlWakeup",
    "cellFiberPpuUtilWorkerControlCreateFiber",
    "cellFiberPpuUtilWorkerControlShutdown",
    "cellFiberPpuUtilWorkerControlCheckFlags",
    "cellFiberPpuUtilWorkerControlInitializeWithAttribute",
};

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }

    ppu::Context ctx;
    std::memset(&ctx, 0, sizeof ctx);

    const uint32_t buf   = vm::alloc(vm::Region::Stack, 0x1000, 0x80);
    const uint32_t sched = vm::alloc(vm::Region::Stack, 0x800, 0x80);
    const uint32_t fib   = vm::alloc(vm::Region::Stack, 0x800, 0x80);
    const uint32_t stack = vm::alloc(vm::Region::Stack, 0x4000, 0x10);
    const uint32_t out   = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    CHECK(buf && sched && fib && stack && out, "guest memory allocated");
    CHECK(!vm::range_mapped(UNMAPPED, 0x1000), "0x20000000 is genuinely unmapped");
    CHECK(((sched | fib) & 0x7F) == 0, "scheduler and fiber buffers are 128-aligned");

    void (*const sched_attr_init)(ppu::Context&, uint8_t*) = find("_cellFiberPpuSchedulerAttributeInitialize");
    void (*const attr_init)(ppu::Context&, uint8_t*)       = find("_cellFiberPpuAttributeInitialize");
    void (*const ctx_attr_init)(ppu::Context&, uint8_t*)   = find("_cellFiberPpuContextAttributeInitialize");
    void (*const util_attr_init)(ppu::Context&, uint8_t*)  = find("_cellFiberPpuUtilWorkerControlAttributeInitialize");
    void (*const initialize)(ppu::Context&, uint8_t*)      = find("_cellFiberPpuInitialize");
    void (*const sched_init)(ppu::Context&, uint8_t*)      = find("cellFiberPpuInitializeScheduler");
    void (*const sched_fin)(ppu::Context&, uint8_t*)       = find("cellFiberPpuFinalizeScheduler");
    void (*const run_fibers)(ppu::Context&, uint8_t*)      = find("cellFiberPpuRunFibers");
    void (*const create)(ppu::Context&, uint8_t*)          = find("cellFiberPpuCreateFiber");
    void (*const join)(ppu::Context&, uint8_t*)            = find("cellFiberPpuJoinFiber");
    void (*const yield_)(ppu::Context&, uint8_t*)          = find("cellFiberPpuYield");
    void (*const exit_)(ppu::Context&, uint8_t*)           = find("cellFiberPpuExit");
    void (*const self)(ppu::Context&, uint8_t*)            = find("cellFiberPpuSelf");
    void (*const get_sched)(ppu::Context&, uint8_t*)       = find("cellFiberPpuGetScheduler");
    void (*const set_prio)(ppu::Context&, uint8_t*)        = find("cellFiberPpuSetPriority");
    void (*const check_stack)(ppu::Context&, uint8_t*)     = find("cellFiberPpuCheckStackLimit");
    void (*const send_signal)(ppu::Context&, uint8_t*)     = find("cellFiberPpuSendSignal");
    void (*const wait_signal)(ppu::Context&, uint8_t*)     = find("cellFiberPpuWaitSignal");
    void (*const wait_flag)(ppu::Context&, uint8_t*)       = find("cellFiberPpuWaitFlag");
    void (*const ctx_self)(ppu::Context&, uint8_t*)        = find("cellFiberPpuContextSelf");

    CHECK(sched_attr_init && attr_init && ctx_attr_init && initialize && sched_init &&
          sched_fin && run_fibers && create && join && yield_ && exit_ && self &&
          get_sched && set_prio && check_stack && send_signal && wait_signal &&
          wait_flag && ctx_self,
          "every implemented export has a handler under cellFiber::<name>");
    /* Un handler renomme ferait derailleur les appels ci-dessous en SIGSEGV :
     * on s'arrete ici, bruyamment, plutot que de masquer la cause. */
    if (fails) {
        std::printf("cellfiber_handlers: %d checks, %d failures (handler missing)\n", checks, fails);
        return 1;
    }

    /* ---- A. les quatre initialiseurs d'attributs ------------------------- */

    /* A1-A4 : 256 o, alignement 8 (cellFiber.h:42), defauts a 0 (rpcs3:53-56). */
    CHECK(call(sched_attr_init, ctx, 0) == NULL_PTR, "A1 SchedAttrInit(null) -> NULL_POINTER");
    seed(buf, 0x400);
    CHECK(call(sched_attr_init, ctx, buf + 8) == ALIGN_ERR, "A2 SchedAttrInit(+8) -> ALIGN");
    CHECK(untouched(buf, 0x400), "A2 ALIGN leaves the caller's bytes alone");
    CHECK(call(sched_attr_init, ctx, UNMAPPED) == PERM, "A3 SchedAttrInit(unmapped) -> PERM");
    seed(buf, 0x400);
    CHECK(call(sched_attr_init, ctx, buf) == OK, "A4 SchedAttrInit -> CELL_OK");
    CHECK(all_zero(buf, 256), "A4 the 256-byte SchedulerAttribute is zeroed");
    CHECK(byte_is(buf + 0x10, 0) && byte_is(buf + 0x11, 0) && byte_is(buf + 0x14, 0),
          "A4 autoCheckFlags/debuggerSupport/interval are 0 at 0x10/0x11/0x14");
    CHECK(untouched(buf + 256, 0x400 - 256), "A4 nothing past 256 is written");

    /* A5-A8 : 256 o, onExitCallback a 0x30 (rpcs3:160-161). */
    CHECK(call(attr_init, ctx, 0) == NULL_PTR, "A5 AttrInit(null) -> NULL_POINTER");
    seed(buf, 0x400);
    CHECK(call(attr_init, ctx, buf + 8) == ALIGN_ERR, "A6 AttrInit(+8) -> ALIGN");
    CHECK(untouched(buf, 0x400), "A6 ALIGN leaves the caller's bytes alone");
    CHECK(call(attr_init, ctx, UNMAPPED) == PERM, "A7 AttrInit(unmapped) -> PERM");
    seed(buf, 0x400);
    CHECK(call(attr_init, ctx, buf) == OK, "A8 AttrInit -> CELL_OK");
    CHECK(all_zero(buf, 256), "A8 the 256-byte Attribute is zeroed");
    CHECK(vm::read64(buf + 0x30) == 0, "A8 onExitCallback (0x30) is null");
    CHECK(untouched(buf + 256, 0x400 - 256), "A8 nothing past 256 is written");

    /* A9-A12 : 128 o, debuggerSupport a 0x30 (rpcs3:313-314). */
    CHECK(call(ctx_attr_init, ctx, 0) == NULL_PTR, "A9 CtxAttrInit(null) -> NULL_POINTER");
    seed(buf, 0x400);
    CHECK(call(ctx_attr_init, ctx, buf + 8) == ALIGN_ERR, "A10 CtxAttrInit(+8) -> ALIGN");
    CHECK(untouched(buf, 0x400), "A10 ALIGN leaves the caller's bytes alone");
    CHECK(call(ctx_attr_init, ctx, UNMAPPED) == PERM, "A11 CtxAttrInit(unmapped) -> PERM");
    seed(buf, 0x400);
    CHECK(call(ctx_attr_init, ctx, buf) == OK, "A12 CtxAttrInit -> CELL_OK");
    CHECK(all_zero(buf, 128), "A12 the 128-byte ContextAttribute is zeroed");
    CHECK(byte_is(buf + 0x30, 0), "A12 debuggerSupport (0x30) is false");
    CHECK(untouched(buf + 128, 0x400 - 128), "A12 nothing past 128 is written");

    /* A13-A16 : 384 o (cellFiber.h:116, rpcs3:500-520). CE HANDLER N'EXISTE
     * PAS aujourd'hui : l'appel tombe sur ppu_runtime.cpp:941-945, qui rend 0
     * SANS ECRIRE. Ces quatre assertions echouent : c'est E1. */
    CHECK(util_attr_init != nullptr,
          "A13 _cellFiberPpuUtilWorkerControlAttributeInitialize is registered (TODO-FAIL)");
    if (util_attr_init) {
        CHECK(call(util_attr_init, ctx, 0) == NULL_PTR, "A13 UtilAttrInit(null) -> NULL_POINTER");
        seed(buf, 0x400);
        CHECK(call(util_attr_init, ctx, buf + 8) == ALIGN_ERR, "A14 UtilAttrInit(+8) -> ALIGN");
        CHECK(untouched(buf, 0x400), "A14 ALIGN leaves the caller's bytes alone");
        CHECK(call(util_attr_init, ctx, UNMAPPED) == PERM, "A15 UtilAttrInit(unmapped) -> PERM");
        seed(buf, 0x400);
        CHECK(call(util_attr_init, ctx, buf) == OK, "A16 UtilAttrInit -> CELL_OK");
        CHECK(all_zero(buf, 384), "A16 the 384-byte UtilWorkerControlAttribute is zeroed (TODO-FAIL)");
        CHECK(byte_is(buf + 0x10, 0) && byte_is(buf + 0x11, 0) && byte_is(buf + 0x14, 0),
              "A16 the embedded scheduler defaults are 0 at 0x10/0x11/0x14");
        CHECK(untouched(buf + 384, 0x400 - 384), "A16 nothing past 384 is written");
    }

    /* ---- B. scheduler, fibres, refus : sans thread invite ----------------- */

    CHECK(call(initialize, ctx) == NOSYSINIT, "B1 _cellFiberPpuInitialize without a guest thread -> NOSYSINIT");
    CHECK(call(sched_init, ctx, 0, 0) == NULL_PTR, "B2 InitializeScheduler(null) -> NULL_POINTER");
    seed(sched, 0x800);
    CHECK(call(sched_init, ctx, sched + 8, 0) == ALIGN_ERR, "B3 InitializeScheduler(+8) -> ALIGN");
    CHECK(untouched(sched, 0x800), "B3 ALIGN leaves the scheduler's bytes alone");
    CHECK(call(sched_init, ctx, UNMAPPED, 0) == PERM, "B4 InitializeScheduler(unmapped) -> PERM");
    seed(sched, 0x800);
    CHECK(call(sched_init, ctx, sched, 0) == NOSYSINIT, "B5 InitializeScheduler without a thread -> NOSYSINIT");
    CHECK(untouched(sched, 0x800), "B5 the 512-byte Scheduler is never written");

    CHECK(call(sched_fin, ctx, 0) == NULL_PTR, "B6 FinalizeScheduler(null) -> NULL_POINTER");
    CHECK(call(sched_fin, ctx, sched + 8) == ALIGN_ERR, "B7 FinalizeScheduler(+8) -> ALIGN");
    seed(sched, 0x800);
    CHECK(call(sched_fin, ctx, sched) == OK, "B8 FinalizeScheduler -> CELL_OK without a thread");
    CHECK(untouched(sched, 0x800), "B8 FinalizeScheduler writes nothing");

    CHECK(call(run_fibers, ctx, 0) == NULL_PTR, "B9 RunFibers(null) -> NULL_POINTER");
    CHECK(call(run_fibers, ctx, sched + 8) == ALIGN_ERR, "B10 RunFibers(+8) -> ALIGN");
    seed(sched, 0x800);
    CHECK(call(run_fibers, ctx, sched) == NOSYSINIT, "B11 RunFibers without a thread -> NOSYSINIT");
    CHECK(untouched(sched, 0x800), "B11 RunFibers never writes the scheduler object");

    /* CreateFiber : ordre NP -> ALIGN -> INVAL(prio) -> PERM/NOMEM -> NOSYSINIT.
     * rpcs3:170-183 valide NP, ALIGN, prio, pas la pile. */
    seed(fib, 0x800);
    CHECK(call(create, ctx) == NULL_PTR, "B12 CreateFiber(all null) -> NULL_POINTER");
    CHECK(call(create, ctx, sched, 0, 0x1000, 0xCAFE, 0, stack, 0x2000, 0) == NULL_PTR,
          "B13 CreateFiber(fiber=null) -> NULL_POINTER");
    CHECK(call(create, ctx, sched, fib, 0, 0xCAFE, 0, stack, 0x2000, 0) == NULL_PTR,
          "B14 CreateFiber(entry=null) -> NULL_POINTER");
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 0, 0, 0x2000, 0) == NULL_PTR,
          "B15 CreateFiber(eaStack=null) -> NULL_POINTER");
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 4, stack, 0x2000, 0) == INVAL,
          "B16 CreateFiber(priority=4) -> INVAL");
    CHECK(untouched(fib, 0x800), "B16 priority refusal writes no handle");
    CHECK(call(create, ctx, sched + 8, fib, 0x1000, 0xCAFE, 0, stack, 0x2000, 0) == ALIGN_ERR,
          "B17 CreateFiber(scheduler unaligned) -> ALIGN");
    CHECK(call(create, ctx, sched, fib + 8, 0x1000, 0xCAFE, 0, stack, 0x2000, 0) == ALIGN_ERR,
          "B18 CreateFiber(fiber unaligned) -> ALIGN");
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 0, UNMAPPED, 0x2000, 0) == PERM,
          "B19 CreateFiber(stack unmapped) -> PERM");
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 0, stack, 0xFFF, 0) == NOMEM,
          "B20 CreateFiber(sizeStack 0xFFF) -> NOMEM");
    seed(fib, 0x800);
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 1, stack, 0x4000, 0) == NOSYSINIT,
          "B21 CreateFiber without a thread -> NOSYSINIT");
    CHECK(untouched(fib, 0x800), "B21 no handle is written when the call refuses");

    CHECK(call(join, ctx, 0, 0) == NULL_PTR, "B22 JoinFiber(null, null) -> NULL_POINTER");
    seed(out, 4);
    CHECK(call(join, ctx, fib + 8, out) == ALIGN_ERR, "B23 JoinFiber(fiber unaligned) -> ALIGN");
    CHECK(untouched(out, 4), "B23 ALIGN leaves *status alone");
    CHECK(call(join, ctx, fib, 0) == NULL_PTR, "B24 JoinFiber(status=null) -> NULL_POINTER");
    seed(out, 4);
    CHECK(call(join, ctx, fib, out) == INVAL, "B25 JoinFiber without a thread -> INVAL");
    /* E5 : RPCS3 (202-216) n'ecrit pas *status sur ce chemin. Aujourd'hui on
     * ecrit 0, donc un appelant qui ignore le code lit un succes a 0. La cible
     * est l'absence d'ecriture : passer a untouched(out, 4) corrige E5. */
    CHECK(vm::read32(out) == 0, "B25 the INVAL path writes 0 to *status (divergence E5)");

    CHECK(call(exit_, ctx) == PERM, "B26 Exit outside a fibre -> PERM");
    CHECK(call(yield_, ctx) == NOSYSINIT, "B27 Yield without a scheduler -> NOSYSINIT");
    CHECK(call(self, ctx, 0xDEADBEEF) == 0, "B28 Self -> 0, the console's 'zero for a PPU thread'");

    CHECK(call(get_sched, ctx, 0, out) == NULL_PTR, "B29 GetScheduler(fiber=null) -> NULL_POINTER");
    CHECK(call(get_sched, ctx, fib, 0) == NULL_PTR, "B30 GetScheduler(out=null) -> NULL_POINTER");
    CHECK(call(get_sched, ctx, fib, UNMAPPED) == PERM, "B31 GetScheduler(out unmapped) -> PERM");
    seed(out, 4);
    CHECK(call(get_sched, ctx, fib, out) == OK, "B32 GetScheduler -> CELL_OK");
    CHECK(vm::read32(out) == 0, "B32 no scheduler yet, so *pScheduler is 0");
    /* E3 : rpcs3:272-275 refuse un fiber non aligne avant tout. Aujourd'hui
     * nous rendons OK et ecrivons. Ce cas echoue : c'est l'ecart E3. */
    seed(out, 4);
    CHECK(call(get_sched, ctx, fib + 8, out) == ALIGN_ERR,
          "B33 GetScheduler(fiber unaligned) -> ALIGN (TODO-FAIL, E3)");
    CHECK(untouched(out, 4),
          "B33 the ALIGN path writes nothing (TODO-FAIL with B33)");

    for (uint32_t p : {0u, 1u, 2u, 3u})
        CHECK(call(set_prio, ctx, p) == OK, "B34 SetPriority(0..3) -> CELL_OK");
    CHECK(call(set_prio, ctx, 4) == INVAL, "B35 SetPriority(4) -> INVAL");
    CHECK(call(set_prio, ctx, 0xFFFFFFFFu) == INVAL, "B35 SetPriority(0xFFFFFFFF) -> INVAL");

    CHECK(call(check_stack, ctx) == INVAL, "B36 CheckStackLimit -> INVAL (no body)");
    CHECK(call(send_signal, ctx, 0, 0) == INVAL,
          "B37 SendSignal(null) -> INVAL (current; RPCS3:231-234 says NULL_POINTER)");
    /* E2 : RPCS3:244-249 rend CELL_OK, et libspurs_jq importe cet export dans
     * rc2 et gta. Ce cas echoue : c'est l'ecart E2. */
    CHECK(call(wait_signal, ctx) == OK,
          "B38 WaitSignal -> CELL_OK (TODO-FAIL, E2: RPCS3 and libspurs_jq)");
    CHECK(call(wait_flag, ctx, 0, 0) == NULL_PTR, "B39 WaitFlag(null) -> NULL_POINTER");
    seed(buf, 0x100);
    CHECK(call(wait_flag, ctx, buf, 1) == INVAL,
          "B40 WaitFlag -> INVAL (current; RPCS3:255-260 says CELL_OK)");
    CHECK(untouched(buf, 0x100), "B40 the flag word is never touched");

    for (const char* n : {"cellFiberPpuContextInitialize", "cellFiberPpuContextFinalize",
                          "cellFiberPpuContextRun", "cellFiberPpuContextSwitch",
                          "cellFiberPpuContextReturnToThread",
                          "cellFiberPpuContextCheckStackLimit",
                          "cellFiberPpuContextRunScheduler",
                          "cellFiberPpuContextEnterScheduler"}) {
        void (*fn)(ppu::Context&, uint8_t*) = find(n);
        char line[160];
        std::snprintf(line, sizeof line, "B41 %s is registered", n);
        CHECK(fn != nullptr, line);
        if (fn) {
            std::snprintf(line, sizeof line, "B41 %s -> INVAL", n);
            CHECK(call(fn, ctx, 0, 0, 0, 0, 0, 0, 0, 0) == INVAL, line);
        }
    }
    /* E4 : ContextSelf retourne un pointeur ; rpcs3:387-392 rend vm::null.
     * Aujourd'hui on rend 0x80760002, un pointeur non nul et invalide. */
    CHECK(call(ctx_self, ctx) == 0, "B42 ContextSelf -> 0, not an error code (TODO-FAIL, E4)");

    /* B43-B44 : les 19 refus, code exact et aucune ecriture. */
    for (const char* n : kRefusals19) {
        void (*fn)(ppu::Context&, uint8_t*) = find(n);
        char line[160];
        std::snprintf(line, sizeof line, "B44 %s is registered", n);
        CHECK(fn != nullptr, line);
        if (!fn) continue;
        seed(buf, 0x100);
        char line2[160];
        std::snprintf(line2, sizeof line2, "B43 %s -> ENOSYS", n);
        CHECK(call(fn, ctx, buf, buf) == ENOSYS, line2);
        char line3[160];
        std::snprintf(line3, sizeof line3, "B43 %s writes nothing", n);
        CHECK(untouched(buf, 0x100), line3);
    }

    /* B45 : les 47 exports de la console sont tous enregistres. Aujourd'hui 46 :
     * _cellFiberPpuUtilWorkerControlAttributeInitialize manque (E1). */
    for (const char* n : kExports47) {
        char line[160];
        std::snprintf(line, sizeof line, "B45 export %s is registered", n);
        CHECK(find(n) != nullptr, line);
    }

    /* ---- C. cycle de vie reel, avec un thread invite --------------------- */

    g_thread.id = 0x7777;
    g_current_thread = &g_thread;
    g_entry_status = 7;
    g_entry_hook = nullptr;
    g_entry_calls = 0;

    seed(fib, 0x800);
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 1, stack, 0x4000, 0) == OK,
          "C1 CreateFiber -> CELL_OK");
    CHECK(vm::read32(fib) == 0, "C1 handle 0 is written into the caller's CellFiberPpu");

    /* JoinFiber sur une fibre Ready : elle tourne, et son retour est ecrit. */
    seed(out, 4);
    CHECK(call(join, ctx, fib, out) == OK, "C2 JoinFiber on a Ready fibre -> CELL_OK");
    CHECK(vm::read32(out) == 7, "C2 the entry's return value (7) is written to *status");
    CHECK(g_entry_calls == 1, "C2 the fibre entry really ran once");

    seed(fib, 0x800);
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 1, stack, 0x4000, 0) == OK,
          "C3 CreateFiber (second) -> CELL_OK");
    CHECK(call(run_fibers, ctx, sched) == OK, "C3 RunFibers -> CELL_OK");
    CHECK(g_entry_calls == 2, "C3 RunFibers ran the new fibre");
    seed(out, 4);
    CHECK(call(join, ctx, fib, out) == OK, "C4 JoinFiber on a terminated fibre -> CELL_OK");
    CHECK(vm::read32(out) == 7, "C4 the exit status survives to JoinFiber");
    CHECK(call(run_fibers, ctx, sched) == OK, "C5 RunFibers on an empty table -> CELL_OK");
    CHECK(g_entry_calls == 2, "C5 nothing runs when nothing is Ready");

    /* Une fibre qui Yield puis Exit : Yield suspend (pas de boucle), Exit
     * termine. Sans Exit, RunFibers tournerait jusqu'au garde de 100000. */
    g_yield = yield_;
    g_entry_hook = yield_then_exit;
    seed(fib, 0x800);
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 1, stack, 0x4000, 0) == OK,
          "C6 CreateFiber (yield then exit) -> CELL_OK");
    CHECK(call(run_fibers, ctx, sched) == OK, "C6 RunFibers with a yielding fibre -> CELL_OK");
    CHECK(g_entry_calls == 3, "C6 the entry ran once and Yield resumed it inside the fibre");
    seed(out, 4);
    CHECK(call(join, ctx, fib, out) == OK, "C7 JoinFiber after Exit -> CELL_OK");
    CHECK(vm::read32(out) == 0, "C7 Exit does not set exit_status, so *status is 0");

    CHECK(call(yield_, ctx) == PERM,
          "C8 Yield with a scheduler but outside any fibre -> PERM (not NOSYSINIT)");

    std::printf("cellfiber_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
```

### 4.3 Cible CMake (frère de `mouse_handlers`, `CMakeLists.txt:786-790`)

```cmake
# cellfiber_handlers: every cellFiber handler and the 19 named refusals. The
# refusal block of 5924db5d (cellFiber.cpp:786-804) is only reachable through
# the registry -- none of the four games imports it -- so this test is the only
# thing that exercises it. Also pins the three writes RPCS3 performs (256/256/
# 128 bytes) and the fourth it performs and we do not (384, E1).
add_executable(cellfiber_handlers tests/cellfiber_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
target_include_directories(cellfiber_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
target_compile_options(cellfiber_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
target_link_libraries(cellfiber_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
add_test(NAME cellfiber_handlers COMMAND cellfiber_handlers)
```

### 4.4 Ce qui échouera au premier run, et ce que ça prouve

| Assertion | Aujourd'hui | Preuve de |
|---|---|---|
| A13 | `find()` rend `nullptr` | E1 : 47ᵉ export sans handler, faux CELL_OK |
| A14-A16 | **sautées** (le bloc est sous `if (util_attr_init)`) ; une fois le handler ajouté, A16 rendrait 0 sans écrire | E1, vu par les écritures |
| B33 | rend OK et écrit `*out` | E3 : validation d'alignement absente de `GetScheduler` |
| B38 | rend `0x80760002` | E2 : refus sur un export importé par `libspurs_jq` |
| B42 | rend `0x80760002` | E4 : pointeur-erreur rendu par un export pointeur |
| B45 | 46/47 | E1, vu par la couverture des noms |

Tout le reste passe sur le code actuel. Si le choix est de garder les 13 refus
en `INVAL` (E8), B36/B37/B40 restent verts ; le jour où E33 les passe à ENOSYS,
ce sont trois littéraux à changer (`INVAL` → `ENOSYS`) et B38 devient vert si
`WaitSignal` est traité à part.

### 4.5 Ce que ce test ne couvre pas, et pourquoi

- **Les 8 exports de RDR dans leur usage réel** (une fibre qui exécute du code
  levé) : la section C utilise `call_opd` en stub. Un vrai run RDR reste la
  seule mesure de `CreateFiber` 16 678 fois et `Yield` 426 077 fois.
- **Les cinq handlers `*UtilWorkerControl*` au-delà du refus** : aucun corps.
- **`DeleteFiber`** (`:452-455`) : ce n'est pas un export (absent de
  `console-map` et de `nid_db`) ; le tester reviendrait à figer du code mort.
- **Le chemin de garde de `JoinFiber`** (`ran > 100000`, `:497-500`) : le
  déclencher demande 100 000 commutations ; c'est un test de durée, pas de
  contrat.
- **`FinalizeScheduler` qui n'efface pas l'état** (E9) : non observable sans
  appeler `Yield` après, et le contrat RPCS3 ne dit rien. À traiter avec la
  refonte d'état, pas dans ce fichier.

---

## 5. Ce que cet audit n'a pas vérifié

- Aucun run de titre : `WaitSignal` reachable via `libspurs_jq` est une
  déduction des tables d'imports, pas une mesure. Un run rc2/gta avec
  `GOWA_FIBER_HLE` par défaut et le log `cellFiber` montrerait soit le
  `LOG_WARN` du refus, soit rien.
- ssx et lego n'ont pas de table générée sur cette machine : leur « zéro import
  cellFiber » vient de `console-map` seul.
- Aucun NID n'est vérifié par le code (résolution par nom) ; les NID cités
  viennent de `console-map.json`.
- Le test proposé n'a pas été compilé (consigne : aucun build). Il suit
  exactement les includes et stubs de `tests/cellfiber_contract.cpp:36-101`, qui
  compile, plus le `ModuleOverride` que ce fichier définit déjà.
