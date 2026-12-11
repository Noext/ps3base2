# Revue : `cellSaveDataUserListSave` / `cellSaveDataUserListLoad` (fcffa3d1)

Rôle auditeur : **aucun code modifié, aucun build, aucun test lancé**. Tout ce qui
suit vient de la lecture de l'arbre au `HEAD` = `23e9da3a` (branche `hle-conformite`),
du commit `fcffa3d1` (`git show`), et de la source RPCS3 de référence.

Fiche de contrôle : `docs/conformite/scan/savedata-variants-impl.md`.

Fichiers lus : `runtime/src/hle/cellSaveData.cpp`, `runtime/src/hle/savedata_hle.h`,
`runtime/include/runtime/memory.h`, `runtime/src/vfs.cpp`, `tests/listsave2.cpp`,
`tests/savedata_arity.cpp`, et
`/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSaveData.cpp` + `cellSaveData.h`.

> Note de méthode : le lien `refs/` de cette arborescence pointe sur
> `/root/Dev/ps3base/refs`, qui **n'existe pas** (`ls` : no such file). Les
> citations RPCS3 ci-dessous viennent de `/root/Dev/ps3/refs/rpcs3/…`, dont les
> numéros de ligne correspondent exactement à ceux que cite la fiche
> (`:2542`, `:2550`…), donc c'est bien la même copie.
>
> Une seconde copie existe en `/tmp/rpcs3src/rpcs3/` (autre révision : les
> numéros y sont décalés de +26, `cellSaveDataUserListSave` à `:2568`,
> `base_dir` à `:834`). Les deux donnent la **même** signature pour les deux
> fonctions auditées — pas d'`errDialog`, `setList` en 3e argument — et le même
> `%08u`. Les verdicts ci-dessous ne dépendent donc pas de la copie lue ;
> seuls les numéros de ligne cités sont ceux de `refs/`, comme la fiche.

## Tableau

| # | Point | Verdict | Ligne(s) | Correctif en une phrase |
|---|-------|---------|----------|-------------------------|
| 1 | Arité et registres des deux handlers | **FAUX** | `cellSaveData.cpp:1181` et `:1191` | Lire `a32(ctx,2)`..`a32(ctx,6)` pour `setList`/`setBuf`/`funcList`/`funcStat`/`funcFile` : le décalage d'un cran vient d'un argument `errDialog` **inventé**, qui n'existe pas dans `cellSaveDataUserListSave`/`UserListLoad` (RPCS3 `:2542`, `:2550`) et ne concerne que les familles voisines : `UserAuto*` (9 arguments, `errDialog` en 5e position, `:2574`, `:2582`) et `UserListAuto*` (10 arguments, `errDialog` en 3e, `:2590`, `:2598`). |
| 2 | `userdata` = moitié basse du doubleword à `sp+0x70` | **VERIFIE** | `:1178-1179`, `:1188-1189` | Aucun : `vm::read64(sp+0x70) & 0xffffffff` = `sp+0x74`, `read64` est bien big-endian (`memory.h:107`) ; la valeur arrive à `cbResult+0x10` pour `funcList` (`:1119`), `funcStat` (`:436`) et `funcFile` (`:545`). |
| 3a | Format de la racine : `<uid>` sur 8 chiffres décimaux | **VERIFIE** | `:169-172`, `:1180`, `:1190` | Aucun : `%08u` est exactement le `fmt::format("/dev_hdd0/home/%08u/savedata/", …)` de RPCS3 `:802-803` ; le runtime crée et utilise déjà `home/00000001` (`vfs.cpp:90`, `cellSysutil.cpp:159`, `sceNpTrophy.cpp:71`). |
| 3b | `userId == 0` | **VERIFIE** (effet) | `:171` | Aucun pour le comportement, mais remplacer le `1u` en dur par la même source que `save_root()` (`:165`) : `0` doit signifier « compte courant » (RPCS3 `:802`), pas « le compte 1 ». |
| 3c | `userId != 0` absent du disque / hors bornes | **FAUX** | `:1176-1182`, `:1186-1192` | Rendre `ERR_NOUSER` **avant tout callback** quand `userId && !is_dir(root)` et `ERR_PARAM` (91) quand `userId > 99999999` : `ERR_NOUSER` existe déjà et n'est utilisé nulle part (`savedata_hle.h:40`). |
| 4 | `save` vs `load` dans le helper | **FAUX** | `:1156` | Passer `save` au lieu de `true` : en l'état `UserListLoad` emprunte la branche d'écriture de `run_op` (`:474-481`) et ne lit jamais rien. |
| 4b | `READ` d'un fichier absent : `FAILURE`, pas `NODATA` | **FAUX** (hérité de `ListSave2`) | `:289` | Rendre `ERR_FAILURE` (`0x8002b407`) sur `fopen` raté en `OP_READ`, comme RPCS3 `:2091`. |
| 5 | Le test couvre-t-il le chemin LOAD ? | **FAUX** | `tests/listsave2.cpp:246-257` | Écrire un fichier de données, faire renvoyer `OP_READ` par `funcFile` et comparer les octets lus : les trois `CHECK` actuels sont satisfaits par un handler qui *écrit*. |

## Détail

### 1. Le décalage d'un cran est réel, et il n'est pas celui que la fiche décrivait

RPCS3, source de référence du projet (`AGENTS.md`, « an implemented syscall answers
what the console answers ») :

```c
// cellSaveData.cpp:2542
cellSaveDataUserListSave(ppu, u32 version, u32 userId, PSetList setList, PSetBuf setBuf,
                         PFuncList funcList, PFuncStat funcStat, PFuncFile funcFile,
                         u32 container, vm::ptr<void> userdata)
```

Donc, `ppu` exclu : `version` r3, `userId` r4, `setList` **r5** (`a32 2`), `setBuf`
r6 (`a32 3`), `funcList` r7 (`a32 4`), `funcStat` r8 (`a32 5`), `funcFile` r9
(`a32 6`), `container` r10 (`a32 7`), `userdata` 9e argument de pile à `sp+0x70`.
La fiche (§1, tableau) dit exactement cela ; la question posée (« `setList` en r7
= `a32 4` ») est donc elle aussi inexacte : **r7 est `funcList`**.

Le code livré :

```c
// :1176-1182, commentaire : "version, userId, errDialog, setList, setBuf, ..."
list_save_load_op(ctx, root, a32(ctx, 3), a32(ctx, 4), a32(ctx, 5),
                  a32(ctx, 6), a32(ctx, 7), userdata, true)
```

| argument | RPCS3 | code | registre lu en trop |
|---|---|---|---|
| `setList` | r5 / `a32 2` | r6 / `a32 3` | r6 = `setBuf` |
| `setBuf` | r6 / `a32 3` | r7 / `a32 4` | r7 = `funcList` |
| `funcList` | r7 / `a32 4` | r8 / `a32 5` | r8 = `funcStat` |
| `funcStat` | r8 / `a32 5` | r9 / `a32 6` | r9 = `funcFile` |
| `funcFile` | r9 / `a32 6` | **r10 / `a32 7`** | r10 = `container` |

`cellSaveDataUserListLoad` (`:1186-1192`) a la même forme, et le commentaire
`:1172-1175` annonce « NINE arguments » tout en insérant `errDialog` en 3e
position : c'est la disposition d'une **autre** fonction du fichier.
`cellSaveDataUserListAutoLoad` (`:805-828`), qui a bien `errDialog` en 3e et
`container` en 9e, lit `a32(3)`..`a32(7)` puis `sp+0x70` et `sp+0x78` : dix
arguments. Le nouveau handler a hérité du décalage sans hériter de l'argument
manquant. Côté `UserAuto*`, `errDialog` est en 5e position et la fonction a
**neuf** arguments (RPCS3 `:2574`, `:2582`) — même arité que `UserListSave`,
même `sp+0x70`, registres différents. C'est exactement ce qui rend l'erreur
invisible sur les deux contrôles que le test fait (arité, slot de pile) et
visible sur tous les autres.

Effet sur un appel réel : `funcFile` reçu = `container`. Comme RPCS3 ne lit
jamais `container` (`:478`, paramètre `u32 /*container*/`) et que les titres
passent `0`, `list_save_load_op` rend `ERR_PARAM` à `:1075` — **le handler répond
PARAM à tout appel réel**. Si un titre passait un `container` non nul, la
validation passe et c'est `funcStat` qui est appelé à la place de `funcList`
(garbage dans `setList`/`setBuf`), c'est-à-dire un chemin de rappel faux.

### 2. `userdata` : la seule chose que le commit a correctement reprise

`read64` est `__builtin_bswap64` (`runtime/include/runtime/memory.h:107`) : sur
un slot big-endian `0xBBBBBBBB_AAAAAAAA`, `read64(sp+0x70) & 0xffffffff` rend
`0xAAAAAAAA`, soit l'octet à `sp+0x74`. C'est la forme prescrite par la fiche
§1.1 et par `docs/PORTING.md:97`, et c'est la même que celle des deux autres
handlers à argument de pile (`UserAutoSave` `:862-863` à `sp+0x70`,
`UserListAutoLoad` `:818`/`:827` à `sp+0x70` puis `sp+0x78` pour une fonction à
dix arguments). Point cohérent dans tout le fichier.

Réserve : la lecture a lieu **avant** le contrôle de `version` et avant le
`NOUSER` ; sans conséquence aujourd'hui (le pointeur de pile est toujours mappé),
mais elle survivra à la correction du point 1 et doit rester à `sp+0x70` parce
que `UserListSave` a bien 9 arguments — ne pas la déplacer en même temps que les
registres.

### 3. La racine

- **Format** : `%08u` décimal, pas hexadécimal, pas 4 chiffres. Concordance
  vérifiée sur trois sources internes (`vfs.cpp:90` crée
  `home/00000001/savedata`, `cellSysutil.cpp:159` lit
  `home/00000001/localusername`, `sceNpTrophy.cpp:71` `kUser = "00000001"`) et
  sur RPCS3 `:802`. **VERIFIE.**
- **`userId == 0`** : `user_dir(0)` rend `"00000001"`, qui est le compte courant
  de ce runtime ; RPCS3 utilise `Emu.GetUsrId()` (`u32`, défaut 1) et
  **n'exécute pas** le test d'existence dans ce cas (`if (userId && …)`, `:804`).
  L'effet est donc fidèle. **VERIFIE**, avec la réserve que la constante `1u` est
  une seconde copie de `save_root()` (`:165`) : si le compte courant devient
  configurable, les deux divergent silencieusement.
- **`userId != 0`** : aucun contrôle. `vfs::host_path` mappe le chemin même s'il
  n'existe pas (`vfs.cpp:117-131` ne crée rien), `enumerate_saves` rend une liste
  vide, `funcList` **est appelé** avec `dirNum = 0`, la politique par défaut ne
  choisit rien et le handler rend `1` (`:1149-1153`). La console rend
  `0x8002b409` `NOUSER` **avant le premier callback** (RPCS3 `:804-807`), et
  `0x8002b404` PARAM 91 pour `userId > 99999999` (`:707-712`). **FAUX**, deux
  codes de retour manquants, dont la constante déjà définie
  (`savedata_hle.h:40`) et jamais utilisée.

### 4. `save` est un paramètre mort

`grep -n "save"` dans le helper : la variable n'apparaît qu'à la signature
(`:1071`) et dans le log (`:1159`). La ligne qui construit l'opération écrit un
littéral :

```c
// :1156
Op op{ctx, dir_name, root + "/" + dir_name, set_buf, func_stat, func_file, userdata, true, 0};
```

Conséquence en cascade, dans l'ordre du fichier :

1. `run_op` prend la branche d'écriture (`:474-481`) : `create_directories`,
   `write_param` si `setParam` est fourni, et refus `ERR_PARAM` si l'entrée est
   nouvelle et `setParam` nul (`:475`) ;
2. le chemin « load sans données » (`:467-471`) est inatteignable depuis
   `UserListLoad` ;
3. `trace_state = trace_files && !op.save` (`:542`) reste faux, donc le dump
   d'état de chargement (`:549-566`) ne s'affiche jamais pour ce handler.

`save` n'a donc qu'un seul usage : le message de log (`:1159`). `err_dialog`
à `0` est **correct** pour ces deux variantes par coïncidence (RPCS3 passe
`errDialog = 0` en `:2547` / `:2555`), pas parce que le paramètre a été modélisé.

Deux écarts hérités de `ListSave2`, que la fiche §5 liste et que ce commit
n'essaie pas de corriger :

- `READ` d'un fichier absent → `ERR_NODATA` (`:289`) au lieu de
  `CELL_SAVEDATA_ERROR_FAILURE` (RPCS3 `:2091`) ;
- `funcFile` est exigé (`:1075`) alors qu'il est facultatif pour toutes ces
  variantes (drapeau 6, RPCS3 `:700`), et il n'y a pas d'étape de commit
  équivalente à `save_entry.commit`.

### 5. Le test ne peut pas voir quatre des cinq défauts

`tests/listsave2.cpp` :

- **bloc 4** (`:224-244`) appelle le handler avec `a2 = 0` en remplissage et
  `setList` en `a3`. C'est **la forme fausse** : le `0` occupe la place de
  l'`errDialog` inventé. Le test est donc construit sur le code, pas sur la
  fiche, et il verrouille le décalage. `savedata_arity.cpp` ne couvre pas ces
  deux handlers (seuls `UserAutoSave` et `UserListAutoLoad`, `:176`, `:197`).
- **bloc 5** (`:246-257`) est le bloc « LOAD ». Trois `CHECK` :
  `rc == 0`, `userdata == 0xAAAAAAAA`, `g_file_calls >= 0`. Le troisième est une
  tautologie (le compteur vient d'être remis à zéro `:251`), et les deux autres
  sont satisfaits par un handler qui écrit : ce bloc **écrit** `PARAM.SFO` dans
  `home/00000002/savedata/TEST00002-SAVE1` (via `:474-480`) et ne lit aucun
  octet. Aucun fichier de données n'est créé, aucun `OP_READ` n'est demandé par
  le `funcFile` de test (`:74-78` rend `OK_LAST` sans rien faire), aucun contenu
  n'est comparé.
- Aucun test de `userId` : ni `0`, ni un compte absent (`NOUSER`), ni
  `100000000` (PARAM 91), ni la preuve que la sauvegarde a atterri dans
  `home/00000002` et pas dans `home/00000001`.
- Le seul contrôle de registre du fichier porte sur `ListSave2`
  (`:260`), pas sur les deux nouveaux noms.

## Écarts secondaires (vus en passant, non demandés)

| # | Point | Verdict | Ligne | Correctif |
|---|-------|---------|-------|-----------|
| A | Validation PARAM 12/13/15/17 (`sortType`, `sortOrder`, `dirNamePrefix`) | FAUX | `:1084-1090` | Lire sans valider : `check_list_args` (`savedata_hle.h:202`) existe et n'est appelé que par `ListDelete` (`:1243`) ; l'appeler ici, après y avoir ajouté 74/19/20/91 (fiche §4.1). |
| B | `container` (jamais lu par RPCS3, `:478`) | FAUX | `:1181`, `:1191` | Ne pas le lire : il est aujourd'hui pris pour `funcFile` (point 1) ; le contrôle `!func_file` de `:1075` le refuse dès qu'il vaut 0. |
| C | Logs | cosmétique | `:1122`, `:1145`, `:1151` | Trois messages nomment `cellSaveDataListSave2` en dur, y compris pour les variantes USER et pour un LOAD ; seul `:1159` est dynamique. |

## Les trois risques les plus sérieux

1. **Le handler répond `PARAM` à tout appel réel** (point 1) : `container` (r10,
   argument que RPCS3 n'utilise jamais et que les titres passent à `0`) est pris
   pour `funcFile`, donc `ERR_PARAM` à `:1075` avant le premier callback. Le test
   ne le voit pas parce qu'il a été écrit avec le même décalage.
2. **`UserListLoad` sauvegarde** (point 4) : `true` en dur à `:1156`. Un titre
   qui charge une sauvegarde la réécrit — c'est le pire des deux sens, parce que
   ça détruit la donnée au lieu de la manquer.
3. **Un compte absent est signalé `CELL_CANCEL` au lieu de `NOUSER`** (point 3c),
   et seulement **après** avoir appelé `funcList` ; un titre qui interprète
   l'annulation comme « l'utilisateur a refusé » ne retombe jamais sur « ce
   compte n'existe pas ».

## Ce que le test doit affirmer (minimum)

1. appeler `UserListSave` avec `setList` en `a2`, `setBuf` en `a3`, `funcList` en
   `a4`, `funcStat` en `a5`, `funcFile` en `a6`, `container = 0` en `a7` (la
   forme RPCS3) : le test actuel échoue sur cette forme, c'est la preuve du
   décalage ;
2. écrire un fichier de données dans l'entrée, faire renvoyer `OP_READ` par
   `funcFile` et comparer les octets reçus dans `fileGet->fileBuf` : un handler
   qui écrit ne peut pas passer ;
3. vérifier que `home/00000002/savedata` a reçu l'écriture et que
   `home/00000001` n'a rien reçu ;
4. `userId = 3` sans répertoire → `0x8002b409` **et** `g_list_calls == 0` ;
5. `userId = 100000000` → `0x8002b404` ; `userId = 0` → `CELL_OK` sur le compte
   courant.
