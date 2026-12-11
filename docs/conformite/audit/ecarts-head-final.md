# Écarts au HEAD `5050dc1e` — vérification indépendante

Rôle : vérificateur. Document seulement — aucun fichier du dépôt modifié, aucun
build système, aucun jeu lancé. Un seul binaire compilé à la main : `tests/spu91_test.cpp`
(une unité, `g++ -std=c++17`, sortie ci-dessous).

Arbre : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`.

```
$ git log --oneline -1
5050dc1e audit: la revue des cinq lots, et les 91 imports morts de libvdec
$ git log --format='%ad' --date=iso -1
2026-12-11 20:55:39 +0100
$ git status --short
?? bgdl_test.log  ?? celp_test.log  ?? reasons_test.log
?? rsx2_test.mirror.log  ?? unresolved_import.log
$ git rev-list --count unifie..HEAD   -> 32        (et 1 derriere)
```

## 0. Deux avertissements avant de lire les verdicts

1. **L'arbre a bougé pendant cette passe, et il a rebasé.** Départ à `e2409868`
   (20:42, 22 commits devant `unifie`), puis `e216a20e` (20:52, 29), `b941dd8c`
   (20:53, 30) et `5050dc1e` (20:55, 32) : un autre agent écrit sur la branche
   pendant la lecture. Les deux derniers commits observés sont des documents ;
   aucun ne change un compte. Si la branche a encore avancé, rejouer les deux
   commandes de la carte (`conformite_map.py` + la re-résolution par port) avant
   de citer un chiffre. **`e2409868` n'est plus un ancêtre de HEAD**
   (`git merge-base --is-ancestor e2409868 HEAD` échoue) : tous les hashes de la
   série ont changé. Tout ce qui suit est mesuré à `5050dc1e` ; les hashes cités
   par les fiches antérieures (`e43b6400`, `dc9c7195`, `d3802eb1`, `d4a62e5d`) ne
   se résolvent plus — seul `git log unifie..HEAD` fait foi. Le compte des écarts
   a changé **pendant** la lecture : `b941dd8c` ferme 9.1 par décision, la
   réponse finale en tient compte.
2. **`docs/conformite/audit/ecarts-verif-finale.md` n'est pas dans le dépôt non
   plus avant ce commit.** Le document que la tâche cite vit à
   `/tmp/opencode/fiches/ecarts-verif-finale.md` (HEAD `f3b909eb`, 20:24). Il a
   depuis été recopié dans `docs/conformite/audit/ecarts-verif-finale.md` par la
   série de docs ; la version du dépôt et celle de `/tmp` disent la même chose.
   Les trois ouverts qu'il annonce sont bien ceux que j'ai vérifiés.

Méthode : lecture du code à HEAD, `grep` sur les tables d'imports des quatre
titres (`/tmp/opencode/inv/{rc2,ssx,lego,gta}.json`), re-résolution indépendante
des 558 imports contre **la table de chaque port**, et relecture des sources
RPCS3 par leur chemin absolu (`/root/Dev/ps3/refs/rpcs3`), qui est lisible.

---

## 1. Les trois lignes de la fiche `ecarts-verif-finale.md`, une par une

### 3.1 — cxml — OUVERT, et la ligne de `01-ecarts.md` est fausse sur son sujet

État du code à HEAD :

```
$ grep -rn "cxml" runtime/ | wc -l
6
$ grep -rn "cxml" runtime/
runtime/src/hle/support.cpp:49:  * cxml::Document, sysutil_cxmlutil::FixedMemory, cellSysutilPacketBegin/End --
runtime/src/hle_unresolved.cpp:66,67,125,127  (commentaires de la table de raisons)
runtime/src/hle_unresolved.cpp:128: {"cxml", "cxml is C++ in cellSysutil; no header in refs, ..."}
$ ls runtime/src/hle | grep -i -E 'cxml|xml'   -> rien
```

- Toujours **aucun handler, aucun parseur**. L'écart fonctionnel est intact.
- Ce qui a changé depuis `f3b909eb` : **rien** côté code. L'import est déjà un
  refus nommé depuis `e43b6400` (renommé dans la série) : `Cell_ENOSYS`
  (`hle_unresolved.cpp:186`), une ligne par slot avec ordinal
  (`:195`), compteur global + synthèse par module (`:209-238`), et `cxml` est
  **la seule des trois ouvertes qui porte une raison dans la table**
  (`:128`) : « cxml is C++ in cellSysutil; no header in refs, names and sizes
  unverifiable ».
- **Défaut de documentation à corriger** : `01-ecarts.md:89` écrit que la
  bibliothèque « est en `UNIMPLEMENTED_FUNC` puis `CELL_OK` ». C'est l'état de
  **RPCS3**, vérifié à `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSysutil.cpp:1026-1036`
  (31 blocs `UNIMPLEMENTED_FUNC(cellSysutil); return CELL_OK;`). Dans cet arbre il
  n'y a **aucun** `UNIMPLEMENTED_FUNC` (le macro n'existe pas) : la ligne décrit
  le voisin, pas nous. Même erreur de sujet pour 1.4 (`:55`), 6.4/6.5
  (`:131-132`) et 10.4 (`:177`).
- 0 import sur les quatre titres, confirmé par nom et par NID sur les quatre
  inventaires (aucune entrée ne contient `cxml`). Le seul titre qui la touche
  (RDR, 230 appels) est hors parc.

**Coût à HEAD : inchangé, et il a même augmenté d'une dépendance.** Ce n'est pas
« 31 handlers » : il n'existe aucun en-tête `cxml` dans les 28 dépôts de `refs/`
(`scan/cxml-sources.md:19-27`), donc ni les noms, ni les tailles, ni les codes
d'erreur ne sont citables — et `AGENTS.md` interdit de les transcrire de mémoire.
Les deux seules issues sont un lot neuf spécifié depuis `fw/4.91/libsysutil.prx`
(35 exports, lift à risque maximal : 225 exports, 53 handlers `cellSysutil`
couverts d'un coup) ou l'attente d'un titre du parc qui l'importe. Fermer 3.1
demande donc d'abord une **tâche de rétro-ingénierie d'en-tête**, pas du code.

### 9.1 — commandes MFC et canaux SPU — FERMÉ PAR DÉCISION à HEAD, et la décision tient

`b941dd8c` (20:53) ferme la ligne par décision. Ce qui est en place dans le code
(tout vérifié directement) :

| élément | fichier:ligne | état |
| --- | --- | --- |
| `PUTS/PUTBS/PUTFS` 0x28/29/2a, `GETS/GETBS/GETFS` 0x48/49/4a, `SDCRS/SDCRF` 0x8d/8f | `runtime/src/spu/thread.cpp:2024` | tombent dans `default:` → `note_channel_fault(CHANNEL_FAULT_MFC_UNKNOWN, 21, cmd, tag, pc)` : comptés, loggés, **pas de levée** |
| WRCH canal 9 (`MFC_WrMSSyncReq`) | `:723` (chemin rapide), `:897` (chemin verrouillé) | `CHANNEL_FAULT_WRCH_MSSYNC`, compté et loggé |
| RCHCNT canal 9 | `:345` | compté, rend 0 — c'est bien la réponse de la référence (`get_ch_count` logue et rend 0) |
| WRCH 69/70/71 | `:901-908` | `return` muet — **correct** : la référence ne touche aucun état (`SPUThread.cpp:6622-6624`) |
| canal inconnu | `:910` | `CHANNEL_FAULT_WRCH_UNKNOWN` |
| compteurs | `runtime/include/spu/channel_state.h:259-284` | un compteur **par motif**, budget de journal 8, premier opérande conservé, compteur non borné |
| mode strict | `thread.cpp:1509`, `:1520` | `PS3BASE_SPU_STRICT_CHANNELS=1` → `halt(pc, value)` sur les 5 motifs fatals ; RCHCNT exclu (`channel_state.h:339`) |

Ce que la référence fait, re-vérifié à la source : `refs/rpcs3/rpcs3/Emu/Cell/MFC.h:34-35`
déclare `MFC_SDCRS_CMD = 0x8D` / `MFC_SDCRF_CMD = 0x8F`, `process_mfc_cmd` n'a de
`case` que pour PUT/PUTB/PUTF, PUTR/PUTRB/PUTRF, GET/GETB/GETF, SDCRZ, SNDSIG,
BARRIER/EIEIO/SYNC et les variantes de liste, et tout le reste atteint
`fmt::throw_exception("Unknown command ...")` à `SPUThread.cpp:5135`.

**Le delta qui subsiste, et pourquoi la décision de le garder est défendable.**
Par défaut nous comptons, loggons et **continuons** ; sur le chemin SPU normal la
référence lève et tue le fil. Mais l'écart n'est pas « nous ignorons la console » :

- `refs/rpcs3/rpcs3/Emu/Cell/RawSPUThread.cpp:149-172` exécute **les variantes S**
  (`MFC_PUTS/PUTBS/PUTFS`, `MFC_GETS/GETBS/GETFS`) comme de simples transferts
  PUT/GET, avec le même `do_dma_transfer`. La référence a donc **deux** réponses
  pour les mêmes commandes selon le chemin ; « elle lève toujours » était faux.
- `MFC_WrMSSyncReq`, `SDCRS` et `SDCRF` n'ont de corps nulle part : il n'y a pas
  de sémantique à reproduire, seulement un arrêt à imiter ou non.
- La mesure citée par le commit (`audit/spu91-decision.md`) : les deux seuls lifts
  SPU de l'arbre (GoW, RDR) exécutent 4 723 et 3 318 opérations de canal et **ne
  touchent jamais le canal 9** ; `MFC_WrMSSyncReq` n'apparaît dans aucune image.
  J'ai re-vérifié le versant négatif : aucun journal conservé de ce worktree (136
  fichiers `.log`) ne contient `REFUSED channel`, `unknown MFC command` ni
  `unknown channel`.
- Le strict existe et rend exactement l'arrêt de la référence, RCHCNT exclu
  (RPCS3 ne lève pas là : `SPUThread.cpp:5555`).

Le test, exécuté ici :

```
$ g++ -std=c++17 -O0 -I runtime/include tests/spu91_test.cpp -o /tmp/opencode/spu91_test
$ /tmp/opencode/spu91_test
76 checks, 0 failures
```

(Le rapport final annonce 75 checks ; la vraie valeur est 76.)

**Coût à HEAD : nul pour fermer, et c'est bien une décision, pas un oubli.**
Fermer « pour de vrai » serait un choix d'une ligne (strict par défaut) + une
mesure, mais le commit montre que ce choix aurait un coût — arrêter un titre sur
une commande que la console exécute — pour un bénéfice mesuré nul. La ligne est
donc fermée avec sa réserve écrite dans `01-ecarts.md` §9 et un document dédié.
C'est la seule des trois ouvertes où la question « faut-il suivre la référence ? »
a été tranchée par une mesure plutôt que par une préférence.

### 10.4 — `cellFont` / `cellFontFT` / `cell_FreeType2` — OUVERT

```
$ grep -rn "cellFont\|cell_FreeType2" runtime/ src/ include/ tools/
tools/conformite_map.py:776:        ("cellFont", "texte a l'ecran hors GCM"),
$ ls runtime/src/hle | grep -i -E 'font|freetype'    -> rien
```

- **Aucun handler, aucun fichier**, 0 import sur les quatre titres (vérifié par
  nom et par module : aucun inventaire ne cite un module de police). La ligne
  `01-ecarts.md:177` (« 69 des 85 valident puis rendent `CELL_OK` ») décrit de
  nouveau **RPCS3** (69/85, 39/43, 155/155 stubs dans la carte, colonne `RPCS3`),
  pas cet arbre : ici il n'y a rien du tout.
- **Nouveauté par rapport aux passes précédentes** : `cellFont` n'est **pas** dans
  `kAbsentModules` (`hle_unresolved.cpp:102-129`, 8 entrées). Un titre qui
  l'importerait obtiendrait bien `CELL_ENOSYS` nommé, mais la synthèse de sortie
  dirait « **no reason recorded (not a module in the reasons table)** »
  (`:230`) — là où `cxml` reçoit sa raison. Ce n'est pas un faux succès, c'est un
  diagnostic incomplet, et c'est **une ligne** à ajouter à la table.
- Coût inchangé et **conditionnel** : les PRX sont déchiffrés sur disque et
  présents dans `fw/4.91` (`libfont.prx`, `libfontFT.prx`, `libfreetype.prx` ;
  `devflash-out/.../external/` porte en plus `libfreetypeTT.sprx`, que la fiche
  `lle-path.md:214` ne cite pas). Trois lignes dans `files.firmware` +
  `layout_for`/`prx_relocate`, zéro handler à retirer. À ne pas faire tant
  qu'aucun titre n'importe : il n'y a rien pour prouver le lift.

---

## 2. Les 60 fermées : rien ne se rouvre, mais le compte repose sur une règle

J'ai relu les 62 lignes et re-testé **20 fermetures par un point de code**, en
priorité celles dont la fermeture repose sur un commit de code récent :

| ligne | ce que j'ai vérifié à HEAD |
| --- | --- |
| 1.1 | `stat_outcome()` n'accepte que 1 comme `Last` (`savedata_hle.h:257-261`), et le retour `Last` appelle `call_done` **sans** `funcFile` (`cellSaveData.cpp:531-540`) |
| 1.2 | `funcDone` rempli et appelé (`:444-475`) |
| 1.3 | `fixedList` validé, suppression derrière `PS3BASE_SAVEDATA_DELETE=1`, défaut `CELL_CANCEL` (`:1748-1798`) |
| 1.5 | sélection `fixedList`, sinon la sauvegarde la plus récente, sinon `CELL_CANCEL` (`:1397-1417`) : le résidu est « pas de **nouvelle** sauvegarde », comme la fiche le dit |
| 1.6 | `savedata::overlay_enabled()` stocké puis relu, getter enregistré (`:1180-1195`) |
| 1.9 | `HDD_FREE_SIZE_KB = 40*1024*1024 - 256` (`savedata_hle.h:318`) |
| 1.10 | `STAT_DELAY_US 200'000` / `STAT_DELAY_NEW_US 80'000` / `SAVE_DELAY_BASE_US 630'000` (`savedata_hle.h:379-384`), borne 200 ms réservée à `op.is_auto` (`cellSaveData.cpp:524`) |
| 2.3 | `GetDiscContentInfoUpdatePath` rend `ERR_NOTSUPPORTED = 0x8002cb21` (`cellgame_hle.h:38`, `cellGame.cpp:626-631`), LocalWeb sans handler |
| 3.2 | taille **exacte** exigée, id inconnu `ERROR_VALUE` (`cellSysutil.cpp:221-241`) |
| 3.5 | file bornée `SYSUTIL_QUEUE_MAX = 64` (`runtime/include/runtime/sysutil_events.h:35`), refus compté (`cellSysutil.cpp:50-60`), `sysutil_stop` |
| 3.6 | slots 0..3, `>3` → `ERROR_VALUE` (`:121-123`) |
| 6.1 | `GetInfo` écrit la taille du membre et seulement ça (`cellNetCtl.cpp:187-207`) |
| 6.3 | `AddHandler` écrit `*hid` et enregistre (`:151-167`) |
| 7.1 | `data_len()` (8/20/24), repos 399, en-tête `0x70 | min(len/2,15)` (`cellPad.cpp:366-381`) |
| 8.1 | la taille 0x1C8 est citée comme la valeur qui a coûté une session (`sysutil_hle.h:104-106`) |
| 8.5 | `note_unknown_method` + drop opt-in (`rsx.cpp:553`, `rsx_method.cpp:82`) |
| 10.1 | plus d'override `libsmvd2`, seulement `libvdec` (`cellVdec.cpp:579`), test qui épingle l'absence |
| 10.2 | refus par codec sans écrire `attr` (`cellVdec.cpp:433-470`), `ArgZero` pour un type illégal |
| 10.3 | `ERR_BUSY = SYSUTIL_ERR_BUSY /* 0x8002b105 */` (`cellOskDialog.cpp:57`) |
| 10.6 | `CELL_ENOSYS` nommé, une ligne par slot (`hle_unresolved.cpp:184-203`) |

**Aucune de ces fermetures ne se rouvre.** Mais deux constats de méthode, qui
sont la vraie réponse à « d'autres lignes oubliées ? » :

**(a) La frontière ouvert/fermé est un jugement, pas un état.** Douze lignes sont
comptées fermées au motif « refus nommé : aucun handler » — 1.4, 1.7, 2.2, 2.3,
2.5, 3.3, 3.7, 3.8, 4.2, 4.5, 7.3, 8.3. J'ai vérifié que **aucune** n'est
importée par les quatre titres. **3.1 et 10.4 sont exactement dans le même
état** : zéro handler, refus `CELL_ENOSYS` nommé, zéro import. Elles ne sont
ouvertes que parce qu'un lecteur a jugé que « toute une bibliothèque manquante »
n'est pas la même chose qu'« une fonction manquante ». C'est défendable, mais ce
n'est pas mesuré, et `01-ecarts.md` ne le dit pas : appliquer la règle
uniformément fermerait aussi 3.1 et 10.4, et il resterait **zéro ouvert** — ce qui
montre que le compte final est un jugement de périmètre, pas une mesure. Il faut
l'écrire, sinon chaque passe le recompte différemment (59/3, 60/2, 61/1).

**(b) Une divergence assumée sur un chemin réel n'est comptée nulle part comme
un écart** : 2.3. gta importe `cellGameGetDiscContentInfoUpdatePath` ; la console
(RPCS3 `cellGame.cpp:1685-1695`) répond `CELL_OK` **sans écrire**, nous répondons
`NOTSUPPORTED 0x8002cb21`. C'est mieux, c'est documenté dans le code, mais c'est
un code de retour que la console ne donne pas, sur un titre du parc. La ligne est
comptée « fermée (refus nommé) ».

Réserves que la doc doit garder sinon les lignes se rouvrent :
`1.8` — `savedata_hle.h:53` dit toujours « Kept as a **named open gap** » (le mot
`open` devait disparaître, la réserve de `ecarts-etat-final.md` §4 n'a pas été
appliquée) ; `7.1` — `len` jamais 0 est **figé par test**, pas corrigé ;
`8.2` — sRGB/gamma 2200 sont une déviation assumée ; `8.5` — le drop reste
opt-in ; `6.4` — `sys_net_bnet_*` restent à 0, le lift ferme la conformité, pas
la capacité réseau.

---

## 3. La carte et les comptes

### 3.a « 0 absent » : vrai, et vrai par deux chemins indépendants

La carte **a été régénérée à HEAD** par `e216a20e` (le fichier a changé de 44
lignes), donc elle n'est plus en retard sur les handlers :

```
$ python3 -c "..." docs/conformite/data/console-map.json
ours_hle 560   ours_syscalls 195/454   lle_exports 1416
975 lignes de jeu -> 558 imports distincts
  implemented 281 | refused 16 | LLE 261 | ABSENT 0
```

Re-résolution indépendante, titre par titre, contre **sa** table de port
(rc2 1205 exports, ssx 1205, lego 1416, gta résolu contre lego) :

```
rc2  {'LLE': 131, 'implemented': 111}
ssx  {'implemented': 195, 'LLE': 125, 'refused': 16}
lego {'LLE': 181, 'implemented': 100}
gta  {'LLE': 52,  'implemented': 64}
DISTINCT 558 -> LLE 261 | implemented 281 | refused 16 | ABSENT 0
```

Les deux méthodes donnent **les mêmes 558 et le même zéro**. Aucun import des
quatre titres n'est sans réponse ; les 16 refus nommés sont cellAdec 8 +
cellCelpEnc 8, tous chez ssx. Tous les exports de la table lego portent une
adresse non nulle (1 445 lignes au dernier lift, 0 sans adresse — `README-etat.md`
en annonce encore 1 457, la table a été reliftée à 20:50).

### 3.b Les comptes du rapport ne sont plus ceux du code

**« 285 corps / 20 refus / 253 LLE » n'est plus juste à HEAD.** Trois écarts, tous
expliqués :

| cause | effet |
| --- | --- |
| `libpamf` a été lifté dans le port lego à 20:19 (table `table.cpp`, `port.json` la déclare) : 8 imports `cellPamf` de lego passent de corps HLE à LLE | **253 → 261 LLE**, 285 → 277 corps |
| 4 corps sont en fait des refus nommés (`cellBGDLGetInfo2`, `cellGameDeleteGameData`, `cellUsbdRegisterExtraLdd`, `cellUsbdSetThreadPriority2`) : la carte les étiquette `implemented` | c'est la correction +4/−4 qui donnait 285/20 ; elle tient, d'où **277 corps / 20 refus** |
| le compteur du registre valait 561 par une clé fantôme (`HLE_FUNC(cellCelpEnc, export)` lue comme handler « export ») ; le tool la retire depuis `e216a20e` | **560 entrées** = 504 corps + 56 refus (et non 564) |

Donc, au HEAD :

- **convention de la vérification indépendante** : 558 = **277 corps + 20 refus + 261 LLE**, 0 absent ;
- **convention de l'outil** : 558 = 281 étiquetés `implemented` (dont les 4 refus) + 16 refus de macro + 261 LLE, 0 absent.

Les deux sont vraies ; elles ne comptent pas la même chose. Ce qui est **faux**
dans les documents :

| document | chiffre écrit | valeur à HEAD |
| --- | --- | --- |
| `audit/rapport-final.md:3` | 289 corps / 16 refus / 253 LLE, « carte régénérée à 19:35 » | 277/20/261 (ou 281/16/261 par l'outil) |
| `audit/rapport-final.md:5` et `README-etat.md:12` | « 1 342 exports LLE » | `lle_exports = 1416` |
| `README-etat.md:11` | « 322 corps, 22 refus nommes, 214 LLE », HEAD `e2409868` | n'existe dans aucune mesure ; HEAD est `5050dc1e`, 32 commits devant `unifie` |
| `audit/verif-0-ecart.md:273` | 285/20/253 | 277/20/261 |
| `audit/rapport-final.md:8` | `spu91_test` 75 checks | 76 (exécuté) |

Le **total 558 et le zéro** sont, eux, justes partout. Aucun de ces écarts ne
change une conclusion sur les écarts ; ils changent la répartition, donc la
phrase « 253 servis par une image liftée » doit être réécrite, et
`console-map.json` (déjà bon) ne doit plus être cité avec les chiffres de
`rapport-final.md`.

---

## 4. Réponse

**« sur 62 écarts, 60 fermés, 2 ouverts »** — c'est le compte à HEAD `5050dc1e`,
avec la règle du dossier (un refus nommé ferme une ligne ; une décision motivée
ferme une ligne). Aucun des 60 ne se rouvre : les 20 fermetures que j'ai
re-testées par un point de code tiennent toutes à HEAD. Et si la règle « refus
nommé = fermé » était appliquée jusqu'au bout, 3.1 et 10.4 seraient fermées comme
les douze autres : **le chiffre « 2 » est un jugement de périmètre, pas une
mesure**.

Les 2 ouverts, avec leur coût à HEAD :

| # | classe | ce qui reste | coût |
| --- | --- | --- | --- |
| **3.1** | bloquant probable | cxml : 0 handler, 0 parseur ; refus `CELL_ENOSYS` nommé **avec raison**, 0 import sur les 4 titres | **lot**, qui commence par une RE d'en-tête : aucun `cxml.h` dans les 28 `refs/`, donc rien de citable ; sinon lift `libsysutil` (225 exports, risque maximal) |
| **10.4** | douteux | `cellFont`/`cellFontFT`/`cell_FreeType2` : 0 handler ; refus nommé mais **sans raison dans la table** ; 0 import | **1 ligne maintenant** (raison dans `kAbsentModules`) ; **lift conditionnel** plus tard : 3 PRX déjà déchiffrés et dans `fw/4.91`, 3 lignes `files.firmware` + `layout_for`/`relocate` |

Ordre de coût croissant : 10.4 (une ligne de raison, le lift attend un titre),
3.1 (lot bloqué par une RE préalable). Les deux sont hors parc à 0 import : rien
dans l'arbre ne peut prouver leur fermeture aujourd'hui.

Rappel de `b941dd8c`, qui n'est pas un écart mais change le compte : 9.1 est
**fermé par décision**, avec la mesure (aucun journal ne montre ces chemins, les
deux lifts SPU ne touchent jamais le canal 9, la référence exécute elle-même les
variantes S sur son chemin RawSPU) et le mode strict en opt-in. C'est la seule
ligne du dossier fermée par une mesure de ce genre ; les 12 « refus nommés » le
sont par convention.

---

## 5. Corrections de documentation à passer (aucune ne touche le code)

1. `01-ecarts.md:89` (3.1), `:55` (1.4), `:131-132` (6.4/6.5), `:177` (10.4) :
   ces lignes décrivent le HLE de **RPCS3** (`UNIMPLEMENTED_FUNC` + `CELL_OK`) ;
   dans cet arbre il n'y a **aucun** handler. Les marquer ᴿ comme le reste du
   dossier le fait déjà.
2. `01-ecarts.md` §9 (9.1) : c'est fait par `b941dd8c` (la ligne porte « ferme par
   decision » et le §9 explique). Rien à refaire, mais la phrase « les variantes S
   doivent lever » doit rester corrigée : la référence les **exécute** sur son
   chemin RawSPU (`RawSPUThread.cpp:149-172`).
3. `savedata_hle.h:53` : retirer « named **open** gap » (réserve §4 de
   `ecarts-etat-final.md` non appliquée) ; c'est ce mot qui rend le compte des
   ouverts ambigu.
4. `hle_unresolved.cpp:102-129` : ajouter `cellFont` (et `cellFontFT`,
   `cell_FreeType2`) à `kAbsentModules`, sinon la synthèse de sortie dit
   « no reason recorded » pour le module.
5. `audit/correspondance-finale.md:131` (4.3) : « cellFs absent de l'arbre » est
   faux — `runtime/src/lv2/fs.cpp` en implémente ; il est simplement **mort**
   parce que l'export LLE l'écrase par fonction. Formuler ainsi.
6. `audit/rapport-final.md` et `README-etat.md` : remplacer 289/16/253,
   285/20/253, 322/22/214 et « 1 342 exports » par le chiffre de la carte à
   HEAD (281/16/261 outil, 277/20/261 vérification), et `spu91_test` 75 → 76.
   `README-etat.md` a été mis à jour pour les écarts (60/2) par `b941dd8c`, mais
   pas pour ces quatre chiffres.
7. `README-etat.md:3` : HEAD `e2409868` → `5050dc1e`, 22 → 32 commits devant
   `unifie` (1 derrière), et la réserve sur les hashes réécrits doit nommer la
   nouvelle série.
8. **Enfin, écrire la règle de comptage** : « un refus nommé ferme une ligne » et
   « une décision motivée ferme une ligne » sont ce qui donne 60/2 ; sans cette
   phrase, un lecteur qui applique « la fonction existe ou elle n'existe pas »
   compte 58/4, et un lecteur qui applique « refus nommé = fermé » uniformément
   compte 62/0.
