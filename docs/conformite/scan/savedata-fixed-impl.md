# savedata : comportement de `cellSaveDataFixedSave2` et `cellSaveDataListAutoSave`

Portée : les deux variantes dont le callback d'entrée est `funcFixed`. Ce document décrit ce que la
console fait, pas une façon de l'écrire : aucune ligne de RPCS3 n'est recopiée, les renvois sont des
numéros de ligne dans `refs/rpcs3/rpcs3/`. Il complète `savedata-variants.json` et
`savedata-variants-impl.md`, qui portent déjà l'état, les arités et les séquences ; rien n'y est
répété sans nécessité.

Antécédents, relus pour cette fiche et non repris de mémoire :

| antécédent | ce qu'il établit | s'applique ici |
|---|---|---|
| `Emu/Cell/Modules/cellSaveData.cpp:2432-2441` | signature exacte de `FixedSave2`, huit paramètres | oui — arité 8, rien sur la pile |
| `Emu/Cell/Modules/cellSaveData.cpp:2504-2511` | signature exacte de `ListAutoSave`, neuf paramètres, `errDialog` en 2e | oui — arité 9, `userdata` sur la pile |
| `Emu/Cell/Modules/cellSaveData.cpp:2438`, `:2509` | la ligne d'appel de `savedata_op` : `FIXED_SAVE`/ALWAYS/flags 2 et `LIST_AUTO_SAVE`/errDialog appelant/flags 2 | oui — seul le remplissage change |
| `Emu/Cell/Modules/cellSaveData.cpp:478-712` | `savedata_check_args` : `version > 1` → 1, `errDialog > 2` → 5, `container` et `userdata` **jamais lus** | oui |
| `Emu/Cell/Modules/cellSaveData.cpp:1359-1495` | la branche `funcFixed` : l'appel, l'ordre des contrôles, `option`, la confirmation, le nom retenu | oui — **la spécification de cette fiche** |
| `Emu/Cell/Modules/cellSaveData.cpp:1497-1501` | le tampon de l'appelant est remis à zéro entre la liste et `funcStat` | oui — piège d'implémentation |
| `Emu/Cell/Modules/cellSaveData.cpp:1523-1533` | nom final validé, chemins `.backup_`/`.working_`, `PARAM.SFO` relu du disque | oui |
| `Emu/Cell/Modules/cellSaveData.cpp:1549-1562`, `:1772`, `:1831` | `funcStat` exigé à l'usage (20), `setParam` obligatoire sur une entrée nouvelle (50), création du répertoire après `funcStat` | oui |
| `Emu/Cell/Modules/cellSaveData.h:222-227` | `CellSaveDataFixedSet` : trois champs de 4 octets (224 `dirName`, 225 `newIcon`, 226 `option`) | oui — offsets |
| `Emu/Cell/Modules/cellSaveData.h:204-210`, `:311-318` | `CellSaveDataListGet` et `CellSaveDataCBResult` | oui — offsets |
| `Emu/Cell/Modules/cellSaveData.h:298-309` | `CellSaveDataFileSet` et son `secureFileId` aligné 1 (`:303`) | oui — offsets du dernier relais |
| `Emu/Cell/Modules/cellSysutil.cpp:452-507` | `sysutil_check_name_string` : -1 = caractère, -2 = longueur ; la borne dépend de `sdk_ver` | oui — 27 vs 28 |
| `Emu/Cell/Modules/cellSaveData.cpp:2800`, `:2814` | les deux sont enregistrées sous **`cellSysutil`**, pas `cellSaveData` | oui |
| `docs/conformite/data/console-map.json` | NIDs : `2AAE9EF5` FixedSave2, `4DD03A4E` ListAutoSave, module `cellSysutil`, `ours: absent` | oui — à recouper avec les imports du titre |
| `refs/dod3-recomp/ps3recomp/libs/system/cellSaveData.h:131-135`, `:228-230` | deuxième source pour `CellSaveDataFixedSet` et pour le type du callback : `get` est un **`CellSaveDataListGet`** | oui, mais ce header est une reconstruction : `CellSaveDataListSet` y perd `newData`. **Ne pas** en tirer une arité ni un `CellSaveDataFixedGet` |
| `runtime/src/hle/cellSaveData.cpp` (branche `hle-conformite`) : `enumerate_saves` 331, `run_op` 411, `list_auto_load_op` 684, `list_save_load_op` 1069 | l'accueil : énumération, stat/fichiers/commit, une base `funcList` | oui — voir §6 |

---

## 1. Signatures exactes

`a32(ctx, n)` = `gpr[3 + n]`, n **0-based** (`runtime/src/hle/common.h`) : les registres d'argument
entiers sont `r3`-`r10`, donc **huit** arguments au plus. `r11` n'en est pas un.

| # | `cellSaveDataFixedSave2` | `cellSaveDataListAutoSave` | où |
|---|---|---|---|
| 1 | `version` u32 | `version` u32 | `r3` |
| 2 | `setList` `CellSaveDataSetList*` | `errDialog` u32 | `r4` |
| 3 | `setBuf` `CellSaveDataSetBuf*` | `setList` `CellSaveDataSetList*` | `r5` |
| 4 | `funcFixed` `CellSaveDataFixedCallback` | `setBuf` `CellSaveDataSetBuf*` | `r6` |
| 5 | `funcStat` `CellSaveDataStatCallback` | `funcFixed` | `r7` |
| 6 | `funcFile` `CellSaveDataFileCallback` | `funcStat` | `r8` |
| 7 | `container` u32 | `funcFile` | `r9` |
| 8 | `userdata` `void*` | `container` u32 | `r10` |
| 9 | — | `userdata` `void*` | **pile `sp+0x70`** |

- `FixedSave2` : **huit** arguments, `userdata = a32(ctx, 7)`, `container = a32(ctx, 6)`. **Rien** à
  lire sur la pile.
- `ListAutoSave` : **neuf** arguments, `container = a32(ctx, 7)`, et `userdata` est le premier
  argument de pile, à `sp+0x70`, dans la **moitié basse** du doubleword big-endian
  (`sp+0x74`, ou `read64(sp+0x70) & 0xffffffff`). `read32(sp+0x70)` rend la moitié haute, c'est-à-dire
  zéro : l'erreur ne se voit pas tant que le jeu passe `userdata = 0`. La démonstration de `0x70` et
  de la moitié utile est en `savedata-variants-impl.md` §1.1 ; elle vaut ici telle quelle.
- `container` n'est **jamais** lu par le firmware (`cellSaveData.cpp:480`, paramètre `/*container*/`),
  `userdata` non plus à ce niveau (`/*userdata*/`, même ligne) : il sert au remplissage de
  `CBResult.userdata` dans le corps.
- Les deux sont enregistrées sous **`cellSysutil`** (`:2800`, `:2814`). Un enregistrement sous
  `cellSaveData` laisse l'import non résolu.

Ce que chaque variante passe au corps commun (`savedata_op`), et qui décide de tout le reste :

| variante | operation | errDialog | funcList | funcFixed | unk_op_flags | userId |
|---|---|---|---|---|---|---|
| `cellSaveDataFixedSave2` | `FIXED_SAVE` = **6** | **ALWAYS** (1), forcé | nul | fourni | 2 | 0 |
| `cellSaveDataListAutoSave` | `LIST_AUTO_SAVE` = **2** | **fourni par l'appelant**, `> 2` → PARAM 5 | nul | fourni | 2 | 0 |

L'énumération de l'opération est en `cellSaveData.cpp:91-98` (`AUTO_SAVE` 0, `AUTO_LOAD` 1,
`LIST_AUTO_SAVE` 2, `LIST_AUTO_LOAD` 3, `LIST_SAVE` 4, `LIST_LOAD` 5, `FIXED_SAVE` 6). Ces valeurs ne
sont pas décoratives : deux tests du corps comparent à `AUTO_LOAD` (1) et à `LIST_AUTO_LOAD` (3), et
c'est ce qui rend `ListAutoSave` silencieuse (§4.3).

`userId` vaut 0 pour les deux, donc la racine est le compte courant et `NOUSER` (0x8002b409) est
**impossible** ici : le contrôle `if (userId && !fs::is_dir(base_dir))` (`:804-807`) ne s'exécute pas.

---

## 2. Ce que `funcFixed` reçoit, et ce que le runtime lit ensuite

### 2.1 Il n'y a pas de `CellSaveDataFixedGet`

Le callback est `void (CellSaveDataCBResult*, CellSaveDataListGet*, CellSaveDataFixedSet*)` : le
deuxième paramètre est le **même `CellSaveDataListGet`** que celui de `funcList`
(`cellSaveData.h:331`, corroboré par `dod3-recomp` `:228-230`). Aucune des deux références ne
déclare de `CellSaveDataFixedGet` — le nom n'existe pas ; ne pas en inventer un.

`CellSaveDataListGet` — rempli **par le runtime**, avant l'appel, avec l'énumération complète :

| offset | champ | taille | qui l'écrit | contenu |
|---|---|---|---|---|
| `0x00` | `dirNum` | 4 | runtime | nombre total d'entrées qui matchent le préfixe (plafonné par rien ; `dirListNum` l'est) |
| `0x04` | `dirListNum` | 4 | runtime | nombre de lignes réellement écrites, ≤ `setBuf->dirListMax` |
| `0x08` | `dirList` | 4 | runtime | pointeur = `setBuf->buf` (`:819`) |
| `0x0C` | `reserved[64]` | 64 | runtime | zéros |

Taille `0x4C`. Chaque ligne de `dirList` est un `CellSaveDataDirList` de **48** octets
(`dirName[32]`, `listParam[8]`, `reserved[8]`, `cellSaveData.cpp:637`) et `dirName` y est le
`SAVEDATA_DIRECTORY` du `PARAM.SFO`, pas le nom de répertoire sur disque.

### 2.2 `CellSaveDataFixedSet` — le seul contrat qui compte

| offset | champ | taille | qui l'écrit | ce que le runtime en fait |
|---|---|---|---|---|
| `0x00` | `dirName` | 4 | **le jeu**, dans `funcFixed` | **lu** : pointeur vers une chaîne, validé puis résolu en répertoire cible. `nullptr` → PARAM 26 |
| `0x04` | `newIcon` | 4 | le jeu | **jamais lu** : l'icône imposée n'est pas affichée (TODO explicite en `:1440`). Ne pas la valider, ne pas la déréférencer |
| `0x08` | `option` | 4 | **le jeu** | **lu** : `NONE` 0 ou `NOCONFIRM` 1 ; toute autre valeur → PARAM 81 |

Taille `0x0C`. `dirName` est un **pointeur** : lire les quatre octets comme un nom donne l'adresse
elle-même. Le bloc de contexte qui porte `fixedSet` est mis à zéro **une fois par opération**, avant
la phase de callbacks (`:788`) : un jeu qui n'écrit pas `dirName` laisse donc un pointeur nul, et
`nullptr` est un cas réel, pas une hypothèse.

`option` : `CELL_SAVEDATA_OPTION_NONE = 0`, `CELL_SAVEDATA_OPTION_NOCONFIRM = 1`
(`cellSaveData.h:131-132`).

### 2.3 `CellSaveDataCBResult` — écrit par le jeu, lu par le runtime

| offset | champ | taille | qui l'écrit | remarque |
|---|---|---|---|---|
| `0x00` | `result` | 4 | le jeu | `0` = `OK_NEXT` ; `1` = `OK_LAST` ; **`2` n'est pas valide ici** ; négatif = code d'erreur |
| `0x04` | `progressBarInc` | 4 | le jeu | ignoré sans interface |
| `0x08` | `errNeedSizeKB` | 4 | le jeu | seulement pour `ERR_NOSPACE` (-1), dans le texte du dialogue d'erreur |
| `0x0C` | `invalidMsg` | 4 | le jeu | seulement pour `ERR_INVALID` (-5) |
| `0x10` | `userdata` | 4 | **runtime, une fois** | rempli à l'entrée de l'opération (`:809`) puis **préservé** |

Taille `0x14`. Avant **chaque** callback le runtime remet à zéro `[0, offsetof(userdata))`, soit
16 octets, jamais les 20 : une valeur que le jeu a posée dans `userdata` persiste d'un callback au
suivant. C'est vrai pour `funcFixed` (`:1363`) comme pour `funcStat` (`:1684`) et `funcFile`
(`:1917`).

### 2.4 Ce que le runtime lit après `funcFixed`

Dans l'ordre, et l'ordre est du comportement :

1. `CBResult.result` (`0x00`) — décide de la suite avant même de regarder `dirName`.
2. `fixedSet->dirName` (`0x00`) puis la chaîne, `fixedSet->option` (`0x08`).
3. `statSet` — `setParam` à `0x00`, `reCreateMode` à `0x04`, `indicator` à `0x08`
   (`cellSaveData.h:285-290`). `setParam` non nul sur une entrée **nouvelle** est obligatoire
   (PARAM 50 sinon, `:1772`), et `attribute > 1` → 57, `parental_level > 11` → 58, `listParam` hors
   `A-Z 0-9 - _` → 76/77, `reCreateMode` inconnu → 48, `reserved` non nul → 59. Les trois premiers
   champs du `setParam` alimentent `PARAM.SFO` (`TITLE`, `SUB_TITLE`, `DETAIL`, `SAVEDATA_DIRECTORY`
   = le nom retenu, `SAVEDATA_LIST_PARAM`, `ATTRIBUTE`, `PARENTAL_LEVEL`, `:1759-1770`).
4. `statGet`, que le **runtime** remplit avant d'appeler `funcStat` : `hddFreeSizeKB` `0x00`,
   `isNewData` `0x04`, `dir` `0x08` (atime `0x08`, mtime `0x10`, ctime `0x18`, `dirName[32]` `0x20`),
   `getParam` `0x40`, `bind` `0x650`, `sizeKB` `0x654`, `sysSizeKB` `0x658`, `fileNum` `0x65C`,
   `fileListNum` `0x660`, `fileList` `0x664`, `reserved[64]` `0x668`. Taille `0x6A8`.
   `isNewData = 1` exactement quand `PARAM.SFO` est **illisible ou absent** (`:1562`), et
   `sizeKB = 0` dans ce cas, `sysSizeKB = 35` toujours.
5. `fileSet`, dans la boucle `funcFile` : `fileOperation` `0x00`, `reserved` `0x04`, `fileType`
   `0x08`, `secureFileId[16]` **`0x0C`** (le champ est déclaré `be_t<u128, 1>`, alignement **1**,
   `cellSaveData.h:303`), `fileName` `0x1C`, `fileOffset` `0x20`, `fileSize` `0x24`,
   `fileBufSize` `0x28`, `fileBuf` `0x2C`. Taille `0x30`. `fileGet->excSize` `0x00` reçoit le
   nombre d'octets réellement lus ou écrits.

---

## 3. `dirName` vide, ou répertoire absent

### 3.1 Les cas de validation (`:1381-1401`)

| ce que le jeu a mis dans `fixedSet->dirName` | contrôle | retour |
|---|---|---|
| `nullptr` | `!fixedSet->dirName` | `PARAM` 0x8002b404, log `26` |
| `""` (chaîne vide) | `sysutil_check_name_string` → **-2** (longueur < 1) | `PARAM`, log `28` |
| premier caractère `_`, ou caractère hors `A-Z 0-9 - _` | → **-1** | `PARAM`, log `27` |
| plus de 31 caractères (selon `sdk_ver`), ou pas de terminateur dans la fenêtre | → **-2** | `PARAM`, log `28` |
| nom valide | → 0 | on continue |

« Vide » n'est donc pas un cas unique : le pointeur nul et la chaîne vide donnent **deux codes
différents** (26 et 28). Le contrôle de longueur dépend de `sdk_ver` : au-delà de `0x36FFFF`, le
dernier caractère utile est l'indice 30 et le terminateur doit tenir dans les 32 octets
(`cellSysutil.cpp:456-465`) ; en dessous, la fenêtre tolère un octet de plus. Un nom de 32 caractères
est donc refusé en 28 sur un SDK récent.

Ce n'est **pas** « choisis pour moi ». Aucune de ces branches ne sélectionne une entrée.

### 3.2 Nom valide : présent ou absent de l'énumération

`selected` (initialisé à `-1`) reçoit l'indice de la première entrée dont le `SAVEDATA_DIRECTORY` du
SFO est **égal** à la chaîne demandée (`:1405-1412`). Sinon il reste `-1`, et c'est la branche
« création » : `save_entry.dirName = dirStr` (`:1473`).

Le point qui décide vraiment de l'écrasement n'est cependant **pas** `selected` :

- le chemin cible est, dans les deux cas, `base_dir + vfs::escape(dirName) + "/"` (`:1508` ou
  `:1473-1474`, puis `:1529`) ;
- `isNewData` est calculé en relisant le `PARAM.SFO` de ce chemin (`:1533`, `:1562`) ;
- donc : SFO lisible → écrasement (`isNewData = 0`) ; SFO absent → création (`isNewData = 1`,
  `setParam` obligatoire, PARAM 50 sinon).

`selected` ne change que le **texte** de la confirmation (titre de la sauvegarde existante, ou
« nouvelle sauvegarde ») et le fait qu'une entrée trouvée fournit son `dirName` par la liste. Deux
conséquences pratiques :

- avec `setBuf->dirListMax = 0`, `save_entries` est vide, `selected` reste `-1`, et **le résultat est
  le même** : le nom imposé est écrit au même endroit, et le SFO présent sur le disque fait
  `isNewData = 0`. Il n'y a pas de perte ;
- une entrée au-delà de `dirListMax` n'est pas dans `save_entries` et ne peut pas matcher : même
  conclusion, aucun effet sur la cible.

### 3.3 Création du répertoire

Elle a lieu **après** `funcStat` (`:1831`), pas avant : le jeu voit `isNewData = 1`, fournit
`setParam`, puis le répertoire est créé, la boucle `funcFile` écrit en mémoire, et le commit publie le
tout par `.working_` puis renommage (`:2207-2276`). Un `funcStat` qui rend `OK_LAST` avant cela ne crée
donc **rien** et rend `CELL_OK`.

Un nom qui ne correspond qu'au nom de répertoire sur disque, alors que le SFO en déclare un autre, ne
matche pas : il est traité comme une création sous le nom demandé. Inversement, une entrée trouvée
repart de son `SAVEDATA_DIRECTORY` et **recalcule** son nom échappé (`:1507-1508`) : le nom réellement
sur disque tel que relevé par l'énumération est ignoré à ce stade.

---

## 4. Codes de retour

### 4.1 Validation, avant tout callback

| condition | code | n° console | source |
|---|---|---|---|
| `version > 1` | `PARAM` 0x8002b404 | 1 | `:482-486` |
| `errDialog > 2` — **`ListAutoSave` seulement** | `PARAM` | 5 | `:488-492` |
| `setList` nul | `PARAM` | 11 | `:523-527` |
| `sortType > 1` / `sortOrder > 1` | `PARAM` | 12 / 13 | `:529-540` |
| `setList->dirNamePrefix` nul | `PARAM` | 15 | `:541-545` |
| préfixe non terminé, ou vide avec `sdk_ver > 0x3FFFFF` | `PARAM` | 17 | `:547-602` |
| `setBuf` nul | `PARAM` | 74 | `:623-627` |
| `dirListMax > 2048` | `PARAM` | 8 | `:629-635` |
| `dirListMax*48 > bufSize`, ou `fileListMax*56 > bufSize` | `PARAM` | 7 | `:637-660` |
| `bufSize` non nul sans `buf` | `PARAM` | 6 | `:662-666` |
| `setBuf->reserved` non nul | `PARAM` | 10 | `:668-674` |
| `funcFixed` nul | `PARAM` | **19** | `:682-688` |
| mutex `savedata_manager` déjà pris | `BUSY` 0x8002b408 | — | `:763-768` |

La colonne « n° console » n'est pas un code à rendre : toutes les lignes `PARAM` ci-dessus rendent
`0x8002b404` et ne diffèrent que par le numéro que la console imprime. C'est ce numéro qu'un test doit
lire dans le journal pour distinguer deux refus, sans quoi « c'est une erreur de paramètre » ne dit
rien.

Le verrou HLE (`:755-761`) ne rend pas `BUSY` : il pose `cpu_flag::again` et **fait ré-exécuter
l'appel**, ce qui n'est pas un code de retour observable par le jeu.

`funcStat` **n'est pas** vérifié ici pour ces deux variantes : le drapeau `2` fait sauter le bloc
`:691-706`, et l'opération n'est ni `AUTO_SAVE` (0) ni `AUTO_LOAD` (1). Il est donc exigé **à
l'usage**, en `PARAM` 20 (`:1549-1552`). `funcFile` nul est **légal** : la boucle `while (funcFile)`
(`:1911`) ne tourne pas.

### 4.2 Cycle de vie

| situation | retour |
|---|---|
| `funcFixed` rend `1` (`OK_LAST`) | `CELL_OK` **0, sans rien écrire** — et **avant** tout contrôle de `dirName` |
| `funcFixed` rend `2` (`OK_LAST_NOCONFIRM`) | `PARAM` (log `22`) : ce code n'est valide que pour `funcFile`/`funcDone` |
| `funcFixed` rend `-1..-5` | `CBRESULT` 0x8002b401, après dialogue d'erreur si `errDialog != NONE` |
| `funcFixed` rend autre chose (`3`, `-6`, …) | `PARAM` (log `22`) |
| `dirName` nul / invalide | `PARAM` 26 / 27 / 28 |
| `option` inconnu | `PARAM` (log `81`) |
| `FixedSave2` + `option == NONE`, réponse **NO** ou ESCAPE | **`CELL_CANCEL` (1)** — il n'y a pas de dialogue de liste où revenir |
| `FixedSave2` + `option == NONE`, le dialogue de confirmation ne peut pas s'ouvrir | `INTERNAL` 0x8002b403 — **artefact RPCS3 sans UI**, voir §4.4 |
| `ListAutoSave`, ou `option == NOCONFIRM` | 30 ms de sommeil, **aucune confirmation** |
| `funcStat` rend `1` | `CELL_OK` 0, rien n'est écrit |
| `funcStat` rend `2` ou négatif | `PARAM` 22 / `CBRESULT` |
| `setParam` nul sur une entrée nouvelle | `PARAM` 50 |
| `setParam->attribute > 1` / `parental_level > 11` | `PARAM` 57 / 58 |
| `reCreateMode` inconnu | `PARAM` 48 |
| `funcFile` rend `1` ou `2` | commit, puis `CELL_OK` |
| `READ` d'un fichier absent, ou `fileOffset` au-delà de la taille | **`FAILURE` 0x8002b407** (`:2091`) — pas `NODATA` |
| `WRITE`, `fileBufSize < fileSize` / `fileBuf` nul avec `fileBufSize` | `PARAM` 72 / 73 |
| `fileType` inconnu / `fileOperation` inconnu | `PARAM` 61 / 60 |
| nom de fichier `.` ou `..` en écriture | `BROKEN` 0x8002b406 |
| nom final invalide (`is_valid_dir_name`, filet de sécurité) | `BROKEN` 0x8002b406 |

**`NODATA` 0x8002b40b ne sort d'aucun de ces deux chemins.** L'absence de sauvegarde est un état
normal : `dirNum = 0` pour la liste, `isNewData = 1` pour la suite, et le retour est `CELL_OK` après
création.

### 4.3 L'ordre des contrôles est du comportement

Trois séquences produisent des codes différents selon l'endroit où l'on s'arrête, et un test qui ne
vérifie que « c'est une erreur » ne les distingue pas :

1. `OK_LAST` (1) est traité **avant** `dirName` : un jeu qui rend `OK_LAST` avec `dirName` nul obtient
   `CELL_OK`, pas 26.
2. `dirName` (26/27/28) est traité **avant** `option` : `dirName` nul + `option = 7` donnent 26,
   pas 81.
3. La recherche de l'entrée (`:1405-1412`) précède le `switch` sur `option` (`:1414`), mais elle
   n'écrit que `selected` : elle ne peut pas changer un code de retour, seulement le texte de la
   confirmation.

Le seul point où les trois opérations `FIXED_*` se distinguent est `:1418` : pour toute autre
opération, `option == NONE` **ne montre rien** et se contente de 30 ms. C'est ce test, et lui seul,
qui rend `ListAutoSave` (opération 2) silencieuse alors que `FixedSave2` (opération 6) demande
confirmation.

### 4.4 Sans interface : la réponse console, et l'artefact RPCS3

| fonction | dialogue console | comportement à reproduire | retour attendu |
|---|---|---|---|
| `FixedSave2` + `option == NONE` | YESNO (écraser / confirmer la sauvegarde) | **OUI** : écrire réellement dans `dirName`, puis `CELL_OK` | `CELL_OK` après écriture. `CELL_CANCEL` (1) **seulement** si le runtime choisit explicitement de refuser |
| `FixedSave2` + `option == NOCONFIRM` | aucun | identique avec ou sans interface | `CELL_OK` après écriture |
| `ListAutoSave` | **aucun** | identique avec ou sans interface | `CELL_OK` après écriture |

L'artefact à ne pas recopier : RPCS3 privé de boîte de message fait échouer `open_msg_dialog` en
`CELL_SYSUTIL_ERROR_BUSY` (0x8002b105, `cellMsgDialog.cpp:225-230`, `cellSysutil.h:55`), et
`savedata_op` traduit tout `res != CELL_OK` en `CELL_SAVEDATA_ERROR_INTERNAL` (`:1452`). C'est
l'absence d'UI de l'émulateur, pas la console. `NOCONFIRM` et `ListAutoSave` ne peuvent pas produire
cet échec.

Deuxième piège de la même famille : le dialogue d'**erreur**
(`display_callback_result_error_message`, `:408-455`) ignore le résultat de l'ouverture
(`[[maybe_unused]]`) et rend `CBRESULT` de toute façon. Une erreur de callback ne devient donc
**jamais** `INTERNAL`.

Dans ce runtime, `msgdialog::open` (`runtime/src/hle/msgdialog.cpp:110-136`) ne bloque pas et ne rend
pas le bouton : ouvrir la confirmation ne donne aucun OUI/NON exploitable. La politique fidèle est
donc de ne pas ouvrir de dialogue et de prendre le défaut console (OUI), ce qui est aussi le seul
choix qui rende `CELL_OK` vrai — un `CELL_OK` sans écriture serait un faux succès.

### 4.5 Minutages, seulement si un test les observe

Tous les appels ci-dessous sont en microsecondes : 500 à l'entrée (`:786`) ; 250 avant `funcFixed`
(`:1361`) ; 30 ms (`30000`) dans les deux branches d'`option` (`:1420`, `:1463`) ; 250 avant
`funcStat` (`:1537`) ; 2 ms par tour de `funcFile` (`:1913`).

Le plancher de 200 ms (80 ms si création) ne s'applique qu'aux opérations `<= AUTO_LOAD` (0 et 1) :
**ni** `ListAutoSave` (2) **ni** `FixedSave2` (6) ne le subissent (`:1690`). Le retour différé
est de `630 ms + …` pour ces mêmes opérations, et sinon **100 ms**, ou **500 ms** si des données ont
été modifiées (`:1934-1938`, appliqué en `:2288`).

L'indicateur d'autosave (`statSet->indicator`, `dispPosition` dans les 4 bits bas) est affiché pour
toute opération `<= LIST_AUTO_LOAD`, donc **oui** pour `ListAutoSave`, **non** pour `FixedSave2`
(`:1862`).

---

## 5. Cinq points de vigilance

1. **Huit contre neuf, et `dirName` est un pointeur.** `FixedSave2` : `userdata` en `r10`
   (`a32(ctx, 7)`), aucune lecture de pile. `ListAutoSave` : `userdata` à `sp+0x70`, **moitié basse**
   (`sp+0x74`), sinon zéro silencieux. Et `fixedSet->dirName` à `0x00` est une **adresse** : la lire
   comme un nom de 4 octets donne l'adresse elle-même, ce qui passe tous les contrôles de longueur et
   écrit dans un répertoire nommé d'après un pointeur.
2. **Nul, vide et absent sont trois cas distincts.** `nullptr` → PARAM 26 ; `""` → PARAM 28 ;
   caractère interdit (dont `_` initial) → PARAM 27 ; nom valide absent du disque → **création**, pas
   une erreur. Ne jamais y substituer « la sauvegarde la plus récente » : c'est la politique du chemin
   `funcList`, et elle écrirait dans un emplacement que le jeu n'a pas nommé.
3. **L'ordre des contrôles décide du code.** `OK_LAST` avant `dirName` ; `dirName` (26/27/28) avant
   `option` (81) ; `option == NONE` ne montre une confirmation que pour les opérations `FIXED_*`, donc
   `ListAutoSave` est **muette** et ne doit jamais rendre `CELL_CANCEL`. Un test qui attend 26 en
   passant un `dirName` nul et un `option` invalide documente l'inverse du firmware.
4. **`funcFixed` reçoit le même `listGet` que `funcList`, et le tampon doit être vidé entre les deux
   phases.** Remplir `dirNum`/`dirListNum`/`dirList` depuis `setBuf->buf`, appeler le callback, puis
   remettre `bufSize` octets à zéro si `dirNum` n'est pas nul (`:1497-1501`) : sans cela les lignes de
   `dirList` se retrouvent dans `statGet->fileList` et le jeu lit ses sauvegardes comme des fichiers.
   `CBResult` se remet à zéro jusqu'à `offsetof(userdata)` = 16, jamais 20 : `userdata` est posé une
   fois, à l'entrée, et persiste.
5. **`CELL_OK` seulement après une écriture, et jamais `NODATA`.** `funcStat` manquant → PARAM 20 à
   l'usage ; `funcFile` manquant → légal (boucle vide, commit seulement si `setParam` a modifié le
   SFO) ; `setParam` manquant sur une entrée nouvelle → PARAM 50 ; `READ` d'un fichier absent →
   `FAILURE` 0x8002b407 et pas `NODATA` ; création d'un répertoire absent → `CELL_OK` après commit.
   Un `CELL_OK` rendu sans avoir écrit est le faux succès que la règle du projet interdit, et un
   `CELL_CANCEL` sur `ListAutoSave` est un mensonge : le jeu a nommé la cible.

---

## 6. Où cela tombe dans le runtime actuel

`list_save_load_op` (`runtime/src/hle/cellSaveData.cpp:1069`) est déjà la bonne colonne vertébrale :
énumération (`enumerate_saves`), remplissage de `listGet` depuis `setBuf->buf`, `CBResult` avec
`userdata`, puis `run_op` (`:411`) pour stat/fichiers/commit. Ce qui manque pour les deux variantes :

| besoin | existant | à faire |
|---|---|---|
| callback d'entrée | `list_save_load_op` appelle `func_list` avec `list_set` à `list_get+0x60` | accepter `funcFixed` et un `CellSaveDataFixedSet` de `0x0C` (un troisième emplacement dans `g_scratch`), et lire `option` à `+0x08` |
| cible | `list_save_load_op` choisit dans la liste puis retombe sur la plus récente | prendre `fixedSet->dirName`, valider 26/27/28, ne rien substituer |
| confirmation | aucune | `FixedSave2` + `option == NONE` : défaut OUI, sans dialogue ; 30 ms dans les deux branches d'option |
| `errDialog` | `report_cbresult` (`:626`) le porte déjà | `FixedSave2` force ALWAYS, `ListAutoSave` transmet l'appelant |
| validation | `list_save_load_op` exige `func_file` et `func_stat` (PARAM) | `funcFile` **facultatif** ; `funcStat` contrôlé à l'usage (20) ; `funcFixed` nul → 19 (le `setBuf` nul est déjà couvert) ; `errDialog > 2` → 5 |
| `run_op` sur un `READ` manquant | rend `NODATA` | `FAILURE` 0x8002b407 |
| `run_op` sur `userdata` | le réécrit à chaque callback | le poser une fois, zéro jusqu'à 16 octets |
| `list_auto_load_op` (`:684`) | chemin **LOAD** de `ListAutoLoad`, rend `NODATA` | ne pas le réutiliser pour une sauvegarde : `ListAutoSave` écrit, et rend `CELL_OK` |

Les deux arités sont déjà outillées : `tests/listsave2.cpp:117-118` et `tests/savedata_arity.cpp:103-104`
remplissent `gpr[10]`, et `tests/savedata_arity.cpp:118` écrit les deux moitiés de `sp+0x70` avec des
valeurs distinctes. Ce qui reste à faire est donc un test, pas un harnais : appeler `FixedSave2` avec
un slot de pile et `ListAutoSave` avec `gpr[10]` — l'inverse de leur arité — ne se verrait pas tant que
`userdata` vaut 0, et c'est exactement le défaut qui a déjà été payé sur quatre handlers.
