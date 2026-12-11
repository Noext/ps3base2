# cellSysmodule : les six imports sont servis en LLE, il n'y a pas de refus a ecrire

**Verdict.** Les six fonctions (`Initialize`, `Finalize`, `IsLoaded`, `LoadModule`,
`UnloadModule`, `SetMemcontainer`) sont **exportees par le PRX firmware
`libsysmodule`, present et dechiffre dans `fw/4.91`, lifté dans les quatre ports
et charge au demarrage par `liblv2`**. `ppu_runtime.cpp::resolve()` les sert donc
en LLE, avant tout appel du titre. **Aucun handler a ecrire, aucun refus a
nommer : la reponse correcte est « LLE, rien a faire ».** La ligne « bloquant
probable » de `01-ecarts.md:166` ne s'applique pas a ce module : elle decrit le
cas d'un import qui n'a *ni* export LLE *ni* handler, et `cellSysmodule` a les
six exports (carte : `00-inventaire.md:38`, `6/6`, classe `cosmetique`).

Le fichier `cellSysmodule.cpp` demande par la consigne **n'est pas ecrit** : un
handler HLE qui doublerait du code firmware deja charge serait du code mort, et
le chemin `kNone` du runtime nomme deja l'import quand il n'est pas resolu
(`ppu_runtime.cpp:942`). Un refus nomme n'aurait de sens que si le PRX manquait
ou n'etait pas lifté ; ce n'est le cas pour aucun des quatre titres.

---

## 1. Les six fonctions dans la reference

Reference : `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSysmodule.cpp`
(1408 lignes). Les six sont **de vrais corps**, pas des stubs. `Initialize` et
`Finalize` sont des no-op deliberes (« Doesn't do anything ») rendant `CELL_OK` :
c'est ce que fait la console, un no-op n'est pas un stub. Les quatre autres
tiennent un etat de module (`s_sysmodule_context->module_states[]`) et appellent
`sys_prx_load_module` / `sys_prx_start_module` / `sys_prx_stop_module` /
`sys_prx_unload_module` par leurs NID.

Codes (`refs/rpcs3/.../Modules/cellSysmodule.h:4-10`) :

| code | valeur |
|---|---|
| `CELL_SYSMODULE_ERROR_DUPLICATED` | `0x80012001` |
| `CELL_SYSMODULE_ERROR_UNKNOWN` | `0x80012002` |
| `CELL_SYSMODULE_ERROR_UNLOADED` | `0x80012003` |
| `CELL_SYSMODULE_ERROR_INVALID_MEMCONTAINER` | `0x80012004` |
| `CELL_SYSMODULE_ERROR_FATAL` | `0x800120ff` |

`CELL_OK` = 0. Constantes de decoupage internes : `INTERNAL_MODULE_ID_BASE =
0xf000`, `INTERNAL_MODULE_ID_MASK = 0x0fff` (`cellSysmodule.cpp:41-43`),
`MODULE_INFOS` sur `0xbd` entrees (`:76`).

### 1.1 `cellSysmoduleInitialize` — NID `0x63FF6FF9`

- Signature : `error_code cellSysmoduleInitialize()` — **aucun argument**.
- Corps (`:741-746`) : `notice`, commentaire « Doesn't do anything », `return CELL_OK`.
- Controles : aucun. Retour : toujours `CELL_OK`.
- Ce n'est pas un stub : c'est le contrat. Rien n'est alloue, rien n'est ecrit.

### 1.2 `cellSysmoduleFinalize` — NID `0x96C07ADF`

- Signature : `error_code cellSysmoduleFinalize()` — aucun argument.
- Corps (`:748-753`) : identique, `CELL_OK`.
- Aucun tampon, aucun code d'erreur.

### 1.3 `cellSysmoduleSetMemcontainer` — NID `0xA193143C`

- Signature : `error_code cellSysmoduleSetMemcontainer(ppu_thread&, u32 ct_id)`.
  Un seul argument d'entree, pas de pointeur de sortie.
- Corps (`:755-793`) :
  1. verrou savestate en `try_lock` ; s'il echoue, `cpu_flag::again` (`:758-766`) ;
  2. `sys_lwmutex_lock` sur le mutex prive ; echec -> `CELL_SYSMODULE_ERROR_FATAL` (`:768-772`) ;
  3. `ct_id == SYS_MEMORY_CONTAINER_ID_INVALID` -> `use_mem_container = false` (`:774-777`) ;
  4. sinon `sys_memory_container_get_size` ; echec **ou** `available_user_memory < 0x60000`
     -> `use_mem_container = false` + `CELL_SYSMODULE_ERROR_INVALID_MEMCONTAINER` (`:779-786`) ;
  5. sinon memorise `mem_container_id` et `use_mem_container = true` ; `CELL_OK`.
- Il ne valide pas `ct_id` par une plage : il interroge reellement le conteneur.

### 1.4 `cellSysmoduleLoadModule` — NID `0x32267A31`

- Signature : `error_code cellSysmoduleLoadModule(ppu_thread&, u16 id)`.
- Corps (`:795-878`) :
  1. `id < 0xf000` : cas particuliers `FS`, `GCM_SYS`, `SAIL` (parametre 8), `LV2DBG`
     (`:811-842`) ; `id == 0x58` -> `CELL_SYSMODULE_ERROR_UNKNOWN` (`:843-846`) ;
  2. sinon charges les dependances de `MODULE_INFOS[id]` d'abord, une par une, en
     tolerant `CELL_SYSMODULE_ERROR_DUPLICATED` (`:849-864`), puis `load_module` (`:866`) ;
  3. `id >= 0xf000` : index hors table ou module non chargeable -> `CELL_SYSMODULE_ERROR_UNKNOWN`
     (`:871-876`), sinon `cellSysmoduleLoadModuleInternal` (`:878`).
- `load_module` (`:414-466`) : chemin vide -> `CELL_OK` (`:424-427`) ; `loaded_count == smax`
  ou verrou -> `CELL_SYSMODULE_ERROR_FATAL` (`:429-433`) ; au premier chargement,
  `sys_prx_load_module[_on_memcontainer]` puis `sys_prx_start_module` (`:435-457`) ;
  toute erreur du PRX est **propagee telle quelle**, sans traduction ; puis
  `loaded_count++` et `CELL_OK` (`:459-466`).
- Codes possibles : `CELL_OK`, `DUPLICATED` (consomme comme succes pour une dependance),
  `UNKNOWN`, `FATAL`, plus le code brut de `sys_prx_load_module` / `sys_prx_start_module`.

### 1.5 `cellSysmoduleUnloadModule` — NID `0x112A5EE9`

- Signature : `error_code cellSysmoduleUnloadModule(ppu_thread&, u16 id)`.
- Corps (`:880-979`) : `0x58` -> `UNKNOWN` (`:893-896`) ; les modules par defaut ne se
  dechargent pas (si `loaded_count == 1`, retour `CELL_OK` sans rien faire, `:900-916`) ;
  cas particuliers FS/GCM_SYS/LV2DBG (`:918-944`) ; `ret < CELL_OK` -> `ret` (`:946-949`) ;
  puis dechargement des dependances en ordre inverse (`:951-967`) ; index interne
  invalide -> `UNKNOWN` (`:969-976`).
- `unload_module` (`:467-502`) : chemin vide -> `CELL_OK` ; verrou -> `FATAL` ;
  `loaded_count == 1` -> stop + unload du PRX et `loaded_count = 0` ; `> 1` -> decrement ;
  `CELL_OK`.

### 1.6 `cellSysmoduleIsLoaded` — NID `0x5A59E258`

- Signature : `error_code cellSysmoduleIsLoaded(ppu_thread&, u16 id)`.
- Corps (`:981-1020`) : `0x58` -> `UNKNOWN` (`:994-997`) ; pour `id < 0xf000`, verrou
  (`:1003-1006`), lit `module_states[...].loaded_count`, et rend
  `CELL_OK` si charge, **`not_an_error(CELL_SYSMODULE_ERROR_UNLOADED)` sinon**
  (`:1007-1011`) — c'est-a-dire `r3 = 0x80012003`, marque « pas une erreur » cote
  RPCS3 mais valeur identique pour l'invite ; index interne invalide -> `UNKNOWN` (`:1013-1018`).
- C'est le seul des six dont le code de retour depend d'un etat, et le seul dont un
  code negatif peut arriver en succes (`0x80012003`).

### 1.7 Volume reel

Les quatre titres portent **13 imports** sur ces **6 NID distincts** : gta 1
(`LoadModule`), rc2 3 (`Initialize`, `LoadModule`, `UnloadModule`), ssx 4
(`LoadModule`, `UnloadModule`, `IsLoaded`, `SetMemcontainer`), lego 5
(`Initialize`, `Finalize`, `IsLoaded`, `LoadModule`, `UnloadModule`).
Sources : `out-gta/ppu/table.cpp:22817`, `ports/ps3-port-rc2/lift/ppu/table.cpp:55756-55758`,
`/tmp/opencode/inv-lego.json`, `/tmp/opencode/inv-ssx.json`.

### 1.8 Enregistrement

`:1377-1405` : `REG_VAR(cellSysmodule, s_sysmodule_context)` puis `REG_FUNC` pour les
18 fonctions, `REG_FNID(cellSysmodule, 0x59521326, ...)` et les deux points d'entree
caches `sysmoduleModuleStart`/`Stop`. Les noms d'erreur sont dans le formateur
`:20-37`.

---

## 2. Le PRX existe, il est dechiffre, il est lifté, il est charge au boot

### 2.1 Le fichier de firmware

```
/root/Dev/ps3/moteur/ps3base2/fw/4.91/libsysmodule.prx
  59816 octets
  sha256 6e4c69756c84a0965206e64fee264c14d0e5ae09e35ec37f6713f519283c3be0
  magic  7f 45 4c 46 02 02 01 66      ELF64, MSB, PowerPC64
  e_type 0xffa4                        PRX (type constructeur)
```

Les trois `PT_LOAD` (lus par `readelf -l`) :

| # | flags | offset | vaddr | filesz | memsz |
|---|---|---|---|---|---|
| 0 | R+X | `0xf0` | `0x0` | `0x8a68` | `0x8a68` |
| 1 | RW | `0x8b60` | `0x31008a70` | `0x14d8` | `0x150c` |
| 2 | `LOPROC+0xa4` (info PRX) | `0xa040` | — | `0x4968` | — |

Le fichier est **dechiffre** : un `.sprx` retail commence par `53 43 45 00`
(« SCE\0 ») — c'est le cas de `fw/4.91/libfs.sprx` (36498 o) et
`fw/4.91/libhttp.sprx` (121490 o) — alors que `libsysmodule.prx` commence par
`7f 45 4c 46`. Le `.prx` de ce repertoire est la forme ELF claire du module.

### 2.2 Le lifter applique exactement ce fichier

La copie des ports (`Game/fw/libsysmodule.elf`, identique dans
`ps3-port-rc2`, `ps3-port-lego-avengers`, `ps3-port-ssx`, et
`out-gta/gen/reloc/libsysmodule.elf`) :

```
  59816 octets
  sha256 cb794e9362735169bab8eb0d21715fffeff844db8a02e3f304b4ce0a52eb756a
  e_entry 0x31009900
```

C'est le meme fichier apres `prx_relocate.py` : 769 octets different, tous des
champs d'adresse (octets 29 et 31, dans `e_entry` : 0 -> `0x31009900` ; octet 85,
dans `p_vaddr` : 0 -> `0x31000000` ; puis les tables de pointeurs internes). Le PRX brut est a la base
0, la copie liftée a la base `0x31000000`.

### 2.3 La table liftée exporte les six NID

`out-gta/ppu/table.cpp` (meme table pour rc2, `ports/ps3-port-rc2/lift/ppu/table.cpp`) :

```
ligne 39 :  {"libsysmodule", "out-gta/gen/reloc/libsysmodule.elf", true,
             0x31000000, 0x31008a68, 0x31011e90, 0x31009900}
```

18 exports `cellSysmodule` (`:23291-23308`). Les six importes :

| NID | nom | OPD | code (OPD[0]) | TOC (OPD[1]) |
|---|---|---|---|---|
| `0x63FF6FF9` | `cellSysmoduleInitialize` | `0x31009910` | `0x310038d8` | `0x31011e90` |
| `0x96C07ADF` | `cellSysmoduleFinalize` | `0x31009918` | `0x31003900` | `0x31011e90` |
| `0x5A59E258` | `cellSysmoduleIsLoaded` | `0x310098a0` | `0x31001600` | `0x31011e90` |
| `0x32267A31` | `cellSysmoduleLoadModule` | `0x31009890` | `0x3100088c` | `0x31011e90` |
| `0x112A5EE9` | `cellSysmoduleUnloadModule` | `0x31009898` | `0x31000f24` | `0x31011e90` |
| `0xA193143C` | `cellSysmoduleSetMemcontainer` | `0x31009920` | `0x31003928` | `0x31011e90` |

Chaque `code` est une entree de `functions[]` et un corps lifté non trivial :
`out-gta/ppu/libsysmodule_000.cpp:616-1060` pour `f_3100088c`
(`cellSysmoduleLoadModule`, ~450 lignes de code PPU lifté), `:1544+` pour
`f_31001600` (`IsLoaded`). Le corps construit les codes de la reference a
l'identique : `0 + -2147418112` (`0x80010000`) puis `| 0x2002` = `0x80012002`
(`:634`), `| 0x2003` = `0x80012003` (`:1782`), `| 0x20ff` = `0x800120ff`
(`:790`), `| 0x2001` = `0x80012001` (`:1018`).

A noter pour la regle du projet « jamais comparer une adresse de descripteur a
une borne de code » : l'OPD (`0x310098xx`) est **dans le segment RW**
`0x31008a70-0x31009f7c`, pas dans le texte `0x31000000-0x31008a68`. Le test
verifie les deux separement (OPD dans RW, `OPD[0]` dans le texte).

### 2.4 Le module est charge avant le titre

`liblv2.elf` est le meme fichier dans les quatre ports et dans RDR
(sha256 `8ccbc02f77c289118c8d172cebb9afa96faf440e4e4524ee64b6ef04b8fd7b0f`).
Le thread principal du runtime demarre sur son entree
(`main.cpp:329`, `image::images[lv2].entry`), et c'est `module_start` de
`liblv2` qui charge les modules firmware par chemin. Mesure sur un run reel de
RDR avec le meme binaire (`gowa-runA.log`) :

```
:18  0.048525  ppu: thread 0x1000000 'main_thread' start entry opd 0x30013bd8   <- entree liblv2
:22  0.062288  loader: loaded libsysmodule (...libsysmodule.elf) text 0x31000000-0x31008a68
:23  0.062297  prx: load '/dev_flash/sys/external/libsysmodule.sprx' -> 0x23000a00 (LLE, start 0x31009900)
:27  0.062693  loader: loaded libgcm_sys ...       <- module_start de libsysmodule
:34  0.063228  loader: loaded libsre ...
:37  0.063274  prx: started 'libsysmodule.sprx'
:43  0.064302  loader: loaded libfs ...
:59  0.064890  vm: sys_vm_memory_map ...           <- suite de module_start, puis le titre
```

La sequence `libgcm_sys` / `libsre` / `libfs` juste apres
`started 'libsysmodule.sprx'` est `sysmoduleModuleStart` qui charge
`DEFAULT_MODULES` (`cellSysmodule.cpp:534-673`) : c'est bien le firmware
`libsysmodule` qui tourne, pas une coquille. Le titre n'execute aucune instruction
avant que `module_start` de `liblv2` ne rende la main, soit apres 0.0632, quand
`libsysmodule` est deja charge et demarre.

### 2.5 La resolution effective

`ppu_runtime.cpp:181-206` : `resolve()` cherche d'abord un export
`(module, NID)` dont l'image est chargee (`loader::image_loaded`), puis un
handler HLE, puis `kNone`. `kNone` est **retente a chaque appel**
(`:656-658`), donc meme un appel precoce se resout des que l'image est chargee.
Ici l'image est chargee au boot, avant le titre.

Aucun handler ne peut faire de l'ombre : `runtime/src/hle/` contient 38 entrees (sources et en-tetes)
et **aucun ne mentionne `cellSysmodule`** (ni nom, ni NID). Il n'y a donc ni
handler mort a supprimer, ni handler a ecrire.

---

## 3. Verdict par fonction

| fonction | NID | verdict |
|---|---|---|
| `cellSysmoduleInitialize` | `0x63FF6FF9` | **LLE, rien a faire** — export lifté, no-op `CELL_OK` comme la console |
| `cellSysmoduleFinalize` | `0x96C07ADF` | **LLE, rien a faire** — idem |
| `cellSysmoduleIsLoaded` | `0x5A59E258` | **LLE, rien a faire** — etat de module rendu par le firmware (`CELL_OK` / `0x80012003`) |
| `cellSysmoduleLoadModule` | `0x32267A31` | **LLE, rien a faire** — le firmware appelle `sys_prx_load_module` (notre lv2) |
| `cellSysmoduleUnloadModule` | `0x112A5EE9` | **LLE, rien a faire** — idem, `sys_prx_stop/unload` |
| `cellSysmoduleSetMemcontainer` | `0xA193143C` | **LLE, rien a faire** — interroge `sys_memory_container_get_size` |

Pas de refus a ecrire, pas de tampon a proteger : aucun des six ne prend de
pointeur de sortie. Le seul voisin qui ecrit dans l'appelant est
`cellSysmoduleGetImagesize` (`0x1EF115EF`, ecrit `u32 image_size`,
`cellSysmodule.cpp:1023-1056`) et il n'est importe par aucun des quatre titres ;
il est exporte par le meme PRX, donc couvert de la meme facon s'il apparait.

---

## 4. La reserve, et ce qui la leverait

1. **lego et ssx n'ont pas de table liftée dans leur checkout.** `ps3-port-lego-avengers`
   et `ps3-port-ssx` ont `port.json` et `Game/fw/libsysmodule.elf` (59816 o,
   sha256 `cb794e93…`) mais pas de `lift/ppu/table.cpp` ; seul rc2 en a un, et gta
   passe par `out-gta`. Le verdict pour ces deux titres repose sur le meme
   fichier firmware, le meme `liblv2` et le meme pipeline, pas sur une table
   mesuree chez eux. C'est exactement la reserve de la decision LLE.
2. **Ce qui ferait tomber le verdict** : un port dont `files.firmware` ne
   contient plus `libsysmodule`, ou un `Game/fw/libsysmodule.elf` absent (le
   `lift.sh:41` echouerait alors, il ne produirait pas un module vide). Dans ce
   cas `resolve()` rend `kNone`, le log ecrit
   `unimplemented cellSysmodule::cellSysmoduleLoadModule (0x32267a31)`
   (`ppu_runtime.cpp:942`) et `r3 = 0` (`:945`). C'est le defaut general de la
   ligne `01-ecarts.md:166` — un `r3 = 0` de succes pour quelque chose qui n'a pas
   tourne — mais il se corrige dans le chemin `kNone`, pas par un handler
   `cellSysmodule` : un refus par fonction ne rendrait pas le module charge.
3. **L'ordre ne peut pas mordre ici** : le PRX est charge pendant
   `module_start` de `liblv2`, avant l'entree du titre, et `kNone` est retente.
   Il n'y a pas de `kHle` mis en cache pour ces NID puisqu'aucun handler
   n'existe.

---

## 5. Preuve executee

```
$ g++ -std=c++17 -O2 -Wall -Wextra -o /tmp/opencode/work/sysmod/sysmod_test \
      /tmp/opencode/work/sysmod/sysmod_test.cpp
$ /tmp/opencode/work/sysmod/sysmod_test | grep -c '^PASS'
100
$ /tmp/opencode/work/sysmod/sysmod_test | tail -1
VERDICT: LLE -- every import is served by libsysmodule (0 failed)
$ echo $?
0
```

Extrait (deux lignes par import ; sortie complete dans
`/tmp/opencode/work/sysmod/sysmod_test.out`) :

```
PASS export cellSysmoduleInitialize 0x63FF6FF9
PASS   entry point inside the lifted text -- code 0x310038d8 toc 0x31011e90
PASS export cellSysmoduleFinalize 0x96C07ADF
PASS   entry point inside the lifted text -- code 0x31003900 toc 0x31011e90
PASS export cellSysmoduleIsLoaded 0x5A59E258
PASS   entry point inside the lifted text -- code 0x31001600 toc 0x31011e90
PASS export cellSysmoduleLoadModule 0x32267A31
PASS   entry point inside the lifted text -- code 0x3100088c toc 0x31011e90
PASS export cellSysmoduleUnloadModule 0x112A5EE9
PASS   entry point inside the lifted text -- code 0x31000f24 toc 0x31011e90
PASS export cellSysmoduleSetMemcontainer 0xA193143C
PASS   entry point inside the lifted text -- code 0x31003928 toc 0x31011e90
```


Le test (`/tmp/opencode/work/sysmod/sysmod_test.cpp`, sortie complete dans
`sysmod_test.out`) verifie, sans rien modifier :

- les cinq `CELL_SYSMODULE_ERROR_*` par `static_assert` (`0x80012001` …
  `0x800120ff`) ;
- le PRX : taille 59816, magic ELF, ELF64 MSB, `e_type 0xffa4`, 3 `PT_LOAD`,
  `LOAD` R+X `0x8a68` a la base 0 (donc non relocalise), et la copie relocalisee
  (`e_entry 0x31009900`, meme taille) ;
- pour chacun des six : export present avec le bon NID, image = `libsysmodule`,
  OPD non nul et dans le segment **RW** de l'image, `OPD[0]` dans le texte,
  `OPD[1]` = TOC de l'image, `OPD[0]` present dans `functions[]`, corps lifté
  present dans `libsysmodule_000.cpp` ;
- que le corps lifté construit bien `0x80010000 | 0x2001/0x2002/0x2003/0x20ff` ;
- qu'aucun des six ne prend de tampon de sortie et que le seul ecrivain
  (`GetImagesize 0x1EF115EF`) est hors du lot ;
- zero occurrence de `cellSysmodule` dans `runtime/src/hle/*` ;
- `libsysmodule` dans `files.firmware` de lego, rc2, ssx et dans
  `recomp/images-gta.json` ;
- la table rc2 : 3 imports `cellSysmodule`, tous couverts.

Le meme binaire lance sur une racine inexistante echoue (`4 check(s) failed`) :
le test n'est pas vert par construction.

---

## 6. Diff

Aucune modification du depot. `git status --porcelain` dans
`.agents/worktrees/hle-conformite` ne montre que des fichiers non suivis d'un
autre lot (`sceNpClans`, puis `sceNpTus` pendant la session) ; rien de ce
travail. Les livrables sont hors depot :

```
/tmp/opencode/work/sysmod/sysmod_test.cpp
/tmp/opencode/work/sysmod/sysmod_test       (binaire)
/tmp/opencode/work/sysmod/sysmod_test.out
/tmp/opencode/work/sysmod/sysmod.diff       (diff des fichiers crees)
/tmp/opencode/fiches/sysmodule-justification.md
```
