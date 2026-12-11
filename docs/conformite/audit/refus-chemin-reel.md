# Les refus nommés (`CELL_ENOSYS`) sont-ils sur le chemin réel ?

> **Mis a jour le 2026-12-11** : il y a **57 refus nommes** et non 68. Par
> fichier : `cellAdec` 10, `cellCelpEnc` 10 (nouveau), `cellFiber` 19,
> `cellPamf` 7, `sceNpCommerce2` 10 (les 16 sont devenus des corps reels), et
> `cellUsbd` **0** (les 9 refus sont remplaces par les reponses « bus vide »).
> Classes : **17** atteignables par un EBOOT (`cellAdec` 8, `cellCelpEnc` 8,
> `cellBGDLUtility` 1), **0** par un PRX seul, **40** par personne (adec 2,
> celp 2, fiber 19, pamf 7, com2 10). Le PRX `libpamf.sprx` existe dans
> `dev_flash` et le port lego charge `libpamf.elf` en LLE : « aucun PRX ne
> l'exporte » vaut pour `fw/4.91`, pas pour la console ni pour le port.
> Source : `runtime/src/hle/*.cpp` (`grep -c` par macro), `console-map.json`,
> `ports/ps3-port-lego-avengers/lift/ppu/table.cpp`.

Audit en lecture seule. Aucun fichier du dépôt modifié, aucun build, aucun jeu lancé.
Worktree audité : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`.

## 0. Réponse en cinq lignes

**68 refus nommés** dans 5 modules. **30 sont sur le chemin d'un EBOOT** (classe 1),
**0 sont atteignables seulement par un firmware LLE** (classe 2), **38 ne sont atteignables
par personne** (classe 3). Les 30 de classe 1 se répartissent en trois chantiers inégaux :
13 `sceNpCommerce2` (corps de référence de 12 à 40 lignes, zéro réseau), 9 `cellUsbd`
(réponse « bus vide », zéro matériel), 8 `cellAdec` (bloqués par un codec encore chiffré).

| classe | définition | refus |
|---|---|---|
| 1 | atteignable par l'EBOOT d'un de nos titres | **30** |
| 2 | atteignable seulement par un PRX du firmware chargé en LLE | **0** |
| 3 | atteignable par personne, aujourd'hui | **38** |

Détail par module :

| module | refus | classe 1 | classe 2 | classe 3 | EBOOT qui importe un refus | PRX fw/4.91 exportant le module |
|---|---|---|---|---|---|---|
| cellAdec | 10 | 8 | 0 | 2 | ssx | 10 paires / 1 fichier(s) |
| cellUsbd | 9 | 9 | 0 | 0 | lego | 36 paires / 1 fichier(s) |
| sceNpCommerce2 | 23 | 13 | 0 | 10 | lego, ssx | 0 paires / 0 fichier(s) |
| cellPamf | 7 | 0 | 0 | 7 | — | 0 paires / 0 fichier(s) |
| cellFiber | 19 | 0 | 0 | 19 | — | 47 paires / 1 fichier(s) |

---

## 1. Recensement

```
rg -n "ENOSYS|REFUSAL\(" runtime/src/hle/*.cpp   # 98 lignes
```

Les 98 lignes se répartissent en **68 enregistrements effectifs** (30 lignes sont les cinq
définitions de macro et des commentaires). Un seul gabarit par module, toujours le même :
une macro `X_REFUSAL(export)` qui pose un `hle::Reg` et rend `0x80010003`.

| module (fichier) | macro | refus enregistrés |
|---|---|---|
| `cellAdec.cpp` | `ADEC_REFUSAL` | 10 |
| `cellUsbd.cpp` | `USBD_REFUSAL` | 9 |
| `sceNpCommerce2.cpp` | `COM2_REFUSAL` | 23 |
| `cellPamf.cpp` | `PAMF_REFUSAL` | 7 |
| `cellFiber.cpp` | `FIBER_REFUSAL` | 19 |
| **total** |  | **68** |

Quatre fichiers (`cellVoice.cpp`, `cellUserInfo.cpp`, `cellSysutil.cpp`, `cellL10n.cpp`)
mentionnent `ENOSYS` uniquement dans un commentaire qui raconte la correction d'un ancien
refus : ils ne contiennent aucun refus actif.

---

## 2. Croisement : qui importe quoi

Trois sources, toutes mesurées, dans cet ordre de confiance :

1. **Les tables d'imports liftées** (`table.cpp`, entrées d'image 0) pour rdr, gta et rc2 ;
2. **`tools/inventory.py` lancé à l'instant sur les EBOOT** pour ssx et lego, dont le lift
   n'est pas sur cette machine :
   `/root/Dev/ps3/ports/ps3-port-ssx/Game/EBOOT.elf` (28 347 488 o, 25 modules) et
   `/root/Dev/ps3/ports/ps3-port-lego-avengers/Game/EBOOT.elf` (29 648 408 o, 22 modules) ;
3. **`docs/conformite/data/console-map.json`** en vérification croisée. Il est exact pour ses
   quatre titres : ses lignes par jeu valent exactement le nombre d'imports d'image 0 des
   tables correspondantes (rc2 242 = 242, gta 116 = 116). Il ne couvre pas rdr.

Côté firmware, `fw/4.91` contient **47 entrées : 33 `.prx` et 12 `.sprx`**. Les 33 `.prx`
sont lisibles par `tools/inventory.py` ; les 12 `.sprx` n'ont pas de `prx_param` et ne sont
donc pas parsés, mais chacun a son jumeau `.prx` du même nom, déjà compté. Paires
(module, NID) exportées :
**2 930**. C'est la mesure qui remplace la « liste des PRX chargés en LLE », qui n'existe
pas dans ce worktree : `docs/conformite/decisions/` ne contient que `ui-systeme.md`.

### 2.1 Ce que les PRX du firmware exportent (et donc peuvent servir en LLE)

| module | paires (module,NID) exportées par fw/4.91 | fichier | conséquence |
|---|---|---|---|
| `cellAdec` | 10 | `libadec.prx` | les 10 NIDs refusés existent → LLE possible, mais `libadec.prx` est un **répartiteur** qui importe 25 modules de codec |
| `cellUsbd` | 36 | `libusbd.prx` | les 9 NIDs refusés existent (36 exports) → LLE possible, mais il appelle les syscalls 530-579 |
| `cellFiber` | 47 | `libfiber.prx` | les 19 NIDs refusés existent (47 exports) → LLE possible, refusé par `ModuleOverride` (`cellFiber.cpp:778`) |
| `cellPamf` | 0 | — | **aucun** PRX ne l'exporte : HLE obligatoire (`libpamf.sprx` existe sur la console, non déchiffré ici) |
| `sceNpCommerce2` | 0 | — | **aucun** PRX ne l'exporte : HLE obligatoire (`libsysutil_np_commerce2.sprx` est flag 1, jamais chargé) |

### 2.2 Ce que les PRX du firmware *importent* : la classe 2 réelle est nulle

Aucun PRX présent dans les lifts de rdr, gta ou rc2 n'importe un nom refusé. Le seul PRX qui
importe du `cellFiber` est `libspurs_jq` (2 fonctions : `cellFiberPpuSelf`,
`cellFiberPpuWaitSignal`), et les deux sont **implémentées**.

En revanche, une ligne de manifeste suffirait à créer de la classe 2 : **`libsail.prx`,
déchiffré et présent dans `fw/4.91`, importe 8 fonctions `cellAdec`** — dont
**`cellAdecOpenExt`**, qui est aujourd'hui classé 3 :

```
libsail.prx: imports: 12 modules, 90 functions (83 named)
  cellPamf   16    cellDmux 13    libvdec 10    cellAdec 8
  cellAdec imports: DecodeAu, StartSeq, QueryAttr, Close, GetPcm,
                    GetPcmItem, OpenExt, EndSeq
```

`lego` importe `cellSail` (37 fonctions) et `libsail` n'est pas dans son `files.firmware`.
Le jour où il y entre, 7 des 10 refus `cellAdec` deviennent de la classe 2 et `OpenExt`
passe de 3 à 2 — sans une ligne de code écrite.

---

## 3. Classe 1 — les 30 refus sur le chemin réel

### 3.1 `sceNpCommerce2` — 13 refus, ssx et lego

Trois EBOOT mesurés linkent le module — ssx (41 imports), lego (6), rdr (26) — et gta
ni rc2 ne l'importent du tout. **13 des 23 refus sont dans ces tables d'imports.**

| nom | NID | importé par | corps de référence (RPCS3) |
|---|---|---|---|
| sceNpCommerce2DoCheckoutFinishAsync | `D43A130E` | ssx | 13 lignes, rend CELL_OK après validation |
| sceNpCommerce2DoCheckoutStartAsync | `104551A6` | ssx | 28 lignes, rend CELL_OK après validation |
| sceNpCommerce2DoDlListFinishAsync | `410D42BE` | ssx | 13 lignes, rend CELL_OK après validation |
| sceNpCommerce2DoDlListStartAsync | `6CA9EFD4` | ssx | 36 lignes, rend CELL_OK après validation |
| sceNpCommerce2DoProductBrowseFinishAsync | `B23E3BD1` | lego, ssx | 13 lignes, rend CELL_OK après validation |
| sceNpCommerce2DoProductBrowseStartAsync | `9825A0FC` | lego, ssx | 25 lignes, rend CELL_OK après validation |
| sceNpCommerce2DoProductCodeFinishAsync | `A9F945B3` | ssx | 13 lignes, rend CELL_OK après validation |
| sceNpCommerce2DoProductCodeStartAsync | `DE7AB33D` | ssx | 40 lignes, rend CELL_OK après validation |
| sceNpCommerce2GetGameProductInfoFromGetProductInfoListResult | `D9956CE7` | ssx | 12 lignes, rend CELL_OK après validation |
| sceNpCommerce2GetProductInfoListCreateReq | `E1E7B5AC` | ssx | 16 lignes, rend CELL_OK après validation |
| sceNpCommerce2GetProductInfoListGetResult | `146618DF` | ssx | 12 lignes, rend CELL_OK après validation |
| sceNpCommerce2GetProductInfoListStart | `9CDE07CC` | ssx | 12 lignes, rend CELL_OK après validation |
| sceNpCommerce2InitGetProductInfoListResult | `E0F90E44` | ssx | 20 lignes, rend CELL_OK après validation |

Aucune de ces 13 fonctions ne parle au réseau dans la référence : ce sont des validateurs
d'arguments qui rendent `CELL_OK` (ou `..._NOT_INITIALIZED`, `..._INVALID_SKUID`,
`..._CTX_NOT_FOUND`). Le commentaire de `sceNpCommerce2.cpp:406` — « the reference has
no body at all » — est **faux pour ces 13-là** : les corps existent, de 12 à 40 lignes.

### 3.2 `cellUsbd` — 9 refus, lego

lego importe 11 fonctions du module : `Init`, `End` et **les 9 refusées**. Deux d'entre elles
(`RegisterExtraLdd`, `ScanStaticDescriptor`) sont des appels d'initialisation, pas des
transferts : le refus tombe au démarrage, pas dans un menu.

| nom | NID | rôle réel |
|---|---|---|
| cellUsbdClosePipe | `9763E962` | ferme le tuyau |
| cellUsbdControlTransfer | `97CF128E` | transfert de contrôle (setup USB) |
| cellUsbdInterruptTransfer | `0F411262` | transfert par interruption |
| cellUsbdOpenPipe | `254289AC` | ouvre un tuyau vers un périphérique |
| cellUsbdRegisterExtraLdd | `7FE92C54` | enregistre un pilote supplémentaire |
| cellUsbdScanStaticDescriptor | `2FB08E1E` | lit le descripteur statique du device |
| cellUsbdSetPrivateData | `63BFDB97` | donnée privée du pilote |
| cellUsbdSetThreadPriority2 | `5C832BD7` | priorité du fil USB |
| cellUsbdUnregisterExtraLdd | `90460081` | désenregistre ce pilote |

Le runtime n'a **aucun** des 25 syscalls `sys_usbd_*` : ils sont déclarés dans
`runtime/src/lv2/syscall_table.h:296-320` avec `implemented = 0`, et aucun `LV2_SYSCALL`
dans la plage 530-579 n'existe. Conséquence chiffrée : **le LLE de `libusbd.prx` n'est pas
une échappatoire** — il déplacerait 9 refus nommés vers 25 syscalls non implémentés.

### 3.3 `cellAdec` — 8 refus, ssx

ssx importe 8 des 10 exports du module, et **ce sont exactement 8 des 10 refus**.
Les deux non importés (`OpenEx`, `OpenExt`) sont en classe 3.

| nom | NID | importé par | ce qu'il faudrait |
|---|---|---|---|
| cellAdecClose | `847D2380` | ssx | ferme et libère |
| cellAdecDecodeAu | `1529E506` | ssx | décode un accès |
| cellAdecEndSeq | `E2EA549B` | ssx | termine la séquence |
| cellAdecGetPcm | `97FF2AF1` | ssx | rend le PCM |
| cellAdecGetPcmItem | `BD75F78B` | ssx | consomme l'item PCM |
| cellAdecOpen | `D00A6988` | ssx | alloue le contexte, installe 4 callbacks |
| cellAdecQueryAttr | `7E4A4A49` | ssx | taille de workMem / bsi du codec |
| cellAdecStartSeq | `487B613E` | ssx | démarre une séquence |

Le chemin est atteint, pas théorique : `docs/conformite/audit/import-priority.md:129` cite le
journal de ssx (`ADEC_CELP → libadec → libcelpdec`, puis `CELPENC` et `libmic`) et classe
`cellMic` « bloquant probable » avec 9 imports. C'est un chemin de **messagerie vocale**,
pas le décodage musical : l'échec est nommé dans le journal, pas silencieux.

Le module a raison sur le fond — `libcelpdec.sprx` est bien le codec attendu — mais il omet
un prérequis : **ce PRX n'est pas déchiffré ici**. Mesuré : la copie de
`/root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external/libcelpdec.sprx` commence par
`5343450000000002` (en-tête `SCE\0`, chiffré) et `tools/inventory.py` n'en tire
`exports: []` et `bl_unique_targets: 0`. Les 33 `.prx` de `fw/4.91` sont des ELF
(`7f454c46…`) et aucun n'est `libcelpdec`.

---

## 4. Classe 3 — les 38 refus que personne n'atteint

| module | n | noms | pourquoi c'est sans effet |
|---|---|---|---|
| cellFiber | 19 | `cellFiberPpuCheckFlags`, `cellFiberPpuHasRunnableFiber`, `cellFiberPpuSchedulerTraceFinalize`, `cellFiberPpuSchedulerTraceInitialize`, `cellFiberPpuSchedulerTraceStart`, `cellFiberPpuSchedulerTraceStop`, `cellFiberPpuUtilWorkerControlCheckFlags`, `cellFiberPpuUtilWorkerControlConnectEventQueueToSpurs`, `cellFiberPpuUtilWorkerControlCreateFiber`, `cellFiberPpuUtilWorkerControlDisconnectEventQueue`, `cellFiberPpuUtilWorkerControlFinalize`, `cellFiberPpuUtilWorkerControlInitialize`, `cellFiberPpuUtilWorkerControlInitializeWithAttribute`, `cellFiberPpuUtilWorkerControlJoinFiber`, `cellFiberPpuUtilWorkerControlRunFibers`, `cellFiberPpuUtilWorkerControlSendSignal`, `cellFiberPpuUtilWorkerControlSetPollingMode`, `cellFiberPpuUtilWorkerControlShutdown`, `cellFiberPpuUtilWorkerControlWakeup` | aucun EBOOT n'importe un nom refusé (rdr importe 8 exports du module, gta et rc2 2 via libspurs_jq — tous implémentés) ; les 47 exports sont dans fw/4.91, mais libfiber est forcé en HLE par ModuleOverride |
| cellPamf | 7 | `cellPamfGetHeaderSize2`, `cellPamfReaderGetEpWithIndex`, `cellPamfReaderGetEpWithTimeStamp`, `cellPamfReaderGetEsFilterId`, `cellPamfReaderGetNumberOfSpecificStreams`, `cellPamfReaderSetStreamWithTypeAndChannel`, `cellPamfVerify` | aucun EBOOT ne l'importe ; aucun PRX de fw/4.91 n'exporte cellPamf (0 paire) |
| cellAdec | 2 | `cellAdecOpenEx`, `cellAdecOpenExt` | jamais importé ; OpenExt devient atteignable (classe 2) si libsail entre dans un lift |
| sceNpCommerce2 | 10 | `sceNpCommerce2DoServiceListFinishAsync`, `sceNpCommerce2DoServiceListStartAsync`, `sceNpCommerce2EmptyStoreCheckAbort`, `sceNpCommerce2EmptyStoreCheckFinish`, `sceNpCommerce2EmptyStoreCheckStart`, `sceNpCommerce2GetContentRatingDescriptor`, `sceNpCommerce2GetContentRatingInfoFromCategoryInfo`, `sceNpCommerce2GetContentRatingInfoFromGameProductInfo`, `sceNpCommerce2GetPrice`, `sceNpCommerce2GetStoreBrowseUserdata` | aucun EBOOT n'importe ces 10 noms-là (ssx en importe 41 du module, lego 6, rdr 26, toutes implémentées) |

Deux précisions qui comptent pour ne pas se tromper de conclusion :

- `cellFiber` **est** importé par nos titres — rdr en importe 8, gta et rc2 en importent 2
  (ces 2 viennent de `libspurs_jq`, image 8, pas de l'EBOOT). `console-map.json` dit
  « imported 0 » pour les quatre titres qu'il couvre, et c'est exact ; mais il ne couvre pas
  rdr. Les 8 imports de rdr sont tous des exports **implémentés** (`Yield`, `RunFibers`,
  `CreateFiber`, `JoinFiber`, les trois `Initialize*`) : aucun refus ne mord.
- `cellPamf` est importé par lego (8 fonctions), toutes implémentées. Le refus ne mord pas
  aujourd'hui, mais le module n'a **aucune** échappatoire LLE : si lego change de branche
  et appelle `cellPamfVerify` ou `ReaderGetEpWithIndex`, il tombe sur ENOSYS sans secours.

---

## 5. Les refus à corriger en premier

| # | quoi | n | pourquoi ce rang, chiffré |
|---|---|---|---|
| 1 | `sceNpCommerce2` `DoProductBrowseStartAsync` + `DoProductBrowseFinishAsync` | 2 | les **seuls** refus importés par **deux** titres (ssx et lego) ; 25 + 13 lignes de référence, aucune I/O réseau, aucun état à modéliser — le corps est de la validation |
| 2 | les 11 autres `sceNpCommerce2` de classe 1 | 11 | même fichier, même gabarit, même absence de réseau : 13/13 des refus de classe 1 du module tombent d'un coup, et ssx cesse de recevoir ENOSYS sur 41 imports |
| 3 | les 9 `cellUsbd` | 9 | 9 des 11 imports de lego, dont deux appels d'init ; le bus est vide, donc la bonne réponse est l'erreur « pas de périphérique » de la console, pas ENOSYS. Coût : 0 matériel, 0 syscall (le LLE en exigerait 25, tous `implemented = 0`) |
| 4 | les 10 `sceNpCommerce2` de classe 3 | 10 | même corps que le rang 2 : les écrire coûte zéro risque et referme 10 des 38 refus de classe 3 au lieu de les laisser en dette |
| 5 | les 8 `cellAdec` | 8 | **pas** un travail de handler : le prérequis est de déchiffrer `libcelpdec.sprx` (absent des 33 `.prx` de `fw/4.91`, la copie de devflash est encore en `SCE\0`) puis d'écrire le répartiteur `CellAdecCoreOps`. Tant que ce n'est pas fait, ENOSYS est la bonne réponse |

Ce qui ne doit **pas** être corrigé : les 19 `cellFiber` et les 7 `cellPamf` de classe 3.
Pour `cellFiber`, la sortie existe et est déjà déchiffrée (`libfiber.prx`, 47 exports) :
si un jour un titre importe `PpuUtilWorkerControl*`, la réponse est de retirer
l'`ModuleOverride` de `cellFiber.cpp:778`, pas d'écrire 19 handlers.

---

## 6. Méthode et limites

```
rg -n "ENOSYS|REFUSAL\(" runtime/src/hle/*.cpp            # 98 lignes, 68 refus
python3 tools/inventory.py <EBOOT> ref/nid_db.json out.json  # ssx, lego, libadec,
                                                             # libusbd, libsail
python3 -c "..."  # 2 930 paires (module,NID) lues sur les 45 PRX de fw/4.91
python3 -c "..."  # 68 refus x {imports image 0 des 3 tables, imports PRX, EBOOT ssx/lego}
python3 -c "..."  # 13 corps de référence extraits de sceNpCommerce2.cpp (RPCS3)
```

Aucune mesure de run : les conclusions « atteignable » sont des croisements de tables
d'imports, pas des traces d'exécution. Les seules traces invoquées sont celles déjà
consignées dans `docs/conformite/audit/import-priority.md:129` pour le chemin CELP de ssx.

Limites mesurées :

- Le worktree n'a ni `fw/`, ni `ref/`, ni `lift/` : les mesures ont été faites sur le tronc
  (`/root/Dev/ps3/moteur/ps3base2/fw/4.91`, `ref/nid_db.json`), en lecture seule.
- Les lifts de ssx et lego sont absents de la machine ; leur côté titre a donc été mesuré
  sur l'EBOOT, pas sur une table générée. Le côté PRX de ces deux ports est la même liste de
  huit modules que rc2, dont les imports PRX ont été mesurés.
- `docs/conformite/decisions/` ne contient pas de liste des PRX chargés en LLE. La colonne
  « LLE » a donc été reconstruite par mesure (`fw/4.91` exporte-t-il le (module, NID) ?),
  pas lue dans une décision.

### Défauts relevés en passant

| où | constat |
|---|---|
| `runtime/src/hle/cellAdec.cpp:3` | cite `docs/conformite/scan/adec-impl.md`, qui **n'existe pas** ; les fiches réelles sont `scan/codecs.json` et `scan/media.json` |
| `runtime/src/hle/sceNpCommerce2.cpp:406` | « the reference has no body at all » : faux pour les 13 refus importés, RPCS3 a un corps de 12 à 40 lignes pour chacun |
| `docs/conformite/scan/pamf-impl.md:66` | « 47 PRX dechiffres » : `fw/4.91` contient 47 **entrées**, dont 33 `.prx` et 12 `.sprx` |
| `runtime/src/hle/cellAdec.cpp:21-22` | propose « the LLE line for libcelpdec » comme étape suivante sans dire que le PRX n'est pas déchiffré : l'étape commence par `tools/decrypt_all.py` |

