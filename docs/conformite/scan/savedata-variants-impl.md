# savedata : fiche d'implémentation des quatre variantes restantes

Portée : `cellSaveDataUserListSave`, `cellSaveDataUserListLoad`, `cellSaveDataFixedSave2`,
`cellSaveDataListAutoSave`.

Références de lecture. `.agents/worktrees/hle-conformite` étant le point de départ, les fichiers RPCS3
sont donnés en relatif à `refs/rpcs3/rpcs3/`.

| antécédent | ce qu'il établit | s'applique ici ? |
|---|---|---|
| `Emu/Cell/Modules/cellSaveData.cpp:2432-2611` | les quatre signatures, et les valeurs exactes passées à `savedata_op` | oui — la spécification |
| `Emu/Cell/Modules/cellSaveData.cpp:716-2288` (`savedata_op`) | séquence unique, dialogues, erreurs numérotées, minutages | oui — le corps à reproduire |
| `Emu/Cell/Modules/cellSaveData.h:89-166, 175-330` | `FixedSet`, `ListSet`, `CBResult`, enums focus/option/fileop | oui — offsets, pas de recopie de mémoire |
| `Emu/Cell/PPUThread.cpp:3248` + `PPUFunction.h:89,202` | `get_stack_arg = gpr[1]+0x30+8*(i-1)` ; le binder l'appelle avec le compte 0-based (9e → `sp+0x68`), marqué `TODO` | oui pour la formule, **non pour le binder** : la mesure ci-dessous tranche pour `0x70` |
| `out/ppu/mc_029.cpp:4201` | le titre écrit le 9e argument de `cellSaveDataUserAutoLoad` par `st64(r1+112, ...)` = `sp+0x70`, et le 8e dans `r10` | oui — l'arité mesurée, pas déduite |
| `runtime/src/ppu_runtime.cpp:788-794` | le stub d'import du disque fait `std r2, 0x28(r1)` : l'en-tête de cadre fait `0x30`, la zone d'arguments de pile commence après `0x6F` | oui |
| `docs/PORTING.md:97` | « `userdata` à `sp+0x70`, pas `sp+0x60` », slot de 8 octets, moitié basse à `slot+4` — un debug déjà payé | oui, à ne pas repayer |
| `refs/dod3-recomp/ps3recomp/libs/system/cellSaveData.h:283-310` | prototypes sans les `User*`, reconstruits à la main | **non** — ne pas en tirer une arité |
| `runtime/src/hle/cellSaveData.cpp:1056-1180` (branche `hle-conformite`) | `ListSave2` livrée et verte, `list_auto_load_op`, `run_op`, `enumerate_saves` | oui — la base d'accueil |
| `docs/conformite/scan/savedata-variants.json`, `savedata-listsave.json` | état, arités, séquences, `headless_default` déjà relevés | oui — **non répétés ici** |

Cette fiche ne reprend que ce qui décide d'une ligne de code : registres, offsets, embranchements,
valeurs de retour.

Les quatre sont enregistrées par RPCS3 sous le module **`cellSysutil`**, pas `cellSaveData`
(`REG_FUNC(cellSysutil, ...)` : 2800, 2804-2806, 2814) ; un enregistrement sous `cellSaveData`
laisse l'import non résolu. NIDs relevés dans `ref/nid_db.json` (à recouper avec la table
d'imports du titre au câblage) : `0F03CFB0` UserListSave, `39DD8425` UserListLoad, `2AAE9EF5`
FixedSave2, `4DD03A4E` ListAutoSave.

---

## 1. Signatures exactes, registres et pile

`a32(ctx, n)` = `gpr[3 + n]` (`runtime/src/hle/common.h:14`) : n est l'indice **0-based**, n = 0
est le 1er argument. Les registres d'argument entiers sont `r3`-`r10`, soit **huit** arguments
(`a32(ctx, 0..7)`). `r11` n'est pas un registre d'argument : `a32(ctx, 8)` lit autre chose.

| # | UserListSave | UserListLoad | FixedSave2 | ListAutoSave | où |
|---|---|---|---|---|---|
| 1 | `version` u32 | `version` u32 | `version` u32 | `version` u32 | `r3` |
| 2 | `userId` u32 | `userId` u32 | `setList` ptr | `errDialog` u32 | `r4` |
| 3 | `setList` ptr | `setList` ptr | `setBuf` ptr | `setList` ptr | `r5` |
| 4 | `setBuf` ptr | `setBuf` ptr | `funcFixed` ptr | `setBuf` ptr | `r6` |
| 5 | `funcList` ptr | `funcList` ptr | `funcStat` ptr | `funcFixed` ptr | `r7` |
| 6 | `funcStat` ptr | `funcStat` ptr | `funcFile` ptr | `funcStat` ptr | `r8` |
| 7 | `funcFile` ptr | `funcFile` ptr | `container` u32 | `funcFile` ptr | `r9` |
| 8 | `container` u32 | `container` u32 | `userdata` ptr | `container` u32 | `r10` |
| 9 | `userdata` ptr | `userdata` ptr | — | `userdata` ptr | **pile `sp+0x70`** |

Arité de référence : `cellSaveData.cpp:2542` (UserListSave), `:2550` (UserListLoad),
`:2432` (FixedSave2), `:2504` (ListAutoSave). `container` n'est jamais lu par RPCS3 (paramètre
nommé `/*container*/` dans `savedata_check_args:478`).

Conséquence directe, et c'est le piège :

- **9 arguments** (les deux `User*` et `ListAutoSave`) : les huit premiers sont dans `r3`-`r10`,
  le 9e (`userdata`) est sur la pile à `sp+0x70`.
- **8 arguments** (`FixedSave2`, et `ListSave2` déjà livrée) : **rien sur la pile**,
  `userdata` est le 8e argument, donc `r10` = `a32(ctx, 7)`.

### 1.1 Pourquoi `0x70`, et pourquoi le slot se lit à `+4`

Le cadre PPU a un en-tête de `0x30` octets ; la zone de sauvegarde des huit registres d'argument
occupe `sp+0x30`..`sp+0x6F`, et le premier argument de pile commence à `sp+0x70`. Deux preuves
internes, pas une mémoire :

- le stub d'import du disque sauvegarde le TOC de l'appelant par `std r2, 0x28(r1)`
  (`runtime/src/ppu_runtime.cpp:788-794`) : l'en-tête fait bien `0x30` et s'arrête au TOC ;
- le code levé du titre écrit le 9e argument de `cellSaveDataUserAutoLoad` par
  `st64(r1 + 112, gpr[30])` = `sp+0x70` (`out/ppu/mc_029.cpp:4201`, cité aussi en
  `runtime/src/hle/cellSaveData.cpp:842-847`).

RPCS3 ne peut pas servir de preuve sur ce point : `PPUFunction.h:89` appelle
`get_stack_arg(g_count)` avec `g_count == 8` pour le 9e argument, ce qui donne `sp+0x68` — le slot
de sauvegarde de `r10` — et cette ligne porte un `TODO`. La formule de `PPUThread.cpp:3248` est en
1-based (`0x30 + 8*(9-1) = 0x70`) ; c'est la mesure du titre qui tranche, et elle dit `0x70`.

Le slot est un **doubleword big-endian**, la valeur 32 bits est justifiée à droite : la moitié
utile est à `slot+4`. Lire correctement :

```c
const uint32_t userdata = static_cast<uint32_t>(vm::read64(sp + 0x70) & 0xffffffffull);
/* équivalent : vm::read32(sp + 0x74) */
```

`vm::read32(sp + 0x70)` rend la moitié **haute**, c'est-à-dire 0 : la valeur passe inaperçue
tant que le jeu passe `userdata = 0`, et fausse dès qu'il ne le passe pas.

### 1.2 Les handlers existants portent déjà cette erreur, quatre fois

Relevé dans `runtime/src/hle/cellSaveData.cpp` de la branche `hle-conformite`. La colonne
« correct » est la position déduite de l'arité RPCS3, pas une préférence :

| handler | ligne | arité | code actuel | correct |
|---|---|---|---|---|
| `cellSaveDataListSave2` | 1063 | 8 | `read32(sp+0x70)`, `container` jamais lu | `userdata = a32(ctx,7)`, `container = a32(ctx,6)` |
| `cellSaveDataListDelete` | 1170 | 6 | `read32(sp+0x70)` | `userdata = a32(ctx,5)` |
| `cellSaveDataUserAutoSave` | 850 | 9 | `read32(sp+0x70)` (moitié **haute**) | `read64(sp+0x70) & 0xffffffff` |
| `cellSaveDataUserListAutoLoad` | 789-817 | 10 | `container = a32(ctx,8)` (= `r11`), `userdata = read64(sp+0x70)` | `container = read64(sp+0x70)`, `userdata = read64(sp+0x78)` |

Les deux moitiés du piège sont illustrées : lire un argument de registre sur la pile
(ListSave2, ListDelete) et lire un argument de pile dans la mauvaise moitié du slot
(UserAutoSave). Aucune n'échoue visiblement quand le jeu passe `0`. Le seul handler juste est
`cellSaveDataUserAutoLoad` (981), à prendre comme modèle.

`tests/listsave2.cpp` ne peut pas voir le défaut de `ListSave2` : `call()` ne remplit que
`gpr[3]`..`gpr[9]`, donc aucun contrôle ne passe de `userdata`. Le test des quatre doit remplir
`gpr[10]` pour les fonctions à 8 arguments et écrire un vrai slot (valeur dans la moitié basse)
pour celles à 9 et 10.

---

## 2. Écarts avec `cellSaveDataListSave2`

| axe | ListSave2 | UserListSave / UserListLoad | FixedSave2 | ListAutoSave |
|---|---|---|---|---|
| `userId` | absent | **2e argument**, choisit la racine | absent | absent |
| callback d'entrée | `funcList` (dialogue de liste) | `funcList` | **`funcFixed`** | **`funcFixed`** |
| `errDialog` | forcé `ALWAYS` (1) | forcé **`NONE` (0)** | forcé `ALWAYS` (1) | **fourni par l'appelant**, validé `> 2` → PARAM 5 |
| `unk_op_flags` | 2 | **6** | 2 | 2 |
| dialogues | liste + confirmation | liste + confirmation | confirmation seule si `option == NONE` | **aucun** |
| `fixedList` / `newData` | appliqués | appliqués | **ignorés** | **ignorés** |
| `funcDone` | non | non | non | non |

« Absence de dialogue » ne vaut que pour `ListAutoSave` : les deux `User*` gardent le dialogue de
liste **et** la confirmation, `FixedSave2` garde la confirmation seule (et seulement si
`option == NONE`). C'est le seul point où il serait tentant de généraliser à tort.

Les paramètres qui changent la ligne d'appel (`savedata_op`) sont donc exactement, dans
l'ordre de la signature de `savedata_op:716` : `operation`, `errDialog`, `unk_op_flags`,
`userId`, plus `funcFixed` à la place de `funcList`. Le corps ne change pas.

### 2.1 La racine du `userId`

`cellSaveData.cpp:802-807` :

```c
const std::string base_dir = vfs::get(fmt::format(
    "/dev_hdd0/home/%08u/savedata/", userId ? userId : Emu.GetUsrId()));
if (userId && !fs::is_dir(base_dir))
    return CELL_SAVEDATA_ERROR_NOUSER;
```

- `userId == 0` = `CELL_SYSUTIL_USERID_CURRENT` (`cellUserInfo.h:36`) : compte courant, **aucun
  contrôle d'existence** (la condition est `if (userId && ...)`).
- `userId != 0` : racine `/dev_hdd0/home/<userId sur 8 chiffres>/savedata/`, et le contrôle porte
  sur **le répertoire `savedata/` lui-même**, pas sur `home/` — donc `NOUSER` (0x8002b409) même
  si `home/<id>/` existe sans `savedata/`. Le retour a lieu **avant** tout callback.
- `userId > 99999999` (`CELL_SYSUTIL_USERID_MAX`, `cellUserInfo.h:37`) : PARAM 91, contrôlé en
  `savedata_check_args:707-712`, donc avant `NOUSER`.

Dans ce runtime, `save_root()` (`runtime/src/hle/cellSaveData.cpp:165`) code en dur
`/dev_hdd0/home/00000001/savedata`. Il faut la doubler d'une variante paramétrée
(`save_root(uint32_t user)`), et faire passer la racine à `enumerate_saves`, `run_op` et
`list_auto_load_op` — tous prennent déjà un `root` ou un `op.dir` en paramètre.

### 2.2 Ce que `0x6` veut dire

`unk_op_flags` n'est lu qu'en deux points : `savedata_check_args:692` et `:700`,
`!(unk_op_flags & 0x2)` conditionne l'exigence de `funcStat` puis de `funcFile`. Partout ailleurs
le drapeau vaut `2` ou `6`, donc le bit
`0x2` est toujours posé et la vérification « `funcFile` obligatoire » (erreur 18) **ne se
déclenche jamais** pour aucune des variantes enregistrées. Le bit `0x4` n'est interprété nulle
part. Ne pas lui donner de sens.

---

## 3. La sélection quand `funcFixed` est utilisé

### 3.1 `CellSaveDataFixedSet` (`cellSaveData.h:222-227`)

| offset | champ | type |
|---|---|---|
| `0x0` | `dirName` | `char*` |
| `0x4` | `newIcon` | `CellSaveDataNewDataIcon*` |
| `0x8` | `option` | `u32` |

Taille 12 octets. `newIcon` n'est jamais affiché (TODO RPCS3 en `1440`), ne pas le lire.

### 3.2 Séquence exacte de la branche `funcFixed` (`1359-1490`)

1. `1361` : 250 µs de sommeil.
2. `1363` : `result` remis à zéro **jusqu'à `offsetof(userdata)`** (le `userdata` du jeu
   persiste), puis `funcFixed(ppu, result, listGet, fixedSet)` — `listGet` est rempli avant, avec
   l'énumération complète.
3. `1368-1378` : `result != OK_NEXT` → `OK_LAST` (1) seul est accepté et rend `CELL_OK` sans rien
   écrire ; `OK_LAST_NOCONFIRM` (2) **n'est pas valide ici** et tombe dans
   `display_callback_result_error_message`, donc PARAM « 22 » ; les codes négatifs -1..-5
   rendent `CBRESULT` (0x8002b401) via le dialogue d'erreur si `errDialog != NONE`.
4. `1381-1399` : validation de `fixedSet->dirName` dans cet ordre — pointeur nul → **PARAM 26** ;
   `sysutil_check_name_string` = -1 → **PARAM 27** ; = -2 → **PARAM 28**.
5. `1403-1411` : `selected` = indice de l'entrée dont `dirName` (le `SAVEDATA_DIRECTORY` du
   PARAM.SFO, pas le nom de répertoire sur disque) est **égal** à `fixedSet->dirName` ; sinon
   `selected` reste `-1`, ce qui signifie **création**. Un `fixedSet->dirName` qui ne correspond
   qu'au nom de répertoire sur disque, alors que le SFO en déclare un autre, ne matche donc pas :
   RPCS3 crée une entrée sous ce nom (`save_entry.escaped = vfs::escape(dirStr)`).
6. `1414-1470` : `option` (voir 3.3).
7. `1471-1475` : `selected == -1` → `save_entry.dirName = fixedSet->dirName` (le nom imposé), et
   c'est ce nom qui part dans `statGet->dir.dirName`, `PARAM.SFO` et le répertoire.
8. `1523` : `is_valid_dir_name(save_entry.dirName)` faux → **BROKEN (0x8002b406)**. Après les
   contrôles 26/27/28 ce cas ne devrait plus arriver, mais c'est le filet de sécurité.

Pour `ListAutoSave`, la même branche s'exécute sans aucun dialogue (3.3, `option == NONE`).

### 3.3 `funcFixed->option` : le seul point qui décide d'un dialogue

| `option` | opération `FIXED_SAVE` (FixedSave2) | opération `LIST_AUTO_SAVE` (ListAutoSave) |
|---|---|---|
| `NONE` (0) | YESNO (`CELL_SAVEDATA_OVERWRITE` ou `CELL_SAVEDATA_SAVE_CONFIRMATION` si `selected == -1`) ; NO/ESCAPE → **CELL_CANCEL**, pas de retour à une liste | **30 ms de sommeil, aucun dialogue** (`1418-1422`) |
| `NOCONFIRM` (1) | 30 ms, aucun dialogue | 30 ms, aucun dialogue |
| autre | **PARAM 81** | **PARAM 81** |

Le test `operation != FIXED_SAVE && != FIXED_LOAD && != FIXED_DELETE` en `1418` est le seul
endroit où les trois opérations `FIXED_*` se distinguent : c'est ce qui rend `ListAutoSave`
silencieuse sur console alors que `FixedSave2` demande confirmation.

### 3.4 `dirName` vide : ce qu'il faut faire, et ce qu'il ne faut pas faire

- `fixedSet->dirName == nullptr` → **PARAM 26**, et rien d'autre. Ce n'est pas « choisis pour
  moi ».
- pointeur non nul, chaîne vide ou caractère interdit → 27/28 (`sysutil_check_name_string` :
  longueur 1..31, `A-Z 0-9 - _`, pas de `_` initial).
- chaîne valide absente de l'énumération → **création** : `isNewData = 1` (PARAM.SFO absent,
  `1562`), `statSet->setParam` attendu, écriture, commit. Ce n'est ni NODATA ni CANCEL.
- **ne jamais** appliquer la politique de `ListSave2` (« la plus récente ») : elle appartient au
  chemin `funcList`, où elle remplace le curseur du dialogue. Ici le jeu a nommé la cible ;
  substituer une autre entrée écrirait dans une sauvegarde que le jeu n'a pas demandée.

### 3.5 Ce que la branche `funcFixed` ne fait pas

`fixedListNum`/`fixedList` et `newData` sont validés et appliqués **à l'intérieur de
`if (funcList)`** (`987-1120`). Pour `FixedSave2` et `ListAutoSave`, `funcList` est nul : ces
champs sont **ignorés** (pas de filtrage, pas de validation 34..46). De même,
`listSet->focusPosition` n'est forcé qu'en `965`, dans le bloc `funcList` : pour les deux
`funcFixed`, la position de focus n'est ni imposée ni lue.

---

## 4. Codes de retour attendus

### 4.1 Arguments (PARAM = 0x8002b404, numéro dans le log)

Communs aux quatre, dans l'ordre de RPCS3 : `version > 1` → 1 ; `errDialog > 2` (ListAutoSave
seule) → 5 ; `setList` nul → 11 ; `sortType > 1` → 12 ; `sortOrder > 1` → 13 ;
`dirNamePrefix` nul → 15 ; préfixe non terminé, ou vide avec `sdk_ver > 0x3FFFFF` → 17 ;
`setBuf` nul → 74 ; `dirListMax > 2048` → 8 ; `dirListMax*48 > bufSize` → 7 ;
`fileListMax*56 > bufSize` → 7 ; `bufSize` non nul sans `buf` → 6 ; `reserved` non nuls → 10 ;
`funcList` nul (User*) → 18 ; `funcFixed` nul (FixedSave2, ListAutoSave) → 19 ;
`userId > 99999999` (User*) → 91.

À l'usage, pas à la validation : `funcStat` nul → 20 (`1551`), `fixedSet->dirName` nul/invalide →
26/27/28, `option` inconnu → 81, `setParam` nul sur une entrée nouvelle (PARAM.SFO absent,
`1774`) ou avec `reCreateMode == YES|YES_RESET_OWNER` (`1797`) → 50, `setParam->attribute > 1` →
57, `parental_level > 11` → 58, `listParam` hors `A-Z 0-9 - _` → 76/77, `reCreateMode` inconnu →
48.

`check_list_args` (`savedata_hle.h:202`) ne couvre que 1/11/12/13/15/17/8/7/6/18/9 : il faut y
ajouter **74, 19, 20 et 91** (et le 5 de `errDialog` pour ListAutoSave), sinon les quatre
accepteront des appels que la console refuse.

### 4.2 Cycle de vie

| situation | retour |
|---|---|
| verrou HLE ou mutex `savedata_manager` déjà pris | `BUSY` 0x8002b408 (`767`) |
| `userId != 0` et `.../savedata/` absent, **avant tout callback** | `NOUSER` 0x8002b409 (User* seulement) |
| `funcList`/`funcFixed` rend `OK_LAST` (1) | `CELL_OK` 0, rien n'est écrit |
| `funcList` rend `OK_LAST_NOCONFIRM` (2) | `CELL_OK` 0 (accepté pour `funcList`, refusé pour `funcFixed`/`funcStat`) |
| `funcStat` rend `OK_LAST` (1) | `CELL_OK` 0 |
| `funcFile` rend `OK_LAST`/`OK_LAST_NOCONFIRM` | `CELL_OK` 0 après commit |
| refus YESNO, ou annulation du dialogue de liste | `CELL_CANCEL` 1 |
| résultat de callback -1..-5 (NOSPACE/FAILURE/BROKEN/NODATA/INVALID) | `CBRESULT` 0x8002b401, sans dialogue si `errDialog == NONE` (User*) |
| autre code de callback (dont 2 sur `funcFixed`/`funcStat`) | `PARAM` 0x8002b404, « 22 » |
| `dirName` final invalide | `BROKEN` 0x8002b406 |
| `open_msg_dialog` échoue (RPCS3 sans UI) | `INTERNAL` 0x8002b403 (artefact, voir 4.3) |
| `READ` d'un fichier absent | `FAILURE` 0x8002b407 (`2091`), **pas** NODATA |

**`NODATA` (0x8002b40b) ne sort d'aucun de ces quatre chemins.** Il n'apparaît que dans
`cellSaveDataGetListItem` quand le répertoire demandé n'existe pas (`2331`). Rendre NODATA depuis
une opération de liste est le défaut que la fiche `savedata-listsave.json` reproche déjà à
`cellSaveDataListLoad2`.

### 4.3 Sans interface : ce que la console rend

La console n'a pas d'état « pas d'interface » : son état par défaut est celui du dialogue, donc
du curseur. Un runtime sans interface doit reproduire **le choix par défaut**, pas l'annulation.

| fonction | dialogue console | défaut fidèle | retour |
|---|---|---|---|
| UserListSave | liste, curseur `LISTHEAD` imposé avant `funcList` (le jeu peut le changer) | écrase l'entrée désignée par `focusPosition` ; `NEWDATA` → crée `newData->dirName` ; liste vide sans `newData` → rien à valider | `CELL_OK` après écriture, sinon `CELL_CANCEL` |
| UserListLoad | idem | charge l'entrée désignée ; `dirNum == 0` → rien | `CELL_OK` après lecture, sinon `CELL_CANCEL` |
| FixedSave2 | YESNO seulement si `option == NONE` | OUI : écrase ou crée `fixedSet->dirName`, puis commit | `CELL_OK` ; `NOCONFIRM` = même chemin sans dialogue |
| ListAutoSave | **aucun** | identique avec ou sans UI | `CELL_OK` |

Deux pièges de lecture, à ne pas confondre avec la réponse console :

- RPCS3 lui-même, privé de boîte de message, fait échouer `open_msg_dialog` et rend `INTERNAL`
  (0x8002b403) sur `FixedSave2` + `option == NONE` : c'est l'absence d'UI de RPCS3, pas la
  console. `NOCONFIRM` et `ListAutoSave` ne peuvent pas produire cet échec.
- `cellSaveDataListSave2` en `hle-conformite` rend `CELL_CANCEL` quand il n'y a ni sélection ni
  sauvegarde utilisable. C'est la bonne réponse **faute de politique**, mais elle reste un refus :
  ne pas la recopier dans `ListAutoSave`, où la cible est nommée et où un `CELL_CANCEL` serait un
  mensonge.

### 4.4 Minutages (à respecter seulement si un test les observe)

500 µs à l'entrée (`786`) ; 250 µs avant `funcFixed` (`1361`) ; 30 ms dans les deux branches
`option` (`1420`, `1463`) ; 250 µs avant `funcStat` (`1537`) ; 2 ms par tour de `funcFile`
(`1913`). Plancher de 200 ms (80 ms si création) **seulement** pour `operation <= AUTO_LOAD`
(0/1), donc **pas** pour `ListAutoSave` (2) ni pour `FixedSave2` (6) (`1690`). Retour différé de
`operation <= AUTO_LOAD` : `630 ms + 550 ms si modifié + 50 ms/fichier + 280 ms/fichier sécurisé` ;
sinon `100 ms`, ou `500 ms` si des données ont été modifiées (`1930-1940`, appliqué en `2288`).
`ListAutoSave` montre l'indicateur d'autosave si `statSet->indicator` est fourni (opération `<= 3`,
`1862`).

---

## 5. Réutilisation dans ce runtime : ce qui existe, ce qui manque

À partager avec `ListSave2`, sans dupliquer (`enumerate_saves` a déjà été extraite pour cela) :

| besoin | existant | à faire |
|---|---|---|
| énumération + tri | `enumerate_saves` (323) | passer la racine en paramètre (déjà le cas) |
| `dirNum`/`dirListNum`/vidage du buffer | `savedata::count_listing` | — |
| validation d'arguments | `savedata::check_list_args` | ajouter 74/19/20/91/5 (4.1) |
| livraison `funcList`/`funcFixed` + `listGet` | `list_auto_load_op` (676) et `ListSave2` (1094-1120) | extraire le bloc commun, `funcList` et `funcFixed` ne diffèrent que par le 3e argument et le callback |
| stat/fichiers/commit | `run_op` (403) | voir les trois écarts ci-dessous |
| racine par utilisateur | `save_root()` (165), code en dur | `save_root(uint32_t user)` |

Trois écarts de `run_op` que les quatre variantes vont exposer :

1. `run_op` exige `func_file` mappé (PARAM) alors que `funcFile` est **facultatif partout**
   (2.2) : boucle vide, aucun commit, `CELL_OK`.
2. `file_op` rend `NODATA` sur un `READ` dont le fichier manque ; RPCS3 rend `FAILURE`
   (0x8002b407, `2091`).
3. `run_op` réécrit `CBResult.userdata` à chaque callback ; RPCS3 l'affecte **une fois** (`809`)
   et ne remet à zéro que jusqu'à `offsetof(userdata)` (`967`, `1363`, `1684`, `1917`), donc une
   valeur modifiée par le jeu persiste d'un callback au suivant.

Une différence d'énumération héritée, à ne pas découvrir en debug : quand `PARAM.SFO` est
illisible, RPCS3 a déjà incrémenté `dirNum` **et** `dirListNum` avant de `break` (`862-877`),
alors que `enumerate_saves` ignore l'entrée : `dirNum` peut donc être plus grand que le nombre de
lignes réellement remplies dans `dirList`.

---

## 6. Points de vigilance

1. **Huit arguments tiennent dans `r3`-`r10`** : pour `FixedSave2` (et `ListSave2`), `userdata` est
   `a32(ctx, 7)` et `container` `a32(ctx, 6)` — seul le 9e argument (`User*`, `ListAutoSave`) est
   à `sp+0x70`, et sa moitié utile est à `sp+0x74` (`read64 & 0xffffffff`), jamais `read32(sp+0x70)`.
2. **`fixedSet->dirName` absent n'est pas « choisis une entrée »** : pointeur nul → PARAM 26,
   chaîne invalide → 27/28, nom valide absent de la liste → création (`isNewData = 1`) ; ne jamais
   y substituer la sauvegarde la plus récente, politique du chemin `funcList`.
3. **Un seul corps** : les quatre ne diffèrent de `ListSave2` que par `operation`, `errDialog`,
   `unk_op_flags`, `userId` et `funcList`↔`funcFixed` ; les partager plutôt que recopier, et
   corriger au passage les quatre handlers de §1.2 (`ListSave2`, `ListDelete`, `UserAutoSave`,
   `UserListAutoLoad`), qui lisent tous un argument au mauvais endroit.
4. **Sans interface, la console ne décide que le curseur** : `LISTHEAD` pour `User*`, OUI pour
   `FixedSave2`+`NONE`, rien du tout pour `ListAutoSave` ; rendre `CELL_OK` seulement après une
   écriture ou une lecture réelle, sinon `CELL_CANCEL` (1) — et jamais `NODATA`.
5. **`funcFile` facultatif et erreurs différées** : erreur 18/20 jamais levées à la validation
   (drapeau 2/6), 20 à l'usage, 50 à l'usage aussi (entrée nouvelle ou `RECREATE_YES` sans
   `setParam`), `READ` manquant → `FAILURE` (0x8002b407), `userdata` affecté une seule fois.
