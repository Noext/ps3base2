# Fiche d'implémentation — `cellGameDeleteGameData` et `cellGameGetDiscContentInfoUpdatePath`

Rôle : lecteur (clean room). Aucun code copié, aucun build, aucune modification du dépôt.
Référence : `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellGame.cpp` (lecture seule), constantes
`refs/rpcs3/rpcs3/Emu/Cell/Modules/cellGame.h`.
Dépôt observé : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite` @ `0a180fb6`.

---

## Verdict en tête

| Fonction | État dans ce runtime | Verdict |
|---|---|---|
| `cellGameDeleteGameData` (`B367C6E3`, lego) | handler présent, **refus nommé** `0x80010003` (`runtime/src/hle/cellGame.cpp:524-529`) | **implémentable maintenant**, sauf les manques X1–X5 ci-dessous. La logique de décision est entièrement connue et testable sans GPU. |
| `cellGameGetDiscContentInfoUpdatePath` (`2A8E6B92`, gta) | handler présent, écrit `""` et rend `CELL_OK` (`runtime/src/hle/cellGame.cpp:530-537`) | **implémentable maintenant** au sens « refus explicite ou chaîne vide documentée ». Écrire **le chemin de la console nécessite une mesure** : aucune source ne le donne dans `refs/` (§2.2). |

Ce qui **nécessite X** avant d'implémenter `DeleteGameData` honnêtement :

1. **X1 — la catégorie de boot** : `Permission` ne garde que `mode` ; le garde-fou « patch de boot » teste `Emu.GetCat() == "GD"`, pas `from_patch_dir` (§1.5).
2. **X2 — le nom du dossier de boot** : `Emu.GetDir()` n'a pas d'équivalent ; la valeur se déduit du `TITLE_ID` du SFO de patch (§1.5).
3. **X3 — un primitif de suppression qui rend compte** : il n'existe que `std::filesystem::remove_all` (ce que fait `cellSaveData.cpp:1579`), non atomique ; la référence renomme puis supprime (branche Windows de `VFS.cpp:1194-1240`), ce qui distingue « disparu pour l'invité » de « ramassé sur disque » (§1.7).
4. **X4 — un validateur de nom dans `cellgame`** : la règle existe déjà mais dans l'espace `savedata` (`savedata_hle.h:81`), qu'il ne faut pas importer ici (§1.3).
5. **X5 — borner `vfs::Psf::load`** : la fonction est précisément chargée de classer un SFO corrompu, et le parseur actuel lit les offsets du fichier sans les valider (`vfs.cpp:138-162`).

---

## 1. `cellGameDeleteGameData` — la référence

### 1.1 Signature et ABI

```
error_code cellGameDeleteGameData(vm::cptr<char> dirName)      // cellGame.cpp:1336
```

- Un seul argument, **entrée seule** : `r3 = dirName` (pointeur invité, tampon de **32 octets**,
  `CELL_GAME_DIRNAME_SIZE = 32`, `cellGame.h:55`).
- Retour dans `r3` : `int32_t`, codes `CellGameError` (`cellGame.h:15-30`).
- **Aucune sortie écrite.** Pas de structure de résultat, pas de taille, pas de callback. Le seul
  canal de retour est `r3` ; tout le reste de l'effet est sur le disque hôte et dans l'état de
  permission.

### 1.2 Ordre exact des contrôles

L'ordre est significatif : chaque test qui passe avant un autre décide du code que le titre reçoit.
Numéros = `cellGame.cpp`.

| # | Ligne | Condition | Résultat |
|---|---|---|---|
| 0 | 1338 | log `dirName=%s` | — (lecture de la chaîne **avant** toute validation : une chaîne non terminée est lue au-delà du tampon) |
| 1 | 1340-1343 | `!dirName` **ou** `sysutil_check_name_string(dirName, 1, 32) != 0` | `CELL_GAME_ERROR_PARAM` = **0x8002cb07** |
| 2 | 1345-1346 | `name = dirName` ; `dir = vfs::get("/dev_hdd0/game/" + name)` | — (si le montage est inconnu, `dir` est vide → §4.2) |
| 3 | 1348 | `perm = content_permission` | — |
| 4 | 1390 | `perm.init.init()` | succès ⇔ mutex **non initialisé** → branche A |
| 5 | 1392-1411 | échec de `init()` → `acquire_access_lock(perm.init)` | succès ⇔ mutex **initialisé** → branche B |
| 5a | 1399-1402 | branche B **et** `perm.dir == name && perm.can_create` | `CELL_GAME_ERROR_NOTSUPPORTED` = **0x8002cb21** |
| 5b | 1395-1404 | branche B sinon | `remove_gd()` |
| 5c | 1406-1410 | `access()` a échoué aussi | `continue` (boucle ; voir §1.6) |
| 6 | 1413-1415 | branche A : `err = remove_gd(); _init.cancel(); return err` | — |
| 7 | 1352-1358 | dans `remove_gd` : `Emu.GetCat() == "GD"` **et** `basename(trim_back(Emu.GetDir())) == vfs::escape(name)` | `NOTSUPPORTED` = **0x8002cb21** |
| 8 | 1360-1365 | `psf::load(dir + "/PARAM.SFO")` ; si `CATEGORY != "GD"` **et** `psf_error != stream` | `{NOTSUPPORTED, psf_error}` → **0x8002cb21** |
| 9 | 1367-1371 | `sfo.empty()` | `CELL_GAME_ERROR_NOTFOUND` = **0x8002cb04** |
| 10 | 1373-1376 | `TITLE_ID` présent et `!= Emu.GetTitleID()` | **log d'erreur seulement**, la suppression continue |
| 11 | 1379-1382 | `vfs::host::remove_all(dir, hdd0_root, &g_mp_sys_dev_hdd0, true)` faux | `{CELL_GAME_ERROR_ACCESS_ERROR, dir}` → **0x8002cb09** |
| 12 | 1384 | sinon | `CELL_OK` = 0 |

Deux points que la lecture rapide rate :

- Le test de nom (#1) est **le premier**, avant toute lecture d'état et avant tout accès disque.
  Un nom invalide sur une permission établie rend PARAM, jamais NOTSUPPORTED.
- `{valeur, argument}` n'est pas un code composite : `error_code` a un constructeur
  `(value, diagnostic)` (`ErrorCodes.h:12-48`) et l'argument ne part que dans le log. Le titre
  reçoit **0x8002cb21** seul, jamais `0x8002cb21 | psf_error`.

### 1.3 La validation du nom — `sysutil_check_name_string`

`refs/.../cellSysutil.cpp:452-509`, appelée ici avec `minlen = 1`, `maxlen = 32`.

Bornes effectives :

```
lastpos = (sdk_ver > 0x36FFFF) ? max(maxlen-1, 0) : maxlen      // :456-465
```

- **SDK récent** (`> 0x36FFFF`, la branche normale) : `lastpos = 31`.
  Longueurs acceptées : **1 à 31** caractères + NUL. Un nom de 32 caractères termine à
  `index == maxlen` avec `src[31] != 0` → refusé.
- **SDK ancien** : `lastpos = 32`. Un nom de 32 caractères est accepté si `src[32] == '\0'` —
  c'est-à-dire en lisant **un octet hors du tampon de 32** fourni par l'appelant. C'est un
  débordement de lecture dans la mémoire invitée, pas une convention à reproduire.

Caractères (`:469-505`) :

- `src[0] == '_'` → **-1** immédiatement (un nom ne peut pas commencer par souligné).
- Autorisés : `A-Z`, `0-9`, `-`, `_`. Tout le reste — **minuscules comprises**, `.`, `/`,
  espace, non-ASCII — → **-1**.
- Fin de chaîne : `minlen > index` (chaîne vide) ou (`index == maxlen` et `src[lastpos]`) → **-2**.

Codes de retour : `-1` (caractère invalide), `-2` (longueur invalide), `0` (valide).
**`cellGameDeleteGameData` ne teste que `!= 0`** : la distinction -1 / -2 est perdue, les deux
donnent PARAM. Ne pas inventer deux codes côté invité.

Conséquence pratique : un nom minuscule est refusé. Un titre qui construit son nom à partir
d'une chaîne de configuration en minuscules reçoit PARAM et ne supprime rien — comportement
correct, mais qui surprend en test.

### 1.4 Le PARAM.SFO et la condition sur `CATEGORY`

```
const auto [sfo, psf_error] = psf::load(dir + "/PARAM.SFO");                    // :1360
if (psf::get_string(sfo, "CATEGORY") != "GD" && psf_error != psf::error::stream) // :1362
    return {CELL_GAME_ERROR_NOTSUPPORTED, psf_error};                           // :1364
if (sfo.empty())                                                               // :1367
    return CELL_GAME_ERROR_NOTFOUND;                                           // :1370
```

`psf::error` a quatre valeurs (`Loader/PSF.h:42-48`) : `ok`, `stream`, `not_psf`, `corrupt` ;
`stream` est le seul « je n'ai pas pu ouvrir », les trois autres classent un fichier présent.
`get_string` rend `""` pour une clé absente **ou d'un type non-chaîne** (`PSF.cpp:383-393`).
`load` vérifie aussi `version == 0x101` (`PSF.cpp:206`) : un SFO dont la version diffère est
`not_psf`, donc NOTSUPPORTED — un cas facile à oublier en test.

Table de décision complète :

| État du fichier | `CATEGORY` | `psf_error` | Code rendu |
|---|---|---|---|
| absent ou non ouvrable (`ENOENT`, `ENOTDIR`, `EACCES`, chemin vide) | — | `stream` | **NOTFOUND 0x8002cb04** |
| présent, pas un PSF (magie, ou version ≠ 0x101) | — | `not_psf` | **NOTSUPPORTED 0x8002cb21** |
| présent, PSF tronqué / offsets faux | — | `corrupt` | **NOTSUPPORTED** |
| présent, valide | `GD` | `ok` | continue → suppression |
| présent, valide | autre valeur, ou clé absente, ou clé entière | `ok` | **NOTSUPPORTED** |

Donc : **NOTFOUND = « je n'ai pas pu ouvrir le SFO »**, pas « le dossier n'existe pas ».
Un répertoire existant mais vide (sans PARAM.SFO) rend **NOTFOUND et n'est pas supprimé**.
Symétriquement, un *fichier* nommé `<name>` rend NOTFOUND (`ENOTDIR`) et reste en place.

La vérification du `TITLE_ID` (#10) ne bloque rien : c'est un log d'erreur, puis la suppression
a lieu. Ne pas transformer ce log en refus : ce serait un écart non mesuré.

### 1.5 Le patch de boot qui ne peut pas se supprimer

```
boot_dir = fmt::trim_back_sv(Emu.GetDir(), fs::delim);                          // :1352
if (Emu.GetCat() == "GD" &&
    boot_dir.substr(boot_dir.find_last_of(fs::delim) + 1) == vfs::escape(name))  // :1354
    return CELL_GAME_ERROR_NOTSUPPORTED;
```

- `Emu.GetDir()` est le **répertoire de boot côté invité** : `"/dev_hdd0/game/<TITLE_ID>/"` pour
  un boot patch/HDD (`System.cpp:1710`, `:2673`), `"/dev_bdvd/PS3_GAME/"` pour un disque.
  `trim_back` enlève le séparateur final, `substr(find_last_of + 1)` prend le **dernier
  composant**.
- `Emu.GetCat()` est la **vraie** catégorie du SFO de boot (`m_cat`, `System.cpp:1752`).
  ⚠️ `cellGameBootCheck` utilise `Emu.GetFakeCat()` (`:786`), qui peut substituer `"HG"` à `"DG"`
  selon l'origine du boot (`System.cpp:4867-4881`). Les deux accesseurs ne sont pas
  interchangeables ; `DeleteGameData` consulte le vrai.
- `vfs::escape(name)` (`VFS.cpp:543+`) ne réécrit que NUL, les caractères « NTFS trash » et les
  points. Comme `name` est déjà validé en `[A-Z0-9-_]`, **l'échappement est l'identité** : le test
  se réduit à `dernier_composant == name`.

Effet : une application **bootée en game data (CATEGORY `GD`)** ne peut pas supprimer le
répertoire depuis lequel elle tourne. Sur console, le patch atterrit justement dans
`/dev_hdd0/game/<TITLE_ID>`, donc le garde-fou veut dire : « un titre patché ne peut pas effacer
son propre dossier de patch/game data ».

Nuance à ne pas rater : le garde-fou ne se déclenche **que** si `GetCat() == "GD"`. Un jeu HDD
(`CATEGORY "HG"`) qui demande la suppression de son propre dossier **passe** et se supprime
lui-même. C'est le comportement de la référence, pas un oubli.

### 1.6 L'état de permission — `init` vs `access`, et quand NOTSUPPORTED

`content_permission` (`cellGame.cpp:129-186`) porte `dir`, `sfo`, `temp`, un `stx::init_mutex`
`init`, et `can_create`.

Le mutex (`util/init_mutex.hpp`) a trois états : `0` = non initialisé, bit `0x80000000` =
initialisé, bits bas = nombre d'access locks.

- `init()` réussit **ssi** l'état vaut `0` (`init_mutex.hpp:28-88`).
- `access()` réussit **ssi** le bit d'init est posé (`init_mutex.hpp:268-278`).
- `BootCheck` / `PatchCheck` / `DataCheck` prennent un `init_lock` : à leur retour le mutex est
  **initialisé** (le destructeur ajoute `c_init_bit - 1`). Donc `DeleteGameData` prend
  normalement la **branche B** (access), pas la branche A.
- `ContentPermit` utilise un `reset_lock` puis `perm.reset()` (`:975`, `:1062`), qui remet
  `dir` à vide et `can_create` à 0.

Quand NOTSUPPORTED vient de l'état :

```
if (perm.dir == name && perm.can_create) return CELL_GAME_ERROR_NOTSUPPORTED;   // :1399
```

`can_create` n'est à 1 qu'après `cellGameDataCheck(CELL_GAME_GAMETYPE_GAMEDATA, name, …)`
(`:950`) ou `CreateGameData`. Autrement dit : **« le titre est en train de créer ce game data
précis et n'a pas encore appelé ContentPermit »**. Après `ContentPermit`, `perm.dir` est vide et
`can_create` vaut 0 : la suppression redevient possible.

Pour être complet sur `perm.dir` : `PatchCheck` l'initialise au `TITLE_ID` (`:878`), `BootCheck`
le laisse **vide** pour un boot `GD` (seule la branche HDD le remplit, `:817`). Comme `can_create`
reste 0 dans ces deux cas, le test `:1399` ne peut pas se déclencher depuis un simple boot : il
faut un `DataCheck` de type GAMEDATA sur le même nom.

Les trois NOTSUPPORTED possibles, à ne pas confondre :

1. game data de ce nom en cours de création (§ ci-dessus) ;
2. l'application est game data et supprime son propre dossier de boot (§1.5) ;
3. le PARAM.SFO existe mais n'est pas `CATEGORY == "GD"`, ou n'est pas un PSF lisible (§1.4).

Le `continue` de `:1409` est du code mort en pratique : `access()` ne peut échouer que si le bit
d'init est absent, état où `init()` aurait réussi. Il existe parce que le mutex peut changer
d'état entre les deux appels (init concurrente). Sans concurrence, il ne tourne jamais.

### 1.7 La suppression réelle

```
vfs::host::remove_all(dir, rpcs3::utils::get_hdd0_dir(), &g_mp_sys_dev_hdd0, true)  // :1379
```

`remove_all` est dans `refs/.../Emu/VFS.cpp:1194-1275`. Sa signature complète est
`(path, dev_root, mp, remove_root = true, lock = true, force_atomic = false)` ; l'appel ne passe
que quatre arguments, donc le `true` est **`remove_root`** et **`force_atomic` reste faux**.
C'est donc la branche `fs::remove_all(path, remove_root)` qui s'exécute sur Linux
(`VFS.cpp:1196-1201`), pas le renommage atomique.

Ce que cela implique, et qui est le vrai sujet :

- sur Linux, la suppression est un **parcours récursif** (`fs::remove_all`), pas un renommage
  atomique. Un échec au milieu laisse un arbre à moitié supprimé et rend `false` →
  ACCESS_ERROR, alors que la moitié des fichiers a disparu ;
- sur Windows (`force_atomic` forcé par la plateforme), la suppression passe par un renommage
  puis un parcours : le chemin invité disparaît d'un coup, et les handles ouverts continuent de
  lire l'arbre déplacé ;
- dans les deux cas, `remove_root` supprime la racine : `"/dev_hdd0/game/<name>"` entier, USRDIR
  compris.

Codes : `false` → **ACCESS_ERROR 0x8002cb09** (`:1381`). Il n'y a **aucun** code BUSY dans cette
fonction. Le plan de test noté dans `docs/conformite/audit/imports-restants.md:374-376` (« un
fichier encore ouvert → le code BUSY documenté ») attend un code que la référence ne produit
jamais : à corriger dans le plan, pas à implémenter.

### 1.8 Ce qui est écrit dans les sorties

Rien. Pas de pointeur de sortie, pas de `CellGameContentSize`, pas de callback. Le seul résultat
observable est `r3`. Les seuls effets sont sur le disque hôte et sur l'état de permission.

### 1.9 Effets de bord

| Effet | Détail |
|---|---|
| arbre supprimé | `/dev_hdd0/game/<name>` en entier (USRDIR inclus), si et seulement si le SFO est `GD` |
| état de permission (branche B) | **préservé** : l'access lock est relâché, le mutex reste initialisé, `perm.dir` / `perm.sfo` / `perm.exists` ne sont pas touchés. Un `GetSizeKB` ou `GetParamString` ultérieur répond encore à partir du SFO d'un dossier qui n'existe plus |
| état de permission (branche A) | `_init.cancel()` remet le mutex à `0` : la permission redevient « non initialisée ». `GetSizeKB` répondra FAILURE ensuite (`acquire_access_lock` échoue) |
| montages | aucun changement (pas de `unmount`, pas de cache invalidé) |
| handles ouverts | sur Linux, un fichier ouvert garde son inode ; la suppression réussit quand même. Sur Windows, le renommage atomique le permet aussi. Donc **pas de BUSY** |
| TITLE_ID étranger | log d'erreur, suppression quand même |
| répertoire absent | NOTFOUND, rien n'est créé ni supprimé |

---

## 2. `cellGameGetDiscContentInfoUpdatePath`

### 2.1 Ce que la référence fait (et ne fait pas)

```
error_code cellGameGetDiscContentInfoUpdatePath(vm::ptr<char> updatePath)   // :1685
{
    cellGame.todo("cellGameGetDiscContentInfoUpdatePath(updatePath=*0x%x)", updatePath);
    if (!updatePath) return CELL_GAME_ERROR_PARAM;                          // :1689
    return CELL_OK;                                                        // :1694
}
```

- protocole : `r3 = updatePath`, tampon de **128 octets** (`CELL_GAME_PATH_MAX = 128`,
  `cellGame.h:54` ; il n'y a **pas** de paramètre de taille, donc la taille est contractuelle).
- `!updatePath` teste `m_addr != 0` (`vm_ptr.h:62-65`) : l'adresse nulle seule. Aucun test de
  mapping, aucun test de terminaison, aucune écriture.
- **La référence n'écrit rien du tout.** Le titre lit ce qu'il avait dans son propre tampon.
  C'est le faux succès type : `CELL_OK` sur une sortie non initialisée.
- Elle est enregistrée (`:2003`) sous le module `cellGame`, NID `2A8E6B92`.

### 2.2 Ce qu'une console écrit — état de la preuve

**Non mesuré dans cet arbre, et je ne le présente pas comme connu.** Ce que j'ai vérifié :

- `grep -rn "DiscContentInfo" refs/` ne rend que RPCS3 (`cellGame.cpp`) et deux copies de
  `nid_db.json` (tables NID → nom, aucune sémantique) ;
- aucun en-tête SDK Sony, aucune implémentation d'un autre émulateur, aucune trace console dans
  `refs/` ;
- `docs/conformite/data/console-map.json:41641` et `scan/boot-cellgame.json:30` décrivent
  seulement le stub RPCS3 (« todo + CELL_OK ; n'écrit jamais le chemin »).

Ce qui peut être affirmé depuis le contrat et le nom, sans invention :

- la console écrit une **chaîne de chemin absolu, terminée par NUL, dans au plus 127 octets**,
  et rend `0` ; le tampon n'a pas de paramètre de taille, donc le dépassement est un contrat
  violé, pas une erreur détectable ;
- c'est le **chemin d'écriture** de l'« update » de la content-info du disque : le pendant
  inscriptible, sur le HDD, de la content-info lue sur le disque. Par construction il est sous
  l'espace du titre, `/dev_hdd0/game/<TITLE_ID>/…` ;
- le suffixe exact (nom de fichier, ou simple préfixe de dossier), le comportement quand le titre
  est un jeu disque sans patch, et le code sur un titre non-disque ne sont **pas** déterminés par
  les sources présentes.

Comment le déterminer, par ordre de coût :

1. **mesure console** : journaliser le tampon juste après l'appel (gta l'importe au moment de
   préparer l'installation disque) ;
2. **lire le module `cellGame` du firmware de l'utilisateur** avec le lifter épinglé du projet —
   c'est la voie que prévoit `AGENTS.md` (« les bibliothèques sont lifées depuis le firmware de
   l'utilisateur ») et la seule qui donne la chaîne exacte sans copier RPCS3 ;
3. en attendant, garder l'écart actuel, explicite.

### 2.3 Les options honnêtes, classées

| Option | Verdict |
|---|---|
| `CELL_OK` sans écrire (RPCS3) | **à rejeter** : sortie non initialisée, exactement ce que la règle du dépôt interdit |
| écrire `""` + `CELL_OK` (état actuel, `cellGame.cpp:530-537`) | défendable **si** le log dit « écart » : un appelant qui teste `path[0]` lit « pas de mise à jour » ; un appelant qui ouvre le chemin reçoit une vraie erreur de `sys_fs` (ENOENT), pas un faux succès. Ce n'est pas la console, c'est un refus déguisé en valeur |
| refus nommé (`CELL_ENOSYS 0x80010003`) | le plus honnête tant que la chaîne est inconnue, mais ferme un chemin que gta emprunte : à ne faire que si le titre sait survivre au refus |
| écrire la chaîne console mesurée | la seule réponse correcte ; **bloquée sur §2.2** |

Tant que §2.2 n'est pas résolu, la version actuelle est la moins mauvaise — à condition que la
ligne de log reste « no update » et que la fiche de progrès porte l'écart, ce qui est le cas.

---

## 3. Ce qui existe déjà dans ce runtime, et ce qui manque

### 3.1 Existe

| Besoin | Ce qui existe | Où |
|---|---|---|
| enregistrement d'un handler | macro `HLE_FUNC` → `hle::Reg`, `hle::find` | `runtime/include/runtime/hle.h:26-30`, `runtime/src/ppu_runtime.cpp:88` |
| import non résolu | `r3 = 0` (CELL_OK) — c'est le faux succès qui a motivé le refus actuel | `runtime/src/ppu_runtime.cpp:945` (`ctx.gpr[3] = 0`) |
| guest → hôte | `vfs::host_path`, table de montages, repli insensible à la casse | `runtime/src/vfs.cpp:101-131` |
| lecture d'un PARAM.SFO | `vfs::Psf::load` + `str()`/`num()` | `runtime/src/vfs.cpp:138-174`, `runtime/include/runtime/vfs.h:12-24` |
| présence d'un fichier | `host_file_exists` (déjà utilisé par `cellGameDataCheck`) | `runtime/src/hle/cellGame.cpp:98-104` |
| SFO d'un dossier | `load_sfo` | `runtime/src/hle/cellGame.cpp:91-96` |
| écriture d'un SFO | `build_psf` / `write_psf` (fixtures de test) | `runtime/src/hle/cellgame_hle.h:275-317` |
| codes d'erreur | `ERR_NOTFOUND`, `ERR_PARAM`, `ERR_ACCESS`, `ERR_NOTSUPPORTED` | `runtime/src/hle/cellgame_hle.h:31-42` |
| constantes | `GAME_PATH_MAX = 128`, `DIRNAME_SIZE = 32` | `runtime/src/hle/cellgame_hle.h:57-59` |
| état de permission | `Permission{ mode, dir_name, guest_dir, sfo, exists, can_create, temp_host }` + `g_perm_init` | `runtime/src/hle/cellGame.cpp:52-73` |
| validation de nom (règle identique) | `savedata::is_valid_dir_name` : 1..31, `A-Z0-9-_`, pas de `_` initial | `runtime/src/hle/savedata_hle.h:81-89` |
| lecture invitée bornée / écriture terminée | `gstr`, `put_str` (cap-1 + NUL) | `runtime/src/hle/common.h:19-38` |
| preuve | `tests/game_handlers.cpp` inclut `cellGame.cpp` et appelle les handlers en direct | `tests/game_handlers.cpp:1-162` |

Le tri-état « SFO absent / SFO présent mais illisible » est **déjà constructible** par
`host_file_exists(dir + "/PARAM.SFO")` combiné à `load_sfo` — ce que fait déjà
`cellGameDataCheck` (`cellGame.cpp:199-200`). Il n'y a donc pas de nouvelle API à inventer pour
§1.4, seulement à l'utiliser correctement : absent → NOTFOUND, présent && illisible →
NOTSUPPORTED.

### 3.2 Manque

1. **Catégorie de boot (X1).** `Permission` ne garde pas la catégorie ; `boot_mode_from_category`
   (`cellgame_hle.h:216-243`) mappe **`"GD"` et les catégories HDD** sur `from_patch_dir = true`.
   Utiliser `from_patch_dir` comme test du garde-fou refuserait à tort la suppression pour un jeu
   HDD qui supprime son propre dossier. Il faut stocker la catégorie (ou `cat == "GD"`) au moment
   de `BootCheck`/`PatchCheck`.
2. **Nom du dossier de boot (X2).** Pas d'équivalent de `Emu.GetDir()`. Pour un boot `GD`, c'est
   le `TITLE_ID` du SFO de patch (`vfs::patch_sfo().str("TITLE_ID")`), et
   `vfs::patch_root()` a ce même identifiant pour dernier composant par construction
   (`vfs.cpp:99-106`). Comparer au `TITLE_ID` du SFO de boot, pas au chemin hôte.
3. **Verrou de permission (X3a).** Le runtime n'a ni mutex ni compteur : `g_perm_init` est un
   booléen posé par les Check et jamais effacé par `reset_perm()` (commentaire `cellGame.cpp:68-73`).
   Le test `perm.dir_name == name && perm.can_create` est donc reproductible **tel quel**, mais
   pas la partie « attendre une init concurrente puis retester ». À consigner comme écart assumé
   (même famille que les `lv2_sleep` déjà assumés, `audit/game.md` lignes 7 et 9).
4. **Primitif de suppression (X3b).** Il n'existe rien de plus fin que
   `std::filesystem::remove_all(host, ec)` (l'usage de `cellSaveData.cpp:1579`). Pour rester
   honnête il faut, au choix :
   (a) supprimer puis **mesurer ce qui reste** et, en cas d'échec partiel, rendre ACCESS_ERROR en
   journalisant ce qui subsiste (le code est le bon, mais l'état doit être dit) ;
   (b) reproduire la forme atomique de la référence sous Windows : `rename(host, host + ".__del")` puis
   `remove_all` du renommé — le chemin invité disparaît d'un coup, et un échec du ramassage est
   rapporté comme « disparu du point de vue invité, arbre encore sur disque ».
   (b) est la forme qui correspond à la référence et la seule qui distingue proprement
   « suppression visible » de « ramassage ».
5. **Garde de containment.** `host_path` peut rendre un chemin hors de la racine hdd0 si un
   montage le décide (la table contient un montage littéral `"/dev_hdd0/game/bces01741"` vers le
   *patch* installé, `vfs.cpp:103`). Pour ce titre-là, la suppression de
   `"/dev_hdd0/game/BCES01741"` atteint le dossier de patch de l'opérateur — ce qui est cohérent
   avec ce que voit l'invité (`runtime/src/lv2/fs.cpp:90` utilise le même résolveur), mais rend le
   garde-fou §1.5 **indispensable** ici : ce titre boote depuis `/dev_hdd0/game/BCES01741`
   (`runtime/src/game/profile_gowa.cpp:28-31`). Sans le garde-fou, implémenter cette fonction
   permettrait au titre de supprimer sa propre installation. Ajouter en plus un test
   `host.rfind(racine_hdd0, 0) == 0` avant `remove_all`, en défense en profondeur.
6. **Bornes de `vfs::Psf::load` (X5).** `kt`, `dt`, `n` sont lus dans l'en-tête puis utilisés sans
   vérification (`vfs.cpp:147-159`) : un SFO corrompu — précisément l'entrée que cette fonction
   doit classer — provoque une lecture hors du vecteur. À durcir avant de s'appuyer dessus, sinon
   le test « SFO corrompu → NOTSUPPORTED » plante au lieu de rendre un code.
7. **Registre de test.** `tests/game_handlers.cpp:150-157` affirme aujourd'hui
   `DeleteGameData → 0x80010003` et « dirName non touché ». Ces deux assertions devront changer
   ensemble : la première disparaît, la seconde reste (aucune fonction `cellGame` n'écrit dans
   `dirName`).

---

## 4. Les cinq pièges

### 4.1 Tailles de tampon

- Entrée : `dirName` fait **32 octets** (`CELL_GAME_DIRNAME_SIZE`). La référence le lit **deux
  fois sans borne** : le log `%s` (`:1338`) et le constructeur `std::string` (`:1345`). Une chaîne
  de 32 caractères sans NUL fait lire au-delà du tampon invité. Côté runtime, `gstr(ea, 32)` est
  borné et s'arrête au premier octet non mappé (`common.h:19-32`) : c'est la bonne lecture, mais
  elle **tronque silencieusement** — donc valider la longueur sur la chaîne *tronquée* ne prouve
  rien sur l'intention. Valider d'abord que le NUL existe dans les 32 octets, puis la longueur.
- Le cas `lastpos = 32` (§1.3) est un octet lu hors des 32 : ne pas le reproduire, et le dire.
- Sortie : `updatePath` fait **128 octets** et l'appel n'a pas de paramètre de taille. Écrire au
  plus 127 + NUL (`put_str(ea, s, 128)`, `common.h:34-38`). Un `strcpy` sur un chemin construit
  est un dépassement que personne ne signalera.

### 4.2 Code confondu

- `NOTFOUND` ≠ `NOTSUPPORTED` : **NOTFOUND = le SFO n'a pas pu être ouvert** ; un dossier
  corrompu ou d'une autre catégorie est **NOTSUPPORTED**. Inverser les deux est invisible en
  test si le test ne fabrique que des dossiers absents.
- `NOTSUPPORTED` ≠ `BROKEN` : `DeleteGameData` **ne rend jamais** `0x8002cb05`. BROKEN
  (`0x8002cb05`) appartient à `DataCheck`.
- **BUSY (0x8002cb23) n'existe pas dans cette fonction** : ni `Check`, ni verrou qui échoue, ni
  fichier ouvert. Le plan de test de `imports-restants.md:374-376` l'attend : c'est une erreur du
  plan.
- Les paires `{code, argument}` de `:1364` et `:1381` ne changent pas le code rendu
  (`ErrorCodes.h:12-48`). Ne pas combiner.
- Un montage inconnu (`vfs::get` → chaîne vide) se traduit par `/PARAM.SFO` introuvable →
  **NOTFOUND**, pas ACCESS_ERROR (`cellGame.cpp:1346`). Un titre dont le montage manque lit
  « rien à supprimer ».

### 4.3 Ordre pointeur / état

- Le test du pointeur et du nom passe **avant** toute lecture de `perm` (`:1340` vs `:1348`).
  Un nom invalide pendant qu'un game data du même nom est en création doit rendre **PARAM**, pas
  NOTSUPPORTED. Si l'implémentation consulte `perm` d'abord, elle rend NOTSUPPORTED et le titre
  croit à un refus de permission.
- Le garde-fou « boot GD » passe **avant** la lecture du SFO (`:1354` vs `:1360`) : supprimer son
  propre dossier rend NOTSUPPORTED même si le PARAM.SFO est absent. L'inverse donnerait NOTFOUND.
- Le test `perm.dir == name && can_create` ne s'applique que dans la branche **access** (`:1399`).
  Dans la branche `init` (aucun Check préalable), un game data « en cours de création » ne peut
  pas exister, et le test ne doit pas être déplacé : le placer avant la boucle changerait le
  résultat pour un titre qui supprime sans avoir jamais appelé Check.
- `Emu.GetCat()` ≠ `Emu.GetFakeCat()` (`:1354` vs `:786`) : un titre lancé avec une catégorie
  forcée est jugé sur la vraie.
- Après un succès, la référence **ne remet pas** `perm` à zéro : un `GetParamString` ultérieur
  répond encore depuis le SFO du dossier supprimé. Si l'implémentation appelle `reset_perm()`,
  elle rend un état différent de la référence (et `GetSizeKB` change de réponse).

### 4.4 Nom invalide

- Minuscules, `.`, `/`, espace, non-ASCII → refus. Un test qui n'essaie que `"BLES00680"` et
  `"../x"` ne couvre que deux des trois familles : ajouter une minuscule (`"bles00680"`) et un
  `_` initial (`"_GDATA_1"`).
- `"_GDATA_…"` est refusé par `sysutil_check_name_string` (-1), ce qui **protège** les dossiers
  temporaires de `CreateGameData` d'une suppression par ce chemin. Un validateur maison qui
  accepterait `_` initial rendrait supprimable un game data en cours de création par un autre
  chemin que le test d'état.
- 31 caractères passent, 32 sont refusés (branche SDK récent). Tester la frontière des deux côtés.
- La règle existe déjà (`savedata_hle.h:81`), mais l'importer depuis `cellGame` créerait une
  dépendance de layering entre deux modules HLE. La dupliquer dans `cellgame_hle.h` est le moindre
  mal ; la *tester* une fois, contre la même table.

### 4.5 Suppression partielle

- Sur Linux la référence **n'est pas atomique** (§1.7) : `fs::remove_all` peut échouer au milieu et
  rendre ACCESS_ERROR alors qu'une partie de l'arbre a disparu. Un test qui vérifie « ACCESS_ERROR
  ⇒ rien n'a été supprimé » est faux par construction.
- Le runtime n'a que `std::filesystem::remove_all`, qui a exactement ce défaut. Rendre
  ACCESS_ERROR sans dire ce qui reste est un demi-mensonge : soit mesurer l'état après échec et le
  journaliser, soit faire le renommage préalable (§3.2 point 4).
- Un échec de permission sur un sous-répertoire (fichier en lecture seule, dossier sans `w`)
  produit exactement ce cas : à provoquer en test avec un `chmod 0500` sur un sous-dossier.
- Ne pas confondre « le chemin n'existe pas » (rename/remove → `ENOENT`, ACCESS_ERROR) avec
  NOTFOUND : NOTFOUND est décidé par le SFO *avant* toute suppression. Une course entre les deux
  (dossier supprimé entre `psf::load` et `remove_all`) rend ACCESS_ERROR, et c'est correct.

---

## 5. Ce qu'il faudra prouver, dans l'ordre

1. `tests/game_handlers.cpp` (déjà en place, invité en mémoire réelle) : nom valide + SFO `GD` →
   `CELL_OK` **et** l'arbre a disparu ; nom valide + SFO absent → `0x8002cb04` **et** l'arbre est
   intact ; SFO `HG` → `0x8002cb21` **et** intact ; nom minuscule → `0x8002cb07` **et** intact.
2. Le cas boot-`GD` : sans le garde-fou, le test « le titre supprime son propre dossier » doit
   échouer ; avec, il rend NOTSUPPORTED. C'est la preuve que X1/X2 sont réellement branchés, et
   c'est le seul test qui protège l'installation de l'opérateur sur `BCES01741`.
3. Le cas « game data en cours de création » : `DataCheck(GAMETYPE_GAMEDATA, "X")` (rend
   `RET_NONE`, le dossier n'existe pas) puis `DeleteGameData("X")` → **NOTSUPPORTED** : c'est
   l'état qui décide, pas le disque. Puis `CreateGameData` + `ContentPermit`, puis
   `DeleteGameData("X")` → `CELL_OK` et le dossier a réellement disparu.
4. Pour `GetDiscContentInfoUpdatePath` : garder les trois assertions actuelles (`CELL_OK`,
   `path[0] == 0`, pointeur nul → PARAM) et **ajouter** une assertion qui échouera le jour où le
   chemin console sera connu — par exemple un test nommé « chemin non vide », désactivé, avec la
   référence de la mesure à faire. Un écart non testé se perd.

Aucun de ces tests n'a besoin de GPU, de jeu ni de réseau : ce sont des répertoires temporaires et
un tampon invité, comme le fait déjà `tests/game_handlers.cpp`.
