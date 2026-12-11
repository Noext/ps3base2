# `cellSaveDataListLoad2` — de stub a ecran « Continuer »

> **Mis a jour le 2026-12-11** : le plan de cette fiche est applique.
> `cellSaveDataListLoad2` est un vrai handler (`cellSaveData.cpp:1558`), pas un
> stub ; il partage `list_save_load_op` avec `ListSave2` (`:1540`) et
> `UserListLoad` (`:1593`). Le corps stub de `cellSysutil.cpp:595-597` a ete
> deplace, comme le document le demandait.
> Source : `runtime/src/hle/cellSaveData.cpp:1306-1600`, `cellSysutil.cpp:657`.

Lecteur (clean room) : comportement seulement, aucun code recopie.
Sources lues : `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSaveData.cpp` (2854 l.),
`refs/.../cellSaveData.h`, `runtime/src/hle/cellSaveData.cpp` (1598 l.),
`runtime/src/hle/savedata_hle.h`, `runtime/src/hle/cellSysutil.cpp`,
`docs/conformite/decisions/ui-systeme.md`, `docs/conformite/scan/savedata-variants.json`,
`docs/conformite/scan/savedata-listsave.json`, `docs/conformite/audit/ui-policy-review.md`.
Toutes les references `fichier:ligne` sont verifiees sur l'arbre hle-conformite.

---

## Ce qu'il faut changer dans notre fichier, en 5 lignes

1. **Deplacer** le corps stub de `runtime/src/hle/cellSysutil.cpp:595-597` vers
   `cellSaveData.cpp` et l'implementer sur `list_save_load_op(..., save=false)` —
   c'est deja le chemin exact de `cellSaveDataUserListLoad` (`cellSaveData.cpp:1330-1345`).
   Ne pas laisser deux corps : `hle::Reg` indexe `module::nom`, deux enregistrements
   de la meme cle dependent de l'ordre d'init statique.
2. **8 arguments en registres** (r3=version … r10=userdata), refuser `version > 1`
   en PARAM, et passer **errDialog = 1 (ALWAYS)** dans l'`Op` — `cellSaveData.cpp:1187`
   code `0` en dur aujourd'hui.
3. **Remplir `listGet` AVANT `funcList`** (dirNum = total, dirListNum = ecrits,
   dirList force sur `setBuf->buf`) et ecrire **`focusPosition = LISTHEAD (1)`**,
   pas `0` (`cellSaveData.cpp:1148` ecrit `0`, qui veut dire « focus par dirName »).
4. **Aucune sauvegarde → `funcList` quand meme, puis `CELL_CANCEL` (1)**, jamais
   `NODATA` : `0x8002b40b` ne sort d'aucun chemin LIST de la reference. Si
   `funcList` rend 1/2 → `CELL_OK` sans stat ni fichier.
5. **Ne jamais appeler `funcDone`** (absent de la signature), **tolérer `funcFile`
   nul** (drapeaux 2), et corriger trois champs : `hddFreeSizeKB` = 40\*1024\*1024−256,
   `parental_level` ecrit dans `getParam`, et `LIST_GET_SIZE` (0x58 faux, il vaut 0x4C).

---

## 1. Signature exacte et contrat des callbacks

### 1.1 Signature

Reference : `cellSaveData.cpp:2405-2411`.

```
cellSaveDataListLoad2(version, setList, setBuf, funcList, funcStat, funcFile,
                      container, userdata)
```

Huit arguments, tous en registres r3→r10 (`userdata` = r10, pas un argument de pile —
contraste avec `UserListLoad` qui en a neuf et lit sp+0x70). Types :
`version u32`, `setList CellSaveDataSetList*`, `setBuf CellSaveDataSetBuf*`,
`funcList CellSaveDataListCallback*`, `funcStat CellSaveDataStatCallback*`,
`funcFile CellSaveDataFileCallback*`, `container u32`, `userdata void*`.

Le corps de la reference ne fait que deleguer a `savedata_op` avec :
operation `SAVEDATA_OP_LIST_LOAD` (5), `dirName = null`, `errDialog = ALWAYS (1)`,
`funcFixed = null`, `unk_op_flags = 2`, `userId = 0` (utilisateur courant),
`funcDone = null`. **`funcDone` n'existe pas dans cette operation** : il n'apparait
que dans les variantes Delete (`:1206-1258`, `:2527-2540`).

`unk_op_flags = 2` a une consequence concrete : dans `savedata_check_args`
(`:694-704`), `funcStat` est obligatoire (erreur 20) mais `funcFile` seulement si
`!(flags & 2)` — donc **`funcFile` peut etre nul pour ListLoad2** et l'appel doit
quand meme reussir (la boucle `while (funcFile)`, `:1911`).

`container` n'est jamais lu (`:479` le commente `/*container*/`).

### 1.2 Validation avant tout callback (`:479-714`)

Ordre des refus, avec les numeros que la reference journalise :
version > `CELL_SAVEDATA_VERSION_420` (1) → **1** ; `setList` nul → **11** ;
`sortType > 1` → **12** ; `sortOrder > 1` → **13** ; `dirNamePrefix` nul → **15** ;
prefixe non termine ou nom invalide → **16/17** ; `setList->reserved` non nul → **14** ;
`setBuf` nul → **74** ; `dirListMax > 2048` → **8** ;
`dirListMax*48 > bufSize` → **7** ; `fileListMax*56 > bufSize` → **7** ;
`bufSize` non nul avec `buf` nul → **6** ; `setBuf->reserved[6]` non nul → **10** ;
`funcList` nul → **18** ; `funcStat` nul → **20** ; `userId > max` → **91**.

A noter : la contrainte `dirListMax*48 <= bufSize` (7) est ce qui garantit ensuite
qu'ecrire `dirListMax` entrees dans `buf` ne deborde pas. Notre code ne fait pas
cette verification et se protege par `range_mapped` entree par entree.

### 1.3 `funcList` — appele UNE fois

`funcList(cbResult, listGet, listSet)`, une seule fois par appel, apres
l'enumeration et **avant** tout dialogue (`:963-970`). Juste avant :
`listSet->focusPosition` est **ecrit par le runtime** a
`FOCUSPOS_LISTHEAD (1)` pour un load (a `FOCUSPOS_DIRNAME (0)` seulement pour un
delete, `:965`), et `cbResult` est remis a zero sauf `userdata` (`:967`).

Contrat de retour (`:972-990`) :
- `OK_NEXT (0)` → on continue vers le dialogue de liste ;
- `OK_LAST (1)` **ou** `OK_LAST_NOCONFIRM (2)` → **`CELL_OK` immediat**, sans
  dialogue, sans `funcStat`, sans `funcFile`, disque intact. (Le commentaire de la
  reference reconnait que NOCONFIRM n'est pas valide ici mais l'accepte.)
- tout autre code, y compris negatif → `display_callback_result_error_message`
  (`:408-453`) puis `CELL_SAVEDATA_ERROR_CBRESULT` (0x8002b401), avec la boite
  d'erreur si `errDialog` le permet.

Le runtime lit ensuite ce que le titre a ecrit dans `listSet` : `fixedListNum`
(≤ 2048, erreur 38), `fixedList` (pointeur non nul si num > 0, 39), chaque nom de
`fixedList` valide (40/41), `newData` (43/44/45, interdit en suppression), puis
`focusPosition` (34/35/36/37). `fixedList` **filtre destructivement** la liste que
verra le dialogue — il ne designe pas directement l'entree chargee.

### 1.4 `funcStat` — appele une fois, apres le choix

`funcStat(cbResult, statGet, statSet)` (`:1694`), apres que l'entree a ete choisie
et son `PARAM.SFO` lu. `statGet` est **entierement rempli avant l'appel** ; le titre
peut refuser en ecrivant 1 (`:1697-1707` → `CELL_OK`) ou une valeur negative
(→ CBRESULT). En `OK_NEXT`, le runtime lit `statSet->setParam` (metadonnees de la
sauvegarde) et `statSet->reCreateMode` ; pour un LOAD, `setParam` nul est tolere
tant que l'entree n'est pas « nouvelle » (sinon erreur 50).

### 1.5 `funcFile` — boucle pilotee par le titre

`funcFile(cbResult, fileGet, fileSet)` (`:1911-1950`), une operation par appel.
Avant chaque appel : `fileSet` remis a zero, `fileGet->reserved` a zero,
`cbResult` a zero sauf `userdata`. Le titre decrit une operation
(READ 0 / WRITE 1 / DELETE 2 / WRITE_NOTRUNC 3), un type de fichier
(0 securise, 1 normal, 2..5 ICON0/ICON1/PIC1/SND0), un nom, offset, taille,
buffer. Le runtime ecrit `fileGet->excSize` (octets reellement transferes) en
retour. Fin de boucle : `OK_LAST` ou `OK_LAST_NOCONFIRM`. Un code entre −5 et −1
rend `CELL_SAVEDATA_ERROR_CBRESULT` avec cette valeur ; hors de cette plage → PARAM 22.
Pour un LOAD, le titre n'envoie que des READ et rien n'est ecrit sur le disque
(pas de commit : `has_modified` reste faux).

### 1.6 Ce qui est ecrit dans `listGet` / `listSet`

`listGet` (`CellSaveDataListGet`, 0x4C) — c'est le runtime qui l'ecrit, le titre
le lit :
- `dirNum` (0x00) : **total** des correspondances, meme celles qui ne tiennent pas
  dans le buffer (`:853-859`, `++` avant le test de `dirListMax`) ;
- `dirListNum` (0x04) : nombre d'entrees effectivement ecrites (≤ `dirListMax`) ;
- `dirList` (0x08) : **force** sur `setBuf->buf` (`:819`) — le pointeur fourni par
  le titre dans sa propre structure n'est pas utilise ;
- `reserved[64]` (0x0C) : zero (`:820`).

Le buffer du titre (`setBuf->buf`) recoit des `CellSaveDataDirList` de 0x30 :
`dirName[32]` a 0x00 (= `SAVEDATA_DIRECTORY` du PARAM.SFO, pas le nom de dossier
sur disque), `listParam[8]` a 0x20, `reserved[8]` a 0x28. Il est **remis a zero sur
`bufSize` des que la premiere correspondance est trouvee** (`:853-857`) — pas du
tout quand il n'y en a aucune.

`listSet` (`CellSaveDataListSet`, 0x18) : le runtime n'ecrit que
`focusPosition` (0x00). Tout le reste (focusDirName 0x04, fixedListNum 0x08,
fixedList 0x0C, newData 0x10, reserved 0x14) appartient au titre.

---

## 2. Aucune sauvegarde : ce que fait exactement la reference

1. `listGet->dirNum = 0`, `dirListNum = 0`, `dirList = setBuf->buf`, `reserved` a
   zero (`:817-820`). **Le buffer du titre n'est pas vide** (la remise a zero est
   conditionnee a la premiere correspondance, `:853-857`).
2. `focusPosition` force a `LISTHEAD (1)`, `cbResult` a zero, puis **`funcList` est
   appele une fois** avec ces valeurs (`:963-970`). Le titre voit donc `dirNum = 0`
   et peut repondre « pas de donnees ».
3. Si `funcList` rend 0 : la reference ouvre le dialogue de liste
   (`:1266-1273`). Sans dialogue disponible — le cas headless — `selected = -2` et
   l'appel rend **`CELL_CANCEL` (1)** (`:1282-1285`). Aucun `funcStat`, aucun
   `funcFile`, aucun `funcDone`, disque intact.
   Avec dialogue et une liste vide : la seule ligne est « nouvelle sauvegarde »
   et seulement si le titre a pose `listSet->newData` ; pour un LOAD elle n'est pas
   une cible chargeable, donc l'utilisateur annule.
4. Si `funcList` rend 1 ou 2 : `CELL_OK` immediat (`:976-981`), toujours sans
   `funcStat` ni `funcFile`.
5. Si `funcList` rend une erreur : `CELL_SAVEDATA_ERROR_CBRESULT`, avec la boite
   d'erreur selon `errDialog`.

**`CELL_SAVEDATA_ERROR_NODATA` (0x8002b40b) n'apparait nulle part dans ce chemin.**
Dans tout le module elle ne sort que de `cellSaveDataGetListItem` (`:2340`,
« sauvegarde absente ») et, dans la structure done d'une suppression, pour dire
qu'un repertoire avait deja disparu (`:1246`). Un LIST_LOAD qui rend NODATA
apprend donc au titre « il y a des donnees mais elles sont illisibles », pas
« l'utilisateur a annule » : c'est exactement l'ecart D1 de
`docs/conformite/audit/ui-policy-review.md:143`.

Ce que dit la fiche de scan (`savedata-variants.json`, entree
`cellSaveDataListLoad2`, champ `headless_default`) : « un chargement sans interface
ne doit pas repondre NODATA […] RPCS3 sans dialogue de liste met selected = -2 et
rend CELL_CANCEL (1) apres avoir appele funcList ; […] Si dirNum=0, aucune
sauvegarde n'existe : CELL_CANCEL, car il n'y a rien a valider. »

---

## 3. Une sauvegarde existe : sequence complete, tailles, champs

### 3.1 Sequence

1. **Enumeration** (`:842-935`) : repertoires de `/dev_hdd0/home/<user>/savedata/`,
   nom de dossier valide, prefixe(s) de `dirNamePrefix` separes par `|`, PARAM.SFO
   lisible, `SAVEDATA_DIRECTORY` valide (sinon l'entree est ignoree, `:872-899`).
   Pour un LOAD **un prefixe vide veut dire « tout lister »** (`:821-826`) ; l'etoile
   n'est speciale que pour LIST_DELETE (`:832-836`). Taille = somme des fichiers
   non systeme, dates du repertoire, vignette ICON0.PNG lue.
2. **Tri** (`:937-985`) : `sortType` 0 = mtime, 1 = sous-titre ; egalite departagee
   par l'autre critere ; `sortOrder` 0 = descendant, 1 = ascendant.
3. **Remplissage de `listGet` + `dirList`** (`:848-993`), buffer vide a la premiere
   correspondance seulement.
4. **`funcList`** une fois, `focusPosition = LISTHEAD` (`:963-970`).
   `OK_NEXT` poursuit ; 1/2 rend `CELL_OK` ; erreur → CBRESULT.
5. **Validation de `listSet`** (`:990-1145`) : `fixedListNum`/`fixedList`/`newData`/
   `focusPosition`, erreurs 34 a 46. Le `fixedList` filtre la liste ; `focusPosition`
   place le curseur (`LISTHEAD` = tete, `LATEST` = mtime max, `OLDEST` = min,
   `NEWDATA` = 0 ou fin selon `iconPosition`).
6. **Dialogue de liste** bloquant (`:1260-1290`) : index ≥ 0 = entree, −1 = nouvelle
   sauvegarde (exige `newData`), −2 = annulation → `CELL_CANCEL`.
7. **Confirmation YES/NO** (`:1300-1330`) : un NON ramene au dialogue (le curseur se
   replace sur l'entree choisie) ; un echec d'ouverture du dialogue rend INTERNAL.
8. **`dirName` retenu** = celui de `newData` si index −1, sinon celui de l'entree ;
   nom invalide → `CELL_SAVEDATA_ERROR_BROKEN` (`:1523-1527`).
9. **`funcStat`** (`:1550-1707`), `statGet` rempli depuis le disque.
10. **Boucle `funcFile`** (`:1911`) jusqu'a `OK_LAST`.
11. **Pas de commit** (rien n'a ete modifie), **pas de `funcDone`**, retour `CELL_OK`.

### 3.2 Tailles exactes (arithmetique sur `cellSaveData.h:161-327`)

| structure | taille | verification |
| --- | --- | --- |
| `CellSaveDataSetList` | 0x10 | 4+4+4+4 |
| `CellSaveDataSetBuf` | 0x28 | 4+4+24+4+4 |
| `CellSaveDataDirList` | **0x30** | `CHECK_SIZE(...,48)` en `cellSaveData.cpp:637` |
| `CellSaveDataListGet` | **0x4C** | 4+4+4+64 — **et non 0x58** |
| `CellSaveDataListSet` | 0x18 | 6 x 4 |
| `CellSaveDataCBResult` | 0x14 | 5 x 4, `userdata` a 0x10 |
| `CellSaveDataDirStat` | **0x38** | 3 x 8 + 32 |
| `CellSaveDataSystemFileParam` | **0x610** | 128+128+1024+4+4+8+256 |
| `CellSaveDataStatGet` | **0x6A8** | voir offsets ci-dessous |
| `CellSaveDataFileStat` | **0x38** | `CHECK_SIZE(...,56)` en `cellSaveData.cpp:646` |
| `CellSaveDataFileGet` | 0x44 | 4 + 64 |
| `CellSaveDataDoneGet` | 0x6C | 4+32+4+4+64 |

`CellSaveDataStatGet` (0x6A8) : `hddFreeSizeKB` 0x000, `isNewData` 0x004,
`dir` 0x008 (`atime` 0x008, `mtime` 0x010, `ctime` 0x018, `dirName[32]` 0x020),
`getParam` 0x040, `bind` 0x650, `sizeKB` 0x654, `sysSizeKB` 0x658,
`fileNum` 0x65C, `fileListNum` 0x660, `fileList` 0x664, `reserved[64]` 0x668.

`CellSaveDataSystemFileParam` (0x610) : `title[128]` 0x000, `subTitle[128]` 0x080,
`detail[1024]` 0x100, `attribute` 0x500, `parental_level` 0x504,
`listParam[8]` 0x508, `reserved[256]` 0x510.

`CellSaveDataFileStat` (0x38) : `fileType` 0x00, `reserved1[4]` 0x04, `size` 0x08,
`atime` 0x10, `mtime` 0x18, `ctime` 0x20, `fileName[13]` 0x28, `reserved2[3]` 0x35.

### 3.3 Ou chaque champ est ecrit (`:1560-1700`)

- `hddFreeSizeKB` = **40\*1024\*1024 − 256** (`:1569`) — constante, jamais le disque.
- `isNewData` = 1 si le `PARAM.SFO` est vide/absent (`:1570`).
- `dir.atime/mtime/ctime` = dates du repertoire, `dir.dirName` = nom retenu.
- `getParam` = `PARENTAL_LEVEL`, `ATTRIBUTE`, `TITLE`, `SUB_TITLE`, `DETAIL`,
  `SAVEDATA_LIST_PARAM` lus dans le PSF (`:1573-1580`) ; `reserved` a zero.
- `bind` = 0, `fileNum` = 0, `fileList` **force** sur `setBuf->buf`,
  `fileListNum` = 0, `reserved` a zero (`:1582-1586`).
- Si l'entree n'est pas nouvelle, le buffer est **encore** vide sur `bufSize`
  (`:1588-1592`) — c'est le meme buffer qui servait a la liste de repertoires.
- Puis les fichiers sont enumeres : `fileNum` compte **tous** les fichiers,
  `fileListNum` seulement ceux qui tiennent sous `fileListMax` ; la taille ajoutee
  est arrondie **par fichier** a 1024 (`align`), pas sommee puis arrondie.
- `sysSizeKB` = 35 constant ; `sizeKB` = octets/1024 + 35, et **0 si nouvelle**
  (une creation) (`:1681-1682`).

---

## 4. Notre code aujourd'hui

### 4.1 Le stub, ligne par ligne

`runtime/src/hle/cellSysutil.cpp:595-597` :

| ligne | ce qui se passe |
| --- | --- |
| 595 | `HLE_FUNC(cellSysutil, cellSaveDataListLoad2) {` — l'import est **enregistre**, donc il « repond » et ne tombe pas sur le handler generique |
| 596 | rend la constante `0x8002b40b` (`ERR_NODATA`) sans lire un seul argument |
| 597 | `}` — aucun log, aucun `setList`/`setBuf` lu, aucun `listGet`, aucun callback |

Consequences mesurees/deduites : `funcList` ne voit jamais `dirNum` ; le titre ne
peut pas distinguer « aucune donnee » de « annule » ; l'ecran « Continuer » n'a
rien a afficher et le jeu revient au menu. C'est le constat de
`docs/conformite/audit/couverture-finale.md:222` et de
`docs/conformite/audit/ui-policy-review.md:143` (D1), et la fiche de scan le classe
« chemin le plus important a corriger ».

A noter : le corps est dans `cellSysutil.cpp` alors que toute la machinerie
savedata vit dans `cellSaveData.cpp`. C'est le meme import decrit a deux endroits.
L'import est `cellSysutil` NID `1DFBFDD6`, present chez gta, lego et ssx
(`/tmp/opencode/fiches/ui-politique-audit.md`, table des imports). L'audit cite
`cellSysutil.cpp:586-588` : la ligne a bouge depuis, le corps est bien a 595-597.

### 4.2 Ce qui existe deja et ferait le travail

| element | ou | etat |
| --- | --- | --- |
| `enumerate_saves` (nom valide, PSF lisible, `SAVEDATA_DIRECTORY` valide, prefixe, tri) | `cellSaveData.cpp:331-374` | complet, partage par LIST_DELETE/LIST_SAVE |
| `count_listing` (dirNum total / dirListNum ecrits / clear_buffer) | `savedata_hle.h:170-175` | complet |
| `effective_prefixes`, `name_matches`, `split_prefixes` | `savedata_hle.h:112-140` | complet ; prefixe vide = tout |
| `fill_stat` (`statGet` complet : freeKB, isNew, dir, param, fileList triee arrondie par fichier, sizeKB, sysSizeKB) | `cellSaveData.cpp:203-283` | complet a deux champs pres (voir 4.3) |
| `run_op` : `funcStat` (`:438`), refus 1/negatif (`:449-465`), boucle `funcFile` (`:543-547`), `call_done` (`:586`) | `cellSaveData.cpp:411-588` | fonctionne ; sert deja les LOAD (`UserAutoLoad`) |
| `list_save_load_op` : enumeration, remplissage `listGet` + `dirList`, `funcList` une fois, choix `fixedList` sinon plus recent, sinon CANCEL, puis `run_op` | `cellSaveData.cpp:1100-1195` | **c'est le corps manquant** ; utilise par `ListSave2` et `UserListSave` |
| `cellSaveDataUserListLoad` | `cellSaveData.cpp:1330-1345` | **appelle deja `list_save_load_op` avec `save=false`** — la variante LOAD existe, seul le nom d'import change |
| `report_cbresult` (errDialog → boite d'erreur) | `cellSaveData.cpp:626-640` | existe, non appele par `list_save_load_op` |
| `newest_usable`, `ui_policy_from` | `savedata_hle.h:278-296` | existe, utilise par ListSave2/ListDelete |

Autrement dit : **le travail est deja ecrit a 90 %** ; il manque le cablage de
l'import et les corrections de champ/ordre listees ci-dessous dans le corps commun.

### 4.3 Ce qui manque, precisement

1. **Le handler** : `cellSaveDataListLoad2` doit exister dans `cellSaveData.cpp`
   (8 args, `a32(ctx,1..5)` = setList/setBuf/funcList/funcStat/funcFile,
   `a32(ctx,7)` = userdata, `a32(ctx,0) > 1` → PARAM) et le corps de
   `cellSysutil.cpp:595-597` doit **disparaitre**, pas cohabiter : `hle::Reg`
   enregistre `module::nom` dans une map, deux enregistrements de la meme cle
   laissent gagner le dernier construit — l'ordre d'init statique entre unites de
   compilation n'est pas specifie. C'est le motif que l'arbre documente deja
   (`cellSaveData.cpp:983-999`, deux `Reg` pour `cellSaveDataDelete2`).
2. **`errDialog = 1`** : `list_save_load_op` construit l'`Op` avec `0`
   (`cellSaveData.cpp:1187`). La reference force ALWAYS pour `ListLoad2`/`ListSave2`
   (`:2402`, `:2411`) et laisse `0` pour `UserListLoad` (`:2555`). Sans ce `1`, un
   echec de callback reste silencieux — c'est l'objet de `report_cbresult`, jamais
   appele par ce chemin.
3. **`focusPosition`** : `:1148` ecrit `0` (`DIRNAME`). Pour un load c'est `1`
   (`LISTHEAD`). Un titre qui relit ce champ peut croire qu'on lui demande de
   designer par nom et dereferencer un `focusDirName` qu'il n'a pas pose.
4. **`funcFile` facultatif** : `:1106` et `run_op:430` exigent un pointeur non nul
   et rendent PARAM. La reference accepte `funcFile = null` quand les drapeaux
   valent 2 : `funcStat` est appele, la boucle fichier est simplement sautee, et
   l'appel rend `CELL_OK`.
5. **`NODATA` dans `run_op`** : `:467-471` rend NODATA apres `funcStat` quand
   `!save && !exists`. Le chemin LIST_LOAD de la reference n'a pas ce code : si
   l'entree n'existe pas, `funcStat` la marque nouvelle et le titre decidera
   (erreur 50 seulement s'il ne fournit pas `setParam`). Pour ListLoad2 le cas ne
   devrait pas se produire (on ne choisit qu'une entree enumeree), mais laisser
   NODATA la rend possible des que `PS3BASE_SAVEDATA_PICK` ou un fixedList nomme
   autre chose.
6. **`hddFreeSizeKB`** : `:205` ecrit `40*1024*1024` ; la reference ecrit
   `40*1024*1024 - 256` (`:1569`). Le chemin done, lui, ecrit bien −256
   (`savedata_hle.h`, `DoneGet`) : les deux moities du module divergent.
7. **`parental_level`** : `fill_param` (`:155-163`) ecrit title/subTitle/detail/
   attribute/listParam et **pas** `parental_level` (0x504). Seul
   `cellSaveDataGetListItem` l'ecrit (`:962-963`). Un titre qui lit
   `statGet->getParam.parental_level` recoit donc 0 au lieu du PSF.
8. **BUSY / re-entrance** : `g_lock` est un `std::mutex` bloquant (`:77`), pris
   pour tout l'appel. La reference prend le verrou savedata en `try_to_lock` et rend
   `CELL_SAVEDATA_ERROR_BUSY (0x8002b408)` (`:756-771`), et prend `hle_locks_t` en
   `try_to_lock` en re-planifiant le PPU (`cpu_flag::again`). Un titre dont le
   callback rappelle une fonction savedata se bloquerait chez nous. A noter :
   `cellSaveDataGetListItem` ne prend pas `g_lock`, donc l'appeler depuis `funcList`
   ne bloque pas — c'est deja le chemin normal d'un ecran de liste.
9. **Constante fausse** : `LIST_GET_SIZE = 0x58` (`savedata_hle.h:63`) alors que la
   structure fait 0x4C. La constante n'est utilisee nulle part, mais un implementeur
   qui s'en sert pour `range_mapped` ou pour dimensionner un tampon se trompe de
   12 octets. `list_auto_load_op:699` remplit d'ailleurs `0x60` octets a cet
   emplacement — sans consequence (c'est du scratch), mais cela entretient l'erreur.
10. **Arguments non verifies** : `list_save_load_op` ne controle ni
    `dirListMax*48 <= bufSize` (7), ni `setBuf->reserved` (10), ni la validite des
    prefixes (16/17), ni `version` (le handler de ListSave2 verifie `> 1` seulement).
    Le comportement reste sur, mais un titre fautif obtient `CELL_OK` la ou la
    console rend PARAM.
11. **`userdata` propage** : la reference ecrit `result->userdata` **une fois**
    (`:809`) et, a chaque callback, ne remet a zero que les 16 octets qui precedent
    `userdata` (`:967`, `:1684`, `:1917`). Un titre qui ecrit une nouvelle valeur
    dans `cbResult->userdata` la voit donc dans le callback suivant. Notre code
    reecrit `op.userdata` avant chaque callback (`:435-436`, `:544-545`) : la valeur
    du titre est perdue.
12. **Etiquette de journal** : le log de `list_save_load_op` dit
    `cellSaveDataListSave2` en dur (`:1153`) meme quand `save=false`. Sur un
    « Continuer » qui charge, le journal attribue donc la lecture a l'import
    d'ecriture — le contraire de ce que la politique exige (« journaliser le
    service, l'entree et la raison »).
13. **Confirmation** : la reference ouvre une boite YES/NO avant de charger
    (`:1300-1330`). Notre `msgdialog` est asynchrone (il programme la reponse et
    rend la main : `runtime/src/hle/msgdialog.cpp:156-200`), il ne peut donc pas
    servir de confirmation bloquante a l'interieur de l'appel. Le chemin actuel
    charge directement, ce qui equivaut a la politique B (« valider ») mais
    **sans la ligne de journal `confirm=yes`** que la decision demande.

---

## 5. Politique d'interface : l'ecran « Continuer » sans fenetre

`docs/conformite/decisions/ui-systeme.md` decide **B par defaut** : « repondre
comme un utilisateur qui valide l'option par defaut ». Pour une liste de
sauvegardes : l'entree **la plus recente** (mtime le plus grand, egalite departagee
par le nom) ; **liste vide → « nouvelle sauvegarde »**. Chaque choix automatique
doit etre journalise avec le service, l'entree et la raison (`newest`,
`empty->new`, `confirm=yes`). L'option A (`CELL_CANCEL`, la reponse de la reference
sans dialogue) reste disponible par `PS3BASE_UI=cancel`. L'option C
(`PS3BASE_SAVEDATA_PICK=<nom>`) est prevue par la decision mais **n'est pas
implementee** (`getenv` absent du runtime : seuls `PS3BASE_UI`,
`PS3BASE_SAVEDATA_DELETE`, `PS3BASE_SAVEDATA_DELETE_ONLY`, `PS3BASE_OSK_TEXT`,
`PS3BASE_SAVEDATA_TRACE`, `PS3BASE_SAVEDATA_STACK` existent).

Pour l'ecran « Continuer », la decision se traduit ainsi :
- `dirNum > 0` et le titre n'a rien preselectionne → charger **la plus recente
  entree lisible** (`has_sfo` vrai ; une entree dont le PSF est illisible est
  ecartee et le journal doit le dire) ;
- `dirNum = 0` → **`CELL_CANCEL (1)`**, parce qu'il n'y a rien a valider. C'est la
  precision que `savedata-variants.json` ajoute a la decision : « nouvelle
  sauvegarde » n'est pas une cible de LOAD, donc pas de repli « nouveau » ici ;
- `PS3BASE_UI=cancel` → `CELL_CANCEL` dans tous les cas.

Ce que le code fait deja pour `ListSave2` (`cellSaveData.cpp:1158-1194`), et qui est
directement reutilisable pour `ListLoad2` :
- `fixedList` du titre d'abord (si nom valide), sinon politique : `newest_usable`
  → log `UI default -> newest '<nom>' (mtime <n>)` (`:1173-1178`) ;
- `PS3BASE_UI=cancel` → `CELL_CANCEL (1)` immediat (`:1169-1185`) ;
- rien de selectionnable → `CELL_CANCEL (1)` avec un log qui nomme la raison
  (`newData` non implemente) (`:1181-1185`) ;
- sinon `run_op` : `funcStat` → `funcFile` → retour 0, log final
  `list <save|load> '<nom>' -> 0x...` (`:1187-1194`).

Le parametre `save` de `list_save_load_op` etant deja lu jusqu'a `run_op`, la
variante LOAD suit exactement ce chemin (c'est ce que fait `UserListLoad`) — d'ou
le constat de la section 4 : la politique est ecrite une fois, a la couture, et
`ListLoad2` n'a qu'a s'y brancher.

---

## 6. Cinq pieges

### 6.1 Les tailles de structure

`CellSaveDataListGet` fait **0x4C**, pas 0x58 : 4 + 4 + 4 + 64. Le chiffre 0x58
traine dans `savedata_hle.h:63` ; le commentaire de disposition de
`cellSaveData.cpp:677-682` donne les champs justes (4+4+4+64), ce qui rend l'erreur
d'autant plus facile a ne pas voir a la relecture. `dirList` est a 0x08, pas
a 0x0C (pas de champ `focus` dans cette structure : `focusPosition` est dans
`listSet`). `CellSaveDataDirList` fait 0x30 et son `listParam` est a 0x20, pas a
0x08. `CellSaveDataDirStat` fait **0x38** — le `dirName` est a 0x18 dans la
structure (0x20 en absolu dans `statGet`, qui commence a 0x08), ce qui se confond
facilement avec la fin des trois dates. `CellSaveDataSystemFileParam` fait 0x610,
`detail` 1024 octets a 0x100, `attribute` a 0x500 et `listParam` a 0x508 : ecrire
`listParam` a 0x504 ecrase `parental_level`.

### 6.2 L'ordre des callbacks

`funcList` (une fois, avant tout dialogue) → `funcStat` (une fois, apres le choix)
→ `funcFile` (N fois, jusqu'a `OK_LAST`). **`funcDone` n'est jamais appele** : il
n'est pas dans la signature de ListLoad2 et n'existe que pour les suppressions.
Notre `run_op` appelle `call_done` sur tous ses chemins de sortie (`:452`, `:469`,
`:586`) : c'est inoffensif seulement parce que l'`Op` de `list_save_load_op` laisse
`func_done` a zero (`:1187`). Implementer ListLoad2 en reutilisant un `Op` qui
porte un `funcDone` (comme la boucle de `cellSaveDataListDelete`) livrerait une
structure done a un callback qui n'existe pas — ou deux fois, sur le chemin
« erreur puis retour ». Inversement, ne pas oublier `funcStat` : la reference
l'appelle meme quand il n'y a rien a lire, et c'est ce que `list_auto_load_op`
documente comme la cause du SIGSEGV de LEGO (`cellSaveData.cpp:767-776`).

### 6.3 `listGet.num` et `focus`

`dirNum` est le **total** des correspondances, y compris celles qui ne tiennent pas
dans le buffer ; `dirListNum` est le nombre **ecrit**. Beaucoup de titres lisent
`dirNum` pour savoir s'il existe une sauvegarde et `dirListNum` pour boucler : les
confondre fait afficher une liste incomplete comme si c'etait tout, ou fait croire
a une sauvegarde qui n'est pas dans le buffer (`cellSaveData.cpp:853-885`).
`dirList` doit etre **force** sur `setBuf->buf` : laisser le pointeur du titre (que
`listGet` ne contient d'ailleurs pas en entree, il est ecrit par le runtime) mene a
ecrire dans une zone non allouee. Cote focus, `focusPosition` est ecrit par le
runtime (`LISTHEAD` pour un load) puis **relu** apres `funcList` : ecrire 0
(`DIRNAME`) sans `focusDirName` est une combinaison que la reference refuse
(erreur 35) ; notre code l'ecrit et ne verifie pas.

### 6.4 Un champ ecrit avant un echec

Le buffer du titre et `listGet` sont remplis **avant** `funcList` : si `funcList`
rend une erreur (ou si la validation de `listSet` echoue ensuite, erreurs 34-46),
le titre a deja son buffer ecrase et `listGet` rempli. De meme `statGet` est
complet avant `funcStat`, et le buffer est **re-vide sur `bufSize`** juste avant
cet appel quand `dirNum != 0` (`:1497-1501`) — donc la liste de repertoires que le
titre venait de lire disparait au profit de la liste de fichiers. Ce n'est pas un
bug a corriger : c'est ce que la console fait, et un implementeur qui « protege »
le buffer du titre (en ecrivant dans une copie) casse le contrat. Le corollaire
pratique : ne jamais relire `dirList` apres `funcStat`.

### 6.5 Un callback appele deux fois

Trois formes observees dans l'arbre :
- **deux corps pour un import** : `cellSysutil.cpp:595` et un futur corps dans
  `cellSaveData.cpp` s'enregistrent tous les deux sous `cellSysutil::cellSaveDataListLoad2` ;
  la map garde le dernier construit, donc le comportement depend de l'ordre
  d'initialisation des unités de compilation. Deplacer, ne pas dupliquer.
- **la boucle de confirmation** : chez la reference, un NON reaffiche le dialogue
  de liste (`continue` dans `while (funcList)`), mais **`funcList` n'est pas
  rappele** — c'est le dialogue qui recommence, pas le callback. Un implementeur
  qui modelise « annule → on redemande au titre » livrera `funcList` deux fois et
  le titre, qui a deja Pose `fixedList`/`newData` dans sa structure, la verra
  modifiee sous lui.
- **le retry sur `NODATA`** : rendre NODATA pour « annule » (le stub actuel) fait
  que les titres qui bouclent sur l'echec rappellent `cellSaveDataListLoad2` — et
  donc `funcList` — a chaque frame. C'est le meme mecanisme que le `AutoLoad2` de
  Red Dead Redemption decrit a `cellSaveData.cpp:423-436`, qui rendait NODATA avant
  d'entrer dans le callback du titre et bouclait sans fin.

---

## Annexe — table des references

| sujet | reference |
| --- | --- |
| signature et delegation | `cellSaveData.cpp:2405-2411` |
| validation des arguments | `:479-714` |
| `listGet` initialise | `:817-820` |
| prefixe vide = tout (LOAD) | `:821-826` |
| enumeration / PSF / tri | `:842-993`, `:937-985` |
| `funcList` (focus, ordre, retours) | `:963-990` |
| dialogue de liste, −2 = CANCEL | `:1260-1290` |
| confirmation YES/NO | `:1300-1330` |
| `dirName` invalide = BROKEN | `:1523-1527` |
| `statGet` rempli, `funcStat` | `:1550-1707` |
| `funcFile` | `:1911-1950`, `:2212-2290` |
| `funcDone` = suppressions seulement | `:1206-1258` |
| NODATA (GetListItem) | `:2340` |
| NODATA (done de suppression) | `:1246` |
| `hddFreeSizeKB` = 40Mo−256 | `:1569` |
| tailles verifiees | `:637`, `:646` ; `cellSaveData.h:161-327` |
| notre stub | `runtime/src/hle/cellSysutil.cpp:595-597` |
| notre chemin LIST complet | `runtime/src/hle/cellSaveData.cpp:1100-1195` |
| notre `UserListLoad` (LOAD deja cable) | `cellSaveData.cpp:1330-1345` |
| notre `run_op` (`funcStat`, fichiers, NODATA) | `cellSaveData.cpp:411-588` |
| notre `fill_stat` | `cellSaveData.cpp:203-283` |
| notre `enumerate_saves` | `cellSaveData.cpp:331-374` |
| `LIST_GET_SIZE` faux | `runtime/src/hle/savedata_hle.h:63` |
| politique | `docs/conformite/decisions/ui-systeme.md` |
| constat D1 | `docs/conformite/audit/ui-policy-review.md:143` |
| fiche de scan (sequence, headless) | `docs/conformite/scan/savedata-variants.json`, entree `cellSaveDataListLoad2` |
| imports par titre | `docs/conformite/00-inventaire.md:209` (gta, lego, ssx) |
