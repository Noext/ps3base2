# Audit — `cellGameGetSizeKB`

**Code audité.** `runtime/src/hle/cellGame.cpp`, lignes 352-387 (commit `5693e997`,
`git diff HEAD` vide). En-tête : `runtime/src/hle/cellgame_hle.h:150-159`.

**Référence.** `refs/` n'est pas monté dans ce worktree, mais le dépôt RPCS3 est sur la
machine : `/root/Dev/ps3/refs/rpcs3/`. Citations ci-dessous =
`rpcs3/Emu/Cell/Modules/cellGame.cpp` et `rpcs3/Utilities/File.cpp`.
Fiche : `docs/conformite/scan/gamedata.json` (`sleep_us: 200000`).

## Tableau

| # | Point | Verdict | Ligne | Correctif minimal |
|---|---|---|---|---|
| 1 | `*size` = 0 avant tout test de verrou | **VERIFIE** | 354-355 | — (RPCS3:1639-1640, `*size = 0` puis le verrou en 1645) |
| 2 | Pointeur nul → `PARAM` 0x8002cb07 | **VERIFIE** | 354 | — (RPCS3:1634-1637 ; le test `range_mapped` en plus est une garde locale) |
| 3 | Verrou indisponible → `FAILURE` 0x8002cb22, pas `BUSY` | **VERIFIE** pour le code, **FAUX** pour la condition | 358-361 | Remplacer `p.mode == NotSet` par un vrai verrou d'accès : RPCS3:1645-1650 teste `acquire_access_lock(perm.init)`, `CELL_GAME_ERROR_BUSY` (0x8002cb23) existe mais n'est pas utilisé ici. |
| 4 | Dossier choisi : `_GDATA_*` temporaire, sinon celui de la dernière permission | **FAUX** | 363, 366 | RPCS3:1656 = `!perm.temp.empty() ? perm.temp : vfs::get("/dev_hdd0/game/" + perm.dir)` : le repli est **toujours** `/dev_hdd0/game/<dir>`, jamais `guest_dir` (qui vaut `/dev_bdvd/PS3_GAME` en mode disc et un chemin **hôte** en mode patch), et il est traduit par `vfs::get`. |
| 5 | Dossier absent → `CELL_OK` + 0, pas `NODATA` | **VERIFIE** de forme, **inatteignable** | 379-386 | La forme est juste (RPCS3:1664-1671 : `dirsz == umax` puis `!fs::exists` → `CELL_OK`), mais avec un chemin invité `exists()` est toujours faux : le cas « absent » est le seul qui sorte. Se corrige avec #4. |
| 6 | Sommeil : 1 ms si échec de mesure, 200 ms sinon | **FAUX** | 382, 157-159 | RPCS3:1662 = `lv2_sleep(sub_saturate(dirsz == umax ? 1000 : 200000, elapsed))` : soustraire le temps déjà consommé, et dormir **aussi** sur le chemin `ACCESS_ERROR` (le sommeil précède le test d'erreur en 1662-1664). |
| 7 | Mesure impossible alors que le dossier existe → `ACCESS_ERROR` 0x8002cb09 | **FAUX** (branche inatteignable) | 374-378 | Même cause que #4 ; et l'`ec` d'`exists()` (366) n'est pas testé, donc un `EACCES` devient « absent » → `CELL_OK` 0. |
| 8 | `de.file_size(fe)` : `fe` est celui du fichier, pas de l'itérateur | **VERIFIE** pour l'overload, **FAUX** pour l'usage | 370-373 | `fe` est bien l'erreur du fichier (overload non-levant) mais il est jeté : un fichier non stat-able est omis du total sans trace. |
| 9 | Une erreur de parcours est-elle perdue ? | **FAUX** | 370, 374 | Le range-for utilise `operator++()`, qui **lève** ; `if (ec)` ne voit que l'erreur du constructeur. RPCS3 ne lève jamais : `fs::get_dir_size` rend `umax` (File.cpp:2851-2853, 2876-2879). |
| 10 | `sleep_for` bloque le thread PPU, et la console attend bien | **VERIFIE** quant au blocage, **FAUX** quant au moyen | 382 | Le handler est appelé en ligne dans `slot.hle(ctx, base)` (`ppu_runtime.cpp:927`) avec le `Context` du thread invité : dormir bloque ce thread, et RPCS3 dort aussi (1662). Mais passer par `host::sleep_us()` (`hostsleep.cpp:27`, EINTR-safe, `ppu::time_scale()`-aware) comme le fait `sys_timer_usleep` (`process.cpp:147`), pas `std::this_thread::sleep_for`. |
| 11 | Taille = somme des fichiers / 1024 | **FAUX** | 383, `cellgame_hle.h:153` | RPCS3 aligne **chaque fichier** sur 1024 avant de sommer (File.cpp:2870 `utils::align(entry.size, 1024)`) puis divise (cellGame.cpp:1680) : 100 fichiers de 1 octet font 100 KB chez RPCS3 et 0 KB ici. |
| 12 | Les tests ajoutés testent la règle | **FAUX** | `tests/cellgame.cpp:208-213` | Ils ne couvrent que `kb_of` (division) et les deux constantes de `size_kb_remaining_us` : aucune des règles ci-dessus n'est exercée. Extraire la décision en fonction pure dans `cellgame_hle.h` et la tester. |

## Les 3 points les plus sérieux

### 1. Le dossier mesuré n'est jamais celui que la console mesure (lignes 363 et 366)

RPCS3:1656 est sans ambiguïté :

```cpp
const std::string local_dir = !perm.temp.empty() ? perm.temp : vfs::get("/dev_hdd0/game/" + perm.dir);
```

Deux écarts dans notre ligne 363, et ils se cumulent :

- **le repli n'est pas le bon dossier.** `p.guest_dir` vaut `/dev_bdvd/PS3_GAME` après un
  `BootCheck` disc (ligne 145) et `vfs::patch_root()` — un chemin **hôte** — après un
  `BootCheck` patch (ligne 141). RPCS3 construit toujours `/dev_hdd0/game/` + `perm.dir`.
- **aucune traduction invité → hôte.** `temp_host` est déjà hôte (ligne 328), `guest_dir`
  ne l'est pas : `std::filesystem::exists("/dev_hdd0/game/X")` est faux sur l'hôte
  (`/dev_hdd0` n'existe pas ; les données sont sous `vfs-*/dev_hdd0/game/`).

Conséquence mesurable : hors mode patch, `exists` est toujours `false`, donc la fonction
répond `CELL_OK` + 0 KB + 1 ms sur un dossier de plusieurs centaines de Mo, et journalise
`-> 0 KB (/dev_hdd0/game/…)` sans rien signaler. Le seul chemin qui pouvait rendre
`ACCESS_ERROR` (#7) devient inatteignable. C'est le « faux succès » que les règles du
dépôt interdisent : le code retourne OK avec une valeur fausse.

Correctif : `const std::string dir = p.temp_host.empty() ? "/dev_hdd0/game/" + p.dir_name : p.temp_host;`
puis `vfs::host_path(dir)`, `""` → `ACCESS_ERROR`.

### 2. La taille n'est pas arrondie par fichier : le nombre est faux même quand le chemin est bon (ligne 383)

`kb_of` divise la somme brute des octets (ligne 372, `bytes += de.file_size(fe)`). RPCS3
appelle `fs::get_dir_size(local_dir, 1024)` et, pour chaque fichier :

```cpp
result += utils::align(entry.size, rounding_alignment);   // File.cpp:2870
```

puis divise une seule fois (cellGame.cpp:1680, `dirsz / 1024`). L'arrondi est **par
fichier, vers le haut**. Un dossier de 100 fichiers de 1 octet vaut 100 KB sur la console
et 0 KB ici ; 1000 fichiers de 1,5 Ko valent 2000 KB contre 1500. C'est une erreur
silencieuse qui ne se voit ni au retour (`CELL_OK`) ni au journal, et elle survit au
correctif #1 — d'où son rang.

Correctif : sommer `((size + 1023) / 1024) * 1024` par fichier, ou compter directement en
KiB par fichier et supprimer la division finale.

### 3. Une erreur de parcours s'échappe en exception au lieu de rendre `ACCESS_ERROR` (lignes 370-374)

`recursive_directory_iterator(dir, ec)` ne lève pas, mais le `++` du range-for prend
l'overload **levant**. `if (ec)` après la boucle ne peut donc capter que l'erreur du
constructeur ; une erreur en cours de marche (répertoire illisible, lien cassé) lève
`filesystem_error` depuis `slot.hle(ctx, base)` — `ppu_runtime.cpp:927`, aucun `try`/`catch`
(les seuls `catch` de `runtime/src` sont `gpu/vp_decompiler.cpp:361` et
`wasm_entry.cpp:341`). Le thread invité meurt au lieu de recevoir `0x8002cb09`.

RPCS3 ne lève à aucun moment : `get_dir_size` propage `umax` par valeur de retour
(File.cpp:2851-2853 pour la racine, 2876-2879 pour la récursion), ce qui est précisément
le signal que `cellGameGetSizeKB` traduit en `ACCESS_ERROR` (cellGame.cpp:1664-1675).

Correctif : `for (auto it = recursive_directory_iterator(dir, ec), end; !ec && it != end; it.increment(ec))`
et `if (fe) ec = fe;` dans le corps.

## Quatrième point, à ne pas perdre : le sommeil (ligne 382)

La fiche (`sleep_us: 200000`) et RPCS3:1662 disent la même chose :

```cpp
lv2_sleep(utils::sub_saturate<u64>(dirsz == umax ? 1000 : 200000, get_guest_system_time() - start_sleep), &ppu);
```

Trois écarts : `size_kb_remaining_us` rend la durée **totale** sous un nom qui promet un
reste (en-tête 155-159) ; la branche `ACCESS_ERROR` (377) retourne **sans dormir**, alors
que le sommeil précède le test d'erreur ; et le sommeil passe par
`std::this_thread::sleep_for`, qui ignore `ppu::time_scale()` et n'est pas EINTR-safe,
alors que l'arbre a déjà sa primitive (`host::sleep_us`, `hostsleep.cpp:27`, utilisée par
`sys_timer_usleep` en `process.cpp:147`). Bloque le thread invité : oui, et c'est conforme ;
c'est la durée et le moyen qui ne le sont pas.

## Notes

- **#3** : après `cellGameContentPermit`, RPCS3 appelle `perm.reset()` (cellGame.cpp:1062),
  donc `perm.dir` est vide et `cellGameGetSizeKB` mesure `/dev_hdd0/game/` et répond
  `CELL_OK`. Notre `reset_perm()` (ligne 281) met `mode = NotSet`, donc la même séquence
  répond `FAILURE`. Le code d'erreur est celui de la fiche, mais la condition ne l'est pas.
- `cellGameDataGetSizeKB` et `cellHddGameGetSizeKB` restent absents de `runtime/src`
  (fiche `absent[10]`, `absent[11]`). `cellHddGameGetSizeKB` a sa propre règle : il mesure
  le **dossier du jeu**, dort 200000/2000 us (pas 1000) et rend
  `CELL_HDDGAME_ERROR_FAILURE` en cas d'échec — ne pas le faire passer par le même corps.
- Le commentaire de l'en-tête (151, « BEFORE taking the lock ») et celui de la ligne 346
  décrivent un verrou qui n'existe pas dans le code : seule une comparaison de `mode` en
  tient lieu. À corriger avec #3.
- `vm::write32(size_ea, 0)` avant le test du mode est le bon ordre et doit survivre aux
  correctifs.
