# Audit spurs — `cellSpurs` / `cellSpursJq` / `cellFiber` / `cellSync2`

Rôle : auditeur. Aucune lecture de RPCS3 hors de la fiche
`docs/conformite/scan/spurs.json`, aucun code modifié, aucun build, aucun test
lancé. Les seules commandes exécutées sont `rg`/`sed` de lecture.

Fichiers comparés :

| rôle | chemin | lignes |
|---|---|---|
| fiche | `docs/conformite/scan/spurs.json` | 350 |
| nous | `runtime/src/hle/cellSpurs.cpp` | 180 |
| nous | `runtime/src/hle/cellSync2.cpp` | 302 |
| nous | `runtime/src/hle/cellFiber.cpp` | 761 |
| nous | `tests/spurs.cpp` | 84 |
| nous | `tests/cellfiber_contract.cpp` | 179 |
| carte | `docs/conformite/data/console-map.json` | 71 744 |
| résolution | `runtime/src/ppu_runtime.cpp:181-204, 941-945` | — |
| résolution | `runtime/src/lv2/prx.cpp:40` | — |

Classes, au sens de la consigne : **(a)** nous refusons ce que la console
accepte ; **(b)** nous acceptons en mentant (`CELL_OK` sans effet) ; **(c)** nous
ne faisons pas ce que la fiche décrit — valeur fausse, ou fonction absente, le
cas étant nommé dans la colonne « Écart ». La gravité suit
`01-ecarts.md:129-131` : `bloquant probable` / `douteux` / `cosmetique`.

---

## 0. Deux avertissements de lecture, avant les écarts

**a) La fiche décrit l'état de RPCS3, pas le contrat de la console.** Le
`state` de chaque module (`spurs.json:22,26,34,42`) et les 203 entrées de
`stubs[]` comptent les fonctions que *RPCS3* n'implémente pas. Lire « `cellFiber`
state stub » (`spurs.json:34`) comme un objectif serait une faute : cela
reviendrait à reproduire un `CELL_OK` sans effet, ce que `AGENTS.md`
(« An implemented syscall answers what the console answers ») interdit. Là où la
fiche documente un stub, l'oracle est le bloc `extra` de la même fiche, pas le
paragraphe `modules`.

**b) Le mot « bloquant » ne vient pas de la fiche.** `spurs.json` n'a pas de
champ de gravité ; la fiche dit `partial`/`stub`. La qualification « bloquant
probable » des lignes 129-131 est celle de `01-ecarts.md`, qui a été écrite
avant les trois fichiers ci-dessus. Une partie de ce classement est aujourd'hui
fausse : voir §5.

---

## 1. Qui répond réellement, chez nous

`resolve()` cherche un export d'image **chargée** avant tout handler HLE
(`ppu_runtime.cpp:188-197`), et `prx.cpp:40` ne charge une image que si elle
n'est pas neutralisée par un `ModuleOverride`. Le tableau ci-dessous se déduit
de ces deux règles et des exports du lift (`image::exports[]`, 781 entrées dans
`/root/Dev/ps3/ports/ps3-port-rc2/lift/ppu/table.cpp:56166`) :

| module | où vivent ses exports | preuve | chargé chez nous | qui répond | nos handlers |
|---|---|---|---|---|---|
| `cellSpurs` | **libsre**, image 3, 149 exports `opd 0x3203xxxx` | `table.cpp` exports[] (`cellSpurs/AA6269A8 → 0x32031274`) | oui, le titre charge `libsre.sprx` en LLE | **LLE** | 15, **jamais atteints** |
| `cellSync` | libsre, 42 exports | idem | oui | LLE | 0 |
| `cellSheap` / `cellSpudll` | libsre, 18 / 2 exports | idem | oui | LLE | 0 |
| `cellSpursJq` | **libspurs_jq**, image 8, 63 exports `opd 0x3700fxxx` | `table.cpp` exports[] (`cellSpursJq/01BBF2E0 → 0x3700fca4`) | seulement si le titre charge le PRX — RDR oui (`findings/f-rdr-fiber-crash.md:67`) | LLE | 0 |
| `cellSync2` | **aucun export** dans le lift | les 32 noms n'apparaissent dans aucune `images[]` | — | **HLE, le nôtre** | 14 |
| `cellFiber` | absent du lift rc2 ; `libfiber.prx` levé pour RDR | `cellFiber.cpp:5-6` | **jamais** : `ModuleOverride g_fiber_override("libfiber.sprx", hle_enabled)` (`cellFiber.cpp:759`), ON par défaut | **HLE, le nôtre** | 28 |

Preuve de chargement de libsre au runtime :
`docs/webassembly/M3-FIRMWARE-FIX.md:34` — `prx: load libsre.sprx -> 0x23001000 (LLE)`.
Le boot ne charge que le jeu et `liblv2` (`main.cpp:312-314`) ; c'est le titre
qui charge le reste, et la carte confirme que les 47 imports `cellSpurs` de
rc2/ssx/lego sont servis par une image levée (`console-map.json`,
`modules.cellSpurs.rows[].where = "image liftée"`). Cette preuve de chargement
est celle d'un run Minecraft natif ; pour rc2, ssx et lego c'est la même voie
(`prx.cpp:40`) mais elle n'est pas relevée dans ce tree. **C'est l'hypothèse à
confirmer avant toute correction de `cellSpurs.cpp`.**

**Conséquence, et c'est le pivot de cet audit :** `runtime/src/hle/cellSpurs.cpp`
est du code mort pour tout titre qui charge libsre. Le fichier ne s'exécute que
dans le cas où libsre manque, et dans ce cas il ne couvre que 9 des 47 imports
réels, avec un modèle d'objet différent de celui de la bibliothèque Sony. Les
écarts ci-dessous sont donc réels mais **latents** ; ceux de §4 et §5 sont
**actifs**.

Une seule commande tranche le doute pour rc2/ssx/lego et devrait être le premier
geste de la correction : `PS3BASE_RESOLVE_LOG=1` — elle nomme chaque import qui
ne résout nulle part.

### Qui importe quoi (les quatre ports inventoriés)

| port | `cellSpurs` | `cellSpursJq` | `cellFiber` | `cellSync2` | ce qui compte dans la fiche |
|---|---|---|---|---|---|
| rc2 | **31** | 0 | 0 | 0 | `LFQueue` (init, Push, attach, detach), `Finalize`, `CreateTask`, taskset v1, event flags |
| ssx | **9** | 0 | 0 | 0 | `AddWorkloadWithAttribute`, `ShutdownWorkload`, `WaitForWorkloadShutdown`, `ReadyCountStore` |
| lego | **26** | 0 | 0 | 0 | `Task2`/`JoinTask2`/`CreateTaskset2`/`DestroyTaskset2`, job chains, `CreateTask` |
| gta | 0 | 0 | 0 | **13** | le semaphore et le mutex seulement — ni `Cond`, ni `Queue` |

`cellSpursJq` et `cellFiber` ne sont importés par **aucun** des quatre
(`console-map.json`, `imported: 0`), ce que `01-ecarts.md:183` résume par « aucun
des nôtres ne l'importe aujourd'hui ». C'est faux pour RDR, qui n'est pas dans
l'inventaire : `findings/f-rdr-fiber-crash.md:107` compte **426 077** appels à
`cellFiberPpuYield` sur un seul run, et `:67` montre son `libspurs_jq.prx` levé.
Sur les items que la fiche appelle bloquants, trois seulement sont importés par un
port inventorié — `LFQueue` (rc2), `Task2`/`JoinTask2` (lego) et `Finalize`
(rc2) — et les trois sont servis par libsre ; `ExitCode`, `Semaphore` SPURS et
`cellSpursJq` ne sont importés par personne.

---

## 2. `cellSpurs` — `cellSpurs.cpp`

| # | Fonction | Nous (ligne) | Fiche | Écart | Classe | Gravité | Correctif |
|---|---|---|---|---|---|---|---|
| E1 | `cellSpursEventFlagWait` | 154-164 | `spurs.json:289` : boucle sur l'event queue, mode OR/AND, clear auto/manual | **écrit lui-même les bits demandés** dans `EF_EVENTS` puis rend `CELL_OK` : l'attente réussit sans que personne n'ait posé le bit. L'argument `mode` (`a32(ctx,2)`) n'est jamais lu, donc un wait AND est satisfait par un seul bit. | (b) | bloquant probable | Rendre `0x80410701` (CORE AGAIN) tant que le masque n'est pas satisfait, et n'effacer qu'en mode AUTO. |
| E2 | `cellSpursEventFlagTryWait` | 166-167 | `spurs.json:289` + espace CORE (`:297`) | Même corps que Wait : un `TryWait` qui doit rendre `AGAIN` rend `CELL_OK` **et fabrique le bit**. C'est la forme la plus dangereuse du faux succès : le titre croit un événement arrivé. | (b) | bloquant probable | Corps séparé : tester, ne jamais écrire, rendre `0x80410701` si absent. |
| E3 | `cellSpursEventFlagSet` | 110-122 | `spurs.json:289` : « met les bits **et envoie 0 sur eventPort** » | Pose les bits, ne signale aucun port : un `Wait` côté SPU ne se réveillerait jamais. Le mensonge de E1 le masque aujourd'hui. | (b) | douteux | Une fois E1 corrigé, Set doit réveiller la file d'attente (ou refuser explicitement). |
| E4 | tous les refus du fichier | 35-40, 68-70, 91-92, 157-159 | `spurs.json:297` : CORE = `0x8041070x` (NULL 0711, ALIGN 0710, PERM 0709, STAT 070F, NOMEM 0704) | Nos six constantes valent `0x80410A20/0A22/0A24/0A29/0A2F` — base **JOB** (`0x80410A0x`) plus un décalage `0x20` qui n'existe dans aucun espace. Aucune ne figure dans le tableau de la fiche : un titre qui compare à `CELL_SPURS_CORE_ERROR_*` ne reconnaît jamais le refus. | (c) | douteux | Prendre les six valeurs CORE de `spurs.json:297` telles quelles. |
| E5 | `cellSpursEventFlagAttachLv2EventQueue` | 88-104 | `spurs.json:270` : port statique 0..15 ou dynamique 16..63, connexion réelle, port écrit | Valide la direction puis rend `CELL_OK` sans connecter ni écrire de port. Le test `tests/spurs.cpp:69-75` ne vérifie que le refus, pas l'attachement. | (b) | douteux | Refuser explicitement (`STAT`/`INVAL`) tant que la connexion n'existe pas, plutôt que rendre `CELL_OK`. |
| E6 | `cellSpursEventFlagDetachLv2EventQueue` | 106-108 | `spurs.json:271` | `CELL_OK` nu : ni validation, ni log, ni libération. | (b) | cosmetique | Même traitement que E5. |
| E7 | `_cellSpursLFQueueInitialize` | 171-173 | `spurs.json:314` : valide size (≤0x4000, ×16), depth (1..0x7fff), direction, alignements, puis écrit la queue | Rend `CELL_OK` sans écrire un octet : la queue n'existe pas. Importé par **rc2 et lego** — c'est l'écart le plus concret de la famille. | (b) | bloquant probable | Soit initialiser la file (compteur, buffer, profondeur), soit refuser en nommant la fonction. |
| E8 | `_cellSpursLFQueuePushBody` | 174 | `spurs.json:317` : copie `size` octets à `buffer + (pointer % depth)*size`, bloque ou non | Rend `CELL_OK` sans copie. La tâche SPU qui lit la file lit une zone jamais écrite. Importé par **rc2**. | (b) | bloquant probable | Copier réellement, ou refuser. |
| E9 | `_cellSpursLFQueuePopBody` | 175 | `spurs.json:315-316` | Rend `CELL_OK` sans lire ni publier de pointeur. | (b) | bloquant probable | Idem E8. |
| E10 | `cellSpursLFQueueAttachLv2EventQueue` | 176 | `spurs.json:270` | `CELL_OK` nu. Importé par rc2. | (b) | douteux | Refus nommé ou attachement réel. |
| E11 | `cellSpursLFQueueDetachLv2EventQueue` | 177 | `spurs.json:271` | `CELL_OK` nu. Importé par rc2. | (b) | cosmetique | Idem E10. |
| E12 | `cellSpursLFQueueGetTasksetAddress` | 178 | `spurs.json:271` (libère le port, 0xFF pour un dynamique) | Rend `CELL_OK` sans écrire la sortie : `*taskset` reste indéfini. | (b) | douteux | Écrire l'adresse ou refuser. |
| E13 | 38 des 47 imports (`cellSpursInitialize*`, `AddWorkload*`, `CreateTaskset*`, `CreateTask`, `Task2`/`JoinTask2`, `ShutdownTaskset`, `Finalize`, `GetInfo`, `ReadyCount*`, job chains) | absents du fichier | `spurs.json:267-296` (comportement décrit) | Pas de handler → `ppu_runtime.cpp:941-945` journalise une fois puis pose `r3 = 0`. Inoffensif tant que libsre répond ; faux succès silencieux sinon. | (c) | bloquant probable **si** libsre absent | Ne pas porter ces 38 fonctions maintenant : d'abord mesurer (§1). Si libsre manque, c'est le fallback `r3=0` qu'il faut corriger, pas 38 handlers. |
| E14 | `_cellSpursEventFlagInitialize` | 58-86 | `spurs.json:268` (memset du contexte, semaphores par workload) | Écrit une structure de 0x80 octets aux offsets `0x0E/0x0F/0x70` venus de `refs/jdc-ps3recomp` (`cellSpurs.cpp:11-13`), sans valider `clearMode` ni la direction, et sans `STAT` sur une mémoire déjà initialisée. Ce n'est pas le `CellSpursEventFlag` de libsre : deux modèles d'objet pour la même adresse guest. | (c) | douteux | Aligner le layout sur celui de la fiche, ou ne pas enregistrer ce handler tant que libsre est la référence. |
| E15 | commentaire de cadrage | 169-170 | `spurs.json:315-317` | « the reference forwards these to cellSyncLFQueue and returns CELL_OK, which is exactly what a title needs » : **faux** pour Push/Pop, où la fiche décrit une copie réelle. C'est la prémisse qui a produit E8/E9. | doc | — | Supprimer la phrase et renvoyer à `spurs.json:314-317`. |

Conforme, vérifié : `EventFlagSet`/`Clear` écrivent bien un u16 à l'offset 0
(`:119-120`, `:129-130`), et `tests/spurs.cpp:77-80` le mesure. Le refus d'un
flag non initialisé à l'attachement (`:97-101`, test `:74-75`) est un vrai refus,
pas un faux succès.

---

## 3. `cellSpursJq`

| # | Constat | Nous | Fiche | Classe | Gravité |
|---|---|---|---|---|---|
| E16 | 63 exports, **0 handler** dans tout le tree (`rg -l cellSpursJq runtime/` → 0 fichier) | `r3 = 0` par `ppu_runtime.cpp:945` | `spurs.json:26,99-161` : RPCS3 = 63/63 stub + `CELL_OK` | absence | bloquant probable **si** le PRX n'est pas chargé |
| E17 | Aucun des quatre ports inventoriés n'importe `cellSpursJq` (`console-map.json`, `modules.cellSpursJq.imported = 0`, `games = []`) | — | — | — | sans effet mesuré |

Le module est LLE pour RDR : `findings/f-rdr-fiber-crash.md:67` montre
`libspurs_jq.prx` levé, et le lift rc2 porte ses 63 exports à `opd 0x3700fxxx`.
La fiche elle-même décrit un défaut de RPCS3 (« tout appel réussi est un faux
succès », `spurs.json:26`) : **reproduire ce comportement serait une
régression**, pas une conformité. Rien à porter tant qu'aucun titre ne l'exige
sans son PRX ; si cela arrive, la réponse est un refus nommé, jamais `CELL_OK`.

---

## 4. `cellSync2` — `cellSync2.cpp` (le chemin HLE est réellement actif)

`console-map.json` : GTA importe 13 des 32 fonctions, et les 13 sont servies par
`cellSync2::*` — il n'existe aucun export `cellSync2` dans le lift rc2, donc le
HLE est bien la seule réponse. Les 13 sont implémentées ; les défauts qui les
touchent sont E21 à E24, et E26/E27 en confirment deux. Le fichier dépasse
volontairement la fiche (qui dit RPCS3 = stub, `spurs.json:42,323-331`) : ce
n'est **pas** un écart, c'est la règle « la console répond » appliquée
correctement. E18 à E20 sont les fonctions que GTA n'importe pas et que le
module n'a pas.

| # | Fonction | Nous (ligne) | Fiche | Écart | Classe | Gravité | Correctif |
|---|---|---|---|---|---|---|---|
| E18 | `cellSync2Cond*` (6 : EstimateBufferSize, Initialize, Finalize, Wait, Signal, SignalAll) | absents | `spurs.json:222-227` | Pas de handler → `r3=0`. `CondWait` rend immédiatement : un producteur/consommateur court en avant, le consommateur lit une donnée jamais produite. | (c) | bloquant probable | Les enregistrer avec un état réel (host condvar) ou refuser nommément. |
| E19 | `cellSync2Queue*` (9) + `_cellSync2QueueAttributeInitialize` | absents | `spurs.json:236-243` : anneau `elementSize × depth`, Push/Pop réels, GetSize/GetDepth écrivent | `Push` rend `0` sans écrire, `Pop` rend `0` sans lire : exactement le « faux succès bloquant » que la fiche nomme. | (c) | bloquant probable | Implémenter l'anneau, ou refuser ; c'est l'item « Queue » de la fiche qui reste ouvert côté `cellSync2`. |
| E20 | `cellSync2SemaphoreEstimateBufferSize` | absent | `spurs.json:228` | `*bufferSize` jamais écrit ; l'appelant alloue une taille indéfinie. | (c) | douteux | Écrire la taille réelle du buffer du sémaphore (0 si `maxWaiters == 1`). |
| E21 | `cellSync2MutexLock` | 181-189 | `spurs.json:331` : `DEADLK 0x80410C08` existe | Re-verrou non récursif par le même thread : `cv.wait` sur `owner == 0` alors que `owner == self` → **blocage définitif du thread PPU**. La console rend `DEADLK`, donc le titre peut le diagnostiquer et continuer. | (c) | douteux | `if (!e->recursive && e->owner == self) return DEADLK;` |
| E22 | `cellSync2MutexFinalize` / `SemaphoreFinalize` | 168-174, 242-248 | `spurs.json:331` : `STAT 0x80410C0F`, `BUSY 0x80410C0A` | `destroy()` efface l'entrée sans regarder l'état : un waiter déjà dans `cv.wait` garde son `shared_ptr`, plus personne ne posera `owner = 0` → attente infinie. Aucun `STAT`/`BUSY` n'est jamais rendu. | (c) | douteux | Refuser (`STAT`) si `owner != 0` ou s'il reste des waiters. |
| E23 | `cellSync2MutexUnlock` | 205-221 | `spurs.json:324` : `recursive` existe ; profondeur non spécifiée | Un mutex récursif n'a pas de compteur de profondeur : deux `Lock` puis un `Unlock` libèrent le verrou, et le second `Unlock` rend `INVAL`/`PERM`. | (c) | douteux | Ajouter `depth` et ne libérer qu'à zéro. |
| E24 | `cellSync2MutexEstimateBufferSize` | 135-147 | `spurs.json:329` : la fiche ne donne **aucune** formule (RPCS3 n'écrit rien) | Écrit `waiters * 16`, une valeur inventée. Ce n'est pas un faux succès (le champ est écrit) mais c'est un nombre non vérifié dans une structure appelante. | (c) | douteux | Documenter la provenance du 16, ou refuser tant qu'elle n'est pas établie. |
| E25 | espace d'erreurs | 41-45 | `spurs.json:331` : `DEADLK 0C08`, `NOT_SUPPORTED_THREAD 0C12`, `NO_NOTIFIER 0C13`, `NO_SPU_CONTEXT_STORAGE 0C14` | Quatre codes de la fiche ne sont jamais rendus (seuls `AGAIN/INVAL/NOMEM/ALIGN/NULL` existent dans le fichier). | (c) | cosmetique | Les ajouter en même temps que E21/E22. |
| E26 | `cellSync2MutexEstimateBufferSize` / `SemaphoreInitialize` — bornes | 141, 233-234 | `spurs.json:328` : `initialValue ∈ [-0x800000, 0x7FFFFF]`, buffer absent si `maxWaiters == 1` | **Conforme** : les deux bornes et la règle de buffer sont reproduites exactement. | — | — | — |
| E27 | `Semaphore*` (Initialize/Acquire/TryAcquire/Release/GetCount/Finalize) | 223-300 | `spurs.json:328` : RPCS3 ne conserve rien | **Réel** : compteur, `cv.wait` bloquant, `AGAIN` sur `TryAcquire`, `GetCount` écrit. Contrairement à ce que dit `spurs.json:42`, ce n'est plus un stub. | — | — | — |

---

## 5. `cellFiber` — `cellFiber.cpp` (le chemin HLE est actif **par construction**)

La fiche dit `state: stub` et « create/run/switch/yield rendent `CELL_OK` sans
rien faire » (`spurs.json:34,308-311`). C'est **périmé** : le fichier implémente
de vraies fibres hôte (`makecontext` + `_setjmp`/`_longjmp`, `cellFiber.cpp:228-298`),
`CreateFiber` écrit un handle (`:446`), `RunFibers` commute réellement
(`:637-653`), `Yield` suspend et reprend (`:613-633`), `JoinFiber` attend en
exécutant les autres fibres (`:534-589`), `Exit` termine la fibre (`:658-672`).
`tests/cellfiber_contract.cpp` couvre les refus (5 `CHECK`).

Le problème n'est donc plus « c'est un stub » mais **« c'est le seul module de
la famille que le HLE sert, et il lui manque 20 fonctions sur 47 »**.

| # | Fonction / groupe | Nous (ligne) | Fiche | Écart | Classe | Gravité | Correctif |
|---|---|---|---|---|---|---|---|
| E28 | 20 exports absents : `cellFiberPpuCheckFlags`, `HasRunnableFiber`, `SchedulerTrace{Initialize,Start,Stop,Finalize}`, `_cellFiberPpuUtilWorkerControlAttributeInitialize`, `UtilWorkerControl{Initialize,InitializeWithAttribute,RunFibers,JoinFiber,CreateFiber,Wakeup,Shutdown,CheckFlags,SendSignal,Finalize,SetPollingMode,ConnectEventQueueToSpurs,DisconnectEventQueue}` | absents | `spurs.json:169-207` (validation seule chez RPCS3) | L'override `libfiber.sprx` (`:759`) + `prx.cpp:40` suppriment la réponse LLE : chaque appel tombe sur `ppu_runtime.cpp:945`, donc **`r3 = 0`, sortie non écrite, une seule ligne de log pour toute la vie du processus**. C'est le seul endroit de la famille où l'absence est déjà un faux succès actif. | (c) | bloquant probable | Enregistrer au minimum les 20 noms avec un refus explicite et nommé, pour qu'un manque se lise à l'appel au lieu de se propager. |
| E29 | `cellFiberPpuJoinFiber` | 559-583 | `spurs.json:308` : Join attend la terminaison et lit le statut | Quand la garde se déclenche ou qu'il ne reste aucune fibre exécutable, rend `CELL_OK` avec `*status = 0` : le titre lit « travail terminé, code 0 » pour une fibre qui n'a jamais tourné. Le commentaire `:531-533` assume ce choix, mais `AGAIN` est disponible. | (b) | douteux | Rendre `AGAIN` quand la fibre cible n'est pas `Terminated`. |
| E30 | `cellFiberPpuSelf` | 674-676 | `spurs.json:175` : RPCS3 rend NULL (fibre comprise) | Rend `0` toujours. Conforme à RPCS3, divergent de la console pour une fibre qui s'identifie : elle reçoit un handle nul au lieu du sien. | (b) | douteux | Rendre le handle de `st->current` quand `st->in_fiber`. |
| E31 | `cellFiberPpuSetPriority` | 688-692 | `spurs.json:180` : « refuse priority>3 puis CELL_OK » | Valide puis n'écrit rien ; le scheduler choisit par index (`:469-474`), donc la priorité n'est jamais honorée. Deux fonctions différentes pour le même mensonge. | (b) | cosmetique | Choisir par priorité dans `run_runnable_fibers`, ou documenter que la priorité est ignorée. |
| E32 | `cellFiberPpuFinalizeScheduler` | 374-379 | `spurs.json:269` reproche exactement cela à `cellSpursFinalize` | Valide l'adresse et rend `CELL_OK` sans détruire `ThreadState` : un titre qui finalise puis ré-initialise retrouve ses fibres vivantes et son `scheduler_ea` périmé. | (b) | douteux | Effacer l'état du thread, ou refuser tant qu'il reste des fibres. |
| E33 | `DeleteFiber`, `SendSignal`, `WaitSignal`, `WaitFlag`, `CheckStackLimit`, `Context*` (9) | 452-455, 698-757 | `spurs.json:172-194` : la console les implémente | **Refus explicite** (`INVAL`) avec log : conforme à la règle AGENTS (pas de faux succès), mais `INVAL` affirme que l'argument est mauvais alors qu'il est valide. Un titre qui branche sur `INVAL` se trompe de diagnostic. | (a) | douteux | Garder le refus, mais distinguer « pas implémenté » d'« argument invalide » (état `NOSYSINIT`/`STAT` selon le cas) et couvrir ce choix par un test. |
| E34 | `cellFiberPpuRunFibers` | 639-644 | `spurs.json:166` | Pose `st->initialized = true` sans passer par `_cellFiberPpuInitialize` : après le premier `RunFibers`, la branche `NOSYSINIT` de `Yield` (`:615`) devient inatteignable. L'adresse du scheduler n'est pas vérifiée mappée (seulement alignée). | (c) | cosmetique | Ne pas initialiser depuis `RunFibers` ; tester `vm::range_mapped`. |
| E35 | `run_runnable_fibers` / `Yield` — référence sur le vecteur | 477-495, 617-631 | hors fiche (défaut interne) | `Fiber& f` est tenu à travers le commutateur ; si la fibre en cours appelle `CreateFiber`, `st->fibers.emplace_back()` (`:411-412`) réalloue le vecteur et `f.state` (`:495`) écrit dans la mémoire libérée. `Yield` a la même forme (`:617-631`). | (c) | douteux | Travailler par index et re-résoudre `st->fibers[i]` après chaque commutation. |
| E36 | `cellFiberPpuGetScheduler` | 678-686 | `spurs.json:179` | Ignore le handle de fibre reçu : rend le scheduler du thread même pour un handle invalide. | (c) | cosmetique | Valider le handle avant d'écrire la sortie. |

---

## 6. Le faux succès systémique (rappel, non rouvert ici)

Les 38 absences `cellSpurs`, les 63 de `cellSpursJq`, les 20 de `cellFiber` et
les 18 de `cellSync2` ne produisent pas d'erreur : elles produisent
`ctx.gpr[3] = 0` après un `LOG_WARN` unique par import
(`ppu_runtime.cpp:941-945`). C'est l'écart **E11 de `audit/net.md`**, toujours
ouvert, et il est ici la cause de E13, E16, E28, E18, E19. Tant qu'il tient, la
classe « absence » et la classe « faux succès » sont indiscernables à l'écran :
toutes deux rendent `CELL_OK`.

---

## 7. À corriger d'abord (5 lignes)

1. **Mesurer avant de porter** — `PS3BASE_RESOLVE_LOG=1` sur rc2, ssx et lego :
   si les 47 imports `cellSpurs` nomment une image, tout `cellSpurs.cpp` est
   mort et les 15 handlers doivent être retirés ou alignés sur libsre, pas
   complétés (`§1`, `E13`, `E14`).
2. **`cellSpurs.cpp:154-167`** — Wait et TryWait fabriquent les bits qu'ils
   attendent. C'est le seul écart de la famille qui peut faire avancer un titre
   sur un événement qui n'a jamais eu lieu : `AGAIN` tant que le masque n'est
   pas satisfait, et `TryWait` n'écrit jamais. Ne s'applique que si libsre ne
   répond pas (item 1).
3. **`cellFiber.cpp:452-757`** — enregistrer les 20 exports manquants avec un
   refus nommé : sous l'override, chacun vaut aujourd'hui `CELL_OK` sans effet
   (`E28`), et c'est le seul faux succès déjà actif de la famille.
4. **`cellSync2.cpp`** — `MutexLock` (`:181-189`) doit rendre `DEADLK` au lieu de
   bloquer le thread, et `MutexFinalize`/`SemaphoreFinalize` (`:168-174`,
   `:242-248`) doivent refuser (`STAT`) quand l'objet est tenu ; ensuite les 6
   `Cond` et 9 `Queue` (`E18`, `E19`).
5. **`cellSpurs.cpp:35-40`** — remplacer les six constantes par les valeurs CORE
   de `spurs.json:297` : aujourd'hui aucun refus du fichier n'est reconnaissable
   par un titre qui compare à `CELL_SPURS_CORE_ERROR_*` (`E4`).

---

## 8. Résumé (3 lignes)

`cellSpurs` et `cellSpursJq` ne sont pas notre HLE : leurs 149 + 63 exports
vivent dans `libsre` et `libspurs_jq`, que le titre charge en LLE
(`findings/f-rdr-fiber-crash.md:67`, `M3-FIRMWARE-FIX.md:34`) — les 15 handlers
de `cellSpurs.cpp` sont du code mort dont sept rendent `CELL_OK` sans effet si
libsre manque, et la fiche qui les décrit décrit RPCS3, pas la console.

`cellSync2` et `cellFiber` sont, eux, la seule réponse : `cellSync2` est réel pour
les 13 fonctions que GTA importe (deux défauts de blocage à corriger : relock
non récursif et finalisation d'un objet tenu) mais il manque 18 fonctions, dont
toute la famille `Cond` et toute la famille `Queue` ; `cellFiber` est une vraie
implémentation de fibres, que `01-ecarts.md:130` décrit encore comme un stub.

Le faux succès qui compte n'est donc pas celui que la fiche désigne : c'est
`ppu_runtime.cpp:945`, qui transforme les 20 exports `cellFiber` absents — les
seuls que l'override rend inévitables — en `CELL_OK` silencieux.

---

### Sources consultées

- fiche : `spurs.json:22,26,34,42` (états), `:54-97` (stubs `cellSpurs`),
  `:99-161` (`cellSpursJq`), `:165-207` (`cellFiber`), `:216-243` (`cellSync2`),
  `:267-297` (comportement + espace d'erreurs `cellSpurs`), `:299-301`
  (`cellSpursJq`), `:307-311` (`cellFiber`), `:323-331` (`cellSync2`).
- carte : `console-map.json`, `modules.cellSpurs` (141 fns, 47 importées par
  rc2/ssx/lego), `modules.cellSpursJq` (63 fns, 0 importée), `modules.cellFiber`
  (47 fns, 0 importée par les quatre ports inventoriés), `modules.cellSync2`
  (32 fns, 13 importées par gta).
- résolution : `ppu_runtime.cpp:181-204` (export chargé avant HLE),
  `ppu_runtime.cpp:941-945` (`r3 = 0`), `lv2/prx.cpp:40` (override ⇒ PRX non
  chargé), `main.cpp:312-314` (jeu + `liblv2` seulement au boot).
- lift : `/root/Dev/ps3/ports/ps3-port-rc2/lift/ppu/table.cpp`, `images[]`
  (ligne 36) et `exports[]` (ligne 56166) — `cellSpurs` → image 3 (libsre, opd
  `0x3203xxxx`), `cellSpursJq` → image 8 (libspurs_jq, opd `0x3700fxxx`), aucun
  `cellSync2` ni `libfiber`.
- nous : `cellSpurs.cpp` (180 l.), `cellSync2.cpp` (302 l.), `cellFiber.cpp`
  (761 l.), `tests/spurs.cpp` (12 vérifications), `tests/cellfiber_contract.cpp`
  (5 vérifications).
