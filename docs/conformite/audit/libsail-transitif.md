# libsail — les imports média transitifs (lego / NPUB31708)

Portée : l'entrée d'image `libsail` de `lift/ppu/table.cpp` du port lego,
les 7 modules qu'elle importe sans fournisseur, et ce que chacun demande
lui-même. Lecture seule : aucun build, aucun lancement, aucune donnée de jeu.

Bases de la mesure, toutes absolues :

| quoi | chemin |
|---|---|
| table liftée du port | `/root/Dev/ps3/ports/ps3-port-lego-avengers/lift/ppu/table.cpp` |
| PRX déjà déchiffrés du port | `/root/Dev/ps3/ports/ps3-port-lego-avengers/lift/reloc/*.elf` et `/root/Dev/ps3/moteur/ps3base2/fw/4.91/*.prx` |
| firmware complet (sprx encore SCE) | `/root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external` (436 `.sprx`) |
| runtime de référence | `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite/runtime/src/hle/` (branche `hle-conformite`) |
| base de NIDs | `/root/Dev/ps3/moteur/ps3base2/ref/nid_db.json` |
| RPCS3 | `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/` |

Repro complète en §7.

## 0. Le compte : 48 imports, pas 49 — et aucun « module vide »

Deux chemins indépendants donnent le même nombre :

1. la table liftée : entrées `imports[]` dont le champ `image` vaut **12**
   (l'index de `libsail` dans `images[]`) ;
2. le PRX lui-même : parcours de sa chaîne `libstub` dans
   `/root/Dev/ps3/ports/ps3-port-lego-avengers/lift/reloc/libsail.elf`.

| mesure | valeur |
|---|---|
| imports totaux de libsail | **90** fonctions, 0 variable |
| modules importés | **12** |
| dont les 7 modules média | **48** |

Le détail par module, identique dans les deux mesures :

| module | imports |
|---|---|
| `cellPamf` | 16 |
| `cellDmux` | 13 |
| `cellAdec` | 8 |
| `cellApostSrcMini` | 5 |
| `cellVpost` | 4 |
| `cellMp4` | 1 |
| `cellSailAvi` | 1 |
| `sys_fs` | 5 |
| `cellSpurs` | 4 |
| `libvdec` | 10 |
| `sysPrxForUser` | 19 |
| `cellSysmodule` | 4 |

**La parenthèse « +1 module vide » du brief ne correspond à rien de mesuré.**
Aucune entrée `imports[]` du port n'a un nom de module vide (recherche de
`{""` sur les 804 entrées : 0 résultat), et la chaîne `libstub` de `libsail.elf`
nomme ses 12 modules. Les deux comptes s'arrêtent à 90 imports / 48 média.

Provenance probable du « 49 » : l'en-tête de
`/root/Dev/ps3/moteur/ps3base2/tools/check_export_coverage.py` (« libsail: 141/141 exports lifted,
49 of 90 imports dead »), écrit avant que les handlers `cellPamf` existent —
et le « module vide » vient de `console-map.json`, qui contient un module
`cellDmuxPamf` à **0 fonction** (il n'a que 2 variables, voir §4.1). Ce sont
deux chiffres de documentation, pas deux mesures.

## 1. Les 48 imports, nommés

`(sans nom)` = NID que `ref/nid_db.json` ne nomme pas. Ce n'est pas un détail :
`resolve()` ne cherche un handler HLE **que si `imp.name` est non vide**
(`/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite/runtime/src/ppu_runtime.cpp:254-257`), donc ces 7 NIDs ne peuvent
être servis que par LLE, jamais par un handler.

| module | NID | nom | fournisseur aujourd'hui |
|---|---|---|---|
| `cellAdec` | `1529E506` | `cellAdecDecodeAu` | HLE refus ENOSYS |
| `cellAdec` | `487B613E` | `cellAdecStartSeq` | HLE refus ENOSYS |
| `cellAdec` | `7E4A4A49` | `cellAdecQueryAttr` | HLE refus ENOSYS |
| `cellAdec` | `847D2380` | `cellAdecClose` | HLE refus ENOSYS |
| `cellAdec` | `97FF2AF1` | `cellAdecGetPcm` | HLE refus ENOSYS |
| `cellAdec` | `BD75F78B` | `cellAdecGetPcmItem` | HLE refus ENOSYS |
| `cellAdec` | `DF982D2C` | `cellAdecOpenExt` | HLE refus ENOSYS |
| `cellAdec` | `E2EA549B` | `cellAdecEndSeq` | HLE refus ENOSYS |
| `cellApostSrcMini` | `24F4ECD3` | (sans nom) | **rien** |
| `cellApostSrcMini` | `752E10C4` | (sans nom) | **rien** |
| `cellApostSrcMini` | `8A6D4227` | (sans nom) | **rien** |
| `cellApostSrcMini` | `9AAA0039` | (sans nom) | **rien** |
| `cellApostSrcMini` | `CF350A4C` | (sans nom) | **rien** |
| `cellDmux` | `02170D1A` | `cellDmuxQueryEsAttr` | **rien** |
| `cellDmux` | `04E7499F` | `cellDmuxSetStream` | **rien** |
| `cellDmux` | `05371C8D` | `cellDmuxDisableEs` | **rien** |
| `cellDmux` | `21D424F0` | `cellDmuxResetEs` | **rien** |
| `cellDmux` | `24EA6474` | `cellDmuxReleaseAu` | **rien** |
| `cellDmux` | `2750C5E0` | `cellDmuxPeekAu` | **rien** |
| `cellDmux` | `42C716B5` | `cellDmuxGetAu` | **rien** |
| `cellDmux` | `5D345DE9` | `cellDmuxResetStream` | **rien** |
| `cellDmux` | `7B56DC3F` | `cellDmuxEnableEs` | **rien** |
| `cellDmux` | `8C692521` | `cellDmuxClose` | **rien** |
| `cellDmux` | `A2D4189B` | `cellDmuxQueryAttr` | **rien** |
| `cellDmux` | `E075FABC` | `cellDmuxOpenExt` | **rien** |
| `cellDmux` | `EBB3B2BD` | `cellDmuxFlushEs` | **rien** |
| `cellMp4` | `390BFF1F` | (sans nom) | **rien** |
| `cellPamf` | `01067E22` | `cellPamfStreamTypeToEsFilterId` | HLE réel (branche) |
| `cellPamf` | `041CC708` | `cellPamfReaderGetStreamIndex` | HLE réel (branche) |
| `cellPamf` | `1ABEB9D6` | `cellPamfEpIteratorGetEp` | HLE réel (branche) |
| `cellPamf` | `28B4E2C1` | `cellPamfReaderSetStreamWithTypeAndIndex` | HLE réel (branche) |
| `cellPamf` | `439FBA17` | `cellPamfReaderGetEpIteratorWithTimeStamp` | HLE réel (branche) |
| `cellPamf` | `44F5C9E3` | `cellPamfGetStreamOffsetAndSize` | HLE réel (branche) |
| `cellPamf` | `461534B4` | `cellPamfReaderSetStreamWithIndex` | HLE réel (branche) |
| `cellPamf` | `4DE501B1` | `cellPamfReaderGetPresentationStartTime` | HLE réel (branche) |
| `cellPamf` | `50B83205` | `cellPamfEpIteratorMove` | HLE réel (branche) |
| `cellPamf` | `67FD273B` | `cellPamfReaderGetStreamInfo` | HLE réel (branche) |
| `cellPamf` | `9AB20793` | `cellPamfReaderGetStreamTypeAndChannel` | HLE réel (branche) |
| `cellPamf` | `B8436EE5` | `cellPamfReaderInitialize` | HLE réel (branche) |
| `cellPamf` | `D9EA3457` | `cellPamfReaderGetNumberOfEp` | HLE réel (branche) |
| `cellPamf` | `DB70296C` | `cellPamfReaderGetMuxRateBound` | HLE réel (branche) |
| `cellPamf` | `E8586EC6` | `cellPamfReaderGetEpIteratorWithIndex` | HLE réel (branche) |
| `cellPamf` | `F61609D6` | `cellPamfReaderGetPresentationEndTime` | HLE réel (branche) |
| `cellSailAvi` | `9B02DB99` | (sans nom) | **rien** |
| `cellVpost` | `10EF39F6` | `cellVpostClose` | **rien** |
| `cellVpost` | `40524325` | `cellVpostOpenEx` | **rien** |
| `cellVpost` | `95E788C3` | `cellVpostQueryAttr` | **rien** |
| `cellVpost` | `ABB8CC3D` | `cellVpostExec` | **rien** |

État de `libsail` entier, mesuré : **42 servis par les exports de la table**,
16 par le HLE `cellPamf` de la branche `hle-conformite` (ou 0 sur `main`, §2.3),
8 par les refus nommés `cellAdec` de la branche (ENOSYS), 24 par rien.

## 2. Présence, par module, dans les trois inventaires

| module | PRX exporteur (mesuré) | `fw/4.91/*.prx` (ELF) | `.sprx` dans dev_flash | `files.firmware` de lego | `recomp/lle_modules.txt` |
|---|---|---|---|---|---|
| `cellPamf` | `libpamf.prx` | **non** | oui (`libpamf.sprx`) | **non** | **non** |
| `cellDmux` | `libdmux.prx` | oui | oui (`libdmux.sprx`) | **non** | **non** |
| `cellAdec` | `libadec.prx` | oui | oui (`libadec.sprx`) | **non** | **non** |
| `cellApostSrcMini` | `libapostsrc_mini.prx` | **non** | oui (`libapostsrc_mini.sprx`) | **non** | **non** |
| `cellVpost` | `libvpost.prx` | **non** | oui (`libvpost.sprx`) | **non** | **non** |
| `cellMp4` | `libmp4.prx` | **non** | oui (`libmp4.sprx`) | **non** | **non** |
| `cellSailAvi` | `libsail_avi.prx` | **non** | oui (`libsail_avi.sprx`) | **non** | **non** |

Trois précisions qui changent la conclusion :

1. **`fw/4.91/` est un sous-ensemble, pas le firmware.** 45 `.prx` et deux
   répertoires `reloc*/`, ceux que les ports précédents demandaient ;
   `docs/FIRMWARE.md` §5 le dit explicitement.
   L'extraction complète du PUP est sur la machine : 436 `.sprx` sous
   `/root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external`, et les 7 modules y sont tous.
2. **Les `.sprx` du PUP se déchiffrent sans échec.** `tools/unself.py`
   (`keys/self_keys.json`, 89 entrées) rend un ELF `7f 45 4c 46` pour les 10
   modules testés ici, en une seconde chacun. Mesure de provenance :
   `libsail`, `libdmux`, `libadec`, `libvdec`, `libavcdec`, `libsjvtd`
   déchiffrés depuis le PUP sont **identiques octet pour octet** (sha1) aux
   `.prx` déjà présents dans `fw/4.91/`. Le PUP s'annonce `4.92`
   (`fw-src/version.txt`) et les modules déclarent tous `version=0x101` :
   il n'y a pas de mélange de révisions à craindre.
3. **Le port n'a aucune copie du runtime.** `runtime/`, `third_party/ps3base*`
   et `../ps3base*` sont absents ; `port.json` ne liste que des candidats
   inexistants. Ce que le binaire linke dépend de `PS3BASE` au moment du build
   (`tools/env.sh`). Conséquence directe pour `cellPamf` : §3.3.

## 3. `cellPamf` : les 16 NIDs sont couverts — sur la branche, pas sur `main`

### 3.1 Les 16 NIDs de libsail contre la base de référence

Les 16 NIDs de `libsail` sont confrontés au couple (nom, NID) de
`docs/conformite/data/console-map.json` (table de RPCS3) :

| NID | nom | NID RPCS3 | handler réel |
|---|---|---|---|
| `F61609D6` | `cellPamfReaderGetPresentationEndTime` | `F61609D6` | oui |
| `E8586EC6` | `cellPamfReaderGetEpIteratorWithIndex` | `E8586EC6` | oui |
| `DB70296C` | `cellPamfReaderGetMuxRateBound` | `DB70296C` | oui |
| `D9EA3457` | `cellPamfReaderGetNumberOfEp` | `D9EA3457` | oui |
| `B8436EE5` | `cellPamfReaderInitialize` | `B8436EE5` | oui |
| `9AB20793` | `cellPamfReaderGetStreamTypeAndChannel` | `9AB20793` | oui |
| `67FD273B` | `cellPamfReaderGetStreamInfo` | `67FD273B` | oui |
| `50B83205` | `cellPamfEpIteratorMove` | `50B83205` | oui |
| `4DE501B1` | `cellPamfReaderGetPresentationStartTime` | `4DE501B1` | oui |
| `461534B4` | `cellPamfReaderSetStreamWithIndex` | `461534B4` | oui |
| `44F5C9E3` | `cellPamfGetStreamOffsetAndSize` | `44F5C9E3` | oui |
| `439FBA17` | `cellPamfReaderGetEpIteratorWithTimeStamp` | `439FBA17` | oui |
| `28B4E2C1` | `cellPamfReaderSetStreamWithTypeAndIndex` | `28B4E2C1` | oui |
| `1ABEB9D6` | `cellPamfEpIteratorGetEp` | `1ABEB9D6` | oui |
| `041CC708` | `cellPamfReaderGetStreamIndex` | `041CC708` | oui |
| `01067E22` | `cellPamfStreamTypeToEsFilterId` | `01067E22` | oui |

**16/16** NIDs identiques à la référence, et **16/16** ont un `HLE_FUNC` réel
(pas un refus nommé) dans `runtime/src/hle/cellPamf.cpp`.

### 3.2 Le fichier couvre exactement le périmètre de lego

| compte | valeur |
|---|---|
| NIDs `cellPamf` distincts importés par lego (EBOOT + libsail) | **18** |
| `HLE_FUNC` réels dans le fichier | **18** |
| refus nommés (`PAMF_REFUSAL`) | **7** |
| NIDs du périmètre sans handler réel | **0** |
| handlers réels hors périmètre | **0** |

Autrement dit : 18 handlers réels pour 18 NIDs importés, ensemble **égal**,
dans les deux sens. Les 7 refus restants (`Verify`, `GetHeaderSize2`,
`ReaderGetNumberOfSpecificStreams`, `ReaderSetStreamWithTypeAndChannel`,
`ReaderGetEsFilterId`, `ReaderGetEpWithTimeStamp`, `ReaderGetEpWithIndex`)
sont hors périmètre lego et ne coûtent rien.

### 3.3 Ce que « couvert » veut dire ici — et la réserve

`runtime/src/hle/cellPamf.cpp` **n'existe pas sur `main`, `master`,
`origin/main` ni `origin/master`** :

```
$ git -C /root/Dev/ps3/moteur/ps3base2 ls-tree -r --name-only main -- runtime/src/hle | grep -c pamf
0
$ git -C /root/Dev/ps3/moteur/ps3base2 log --oneline --all -- runtime/src/hle/cellPamf.cpp
d3183c26 cellPamf: l'en-tete ne decrit plus le fichier comme une sonde
...
```

Les 18 handlers vivent sur `hle-conformite` **et** `unifie`, pas sur la ligne
principale. Donc :

- avec `PS3BASE` = la branche `hle-conformite` : `cellPamf` 16/16 réels ;
- avec `PS3BASE` = `main` : **0/16**, et un `cellAdec` qui n'existe pas non plus
  (`cellAdec.cpp` non plus n'est pas sur `main`).

C'est la seule réserve de ce document : la couverture est réelle, mais elle
n'est pas encore dans l'arbre que linke un build par défaut. Le port n'ayant
pas de runtime local, `PS3BASE` décide, et rien dans le dépôt ne l'épingle.

Trois documents sont en retard sur ce point, et c'est mesuré :

| document | ce qu'il dit | ce qui est vrai aujourd'hui |
|---|---|---|
| `docs/conformite/audit/pamf-coverage.md` | « 8 `HLE_FUNC` + 17 refus, 8/18 » | 18 + 7, **18/18** (fichier de 682 lignes, pas 429) |
| `console-map.json`, module `cellPamf` | `ours: 8`, `imported: 8` | 18 handlers ; `imported` compte les EBOOT, pas les imports d'un module LLE |
| `runtime/src/hle_unresolved.cpp` | `cellSail` « not loaded; needs cellPamf and cellDmux first » | `libsail` **est** lifté (37/37 imports de l'EBOOT résolus) |

## 4. Le vrai blocage de `cellDmux` et `cellAdec` : les imports de données

Ce n'est pas une question de coût ni de PRX manquant. Mesure :

| module | imports totaux | dont **variables** | où |
|---|---|---|---|
| `libdmux` (cellDmux) | 2 | **2** | §4.1 |
| `libdmuxpamf` (cellDmuxPamf) | 21 | **0** | §4.1 |
| `libadec` (cellAdec) | 66 | **26** | §4.1 |

### 4.1 `libdmux` ne fait que dispatcher dans deux tables

`libdmux.prx` importe **exactement deux symboles, tous les deux des variables**,
et rien d'autre — pas un syscall, pas une fonction :

```
cellDmuxPamf  g_cell_dmux_core_ops_pamf   (0x28B2B7B2)  variable
cellDmuxPamf  g_cell_dmux_core_ops_raw_es  (0x9728A0E9)  variable
```

Et `libdmuxpamf.prx` exporte ces deux tables comme **données** :

```
g_cell_dmux_core_ops_pamf   attr=0x9  addr=0x0000b8d8  premier mot=0x0000ba20  (dans .data, hors .text)
g_cell_dmux_core_ops_raw_es attr=0x9  addr=0x0000b910  premier mot=0x0000ba20  (dans .data, hors .text)
```

Or la chaîne de lift est **fonctions seulement, des deux côtés** :

- le lifter lit `num_var` et le jette : `recomp/lift-rs/src/elf.rs:204` et
  `:219` (`let _ = num_var;`). Aucune entrée `imports[]` n'est produite pour
  une variable ;
- la table n'a **aucun export de données** : `grep -c '"g_'
  /root/Dev/ps3/ports/ps3-port-lego-avengers/lift/ppu/table.cpp` → **0** sur 1388 exports ;
- le runtime charge un export par `code = ld32(base, e.opd)`
  (`ppu_runtime.cpp:709+`), c'est-à-dire lit le premier mot du descripteur comme
  une adresse de code — sur une variable, ça donne 0x0000ba20, hors texte ;
- le gate `tools/check_export_coverage.py` exige justement « first word inside
  the image text », donc `libdmuxpamf` **échouerait** le gate.

Conséquence, sans ambiguïté : **lifter `libdmux` aujourd'hui produirait un
module dont les 21 fonctions sautent à travers deux pointeurs jamais liés**.
Ce n'est pas un échec silencieux, c'est un saut en zone non mappée au premier
appel `cellDmux*` — et le titre n'a aucune raison de survivre à ça.

RPCS3 a exactement le même diagnostic, et sa réponse le confirme :
`cellDmuxPamf.cpp` (2906 lignes) enregistre les deux tables comme `REG_VNID`
(`:2878-2879`) — c'est-à-dire qu'il **fournit la donnée** au dispatcheur LLE,
puis écrit le démuxeur entier dans ce même fichier.

### 4.2 `libadec` a la même forme, en 23 exemplaires

`libadec.prx` : 66 imports, dont **26 variables** réparties sur 23 modules de
codec (`g_cell_adec_core_ops_{ac3,atrac3,atracx*,Celp,DtsCore,Aac,...}`), plus
22 fonctions déjà servies (`cellSpurs` 18, `sysPrxForUser` 4) et 18 fonctions
`_SceAdecCorrectPtsValue_*` portées par les mêmes PRX de codec. Autrement dit
**44 imports non servis : 26 variables + 18 fonctions**. Le module ne
décode rien : il choisit une table et l'appelle. Même blocage qu'en §4.1, en
23 fois, et il faudrait en plus déchiffrer et lifter 23 PRX de codec.

C'est écrit dans le dépôt, dans les termes de la mesure :
`/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite/runtime/src/hle/cellAdec.cpp` (54 lignes, **10 refus nommés**) et
`docs/conformite/scan/adec-justification.md` : « libadec.prx is a dispatcher
without a core; the core is in lib<codec>dec ».

### 4.3 Les cinq autres modules n'ont que des imports de fonctions

Mesuré, module par module (imports en fonctions / variables) :

| PRX | imports | fonctions | variables | non servis par la table lego |
|---|---|---|---|---|
| `libpamf` | 3 | 3 | 0 | 0 |
| `libvpost` | 19 | 19 | 0 | 0 |
| `libmp4` | 19 | 19 | 0 | 0 |
| `libsail_avi` | 13 | 13 | 0 | 0 |
| `libapostsrc_mini` | 20 | 20 | 0 | 0 |
| `libdmuxpamf` | 21 | 21 | 0 | 0 |

Zéro variable, zéro import non servi : ces PRX-là sont liftables tels quels.

### 4.4 Le précédent qui explique le reste : `libvdec` est lifté et ne décode rien

`libvdec` est dans `files.firmware` et ses 10 imports `cellVdec*` de `libsail`
sont servis. Le module lui-même, pourtant, importe **131 symboles** de 11
modules, dont **40 servis** (`cellSpurs` 14, `libsmvd2` 19, `sysPrxForUser` 5,
`cellOvis` 2) et **91 non servis** : `libsvc1d` 20, `libsjvtd` 18, `libsmvd4` 16,
`libavcdec` 10, `libdivx311dec` 9, `libdivxdec` 9, `libmvcdec` 9.

C'est la même forme qu'en §4.1 : un dispatcheur lifté dont la moitié des
branches ne mène nulle part. Dit autrement : « `libvdec` est lifté » ne veut pas
dire « la vidéo marche » — c'est exactement ce que
`docs/conformite/scan/sail-decision.md` §5.2 redoute pour `libsail`, et
`libvdec` en est déjà l'exemple dans le port.

## 5. Synthèse

« PRX présent ? » = un `.sprx` du firmware complet se déchiffre et s'exporte ;
« lifté ? » = présent dans `fw/4.91/*.prx` **et** dans `files.firmware`.

| module | imports | PRX présent ? | lifté ? | HLE ? | action |
|---|---|---|---|---|---|
| `cellPamf` | 16 | oui (`libpamf.sprx`) | non | 18 réels (branche) / 0 sur main | **rien** (HLE 16/16 sur la branche). Lift `libpamf` facultatif : 1 module, 60 fonctions, 0 dépendance — c'est le meilleur ratio du lot si l'on veut du code Sony à la place du HLE. |
| `cellDmux` | 13 | oui (`libdmux.sprx`) | non | aucun (`runtime/src/hle` n'a pas de `cellDmux.cpp`) | **rien par lift** : impossible sans imports de données (§4.1). HLE `cellDmux` + `cellDmuxPamf` = 1268 + 2906 lignes de référence, ou écrire la couche de dépaquetage (le décodeur existe déjà dans `runtime/src/media/`). |
| `cellAdec` | 8 | oui (`libadec.sprx`) | non | 10 refus nommés, 0 implémentation | **rien par lift** : 26 variables + 18 fonctions de codec, réparties sur 23 PRX de codec (§4.2). HLE = 2211 lignes de référence ; mais le HLE actuel refuse déjà proprement en nommant le codec. |
| `cellApostSrcMini` | 5 | oui (`libapostsrc_mini.sprx`) | non | aucun | **lift** : 1 module (`libapostsrc_mini`), ~416 fonctions, 0 dépendance, ferme 5 imports. |
| `cellVpost` | 4 | oui (`libvpost.sprx`) | non | aucun | **lift** : 1 module (`libvpost`), ~1318 fonctions, 0 dépendance, ferme 4 imports. |
| `cellMp4` | 1 | oui (`libmp4.sprx`) | non | aucun | **lift** : 1 module (`libmp4`), ~1229 fonctions, 0 dépendance, ferme 1 import. 4 exports sans nom : passeront le gate (il vérifie les adresses), resteront anonymes au journal. |
| `cellSailAvi` | 1 | oui (`libsail_avi.sprx`) | non | aucun | **lift** : 1 module (`libsail_avi`), ~144 fonctions, 0 dépendance, ferme 1 import. |

Total : **27 des 48** imports se ferment avec 5 modules liftables aujourd'hui
(`cellPamf` 16, `cellApostSrcMini` 5, `cellVpost` 4, `cellMp4` 1, `cellSailAvi` 1).
Les 21 restants (`cellDmux` 13, `cellAdec` 8) demandent une fonctionnalité, pas
des modules.

## 6. Ce que ce travail corrige dans la documentation

| endroit | affirmation | mesure |
|---|---|---|
| brief de la session | « 49 imports, +1 module vide » | 48 imports, 12 modules tous nommés (§0) |
| `/root/Dev/ps3/moteur/ps3base2/tools/check_export_coverage.py` (en-tête) | « 49 of 90 imports dead » | 48 (le gate lui-même affiche 48) |
| `docs/conformite/scan/sail-decision.md` §4 | `cellPamf` : « pas de PRX, 0 handler » | `libpamf.sprx` existe dans dev_flash, 16/16 handlers sur la branche |
| idem §4 | `cellDmux`, `cellAdec` : « aucun » sans dire pourquoi | bloqués par les imports de données, pas par le coût (§4) |
| idem §4 | `cellVpost`, `cellMp4`, `cellSailAvi`, `cellApostSrcMini` : « pas de PRX » | les 4 `.sprx` sont dans dev_flash, se déchiffrent, et n'importent que des fonctions |
| `docs/conformite/audit/pamf-coverage.md` | 8/18 | 18/18 (fichier 682 lignes, 18 `HLE_FUNC`) |
| `console-map.json` `cellPamf.ours` | 8 | 18 |
| `runtime/src/hle_unresolved.cpp` | `cellSail` « not loaded » | `libsail` lifté, 37/37 imports EBOOT résolus |

Un point de méthode, celui qui a produit le « 49 » : `console-map.json` compte
les imports **des EBOOT**, pas ceux des modules LLE. Ses colonnes `imported` et
`games` sont donc vides pour `cellDmux`, `cellAdec`, `cellVpost`, `cellMp4`,
`cellSailAvi`, `cellApostSrcMini` alors que lego les importe tous — par `libsail`.
Toute question « ce module est-il utilisé ? » posée à ce fichier est fausse dès
qu'un module LLE est dans la chaîne.

## 7. Repro

```bash
# les 48 imports, par module
cd /root/Dev/ps3/moteur/ps3base2 && python3 tools/lle_inventory.py \
  --table /root/Dev/ps3/ports/ps3-port-lego-avengers/lift/ppu/table.cpp \
  --fw /root/Dev/ps3/moteur/ps3base2/fw/4.91 --hle /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite/runtime/src/hle \
  cellPamf cellDmux cellAdec cellApostSrcMini cellVpost cellMp4 cellSailAvi

# 42 / 16 / 8 / 24 — la répartition exacte
python3 tools/check_export_coverage.py /root/Dev/ps3/ports/ps3-port-lego-avengers/lift/ppu/table.cpp \
  --root /root/Dev/ps3/ports/ps3-port-lego-avengers --imports | tail -30

# le PRX dit la même chose que la table
python3 - <<PY
import sys; sys.path.insert(0,"/root/Dev/ps3/moteur/ps3base2/tools")
from inventory import Elf, prx_param, imports
e=Elf("/root/Dev/ps3/ports/ps3-port-lego-avengers/lift/reloc/libsail.elf"); p=prx_param(e)
for m in imports(e,p,{}): print(m["module"], len(m["functions"]), len(m["variables"]))
PY

# déchiffrer un .sprx du firmware complet
cd /root/Dev/ps3/moteur/ps3base2 && python3 - <<PY
import sys; sys.path.insert(0,"tools")
from unself import Self
s=Self("/root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external/libpamf.sprx")
open("/tmp/libpamf.prx","wb").write(s.elf())
PY

# les 18 handlers de cellPamf
grep -c "HLE_FUNC(cellPamf" /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite/runtime/src/hle/cellPamf.cpp
grep -c "PAMF_REFUSAL(" /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite/runtime/src/hle/cellPamf.cpp
```

## 8. Ordre des lifts, et coût

Coût mesuré par module — taille de texte et fonctions à lifter, extrapolées du
ratio constaté sur `libsail` (599 fonctions pour 154 064 octets de texte, soit
~257 octets par fonction) :

| PRX | texte | fonctions estimées | exports à gate-er | imports à servir |
|---|---|---|---|---|
| `libpamf` | 15424 o | ~60 | 25 | 3 |
| `libapostsrc_mini` | 107008 o | ~416 | 16 | 20 |
| `libvpost` | 338816 o | ~1318 | 5 | 19 |
| `libmp4` | 316072 o | ~1229 | 4 | 19 |
| `libsail_avi` | 37160 o | ~144 | 1 | 13 |
| `libdmux` | 9680 o | ~37 | 21 | 2 |
| `libdmuxpamf` | 47232 o | ~183 | 2 | 21 |
| `libadec` | 50176 o | ~195 | 10 | 66 |

Le coût fixe est **le même pour tous** : déchiffrer (1 s), copier dans
`fw/4.91/`, une ligne dans `lift/lle_modules.txt`, `layout_for.py`,
`prx_relocate.py`, puis **un** `setup.py --steps ppu` qui re-lifte les 14 images
(69 778 fonctions aujourd'hui). Les 5 modules du lot ajoutent ~3167 fonctions,
soit **+4,5 %** : le rebuild ne change pas de nature, il change de taille à la
marge.

Ils tiennent donc tous dans **un seul rebuild**.

Ordre, du meilleur rendement au pire :

1. **`cellPamf` — 16 imports, 1 module (`libpamf`, ~60 fonctions), 0 dépendance.**
   Le meilleur ratio de tout le dossier : 16 imports pour le plus petit PRX du
   lot (15 424 o de texte, 25 exports nommés, 3 imports `sysPrxForUser` tous
   servis). **Déjà fermé par le HLE de la branche** : ce lift ne ferme donc rien
   de plus, il remplace du code à nous par du code Sony et supprime la question
   « `PS3BASE` pointe-t-il sur la branche ? » (§3.3). À faire si, et seulement si,
   la doctrine « les bibliothèques se liftent » l'emporte sur un HLE déjà prouvé.
2. **`cellApostSrcMini` — 5 imports, 1 module (`libapostsrc_mini`, 415 fonctions),
   0 dépendance.** 20 imports, tous `cellSpurs` (17) et `sysPrxForUser` (3), déjà
   servis. 16 exports sans nom, 107 008 o de texte. Le seul module média du lot
   dont les 5 imports sont **impossibles à servir autrement** : leurs NIDs ne sont
   pas nommés, donc aucun handler HLE ne peut les trouver (§1).
3. **`cellVpost` — 4 imports, 1 module (`libvpost`, 1 300 fonctions), 0 dépendance.**
   338 816 o de texte, 19 imports tous servis, 5 exports nommés. Le plus gros
   lift du lot pour 4 imports : c'est le post-traitement vidéo (conversion
   couleur), nécessaire dès qu'une image sort, mais il ne ferme que 4 NIDs.
4. **`cellMp4` — 1 import, 1 module (`libmp4`, 1 200 fonctions), 0 dépendance.**
   316 072 o, 19 imports servis, **4 exports sans nom**. Un NID, donc le pire
   ratio en imports — mais 4 des 4 exports sont anonymes, ce qui en fait aussi le
   module dont on ne saura jamais nommer une erreur. Utile pour `libsail`, inutile
   pour lire un PAMF.
5. **`cellSailAvi` — 1 import, 1 module (`libsail_avi`, 145 fonctions), 0 dépendance.**
   37 160 o, 13 imports `sysPrxForUser` servis, 1 export sans nom. Le moins cher
   de tous (~144 fonctions) pour 1 import : à prendre dans le même rebuild que les
   autres, jamais seul.
6. **`cellDmux` — 13 imports, 2 modules (`libdmux` ~37 + `libdmuxpamf` ~183), MAIS
   bloqué** par les imports de données (§4.1). Le lift ne devient possible
   qu'après trois changements : `num_var` émis par le lifter, une entrée
   `imports[]` capable de rendre une adresse de donnée, un export de donnée
   (`kind`) dans `exports[]` et dans le gate. C'est une fonctionnalité du
   runtime, pas un lot de portage — et elle ne sert qu'à ce cas et à `cellAdec`.
   À comparer à l'autre voie : HLE `cellDmux`+`cellDmuxPamf` = 4 174 lignes de
   référence, dont la table de dispatch est déjà écrite par RPCS3.
7. **`cellAdec` — 8 imports, 23 + 1 modules, bloqué deux fois** (26 variables,
   18 fonctions de codec, et toute la ménagerie de PRX). HLE = 2 211 lignes de
   référence, ou lift de `libadec` + le seul codec que le titre utilise. Le
   refus nommé actuel est l'état honnête en attendant.

Ordre de passage recommandé pour un seul rebuild : **`libpamf`, `libapostsrc_mini`,
`libvpost`, `libmp4`, `libsail_avi`** (5 modules, 51 exports à gate-er, ~3167
fonctions, 0 dépendance nouvelle). `cellDmux`/`cellAdec` après, et seulement avec
la fonctionnalité « imports de données » décidée explicitement.

