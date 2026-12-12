# KILLSWITCH-AUDIT — retour exact à `c36ba73b` sans rebuild (12/12, aucun run)

Référence : `c36ba73b` = `76ae9448` (« base qui marche », présent dans l'historique
local ; l'objet `c36ba73b` lui-même n'est pas fetchable depuis les remotes actuels).
Chaque variante ci-dessous est un diff de **1 commit utile** sur `76ae9448`
(merge-base vérifié pour les 17). « Présente dans la DLL » = recherche en flux
(`smbclient get /dev/stdout`, aucun fichier local) de la chaîne UTF-16LE **et**
ASCII dans la DLL du NAS `_candidates/gta/`. Les variantes lues par `getenv`
n'embarquent que l'ASCII (constante C) ; celles lues en wide (`GetEnvironmentVariableW`)
embarquent les deux — l'absence d'UTF-16LE n'est donc pas un défaut pour les
premières. « off == historique » : **prouvé** = le chemin off reprend les lignes
de base à l'identique (diff lu) ; **documenté** = affirmé dans le code/docs de la
variante, zones grises listées ; **supposé** = jamais vérifié contre la base.

| candidate | branche (tip) | variable / sentinelle (défaut) | DLL NAS | présente | off == historique | action |
|---|---|---|---|---|---|---|
| constmemo | `perf/const` bef5f629 | **aucune** — la branche ne change rien au runtime hors `04734e67` (voir note) ; bef5f629 n'ajoute que banc+CMake+docs | aucune | — | **non** : `04734e67` réécrit `lv2/object.h:wait_for` (poll 1 ms au lieu de `cv.wait`) **sans aucun gate** ; aucun réglage ne ramène au `cv.wait` de la base | A/B externe uniquement ; toute DLL issue de cette branche ≠ base même « off » |
| bindmemo | `perf/bind` 9d60a79b | **aucune** (`PS3BASE_LEDGER_PROBE` ne gate qu'un ancien bloc de log, hors sujet) | aucune | — | **non** : clé `uint64` + memo dernier-set inconditionnels dans `bind_for`, + `04734e67` non-gaté | A/B externe uniquement |
| pipememo | `perf/pipe` 10c907f1 | **aucune** (les 2 `getenv` du diff sont préexistants : `PHASE_LOG`, `TRIVIAL_FS`) | aucune | — | **non** : `unordered_map`+fold+memos 2 entrées inconditionnels (3 fichiers gpu), + `04734e67` | A/B externe uniquement |
| texbudget | `perf/texbudget` b2aa957e | `PS3BASE_WGPU_TEX_BUDGET_MB` (défaut forcé 768 ; héritée gagne) | texbudget-2145.dll | oui (ASCII+UTF16) | **prouvé** : `=512` = valeur de base écrite par `uwp_entry` en `76ae9448` ; seul écart = helper `set_tex_budget_default()` | utilisable en A/B interne (`=512`) |
| ringsize | `perf/ringsize` f84b0cc7 | `PS3BASE_WGPU_RING_MB` (défaut forcé 128 ; héritée prioritaire) | ringsize-2144.dll | oui (ASCII+UTF16) | **prouvé** : `=64` = valeur de base | utilisable (`=64`) |
| vslots2 | `perf/vslots2` 077c3352 | `PS3BASE_VSLOTS` (défaut ON, `=0` coupe) | vslots2-2156.dll | oui (ASCII) | **documenté** : `interleave = dense && vslots_enabled()` des 2 côtés (pipeline+draw) ; zones grises = compteurs `g_svb_*` toujours incrémentés, chemin toujours « dense-ifié » (`dense_slot_count`) même off | utilisable, résidu compteurs seulement |
| ringbatch | `perf/ringbatch` c7aec562 | `PS3BASE_RING_BATCH` (défaut ON, `=0` coupe) | ringbatch-2137.dll | oui (ASCII) | **prouvé** : bloc `if/else` — branche else = flush historique (frame+ring) ; `frame=0` restauré off ; compteurs gardés par le gate | utilisable |
| submitbatch2 | `perf/submitbatch2` a17bfb2a | `PS3BASE_SUBMIT_BATCH` (défaut ON, `=0` coupe) | submitbatch2-2126.dll | oui (ASCII) | **prouvé** : `if(!batch){stageu_flush(); submit+note immédiats}` au chunk et au frame ; `submit_batch_flush()` jamais appelé off | utilisable |
| texmemo2 | `perf/texmemo2` 431226d0 | `PS3BASE_TEX_MEMO` (défaut ON, `=0` coupe) | texmemo2-2134.dll | oui (ASCII) | **documenté** : `memo_try=false` ⇒ `mm=nullptr` ⇒ chemin base ; résidu = 1 `LOG_INFO` « texmemo: saved… » non gaté dans la fenêtre de `bind_for` (log seul) | utilisable (A/B interne ; ignorer la ligne de log) |
| sublock | `perf/sublock` b044368e | `PS3BASE_2VB_LOCK` (défaut ON, `=0` coupe) | sublock-2140.dll | oui (ASCII) | **prouvé** : tout le bloc dans `if(sublock_on)` → no-op off | utilisable |
| earlypresent | `perf/earlypresent` 310a36c2 | `PS3BASE_EARLY_PRESENT` (défaut ON, `=0` coupe) | earlypresent-2040.dll | oui (ASCII) | **prouvé** (ordre) : off ⇒ `tail_timing()` avant `end_pass()` + `tail_late()` avant surface = ordre de base ; `tp0/tp1/tp_post` capturés aux mêmes points ; seules différences = lambdas + `tail_done` | utilisable |
| pollonce | `perf/pollonce` 8ade62ec | `PS3BASE_POLL_ONCE` (défaut ON, `=0` coupe) **et** `PS3BASE_POLL_CHUNK` (hérité pollless) | pollonce-2110.dll | oui (ASCII ×2) | **documenté avec écart** : `POLL_ONCE=0` ⇒ retour **pollless** prouvé (diff pollless↔pollonce lu : 1 site) ; `POLL_CHUNK=0` en plus ⇒ polls de création/tête restaurés, **mais** `poll_boundary()` (2 sites chunk+frame, avec `wgpuInstanceProcessEvents` **nouveau**) reste appelé dans tous les modes → off ≠ base bit pour bit | utilisable comme A/B pollless↔pollonce ; **pas** comme retour base exact |
| pollless | `perf/pollless` 77b5d337 | `PS3BASE_POLL_CHUNK` (défaut ON, `=0` coupe) | pollless-2120.dll | oui (ASCII) | **documenté avec écart** : même résidu `poll_boundary()` aux frontières chunk/frame (poll+`ProcessEvents` ajoutés, absents de la base) ; les polls par-draw supprimés sont restaurés par `=0` | utilisable en A/B interne ; retour base **approximatif** (frontières gardées) |
| procprio | `perf/procprio` 8a6e2256 | `PS3BASE_PROC_PRIO` + sentinelle `LocalState\procprio_off` (défaut ABOVE_NORMAL) | procprio-2117.dll | oui (ASCII+UTF16, sentinelle incluse) | **prouvé** : off ⇒ aucun `SetPriorityClass` (classe NORMAL = base) ; sentinelle pose l'env avant l'appel | utilisable (sentinelle ou env) |
| guestprio | `perf/guestprio` 6eaa7668 | `PS3BASE_GUEST_PRIO` + sentinelle `LocalState\guestprio_off` (défaut ON) | **aucune DLL** sur le NAS (seuls `guestprio-out-gta.tgz` = sources générées et `guestprio-wgpu.tgz` = wgpu-native, sans la variable) | **non vérifiable** | **documenté** (code lu : `prio_off` gate le seul `set_priority` ajouté ; sentinelle lue dans `uwp_main` avant le 1er thread PPU) | **construire et déposer la DLL avant tout test** ; kill-switch présent dans le code |
| putspin | `perf/putspin` 8f483ac2 | `PS3BASE_PUT_SPIN` (défaut ON, `=0` coupe ; `PS3BASE_PUT_SPIN_US` défaut 75) | putspin-2015.dll | oui (ASCII) | **prouvé** : off ⇒ branche spin sautée, retombe sur yield/`sleep_us` historique ; signature `idle_wait(spins,get,put)` étendue mais corps historique inchangé off | utilisable |
| fifoaffinity | `perf/fifoaffinity` e4125867 | `PS3BASE_FIFO_AFFINITY` (défaut ON, `=0` coupe ; `PS3BASE_FIFO_AFFINITY_CORE` force) | fifoaffinity-1918.dll | oui (ASCII) | **prouvé** : off ⇒ `fifo_pin_core` logue et retourne, aucun pin ; défaut ON = "non-0" (unset inclus) des 2 sites | utilisable |

## Notes

- **Sans kill-switch utilisable (A/B externe uniquement) : constmemo, bindmemo,
  pipememo.** Aucune DLL GTA sur le NAS pour ces trois (vérifié par `ls`/`ls *bind*`
  etc. : `NT_STATUS_NO_SUCH_FILE`). Leurs branches embarquent toutes le commit
  `04734e67` (« base + object.h/poll_wait.h seulement »), qui réécrit l'attente LV2
  en polling 1 ms **sans gate** : même « off », elles ne peuvent pas égaler `c36ba73b`.
- **guestprio** : kill-switch correct dans le code, mais la DLL livrable est absente
  du NAS — à builder/déposer avant l'A/B ; présence binaire non prouvée.
- **pollonce/pollless** : le seul vrai écart « off ≠ base » des variantes gatées.
  `poll_boundary()` ajoute un `wgpuDevicePoll` + `wgpuInstanceProcessEvents` aux
  frontières chunk/frame dans **tous** les modes. L'A/B interne pollless↔pollonce
  (`POLL_ONCE=0/1`) est propre ; le retour à la base exige `POLL_CHUNK=0` **et**
  accepte ce résidu de frontières.
- Méthode : diffs `76ae9448...branche` lus sur les seuls sites du gate + de l'off-path ;
  DLL scannées en flux jusqu'à preuve de présence (arrêt anticipé) ou EOF.
  Aucun run, aucune console, aucun fichier >50 Mo écrit localement.
