# Audit — `cellGameGetSizeKB`

**Révision auditée.** `runtime/src/hle/cellGame.cpp` tel que commité en `5693e997`
(`git diff HEAD -- runtime/src/hle/cellGame.cpp` vide), lignes 352-387.
Le fichier a bougé pendant l'audit (`fsys::` → `std::filesystem::`, mtime 15:43) :
les deux formes compilent, l'audit porte sur l'état commité.

**Référence.** `docs/conformite/scan/gamedata.json`, entrée `cellGameGetSizeKB` :
`sleep_us: 200000`, `PARAM 0x8002cb07`, `FAILURE 0x8002cb22`, `ACCESS_ERROR 0x8002cb09`,
« sommeil égal à 200000 us moins le temps déjà consommé (1000 us si la mesure a échoué) ».

`refs/` n'existe pas dans ce worktree : les citations `refs/rpcs3/...` du code ne sont
pas vérifiables ici. La fiche fait foi, comme demandé.

| # | Point | Verdict | Ligne | Correctif minimal |
|---|---|---|---|---|
| 1 | `*size` remis à 0 avant tout test de verrou | **VERIFIE** | 354-355 | — |
| 2 | Pointeur nul → `PARAM` 0x8002cb07 | **VERIFIE** | 354 | — (le test `range_mapped` en plus est une garde locale, pas une divergence : la console faulterait) |
| 3 | Mode jamais établi → `FAILURE` 0x8002cb22, pas `BUSY` | **VERIFIE** | 358-361 | — (aucun `ERR_BUSY` n'existe dans la fiche ni dans l'en-tête) |
| 4 | Bon dossier : `_GDATA_*` temporaire s'il existe, sinon le dossier de la dernière permission | **FAUX** | 363, 366 | `p.guest_dir` est un chemin **invité** (`/dev_hdd0/game/…`, `/dev_bdvd/PS3_GAME`) : passer les deux cas par `vfs::host_path()` (et `""` → `ACCESS_ERROR`), car `temp_host` est déjà hôte alors que `guest_dir` ne l'est que pour le mode patch. |
| 5 | Dossier absent → `CELL_OK` + 0 (pas `NODATA`) | **VERIFIE** de forme, **mort** en pratique | 379-386 | Le chemin est correct, mais il est le seul atteignable pour un dossier invité (voir #4) : `exists()` est toujours faux sur `/dev_hdd0`, donc tout dossier game-data réel répond 0 KB. |
| 6 | Sommeil 1 ms si absent, 200 ms sinon | **FAUX** | 382, 157-159 | `size_kb_remaining_us` rend 200000 constant au lieu de `200000 - écoulé` : mesurer puis dormir 200 ms donne mesure+200 ms ; la fiche dit 200 ms **au total**. |
| 7 | Mesure impossible alors que le dossier existe → `ACCESS_ERROR` 0x8002cb09 | **FAUX** (branche présente, inatteignable) | 374-378 | Même cause que #4 : `exists()` faux ⇒ on ne rentre jamais dans la boucle, donc `ec` reste vide et la branche `ACCESS_ERROR` ne peut pas être prise pour un dossier invité ; de plus l'`ec` d'`exists()` (366) n'est pas testé — un `EACCES` devient « absent ». |
| 8 | `de.file_size(fe)` : `fe` est-il celui du fichier et non celui de l'itérateur ? | **VERIFIE** pour l'overload, **FAUX** pour la conséquence | 370-373 | `fe` est bien l'erreur du fichier (overload non-levant), mais il est **jeté** : un fichier non stat-able est silencieusement omis du total. |
| 9 | Une erreur de parcours est-elle perdue ? | **FAUX** | 370, 374 | `for (auto& de : recursive_directory_iterator(dir, ec))` utilise `operator++()`, qui **lève** `filesystem_error` au lieu d'écrire `ec` : `if (ec)` ne voit que l'erreur du constructeur, et une erreur en cours de marche sort de l'import (`ppu_runtime.cpp:927`, aucun try/catch) au lieu de rendre `ACCESS_ERROR`. |
| 10 | `sleep_for` bloque le thread PPU du guest, et la console attend | **VERIFIE** quant au principe | 382 | `HLE_FUNC` est appelé en ligne dans `slot.hle(ctx, base)` (`ppu_runtime.cpp:927`) avec le `Context` du thread invité : dormir bloque bien ce thread. La fiche (`sleep_us: 200000`) décrit une attente réelle. Seule la **durée** est fausse (#6) ; c'est par ailleurs le seul handler HLE de l'arbre qui dort (`grep sleep_for runtime/src/hle`). |
| 11 | Les tests ajoutés testent la règle | **FAUX** | `tests/cellgame.cpp:208-213` | Ils ne couvrent que `kb_of` (division) et les deux constantes de `size_kb_remaining_us` : aucune des règles demandées (choix de dossier, `NotSet`→`FAILURE`, absent→OK+0, `ACCESS_ERROR`, zéro avant verrou) n'est exercée. Extraire la décision en fonction pure dans `cellgame_hle.h` et la tester. |
| 12 | `*size` zéro avant le verrou tient aussi après `ContentPermit` | **A VERIFIER** | 281 vs 358 | `ContentPermit` appelle `reset_perm()` : après un permit, `mode == NotSet` et `GetSizeKB` rend `FAILURE` alors que la fiche dit « le dossier de la dernière permission ». Sans `refs/`, impossible de trancher ici. |

## Les 3 points les plus sérieux

### 1. Le dossier mesuré est un chemin invité passé à `std::filesystem` (lignes 363 et 366)

`Permission::guest_dir` contient un chemin **invité** dans tous les cas sauf le patch :

- `cellGameDataCheck` (ligne 186-187) : `"/dev_hdd0/game/" + name`
- `cellGameBootCheck` (ligne 145) : `"/dev_bdvd/PS3_GAME"`
- `cellGameBootCheck` patch (ligne 141) : `vfs::patch_root()`, qui est un chemin **hôte**
  (`vfs.cpp:100`, `rpcs3_hdd0 + "/game/" + TITLE_ID`)

Alors que `temp_host` (ligne 328) est bien un chemin hôte, et que le reste du fichier
convertit systématiquement (`vfs::host_path` en 254, `load_sfo`, `host_file_exists`).
`std::filesystem::exists("/dev_hdd0/game/X")` est donc faux sur l'hôte :

```
$ python3 -c "import os; print(os.path.exists('/dev_hdd0'))"
False
$ ls -d vfs*/dev_hdd0/game/*/ | head -3
vfs-a2/dev_hdd0/game/NPEB01899/
vfs-i2/dev_hdd0/game/NPEB01899/
vfs-p10/dev_hdd0/game/NPEB01899/
```

Conséquence : hors mode patch, `exists` est toujours `false`, donc `measured=false`,
donc **`CELL_OK` + 0 KB + 1 ms**, y compris sur un dossier de sauvegarde de plusieurs
centaines de Mo. C'est le pire des deux mondes au regard de la règle « jamais de faux
succès » : le code retourne OK avec une valeur fausse, et le journal imprime
`-> 0 KB (/dev_hdd0/game/…)` sans que rien ne signale l'échec de traduction.
`ACCESS_ERROR` (#7) devient de ce fait inatteignable.

Correctif : `const std::string host = vfs::host_path(dir); if (host.empty()) return ACCESS_ERROR;`
puis travailler sur `host`.

### 2. Une erreur de parcours s'échappe en exception au lieu de rendre `ACCESS_ERROR` (lignes 370-374)

`recursive_directory_iterator(dir, ec)` ne lève pas, mais le `++` du range-for utilise
l'overload **levant**. `if (ec)` après la boucle ne peut donc capter que l'erreur du
constructeur. Une erreur en cours de marche (répertoire illisible, lien cassé) lève
`filesystem_error` depuis `slot.hle(ctx, base)` (`ppu_runtime.cpp:927`), où il n'y a
aucun `try`/`catch` — les seuls `catch` de `runtime/src` sont `gpu/vp_decompiler.cpp:361`
et `wasm_entry.cpp:341`. Le thread invité meurt au lieu de recevoir `0x8002cb09`.

Le même bloc perd aussi l'erreur par fichier : `fe` (ligne 372) reçoit bien l'erreur du
fichier — l'overload est le bon — mais il n'est jamais testé, donc un fichier non
stat-able est omis du total sans trace.

Correctif : boucle explicite `for (auto it = …(dir, ec); !ec && it != end; it.increment(ec))`
et `if (fe) { return ACCESS_ERROR; }` dans le corps.

### 3. Le sommeil ne soustrait pas le temps écoulé et n'a pas lieu sur l'échec (ligne 382, en-tête 155-159)

La fiche est explicite : « sommeil égal à 200000 us **moins le temps déjà consommé**
(1000 us si la mesure a échoué) ». `size_kb_remaining_us(bool)` rend 200000 constant :
son nom annonce un reste, son corps rend la totalité. La durée observée par un titre
devient `mesure + 200 ms`, ce qui croît avec la taille du dossier — exactement ce qu'un
titre qui chronomètre distingue. Et la branche `ACCESS_ERROR` (ligne 377) retourne
**sans dormir du tout**, alors que la fiche place le sommeil de 1000 us sur le chemin
d'échec.

Correctif : prendre l'horloge au début du handler, et
`return measured ? 200000u - elapsed_us : 1000u;` (borné à 0), en appelant le sommeil
aussi avant le `return ACCESS_ERROR`.

## Notes mineures

- `cellGameDataGetSizeKB` (`0x8002cb…)` et `cellHddGameGetSizeKB` restent absents de
  `runtime/src` (fiche `absent[10]`, `absent[11]`). Seul `cellGameGetSizeKB` est traité ;
  trois de nos quatre jeux l'importent.
- Le commentaire de la ligne 341 cite `cellGame.cpp get_size_kb`, et le commentaire de
  l'en-tête ligne 151 dit « BEFORE taking the lock » : il n'y a pas de verrou dans ce
  code, seulement un test de `mode`. C'est acceptable (le mode en tient lieu) mais le
  commentaire décrit une implémentation qui n'existe pas.
- `vm::write32(size_ea, 0)` avant le test du mode : correct, et c'est le point qui
  protège contre la valeur périmée. À conserver tel quel lors du correctif #1.
