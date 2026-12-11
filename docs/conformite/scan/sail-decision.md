# cellSail — HLE, LLE ou rien

Portée : les 37 imports `cellSail` de `lego` (aucun handler chez nous), la référence
RPCS3, la présence du PRX firmware, ses dépendances, et la décision. Lecture seule,
aucun build, aucun lancement, aucune donnée de jeu lue.

Chemins : les références RPCS3 sont relatives à
`/root/Dev/ps3/refs/rpcs3/rpcs3/` (copie de 1211 lignes pour `cellSail.cpp`) ; une
copie plus récente existe sous `/tmp/rpcs3src/rpcs3/` (1345 lignes). Les deux
coïncident sur l'état des 37 imports ; elles diffèrent sur le corps de
`PlayerDestroyDescriptor` (la récente déalloue) et sur 18 entrées sans nom
(`cellSail_XXXXXXXX`). Les numéros cités sont ceux de `refs/`. Le runtime et les
scans sont ceux de ce worktree.

Preuve d'inventaire, reproductible :

```
python3 tools/inventory.py fw/4.91/libsail.prx ref/nid_db.json /tmp/libsail.json
# libsail.prx: 203400 bytes, entry 0x0
# imports: 12 modules, 90 functions (83 named)
# exports: [('', 4), ('cellSail', 137)]
```

---

## Antécédents (ce qui était déjà établi, et où)

| antécédent | ce qu'il établit | usage ici |
|---|---|---|
| `docs/conformite/00-inventaire.md:49` | `cellSail` : 124 entrées, 82 stubs, 0 handler, 0/37 imports servis | point de départ, confirmé |
| `docs/conformite/00-inventaire.md:699-739` | les 37 lignes de lego avec leur état RPCS3 | recoupé ligne à ligne, identique |
| `docs/conformite/scan/sweep-modules.json:829` | « 124 entrées dont 82 UNIMPLEMENTED et 16 todo ; 42 réelles » | le compte global |
| `docs/conformite/scan/lle-path.md:230` | `libsail` : 137 exports, dépend de pamf/dmux/vdec/adec/vpost/spurs/sysmodule | chiffres d'imports, mesurés ici de nouveau |
| `docs/conformite/scan/lle-path.md:329` | libsail proposé en LLE, **en dernier**, risque élevé | la recommandation générale existante |
| `docs/conformite/scan/prx-lle.json:484-487` | `libsail.sprx` flag 0 | confirmé dans `sys_prx.cpp:108` |
| `docs/conformite/scan/pamf-impl.md:63-92` | libsail importe **16** `cellPamf`, dont 10 hors des 8 de lego | dépendance de rang 1, déjà instruite |
| `docs/conformite/scan/pamf-impl.md:5e vigilance` | tant que pamf manque, libsail reçoit `r3=0` et son état est faux sans erreur | le risque central de la voie LLE |
| `docs/JOURNAL.md:9` (port lego) | un run de 240 s, cinématique incluse, **aucun appel `cellSail`/`cellPamf`** | la mesure qui décide |
| `AGENTS.md` §« Never a fake success » | `CELL_OK` d'une fonction qui n'a rien fait est interdit | élimine le HLE tel que RPCS3 le fait |

Trou assumé : le run de 480 s qui atteint le menu (`docs/JOURNAL.md:8`) n'est pas
documenté sur ce point. La mesure manquante est nommée en §6.

---

## 1. Les 37 imports, par famille

`lego` importe 37 des 124 entrées que RPCS3 enregistre. Aucune n'est un `Future*`
(la famille « future » n'est pas importée du tout) et aucune n'est un
`PlayerSubscribeEvent`/`Unsubscribe`/`ReplaceEventHandler` : **la famille `event`
est vide**. Les événements n'arrivent au titre que par le callback passé à
`PlayerInitialize2` — qui n'est **pas** importé non plus.

| famille | # | fonctions (NID) | état réf. |
|---|---|---|---|
| init / term | 4 | `MemAllocatorInitialize` (346EBBA3), `PlayerInitialize` (17932B26), `PlayerFinalize` (18B4629D), `PlayerBoot` (BDF21B0F) | 1 réel, 2 partiels, **1 stub** |
| config joueur | 3 | `SetSoundAdapter` (1139A206), `SetGraphicsAdapter` (18BCD21B), `SetRepeatMode` (FC5BAF8A) | 3 réels |
| descripteur / playlist | 7 | `DescriptorSetAutoSelection` (76B1A425), `DescriptorSetEs` (0D0C2F0C), `DescriptorOpen` (C044FAB1), `DescriptorClose` (15FD6A2A), `PlayerCreateDescriptor` (D7938B8D), `PlayerDestroyDescriptor` (FC839BD4), `PlayerAddDescriptor` (7C8DFF3B) | 2 réels, 2 partiels, **3 stubs** |
| lecture | 4 | `PlayerOpenStream` (34ECC1B9), `PlayerCloseStream` (85BEFFCC), `PlayerStart` (E535B0D3), `PlayerStop` (EBA8D4EC) | **4 stubs** |
| sound adapter | 6 | `Initialize` (3D0D3B72), `Finalize` (D1462438), `SetPreferredFormat` (1C9D5E5A), `GetFormat` (F25F197D), `GetFrame` (7EB8D6B5), `UpdateAvSync` (EEC22809) | 4 réels, 1 partiel, 1 stub |
| graphics adapter | 7 | `Initialize` (1C983864), `Finalize` (76488BB1), `SetPreferredFormat` (2E3CCB5E), `GetFormat` (FFD58AA4), `GetFrame` (0247C69E), `UpdateAvSync` (44A20E79), `PtsToTimePosition` (1872331B) | 3 réels, 2 partiels, **2 stubs** |
| source | 6 | `SourceInitialize` (9D30BDCE), `SourceFinalize` (EE724C99), `SourceNotifyCallCompleted` (764EC2D2), `SourceNotifyInputEos` (54C53688), `SourceNotifyStreamOut` (95EE1695), `PlayerRegisterSource` (BEDCCC74) | **6 stubs** |
| **total** | **37** | | **13 réels, 7 partiels, 17 stubs** |

Les trois familles qui portent la lecture — `lecture`, `source`, et les deux appels
de cycle de vie qui ouvrent et ferment un flux — sont **entièrement vides** chez la
référence. C'est le fait qui structure toute la décision : ce n'est pas « 17 stubs
sur 37 » (un peu moins de la moitié), c'est « 100 % des stubs sont exactement là où
le travail se fait ».

---

## 2. Ce que la référence fait vraiment, famille par famille

### 2.1 init / term — un vrai, deux coquilles, un mensonge

| fonction | `refs/…/cellSail.cpp` | corps |
|---|---|---|
| `MemAllocatorInitialize` | `:35-42` | réel : `pSelf->callbacks = pCallbacks`, rend `CELL_OK` |
| `PlayerInitialize` | `:616-620` | **`UNIMPLEMENTED_FUNC` → `CELL_OK`** |
| `PlayerFinalize` | `:651-666` | `todo`, puis corps réel : remet `registered=false` sur les deux adaptateurs |
| `PlayerBoot` | `:776-798` | réel à 80 % : pose `booted=true`, émet `PLAYER_STATE_CHANGED(BOOT_TRANSITION)` puis `PLAYER_CALL_COMPLETED(BOOT)` ; le `// TODO: Do stuff here` est le lancement effectif |

`PlayerInitialize` est le point d'entrée de la famille et il rend `CELL_OK` sans
rien écrire. Conséquence non hypothétique : `cellSailPlayerFinalize` et
`cellSailPlayerBoot` lisent `pSelf->callback` et `pSelf->sAdapter` ; après un
`Initialize` qui n'a rien posé, `Boot` appelle `pSelf->callback(...)` sur un
pointeur **que le jeu n'a jamais fourni par cette voie** (les 4 premiers appels de
`PlayerInitialize2` renseignent `callback`, `callbackArg`, `attribute`,
`resource` — `:631-636`). RPCS3 ne plante pas sur le chemin `lego` uniquement
parce que `lego` n'appelle pas encore `Boot`.

### 2.2 config joueur — trois setters réels, et un bug à ne pas recopier

`SetSoundAdapter` (`:680`), `SetGraphicsAdapter` (`:696`) et `SetRepeatMode`
(`:1011`) écrivent réellement. `SetGraphicsAdapter` pose `registered = true`
(`:709`) alors que `SetSoundAdapter` le fait aussi ; `GraphicsAdapterInitialize`
pose lui aussi `registered = true` (`:305`) — ce qui rend `GraphicsAdapterFinalize`
inatteignable sans passer par `PlayerFinalize`, qui est le seul à remettre le
drapeau à zéro. C'est cohérent avec l'usage réel (le joueur possède l'adaptateur,
le finalize est fait par le joueur), pas avec le contrat apparent.

**`PlayerAddDescriptor` (`:800-816`) contient une erreur d'indice** : le tableau est
`registeredDescriptors[2]` (`cellSail.h:1196`) et le corps fait
`pSelf->descriptors++; registeredDescriptors[pSelf->descriptors] = pDesc;` sous
garde `descriptors < 3`. Le deuxième ajout écrit à l'indice **2**, hors du tableau,
donc sur `paused`/`booted` (`cellSail.h:1197-1198`). Une implémentation qui
recopierait cette logique comme spécification corromprait l'état du lecteur.

### 2.3 descripteur / playlist — la seule vraie machinerie, et elle dépend de pamf

`PlayerCreateDescriptor` (`:818-866`) est le seul endroit de tout le fichier qui
touche à un conteneur : pour `CELL_SAIL_STREAM_PAMF`, il ouvre l'URI
`x-cell-fs://` par le VFS, alloue un tampon à la taille du fichier, lit tout, puis
appelle `cellPamfReaderInitialize` (`:849`) **en ignorant le code de retour**
(`[[maybe_unused]]`). `DescriptorCreateDatabase` (`:123-140`) recopie ensuite le
`CellPamfReader` de 128 octets dans le tampon du jeu.

`DescriptorOpen`, `DescriptorClose` et `DescriptorSetEs` sont des
`UNIMPLEMENTED_FUNC` (respectivement `:149`, `:155`, `:161`). Un descripteur créé
par la référence ne peut donc jamais être ouvert.

### 2.4 lecture — quatre `UNIMPLEMENTED_FUNC`, sans exception

`PlayerOpenStream` (`:909`), `PlayerCloseStream` (`:915`), `PlayerStart` (`:975`)
et `PlayerStop` (`:981`) sont vides et rendent `CELL_OK`. Un titre qui joue un film
reçoit « démarré » et n'aura jamais de première image : la boucle de lecture
n'existe pas.

### 2.5 sound adapter — quatre réels, un partiel, un stub

`Initialize` (`:191`), `Finalize` (`:215`), `SetPreferredFormat` (`:232`) et
`GetFormat` (`:263`) sont réels ; `GetFrame` (`:241`) valide (`initialized`,
`registered`, `samples > 2048`) puis rend `CELL_OK` **sans écrire `pInfo`** ;
`UpdateAvSync` (`:272`) et `PtsToTimePosition` (`:278`) sont vides. Un adaptateur
sonore « initialisé » par cette référence ne peut pas fournir une seule trame :
`GetFrame` rend un succès et laisse la structure de sortie intacte.

### 2.6 graphics adapter — même forme, un cran plus vide

`Initialize` (`:284`) est réel (copie 5 callbacks + `arg`, pose
`initialized`/`registered`) ; `SetPreferredFormat` (`:327`) et `GetFormat` (`:349`)
sont réels ; `Finalize` (`:310`) et `GetFrame` (`:336`) sont des `todo` avec le
même défaut — `GetFrame` ne remplit pas `pInfo` ; `UpdateAvSync` (`:358`) et
`PtsToTimePosition` (`:364`) sont vides.

### 2.7 source — six stubs, dont un qui n'est pas un callback

`SourceInitialize` (`:448`), `SourceFinalize` (`:454`),
`SourceNotifyCallCompleted` (`:460`), `SourceNotifyInputEos` (`:466`),
`SourceNotifyStreamOut` (`:472`) et `PlayerRegisterSource` (`:668`) sont tous
`UNIMPLEMENTED_FUNC`. À noter pour la lecture du fichier : les cinq
`SourceNotify*Completed` (`:490`, `:496`, `:502`, `:508`, `:520`) sont marqués
`cellSail.fatal("… unexpected function")` et commentés « these functions shouldn't
exist » dans le `DECLARE` (`:1139`) ; `libsail.prx` ne les exporte effectivement
pas (mesuré, §4).

### 2.8 Ce que la référence n'est pas

Sur ce fichier précis, la référence est une **reproduction d'observation**, pas une
spécification : 82 entrées sur 124 n'ont pas de corps, `AddDescriptor` écrit hors
tableau, `GetFrame` rend un succès sans écrire, `CreateDescriptor` ignore l'erreur
de `cellPamfReaderInitialize`, et 18 NID exportés par le firmware n'ont même pas de
nom (mesuré, §4). Recopier ce fichier, c'est transférer ses bugs ; s'en écarter,
c'est deviner le contrat. Les deux sont exclus par `AGENTS.md`.

---

## 3. `g_prx_list` : oui à 0, mais sous un autre nom — et 0 ne charge rien

**Il n'y a pas d'entrée `cellSail.sprx`.** Le module firmware s'appelle
`libsail.sprx`, et il est à **0** :

```
refs/…/lv2/sys_prx.cpp:108    { "libsail.sprx", 0 },
refs/…/lv2/sys_prx.cpp:109    { "libsail_avi.sprx", 0 },
refs/…/lv2/sys_prx.cpp:110    { "libsail_rec.sprx", 0 },
```

Sémantique, au même fichier : `ignore = g_prx_list[name] != 0` (`:226`), donc
**0 = ne pas ignorer = charger en LLE** quand le module est demandé. Deux autres
lecteurs confirment : `sys_prx.cpp:233` (chemin complet hors `/dev_flash`) et
`PPUThread.cpp:4257` (`is_ignored`, même règle pour le scan de répertoire).

Trois précisions qui changent la conclusion pratique :

1. **Flag 0 ne signifie pas « chargé ».** Le PRX n'est chargé que si le titre le
   demande, par `sys_prx_load_module("/dev_flash/sys/external/libsail.sprx")` ou par
   `cellSysmoduleLoadModule(0x1d)` (`SAIL`, `scan/system.json:196`). Un import de
   bibliothèque `cellSail` est servi par le **module HLE statique**, enregistré
   comme tel (`PPUModule.cpp:290`). Les deux chemins coexistent : c'est le titre qui
   choisit, à l'exécution.
2. **Si le PRX est chargé, ses 137 exports écrasent le HLE NID par NID.** Mesuré :
   `libsail.prx` exporte **137** entrées sous la bibliothèque `cellSail` (module
   interne `cellSail_Library`, TOC `0x2eee0`, 2 `PT_LOAD`, **pas de `PT_TLS`**).
   RPCS3 n'en enregistre que 124, dont **18 sans nom** et **5 qu'il enregistre mais
   que le firmware n'exporte pas** (`SourceNotify*Completed`). Il n'existe donc
   aucune surface HLE complète pour cette bibliothèque.
3. **Chez nous, `resolve()` est paresseux et l'image doit être déjà chargée** au
   premier appel : `export` d'une image chargée → HLE → `kNone`
   (`runtime/src/ppu_runtime.cpp:181-205`). Le `load()` d'une image absente du
   manifeste rend un PRX factice `image = -1` et logue `(HLE)`
   (`runtime/src/lv2/prx.cpp:40-47`) ; ce n'est pas une erreur. **Aujourd'hui, un
   appel `cellSail` atterrit donc sur `kNone` : `r3 = 0`, et une ligne
   `unimplemented cellSail::<nom> (NID)` (`ppu_runtime.cpp:942`).**

Autrement dit, la question « HLE ou LLE » n'est pas tranchée par `g_prx_list` : le 0
dit seulement que **si** le PRX arrive, il sera exécuté. La vraie question est de
savoir si quelqu'un appelle.

---

## 4. Dépendances : 12 modules, 90 imports, 48 sans fournisseur

La référence ne déclare aucune liste de dépendances ; le seul indice dans le source
est `#include "cellPamf.h"` (`:6`) et l'appel `cellPamfReaderInitialize` (`:849`).
L'ensemble réel est la table d'imports du PRX, mesurée :

| module importé | f. | fournisseur aujourd'hui | flag RPCS3 |
|---|---|---|---|
| `sysPrxForUser` | 19 | **LLE** (`liblv2`, 158 exports) | 0 |
| `cellPamf` | 16 | **aucun** (pas de PRX dans `fw/4.91/`, 0 handler) | **1** (`sys_prx.cpp:102`) |
| `cellDmux` | 13 | **aucun** (0 handler) | **1** (`:67`) |
| `libvdec` | 10 | LLE déclaré (port) **+** override HLE par défaut (`hle/cellVdec.cpp:525`) | 1 (`:172`) |
| `cellAdec` | 8 | **aucun** (0 handler) | **1** (`:39`) |
| `sys_fs` | 5 | **LLE** (`libfs`, 93 exports) | 0 |
| `cellApostSrcMini` | 5 | **aucun** (module « absent » chez RPCS3, pas de PRX) | 0 (`:45`) |
| `cellSpurs` | 4 | **LLE** (`libsre`, 149 exports) | 0 |
| `cellSysmodule` | 4 | **LLE** (`libsysmodule`) | 1 (`:119`) |
| `cellVpost` | 4 | **aucun** (0 handler ; PRX non présent) | 0 (`:174`) |
| `cellMp4` | 1 | **aucun** (module « absent ») | 0 (`:97`) |
| `cellSailAvi` | 1 | **aucun** (module « absent ») | 0 (`:109`) |

> **Mis a jour le 2026-12-11** : les modules donnes dans ce tableau comme
> « absents, pas de PRX » sont dans `dev_flash/sys/external/` et, pour cinq
> d'entre eux, deja dechiffres et charges par le port lego : `port.json` liste
> `libpamf`, `libapostsrc_mini`, `libvpost`, `libmp4`, `libsail_avi` dans
> `files.firmware`, et `lift/ppu/table.cpp:56-77` declare 19 images dont
> `libpamf.elf` (16 exports `cellPamf`), `libvpost.elf`,
> `libapostsrc_mini.elf`, `libmp4.elf`, `libsail_avi.elf` et `libsail.elf`.
> `libdmux.sprx` existe aussi dans dev_flash, mais n'est lifte par aucun port.
> Cote HLE, `cellPamf` n'a plus « 0 handler » mais 18 corps, et `cellAdec` n'est
> pas vide non plus : 10 refus nommes (`runtime/src/hle/cellAdec.cpp`), 0 corps.
> La colonne « fournisseur » et le total « 42/90 » de cette section ne decrivent
> donc plus l'arbre.
> Source : `ls /root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external`,
> `ports/ps3-port-lego-avengers/{port.json,Game/fw/,lift/ppu/table.cpp}`,
> `runtime/src/hle/`.

**42 des 90 imports ont un fournisseur, 48 n'en ont aucun** — et les 48 sont
exactement les familles média : pamf, dmux, adec, vpost, apost, mp4, avi. Les 7 NID
que `ref/nid_db.json` ne nomme pas sont tous dans `cellMp4`, `cellSailAvi` et
`cellApostSrcMini`, c'est-à-dire dans les trois modules qui n'ont de toute façon
aucun handler.

Le point décisif n'est pas le compte, c'est **la forme** des manquants : `libpamf`,
`libdmux`, `libadec` sont à **flag 1** chez RPCS3, c'est-à-dire conçus pour être
HLE ; `libpamf` n'existe même pas dans `fw/4.91/` (47 PRX, aucun pamf). Ce ne sont
pas des modules qu'on va chercher, ce sont des modules qu'il faut écrire. `pamf` est
en cours (`scan/pamf-impl.md`) ; `dmux` et `adec` ne le sont pas.

Côté noyau, en revanche, la voie est propre : le code de `libsail.prx` n'utilise que
**14 numéros de syscall** (`1, 25, 44, 100-102, 104-108, 110, 141, 871`), et les 14
sont implémentés (`runtime/src/lv2/syscall_table.h`). Aucun trou de ce côté.

---

## 5. Décision : **rien** aujourd'hui

### 5.1 HLE écarté — pour trois raisons, dont une suffirait

1. **Ce serait un faux succès, par construction.** La seule chose implémentable sans
   codec, c'est init/term et des setters. Or `PlayerInitialize` rend `CELL_OK` sans
   rien poser chez la référence, et c'est précisément ce que `AGENTS.md` interdit :
   « `CELL_OK` from something that did not run tells the caller its state was
   created when it was not ». Rendre un code d'erreur à la place, c'est choisir un
   `CELL_SAIL_ERROR_*` que personne ne peut vérifier : le contrat de la console sur
   un appel valide n'est écrit nulle part dans les 28 refs.
2. **Aucune structure n'est disponible.** `CellSailPlayer`, `CellSailDescriptor`,
   `CellSailSoundAdapter`, `CellSailGraphicsAdapter` font tous `CHECK_MAX_SIZE(…,
   0x100)` dans `cellSail.h` — c'est un plafond posé par RPCS3, pas une taille
   connue. Écrire un handler, c'est retranscrire une disposition de mémoire depuis
   une reproduction, exactement l'erreur que `AGENTS.md` liste trois fois.
3. **C'est du code mort.** Le seul indice d'exécution disponible dit zéro appel
   (`docs/JOURNAL.md:9`) pendant que la cinématique d'intro défile et que le titre
   avance. Un handler écrit maintenant ne serait jamais exécuté, donc jamais
   prouvé.

Et la version « minimale » ne protège rien : `lego` appelle `PlayerInitialize`
(1 argument), pas `PlayerInitialize2` — celui qui reçoit le callback. Un
`PlayerInitialize` qui rendrait `CELL_OK` laisserait le titre appeler `Boot`, qui
sauterait sur un callback nul. Un refus nommé serait plus honnête, mais il existe
déjà, gratuitement, NID par NID : c'est la ligne `unimplemented cellSail::…` de
`ppu_runtime.cpp:942`.

### 5.2 LLE écarté **maintenant**, pas écarté en principe

Mécaniquement, c'est une ligne et un fichier. Le PRX est disponible et déjà
déchiffré (`fw/4.91/libsail.prx`, ELF, 203 400 o, 2 `PT_LOAD`, pas de TLS), il
exporte les 37 NID que `lego` importe (**0 manquant**, mesuré), et son code
n'utilise que des syscalls implémentés. La chaîne de lift sait traiter ce cas
(`layout_for` + `prx_relocate`, comme `libvdec`).

Ce qui l'interdit aujourd'hui, c'est **48 imports sans fournisseur** (§4). Le
firmware recevrait `r3 = 0` sur « 0 flux », « 0 entry point », « offset 0 », et
construirait un état faux **sans qu'aucune erreur n'apparaisse** — le mode d'échec
que `AGENTS.md` décrit avec `libnet`, où le titre s'est arrêté minutes plus tard,
à 7 081 frame flips de zéro, sur une cause sans rapport apparent. Ajouter la ligne
maintenant, c'est fabriquer ce scénario.

### 5.3 Rien, avec le déclencheur écrit

Le runtime actuel est déjà dans le bon état : nommé, visible, sans mensonge. Rien à
écrire, rien à déclarer.

Le déclencheur est une ligne de journal, pas une opinion : la première occurrence
de `unimplemented cellSail::` dans un run de `lego`. À ce moment-là, dans cet
ordre :

1. **Mesurer** quels NID sont appelés, et à quel moment (avant ou après le menu).
   C'est ce sous-ensemble, et lui seul, qui justifie du travail.
2. **Servir `cellPamf`** (union de 18 NID, `scan/pamf-impl.md` §1.2). Sans lui,
   `CreateDescriptor` échoue et tout le reste est décoratif.
3. **Servir `cellDmux`/`cellDmuxPamf` et `cellAdec`** — ce sont eux qui font la
   lecture, et ils sont HLE par conception. `runtime/src/media/ff_decoder.cpp`
   fournit déjà le décodage H.264/MPEG-2 sur paquets ES : la couche manquante est
   le dépaquetage, pas le codec.
4. **Alors seulement**, la ligne LLE.

### 5.4 La ligne exacte, le jour où elle s'applique

Fichier : `/root/Dev/ps3/ports/ps3-port-lego-avengers/port.json`, tableau
`files.firmware` (lignes 24-33) :

```json
    "firmware": [
      "liblv2",
      "libsysmodule",
      "libsre",
      "libgcm_sys",
      "libfs",
      "libvdec",
      "libsmvd2",
      "libspurs_jq",
      "libsail"
    ],
```

Coût réel de cette ligne, à ne pas sous-estimer :

- **Le fichier joueur est obligatoire.** `tools/lift.sh:41` refuse de démarrer si
  `Game/fw/libsail.elf` manque, en nommant le fichier attendu. Une ligne ajoutée
  sans le fichier casse le lift de quiconque n'a pas le dump — c'est-à-dire tout le
  monde sauf le porteur du firmware.
- **Le gate d'exports devient bloquant** : les **137** exports nommés de
  `cellSail` doivent chacun avoir une ligne, un OPD non nul égal à celui du PRX, et
  une entrée dans `functions[]` (`CMakeLists.txt:204-243`,
  `tools/check_export_coverage.py`). 18 d'entre eux n'ont même pas de nom connu :
  ils passeront le gate (le gate vérifie les adresses), mais resteront anonymes dans
  les journaux.
- **`sys_prx_get_module_id_by_name` échoue toujours** chez nous
  (`runtime/src/lv2/prx.cpp:78`, `0x8001112E`). Si `libsail` cherche un pair par
  nom au démarrage, il le croira absent ; c'est à vérifier dans le premier journal,
  pas à supposer.

### 5.5 Risque de la décision « rien »

Faible et nommé : si `lego` appelle `cellSail` **et** interprète `r3 = 0` comme un
succès, l'échec apparaîtra plus loin que la ligne `unimplemented` qui l'aura causé.
C'est exactement pourquoi la première action du déclencheur est de lire le journal
et non d'écrire un handler. Le coût de l'attente est nul : aucun des 37 NID n'est
appelé dans le seul run documenté, et le titre atteint son menu sans eux.

---

## 6. Ce qu'il faut mesurer pour changer d'avis

| preuve | comment | ce qu'elle tranche |
|---|---|---|
| le run de 480 s (`JOURNAL.md:8`) contient-il `cellSail` ? | `grep -c 'cellSail\|cellPamf'` sur le journal conservé | si 0 : « rien » est confirmé au-delà du run de 240 s |
| quels NID, dans quel ordre ? | `PS3BASE_RESOLVE_LOG=1`, puis les lignes `unimplemented cellSail::*` | le sous-ensemble à traiter, et si `PlayerInitialize` est suivi de `Boot` |
| le titre charge-t-il le PRX lui-même ? | chercher `load '/dev_flash/sys/external/libsail.sprx'` et `(HLE)` dans le journal | si `(HLE)` : `cellSysmoduleLoadModule(0x1d)` a été appelé sans PRX lifté, la ligne LLE devient prioritaire |
| les 137 exports sont-ils liftables ? | `tools/check_lle_exports.py` sur `fw/4.91/libsail.prx` | le vrai coût du gate, avant d'ajouter la ligne |
| `libsail` cherche-t-il un pair par nom ? | première ligne `get_module_id_by_name('…') -> unknown` après chargement | si oui, `prx.cpp:78` devient un prérequis |
| un `.pamf` existe-t-il dans le paquet ? | magie `PAMF` à `0x800` dans les `GAME*.DAT` | si aucun : la voie média est morte et « rien » devient définitif |

---

## 7. Réponse courte

`cellSail` n'est pas dans `g_prx_list` : c'est `libsail.sprx`, à **0**, donc LLE
**si** quelqu'un le charge. Personne ne le charge, et personne ne l'appelle : le
seul run documenté de `lego` traverse la cinématique d'intro et va jusqu'au menu
avec zéro appel. La référence n'offre rien d'utilisable là où le travail se fait
(lecture 4/4, source 6/6, `PlayerInitialize` vide), et ses 13 « vrais » corps sont
des setters dont un écrit hors tableau. La voie LLE est propre côté noyau (14
syscalls, tous implémentés, 37/37 NID exportés) mais bute sur 48 imports média sans
fournisseur, dont trois modules que RPCS3 lui-même n'a jamais eus en LLE.

**Décision : rien, maintenant.** Lampe témoin : la première ligne
`unimplemented cellSail::` dans un journal de `lego`. Alors `cellPamf` d'abord,
`cellDmux`/`cellAdec` ensuite, `libsail` en dernier — et la ligne de `port.json`
ci-dessus, avec `Game/fw/libsail.elf`.
