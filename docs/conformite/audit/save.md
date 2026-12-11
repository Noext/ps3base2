# Audit de conformité — `save` (`cellSaveData` / `cellSysutil` save)

> **Mis a jour le 2026-12-11** : `cellSaveDataGetEnableOverlay` a un handler
> (`cellSaveData.cpp:1188-1196`) qui rend le drapeau memorise par
> `cellSaveDataEnableOverlay` (`:1175-1185`) ; la ligne « aucun handler dans le
> fichier audite » ne decrit plus l'arbre. Les variantes LIST/AUTO existent
> (`ListSave2` `:1540`, `ListLoad2` `:1558`, `UserListLoad` `:1593`). En
> revanche `cellSaveDataUserGetListItem` et `cellSaveDataUserListDelete` restent
> absents, et `hddFreeSizeKB` reste la constante `HDD_FREE_SIZE_KB`
> (`savedata_hle.h:318`).
> Source : `runtime/src/hle/cellSaveData.cpp`, `savedata_hle.h`.

Fiche de référence : `docs/conformite/scan/save-cellsavedata.json` (citée « fiche l.N »).
Code audité : `runtime/src/hle/cellSaveData.cpp` (1085 l.), `runtime/src/hle/savedata_hle.h` (261 l.),
`tests/savedata.cpp` (247 l.).
Méthode : `rg`/`sed` sur ces trois fichiers uniquement. Aucun build, aucun test lancé.
Aucune lecture de RPCS3 : la colonne « console » ne cite que la fiche.

Handlers réellement enregistrés dans le fichier audité (10) :
`AutoLoad2` (:508), `AutoSave2` (:510), `ListAutoLoad` (:648), `UserListAutoLoad` (:669),
`UserAutoSave` (:710), `GetListItem` (:760), `EnableOverlay` (:809), `UserFixedDelete` (:829),
`UserAutoLoad` (:832), `ListDelete` (:913).

---

## A. Suppression — `funcDone` et le faux succès

| fonction | console (fiche) | nous | classe | correctif |
|---|---|---|---|---|
| `cellSaveDataUserFixedDelete` :829 | « FIXED_DELETE pour un userId donné : NOUSER si le home de cet utilisateur n'existe pas, drapeau 6, errDialog 0 » ; plus généralement « fonction done appelée avec excResult CELL_OK, sizeKB et hddFreeSizeKB » et « CELL_CANCEL si l'utilisateur refuse » (l.50, l.51) | `ret(ctx, 0)`. Les 8 arguments sont ignorés, `funcDone` n'est jamais appelé, `NOUSER` jamais testé, **aucun répertoire n'est supprimé**. Le commentaire :824-828 le qualifie lui-même de « still a fake success » | bloquant probable | Renvoyer NOUSER quand le home manque, et n'annoncer CELL_OK qu'après une suppression réelle ou l'appel effectif de funcDone |
| `cellSaveDataListDelete` :913-1085 | « LIST_DELETE avec funcList **et fonction done** » ; « NODATA dans le callback done de suppression » sur un répertoire disparu (l.52, l.56, l.108) ; « callback done (uniquement pour les suppressions) » (l.14) | `func_done` est lu :917 et **uniquement validé** :960. Aucun appel. `savedata::done_of()` / `DoneGet` (savedata_hle.h:227-256), qui portent exactement la structure attendue, **ne sont utilisés nulle part** dans le .cpp (vérifié par `rg`) | bloquant probable | Appeler funcDone avec la structure done (excResult NODATA/CANCEL, sizeKB, hddFreeSizeKB) sur tout chemin où funcList a désigné une entrée |
| `cellSaveDataListDelete` :1064-1068 | Un abandon piloté par `funcList` retombe dans la confusion que la fiche signale explicitement : « CELL_CANCEL, qui n'est pas un code CELL_SAVEDATA_*, … un appelant qui ne teste que les codes CELL_SAVEDATA_* le confondra avec un succès » (l.120) | `funcList` renvoie `OK_LAST`/`OK_LAST_NOCONFIRM` → `ret(ctx, 0)` : un abandon est rendu comme un succès complet, sans funcDone | douteux | Ne pas convertir un abandon de funcList en CELL_OK ; rendre la valeur du callback ou au minimum le distinguer dans le journal |

---

## B. `LIST_AUTO_LOAD` — le choix n'aboutit jamais à un chargement

| fonction | console (fiche) | nous | classe | correctif |
|---|---|---|---|---|
| `list_auto_load_op` :622-628 | « LIST_AUTO_LOAD : liste plus callback fixed pour choisir l'entrée, **puis lecture des fichiers** » (l.67) | Logique inversée : une entrée choisie (`fixed_result == OK_NEXT` et dirName non vide) → `ERR_NODATA` avec le commentaire « the listing call does not load » :626 ; aucune entrée choisie mais des sauvegardes présentes → `return 0` :629, sans avoir appelé funcStat ni funcFile | bloquant probable | Le choix d'une entrée doit mener au chargement (enchaînement stat + fichiers) et rendre 0 ; l'absence de données doit rendre NODATA — c'est l'inverse de notre code |
| `cellSaveDataListAutoLoad` :654-655, `UserListAutoLoad` :676-677 | « puis lecture des fichiers » (l.67) ; « funcStat reçoit les métadonnées PARAM.SFO, funcFile sert chaque fichier » (l.60) | `func_stat` et `func_file` sont lus puis **jamais transmis** : `list_auto_load_op` ne prend que `func_fixed` (signature :548). Un callback enregistré, jamais délivré | bloquant probable | Passer func_stat/func_file à l'opération et exécuter le même `run_op` que les variantes non-listes après le choix |
| `list_auto_load_op` :580 | La liste est triée selon `setList` (mtime/subtitle, ordre ASCENT/DESCENT) — comportement décrit par la fiche comme faisant partie du listing (l.14) et déjà implémenté chez nous pour `ListDelete` (`sort_entries`, savedata_hle.h:144) | `set_list + 0x0` et `+ 0x4` (sortType/sortOrder) **ne sont jamais lus** ; `std::sort(names…)` :580 trie par nom. `ListDelete` trie correctement, `ListAutoLoad` non | douteux | Lire sortType/sortOrder et réutiliser `sort_entries` |
| `list_auto_load_op` :550-608 | « toute validation d'argument » → PARAM avec le numéro sysutil (l.101) ; listing des répertoires prefixés valides (l.14) | Aucune validation de `dirListMax*48 <= bufSize` (la vérification existe pour `ListDelete` via `check_list_args` :215-218), pas de filtre `is_valid_dir_name` (comparer :984), pas de test PARAM.SFO (comparer :992). Une entrée sans SFO apparaît dans la liste | douteux | Réutiliser `check_list_args` et le même filtre d'entrées que `ListDelete` |
| `list_auto_load_op` :554 | Le préfixe fait `CELL_SAVEDATA_PREFIX_SIZE` = 256 octets (savedata_hle.h:53 ; fiche l.101 pour les raisons 17) | `gstr(prefix_ea, 64)` : une liste de préfixes séparés par une barre au-delà de 64 octets est tronquée silencieusement, donc des sauvegardes manquent | cosmétique | Lire `PREFIX_SIZE` octets, comme `ListDelete` :941 |

---

## C. Compte utilisateur (`userId`) — une seule racine pour tous

| fonction | console (fiche) | nous | classe | correctif |
|---|---|---|---|---|
| `cellSaveDataUserAutoSave` :710, `UserAutoLoad` :832, `UserListAutoLoad` :669 | « chemin identique à ListSave2, seule la racine change (`/dev_hdd0/home/<userId>/savedata`) » (l.70) ; « NOUSER … son home /dev_hdd0/home/<uid>/savedata n'existe pas » (l.106) ; NOUSER attendu aussi en l.51, l.53, l.68-69, l.74-75 | L'argument `user` est lu (:712, :834, :671) puis **jamais utilisé** : `save_root()` :155 code en dur `/dev_hdd0/home/00000001/savedata`. Les quatre variantes User écrivent et lisent la même sauvegarde ; NOUSER n'est jamais rendu | bloquant probable | Dériver la racine du userId et renvoyer NOUSER quand le home n'existe pas |
| `cellSaveDataUserAutoSave` :730, `UserAutoLoad` :873 | « CELL_SAVEDATA_ERROR_BROKEN : nom de répertoire de sauvegarde invalide » (l.103) | Seul `name.empty()` est testé ; `dirName = "../.."` ou contenant `/` est accepté et concaténé à `save_root()` :734/:877, donc écrit hors de `savedata/` | douteux | Valider avec `is_valid_dir_name` avant tout accès disque et rendre BROKEN |
| toutes les variantes à `version` :649, :670, :711, :833 | « version > CELL_SAVEDATA_VERSION_420 (1) est refusé en PARAM **avant tout autre contrôle, y compris pour les variantes User** » (l.121) | `version` est lu, journalisé, puis ignoré (`(void)version` :857) ou jamais comparé. Aucun handler de ce fichier ne teste `a.version`, sauf `ListDelete` qui force 0 (:948) | douteux | Refuser `version > 1` en PARAM en première instruction de chaque entrée |

---

## D. Callbacks : valeur passée, ordre, `errDialog`

| fonction | console (fiche) | nous | classe | correctif |
|---|---|---|---|---|
| `run_op` :322-326 (funcStat) | Le stat est une étape de l'enchaînement « callback de liste ou de fixed, callback stat, boucle de callback fichier, commit, puis callback done » (l.14) | `cb` est rempli à 0 (:322) : le callback reçoit **toujours 0 (OK_NEXT)**, y compris pour un appel unique. Aucun chemin ne lui passe 1 | douteux | Passer OK_LAST (1) sur l'appel de stat qui n'est suivi d'aucun autre callback, ou documenter que la fiche ne tranche pas |
| `run_op` :326-336 (retour de funcStat) | Un résultat de callback non nul termine l'opération : « retourne le résultat de l'opération ou le code d'erreur du callback » (l.54) ; l'ordre impose stat **puis** fichiers | Seul `result < 0` est traité (:327). `result == 1`/`2` (OK_LAST : plus rien à transférer) est ignoré et la boucle fichier est lancée quand même (:408) | douteux | Sortir de l'opération quand funcStat rend 1 ou 2, sans appeler funcFile |
| `run_op` :327-330 | « CBRESULT : un callback a renvoyé un résultat d'erreur **et que le dialogue d'erreur est supprimé** (ERRDIALOG_NONE, ou NOREPEAT déjà affiché) » (l.98) | L'échec de funcStat rend CBRESULT **sans passer par `report_cbresult`** ; seul l'échec de funcFile (:445) déclenche le dialogue. Un errDialog ALWAYS n'a donc aucun effet sur une erreur de stat | douteux | Router l'échec funcStat par `report_cbresult` comme la boucle fichier |
| `auto_op` :454-463 | « errDialog … pour les Auto/ListAuto il vient de l'appelant » (l.10) ; ALWAYS(1) = dialogue bloquant, NOREPEAT(2) = une seule fois (l.10, l.98) | Le commentaire :456-459 affirme le contraire de la fiche (« take no errDialog argument ») et le code ne lit jamais `a32(ctx, 2)` : `err_dialog` reste 0 (NONE). Les variantes Auto ne montrent donc jamais le dialogue d'erreur | douteux | Lire l'argument errDialog (index 2) et le placer dans `Op` |
| `cellSaveDataListAutoLoad` :650/657, `UserListAutoLoad` :672/679 | errDialog vient de l'appelant pour les ListAuto (l.10) | Lu puis jeté par `(void)err_dialog` | cosmétique | Transmettre errDialog à l'opération, qui n'appelle aujourd'hui aucun report |
| `run_op` :408-451 | La boucle fichier se termine sur décision du titre (l.14) | `for (…; iter < 4096; …)` : après 4096 itérations la boucle sort et `return 0` : un titre qui demande encore des fichiers reçoit un succès silencieux | douteux | Rendre une erreur explicite (journalisée) si la borne est atteinte |

---

## E. Verrous et concurrence

| fonction | console (fiche) | nous | classe | correctif |
|---|---|---|---|---|
| `run_op` :299, `list_auto_load_op` :556, `ListDelete` :967 | « CELL_SAVEDATA_ERROR_BUSY : le mutex du manager de sauvegarde est déjà pris : **pas de file d'attente, l'appel échoue** » ; « le verrou manager non pris renvoie BUSY » (l.105, l.114) | `std::lock_guard` / `std::unique_lock` **bloquants** : le second appel attend au lieu de rendre BUSY. Les deux verrous de la fiche (hle + manager) sont fusionnés en un seul mutex | douteux | `try_lock` et ERR_BUSY ; garder l'acquisition du verrou hle séparée (0 + relance) |
| `run_op` :325 / :412, `ListDelete` :1052 | L'ordre impose verrou manager → listing → callbacks (l.14) ; aucun texte n'autorise à tenir le verrou pendant le callback | Le mutex est tenu **pendant** `call_guest(func_stat)`, `call_guest(func_file)` et `call_guest(func_list)`. Un callback qui rappelle une fonction `cellSaveData` (cas normal d'un titre qui interroge GetListItem pendant sa liste) se bloque définitivement sur un mutex non récursif | bloquant probable | Relâcher le verrou avant chaque `call_guest` et le reprendre après, ou le rendre récursif et borné |

---

## F. Codes d'erreur jamais rendus

| fonction | console (fiche) | nous | classe | correctif |
|---|---|---|---|---|
| `ERR_INTERNAL` 0x8002b403 | « échec d'ouverture ou de retour du dialogue msg, ou **échec de stat dans GetListItem** » (l.100) | Jamais rendu. `GetListItem` ignore le résultat de `_stat64` (`file_time` :157-161 rend 0 en cas d'échec) et rend 0 avec des dates nulles | douteux | Tester le stat dans GetListItem et rendre INTERNAL |
| `ERR_BROKEN` 0x8002b406 | « nom de répertoire de sauvegarde invalide » (l.103) | Jamais rendu : aucun `dirName` n'est validé (:730, :873, :767) | douteux | Valider les noms et rendre BROKEN |
| `ERR_FAILURE` 0x8002b407 | « lecture hors limites d'un **fichier absent ou trop court** » (l.104) | Jamais rendu. `file_op` rend **ERR_NODATA** pour un fichier absent (:266) et ne compare pas `done` à `want` après `fread` (:270), donc une lecture courte passe pour un succès | douteux | Rendre FAILURE pour fichier absent et pour lecture courte |
| `ERR_BUSY` 0x8002b408 | « le mutex du manager est déjà pris » (l.105) | Jamais rendu (voir E) | douteux | Voir E |
| `ERR_NOUSER` 0x8002b409 | « userId explicite et home absent » (l.106) | Jamais rendu (voir C) | douteux | Voir C |
| `ERR_ACCESS` 0x8002b402 | « échec de **création du répertoire** d'une nouvelle sauvegarde » (l.99) | Rendu, mais pas au bon endroit : `create_directories` :344 et :277 ignorent leur `error_code` ; l'échec ne remonte qu'ensuite via `file_op` :279 | cosmétique | Tester l'`error_code` de la création et rendre ACCESS immédiatement |
| `ERR_NOSPACE` / `SIZEOVER` / `NOTSUPPORTED` | « déclaré et formatable, **jamais renvoyé par ce module** » (l.102, l.107, l.109) | Jamais renvoyés — **conforme**. En revanche `ERR_NOTSUPPORTED` (0x8002b40c) est absent de `savedata_hle.h` (les constantes s'arrêtent à NODATA :42) alors que la fiche le liste | cosmétique | Ajouter la constante 0x8002b40c pour que la fiche et le header coïncident |

---

## G. Champs de structure et ordre de commit

| fonction | console (fiche) | nous | classe | correctif |
|---|---|---|---|---|
| `fill_stat` :182 | « hddFreeSizeKB est une constante **40\*1024\*1024-256** » (l.112) | `40*1024*1024` — 256 Ko d'écart. Incohérent avec `DoneGet::hdd_free_size_kb`, qui applique bien le -256 (savedata_hle.h:231) | cosmétique | Retrancher 256 |
| `fill_stat` :248 | « sizeKB d'une entrée **inclut ces 35 Ko** (GetListItem ajoute aussi 35 à la somme) » (l.112) | `SG_SIZE_KB = total/1024` **sans** les 35 ; les 35 sont publiés à part dans `sysSizeKB` :249. `GetListItem` :801 ajoute bien 35 | douteux | Ajouter 35 à sizeKB si la fiche décrit bien le statGet ; sinon corriger la fiche, mais pas les deux à la fois |
| `GetListItem` :796-801 | « sizeKB = somme des fichiers arrondie au Ko plus 35 » (l.76) et « sizeKB d'une entrée » doit décrire la même entrée que le stat (l.112) | La boucle compte **tous** les fichiers réguliers, PARAM.SFO et PARAM.PFD compris, alors que `fill_stat` les exclut explicitement (:221). Le même répertoire annonce deux tailles différentes selon le chemin | douteux | Exclure PARAM.SFO/PARAM.PFD du calcul, via `is_system_file` |
| `fill_stat` :239 | « les fichiers protégés sont marqués par une clé PARAM.SFO préfixée d'une étoile, pas par un champ dédié ; FILETYPE_SECUREFILE en dérive » (l.118) | `fileType` est déduit du **nom seul** (`content_type`, :80-86) : les 4 noms de contenu donnent 2..5, tout le reste donne 1 (NORMALFILE). Aucune clé `*` du PARAM.SFO n'est lue, donc aucun fichier n'est jamais SECUREFILE (0) | douteux | Marquer SECUREFILE(0) tout fichier dont la clé PARAM.SFO correspondante commence par `*` |
| `write_param` :133-143 | « PARAM.SFO est enrichi de la clé RPCS3_BLIST qui conserve l'ordre des fichiers ; **un runtime qui ne la lit pas réordonne la liste d'une sauvegarde existante** » (l.117) | Ni écrite ni lue ; `fill_stat` trie par nom (:225-226). Sur une sauvegarde écrite par la console, l'ordre des fichiers diffère donc | douteux | Écrire RPCS3_BLIST au commit et l'utiliser comme ordre prioritaire dans le listing |
| `run_op` :339-346 | « enchaînement stat, fichiers, **commit** » (l.54, l.58, l.62) ; « fichiers construits en mémoire, écrits dans `.working_<dir>`, ancien renommé `.backup_<dir>`, `.working_<dir>` renommé en place » (l.116) | `PARAM.SFO` est écrit :345 **avant** la boucle fichier (:408) et directement dans `op.dir` : aucun `.working_`, aucun renommage. Une écriture interrompue laisse une sauvegarde incohérente que le prochain `exists = PARAM.SFO présent` :304 considérera comme valide | douteux | Écrire dans `.working_`, puis renommer en place après la boucle fichier |
| `run_op` :341-342 | Pas de règle explicite dans la fiche pour `recreate == 2/3` | Suppression des fichiers en itérant `directory_iterator` et en supprimant pendant l'itération, sans vérifier `ec` | cosmétique | Collecter les chemins puis supprimer |
| `run_op` :333-336 | « cellSaveDataAutoLoad : un répertoire absent est signalé **par isNewData et non par une erreur d'appel** » (l.64) ; « FixedLoad … statGet isNewData » (l.56) | Après funcStat, un LOAD sur un répertoire absent rend `ERR_NODATA` :335. `isNewData` a bien été posé (:183) mais l'appel échoue quand même. Le commentaire :310-315 cite une autre source : la fiche et le commentaire se contredisent, c'est la fiche qui fait foi ici | douteux | Laisser l'appel rendre 0 avec isNewData=1 et laisser le callback choisir |
| `fill_stat` :233-246 | `CellSaveDataFileStat` = 56 octets, tous champs renseignés (l.112 + taille affirmée, savedata_hle.h:62) | Les entrées de `fileList` sont remplies sur 0x38 = 56 octets, complets (type, size, 3 dates, nom) — **conforme** | — | — |
| `run_op` :411 | `CellSaveDataFileStat` = 56 octets | `pgw::fill(fs, 0, 0x30)` : 48 octets seulement. Les 8 derniers octets de la zone que le titre remplit gardent la valeur de l'itération précédente | cosmétique | Remplir `FILE_STAT_SIZE` (0x38) |

---

## H. Structure du listing et préfixes

| fonction | console (fiche) | nous | classe | correctif |
|---|---|---|---|---|
| `savedata::split_prefixes` / `name_matches` (savedata_hle.h:112-140) | « le préfixe étoile **seul** est autorisé pour lister toutes les sauvegardes » (l.52) ; « un préfixe vide liste toutes les sauvegardes » ne vaut que pour ListLoad (l.60) | Un préfixe **vide** dans la liste est un joker : une barre finale (`"AAA"` + une barre) est découpée en `{"AAA", ""}` (test :102 le consacre) et `name_matches` :136-138 rend vrai pour tout nom. Un titre dont le préfixe se termine par une barre voit donc les sauvegardes de tous les autres jeux, et `ListDelete` peut les proposer à la suppression | douteux | Rejeter ou ignorer les préfixes vides ; seul un `*` unique doit tout matcher |
| `ListDelete` :1039-1045 | `CellSaveDataDirList` = `dirName[32]` + `listParam[8]` + `reserved[8]` ; `CellSaveDataListGet` = dirNum, dirListNum, dirList pointant le buffer appelant | Remplis correctement : buffer vidé une seule fois et seulement s'il y a un match (:1034), dirNum = total, dirListNum = ce qui tient, `dirList` = buffer appelant | — **conforme** | — |
| `ListDelete` :1046-1052 | « ordre imposé … callback de liste » ; focus initial | Rempli à 0 (`DIRNAME`), conforme au commentaire :1047 | — **conforme** | — |
| `check_list_args` (savedata_hle.h:202-222) | ListSave « exige setList, setBuf, **funcList, funcStat et funcFile** » (l.58) | `if (!is_delete && !has_func_list) return 18;` puis `if (is_delete && !has_func_list) return 18;` : la seconde condition est redondante ; `funcStat`/`funcFile` n'existent pas dans `ListArgs` et `setBuf` non plus. Sans effet aujourd'hui (seul `ListDelete` appelle la fonction) mais la liste des raisons est incomplète dès qu'on l'étendra | cosmétique | Un seul test `!has_func_list` et ajouter les champs setBuf/funcStat/funcFile |
| `cellSaveDataListDelete` :953-954 | « un préfixe » de 256 octets, raison 17 pour un préfixe non terminé ou trop long (l.101) | `prefix_length_ok = true` en dur : la longueur n'est jamais contrôlée ; seul `memchr` tranche | cosmétique | Mesurer la longueur effective et rendre la raison 17 |

---

## I. Couverture et fonctions qui rendent 0 sans rien faire

| fonction | console (fiche) | nous | classe | correctif |
|---|---|---|---|---|
| `cellSaveDataEnableOverlay` :809-811 | « seul chemin qui **écrit le drapeau overlay du manager** (enable != 0), en void ; lu ensuite par les dialogues liste/suppression et par le sélecteur » (l.47) | `ret(ctx, 0)`, `enable` ignoré, aucun état stocké | cosmétique | Mémoriser le drapeau (le seul effet attendu est l'état) |
| `cellSaveDataGetEnableOverlay` | Stub RPCS3 « renvoie toujours CELL_OK (0) : l'appelant reçoit 0 donc overlay désactivé quel que soit le réglage » (l.46) | **Aucun handler dans le fichier audité** | cosmétique | L'enregistrer et lui faire rendre le drapeau mémorisé |
| `cellSaveDataUserGetListItem`, `cellSaveDataUserListDelete` | Décrits avec un comportement réel : métadonnées + NOUSER/NODATA/INTERNAL (l.77) ; suppression par userId, NOUSER si home manquant (l.53) | **Absents du fichier** alors que la fiche compte 4 entrées `cellSaveData` implémentées, dont ces deux | douteux | Vérifier leur enregistrement hors de ce fichier ; sinon l'import reste non résolu |
| `FixedSave/2`, `FixedLoad/2`, `ListSave/2`, `ListLoad/2`, `AutoSave/AutoLoad` (non-2), `Delete`, `Delete2`, `FixedDelete`, Import/Export ×8 | Comportements décrits l.48-85, y compris « funcStat reçoit les métadonnées PARAM.SFO, funcFile sert chaque fichier » (l.60) et « rend CELL_OK sans copier un octet » pour les 8 Import/Export (l.78-85) | **Aucun handler dans ce fichier** (le commentaire :813-819 dit que Delete/Delete2/FixedDelete ont été déplacés vers `cellSysutil.cpp`, non audité ici) | douteux | Établir la liste des NIDs effectivement enregistrés : la fiche décrit 28 entrées, ce fichier en porte 10 |
| `run_op` :344-345 (chemin SAVE) | « exige setList, setBuf, funcList, funcStat et funcFile » ; « confirmation sauf NOCONFIRM » (l.54, l.58) | Aucune validation des pointeurs de callback **avant** `fill_stat`, et `run_op` est appelé par `auto_op` :461 après un test qui porte sur `func_stat`/`func_file` mais pas sur `set_buf+0x24` (le buffer de liste de fichiers) : un `buf` nul laisse `fileList` à 0 et `fileListNum` à 0, sans erreur | cosmétique | Valider le buffer de fichiers et le signaler en PARAM |
| `tests/savedata.cpp` (fichier entier) | — | Les 30 tests ne portent que sur les helpers d'en-tête. **Aucun test n'appelle un handler** : les quatre faux succès identifiés ici (`UserFixedDelete`, `EnableOverlay`, `ListAutoLoad` rendant 0, `ListDelete` rendant 0) passeraient tous au vert. `entry` :41 et `entry_ok` :51 sont deux fonctions identiques, la première inutilisée | douteux | Ajouter des tests au niveau handler : valeur de retour, ordre et nombre d'appels des callbacks funcList/funcStat/funcFile/funcDone |

---

## Points vérifiés conformes (à ne pas « corriger »)

- Retour `1` de `ListDelete` pour l'absence de navigateur : identique à CELL_CANCEL de la fiche (l.115).
- `dirNum` = tous les matches, `dirListNum` = ce qui tient sous `dirListMax`, buffer vidé une seule fois et seulement si un match existe (l.14, savedata_hle.h:170-176).
- Règle de l'astérisque limitée à `LIST_DELETE` (savedata_hle.h:127-132).
- `sizeKB` d'une suppression : arrondi **par fichier** avant sommation (savedata_hle.h:237-241), et NODATA sur répertoire disparu (`done_of`).
- ERR_NOSPACE, ERR_SIZEOVER jamais rendus (l.102, l.107) : la fiche l'exige.
- `bind` toujours 0 dans GetListItem (:794) et dans statGet (remis à 0 par `pgw::fill` :181).

---

## À corriger d'abord

1. **`funcDone` n'est jamais appelé** : `cellSaveDataUserFixedDelete` :829 rend CELL_OK sans rien supprimer, et `ListDelete` valide `func_done` :960 sans jamais l'invoquer — la fiche en fait la fin de séquence de toute suppression (l.50, l.52, l.56).
2. **`LIST_AUTO_LOAD` est inversé** : une entrée choisie par funcFixed rend NODATA (:626) et l'absence de choix rend 0 (:629) ; `func_stat`/`func_file` sont lus puis jetés, donc la « lecture des fichiers » de la fiche (l.67) n'a jamais lieu.
3. **`userId` ignoré** : les quatre variantes User partagent la racine `/dev_hdd0/home/00000001/savedata` (:155) et NOUSER n'est jamais rendu, contrairement à l.51, l.53, l.70, l.106.
4. **Verrou manager bloquant et tenu pendant les callbacks** (:299, :325, :412, :967, :1052) : la fiche exige BUSY au lieu d'une file d'attente (l.105) et un callback qui rappelle cellSaveData se bloque définitivement.
5. **Délais imposés absents** : 200 ms (80 ms si nouvelle sauvegarde) avant funcStat et 630 ms+ avant retour (l.113) — la fiche nomme Jak II comme dépendant de ce délai ; aucun `sleep` n'existe dans le fichier.

---

## Résumé

Sur dix handlers présents, un seul (`ListDelete`) suit la fiche dans son déroulement ; les trois autres familles (User, ListAuto, FixedDelete) sont soit incomplètes, soit inversées, soit de faux succès assumés par leurs propres commentaires.
Les écarts les plus coûteux sont silencieux par construction : `funcDone` jamais délivré, `userId` fondu dans une racine unique, et cinq des douze `CELL_SAVEDATA_ERROR_*` (INTERNAL, BROKEN, FAILURE, BUSY, NOUSER) qu'aucun chemin ne peut rendre.
Les tests ne peuvent pas voir ces défauts : ils n'exercent que les helpers d'en-tête, jamais un handler — les quatre retours CELL_OK sans effet passent donc tous au vert.
