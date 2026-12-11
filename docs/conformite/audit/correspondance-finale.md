# Correspondance finale — `docs/conformite/01-ecarts.md`

> **Mis a jour le 2026-12-11 (HEAD `e2409868`) : 59 fermes, 3 ouverts.**
> La colonne « etat » est celle de `2c8f23ce` ; la colonne « etat au HEAD » est la
> lecture a `e2409868` (2026-12-11 20:42:02), faite fichier par fichier et non
> recopiee d'une fiche. Les trois ouverts sont **3.1** (cxml), **9.1** (commandes
> MFC / canaux SPU) et **10.4** (`cellFont`/`cellFontFT`/`cell_FreeType2`) ; aucun
> n'est un bloquant des quatre titres du parc.
>
> - **3.1 — cxml — OUVERT** (bloquant probable). `ls runtime/src/hle | grep -i xml`
>   ne rend rien, et la seule mention est `support.cpp:49` : aucun handler, aucun
>   parseur. Depuis `e43b6400` l'import rend `CELL_ENOSYS` **nomme**, donc la panne
>   est lisible ; la fonction n'existe pas. Cout : un lot (31-35 symboles + un
>   parseur borne), ou le lift `libsysutil` ; 0 import sur les 4 titres.
> - **9.1 — commandes MFC et canaux SPU — OUVERT, reduit** (douteux). Les chemins
>   laissent un etat observable (`note_channel_fault`, `dc9c7195`) et sont fatals
>   sous `PS3BASE_SPU_STRICT_CHANNELS=1`, mais le defaut ne l'est pas
>   (`spu/thread.cpp:1509`, `:1520`). Compteurs, journal et `tests/spu91_test.cpp`
>   (66 appels `check`) sont en place : fermer est un choix d'une ligne, plus une
>   mesure sur les 4 titres.
> - **10.4 — polices — OUVERT** (douteux). `grep -rn cellFont runtime/src` rend 0,
>   aucun fichier `cellFont*` ; l'import rend `CELL_ENOSYS` nomme, les 283 fonctions
>   n'existent pas. Lift conditionnel, a ne pas lancer : 0 import sur les 4 titres.
>
> Sur les 18 lignes marquees OUVERT a `2c8f23ce`, **15 sont fermees** : 9 par un
> commit de code (`d3802eb1` 1.6/1.9/1.10, `ebf1870c` 3.5, `d6756a55` 7.1/8.2,
> `26c2926e` 8.5, `d9325c24` 10.3, `e43b6400` 10.6), 1 par decision sans code
> (`d3802eb1`, 1.8), 3 par le lift des ports (`cd6f81b4`, 6.4/6.5/6.6), et 2 par
> `f80ab8a5`+`ce72260a` (10.1) et `0908c791` (10.2).
> Note d'identite : `ecarts-etat-final.md` cite `d4a62e5d`, `d0d73f71` et
> `d59122e4`, absents de l'histoire de HEAD (l'arbre a ete rebase) ; ce sont
> `e43b6400`, `0908c791` et `ce72260a` (+ `f80ab8a5`) qui portent ces diffs (meme
> titre, meme horodatage, memes diffs).
> Source : `ecarts-etat-final.md` pour les verdicts ; `git log --oneline -1` et le
> code lu a HEAD pour les trois ouverts. Compte recoupe par
> `docs/conformite/README-etat.md` §1.

> **Mis a jour le 2026-12-11** : ces comptes sont ceux de `2c8f23ce`. Depuis,
> `ecarts-etat-final.md` (HEAD `d4a62e5d`) ramene les ouverts de 18 a 5, et
> `d0d73f71`/`d59122e4` en ferment deux de plus : il reste **3** ouverts (3.1
> cxml, 9.1 MFC/SPU, 10.4 cellFont). Les colonnes « OUVERT » de cette table ne
> sont donc plus la liste courante ; `01-ecarts.md` et `ecarts-etat-final.md`
> font foi.
> Source : `ecarts-etat-final.md`, `git log`.

Fusion des cinq fiches de verification (`ecarts-1-2`, `3-4`, `5-6`, `7-8`, `9-10`).
Arbre : `.agents/worktrees/hle-conformite`, HEAD `2c8f23ce` (2026-12-11).
Aucun build, aucun run : les etats viennent du code lu et des commits cites par les fiches.

`#` = numero de ligne dans 01-ecarts.md. `§0` (les six commits deja poses) est hors compte :
ce sont des corrections, pas des ecarts ; ils sont rappeles en fin de table pour que rien
ne reste sans verdict.

Marks : **ᴿ** = la ligne decrit le HLE de RPCS3, pas notre arbre (a reecrire dans
01-ecarts.md) ; **†** = deux verdicts dans une seule ligne ; **‡** = classe non tranchee.

---

## Comptes

**62 lignes** dans les sections 1 a 10.

Par classe :

| classe | lignes |
| --- | --- |
| bloquant probable | **15** |
| douteux | **40** |
| cosmetique | **6** |
| non tranchee (4.4) | 1 |

Par etat :

| etat | lignes |
| --- | --- |
| corrige (commit nomme) | **14** |
| refus nomme | **12** |
| LLE prouve | **4** |
| conforme | **14** |
| OUVERT | **18** |

Au HEAD `e2409868`, la meme table donne **59 fermes et 3 ouverts** (3.1, 9.1, 10.4) ;
les valeurs ci-dessus restent celles de `2c8f23ce` et ne sont pas reecrites.

Croisement, les deux comptes demandes separes :

| | corrige | refus nomme | LLE prouve | conforme | OUVERT | total |
| --- | --- | --- | --- | --- | --- | --- |
| **bloquant probable** | 7 | 3 | 2 | 1 | 2 | 15 |
| **douteux** | 5 | 8 | 2 | 12 | 13 | 40 |
| cosmetique | 1 | 1 | 0 | 1 | 3 | 6 |
| non tranchee | 1 | 0 | 0 | 0 | 0 | 1 |

Lecture : sur 15 bloquants, **2 restent ouverts** (3.1 cxml, 10.6 code de refus) ; sur 40
douteux, **13 restent ouverts**. 7 des 8 bloquants non ouverts sont soldes par un commit ou
une image levee, 1 par une conformite mesuree (5.1).

---

## Table

| # | § | classe | ecart (5-8 mots) | fonctions citees | jeux | etat a `2c8f23ce` | etat au HEAD | action si ouvert |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1.1 | 1 | bloquant probable | `funcStat` ne coupait pas sur `OK_LAST` | `funcStat`, `funcFile` | callbacks Auto/LIST des 4 | corrige `3939a9c6` | ferme (idem) | — |
| 1.2 | 1 | bloquant probable | `funcDone` jamais appele | `funcDone`, `CellSaveDataDoneGet` | idem 1.1 (Done sur suppressions) | corrige `3939a9c6` | ferme (idem) | — |
| 1.3 | 1 | douteux | `ListDelete` ignorait `fixedList` | `cellSaveDataListDelete` | gta | corrige `3939a9c6`+`89ad6f6e`+`c488281a` (gated) | ferme (idem) | — |
| 1.4 | 1 | bloquant probable | 8 Import/Export valident sans copier un octet ᴿ | `cellSaveData{List,Fixed,UserList,UserFixed}{Import,Export}` | 0/4 | refus nomme (`0x8001003F`, aucun handler) | ferme (idem) | 8 handlers si un titre en importe un ; rien pour les 4 |
| 1.5 | 1 | bloquant probable | `LIST_*` passent par un dialogue absent | `ShowSaveDataList`, `ListSave2`, `ListLoad2` | 4/4 sur LIST_* | corrige par decision headless `6e949c19`+`ed4d0924`+`df4dada4` | ferme (idem) | residu assume : pas de « nouvelle sauvegarde » |
| 1.6 | 1 | douteux | overlay : setter rend 0, getter absent ᴿ | `cellSaveData{Get,}EnableOverlay` | setter : ssx | **OUVERT** | ferme `d3802eb1` (corrige) | memoriser le booleen + enregistrer le getter, ~6 lignes |
| 1.7 | 1 | douteux | `Delete` ignore `container`, mauvais prefixe | `cellSaveDataDelete/Delete2` | Delete2 : ssx, lego | refus nomme (`CELL_CANCEL` + log, `6a7a1594`) | ferme (idem) | enumerer `container` seulement si un titre exige la suppression |
| 1.8 | 1 | douteux | NOSPACE/SIZEOVER/NOTSUPPORTED jamais rendus ᴿ | `ERR_NOSPACE`, `ERR_SIZEOVER`, `ERR_NOTSUPPORTED` | Auto/LIST des 4 | **OUVERT** (identique a RPCS3) | ferme `d3802eb1` (clos par decision, aucun code ajoute) | `statvfs` + constante `0x8002b40c`, ou clore comme ecart de reference |
| 1.9 | 1 | douteux | `hddFreeSizeKB` constante, 256 KiB d'ecart | `fill_stat`, `DoneGet` | Auto/LIST des 4 | **OUVERT** | ferme `d3802eb1` | une ligne : `40*1024*1024 - 256` |
| 1.10 | 1 | cosmetique | delais 200/630 ms absents | `funcStat`, `DIRINFO` | Auto/LIST des 4 | **OUVERT** | ferme `d3802eb1` (valeurs de reference, test fige l'arithmetique) | code, avec la mesure d'un titre (Jak II nomme) ; pas a l'aveugle |
| 1.11 | 1 | douteux | `cellMinisSaveData` absent des deux cotes | 9 `REG_FUNC` commentees | 0/4 | conforme (aucun ecart) | ferme (idem) | — |
| 2.1 | 2 | douteux | `cellStorage*` : succes et callback, aucune I/O | `cellStorageDataImport/ImportMove/Export` | 0/4 | corrige `86b090d1` (comportement de reference) | ferme (idem) | — |
| 2.2 | 2 | bloquant probable | `cellHddGameCheck` : PARAM.SFO jamais ecrit ᴿ | `cellHddGameCheck`, `cellHddGameCheck2` | 0/4 | refus nomme (aucun handler) | ferme (idem) | handler si un titre installe sur HDD ; PARAM.SFO non ecrit chez RPCS3 non plus |
| 2.3 | 2 | bloquant probable | chemins de boot non ecrits | `GetDiscContentInfoUpdatePath`, `GetLocalWebContentPath` | UpdatePath : gta | refus nomme (`NOTSUPPORTED 0x8002cb21` `10e61276` ; LocalWeb : ENOSYS) | ferme (idem) | LocalWeb si un titre l'importe ; mesurer NOTSUPPORTED sur gta |
| 2.4 | 2 | douteux | `GetParamInt` : ids 102-104 seulement | `cellGameGetParamInt`, `int_key_for` | rc2, ssx, gta | corrige `ca880504` | ferme (idem) | — |
| 2.5 | 2 | douteux | `cellGameExec` : 9/10 stubs inverses ᴿ† | 10 fonctions `cellGameExec` | 0/4 | refus nomme (9 absents) + corrige pour `GetHomeDataExportPath` | ferme (idem) | — |
| 2.6 | 2 | douteux | `SysCacheMount`/`Clear` : codes 1/0 a rendre | `cellSysCacheMount`, `cellSysCacheClear` | Mount 3/4 ; Clear : ssx, gta | corrige `6a7a1594` | ferme (idem) | — |
| 3.1 | 3 | bloquant probable | cxml absent (31 symboles) ᴿ | `cxml::*`, `sysutil_cxmlutil::FixedMemory` | 0/4 (RDR : 230 appels) | **OUVERT** (refus nomme `0x8001003F`) | **OUVERT** (refus `CELL_ENOSYS` nomme, aucun handler) | ecrire 35 symboles HLE + parseur XML borne (LLE interdit, D-007) |
| 3.2 | 3 | douteux | `GetSystemParamString` : taille exacte exigee | `cellSysutilGetSystemParamString` | ssx | conforme | ferme (idem) | — |
| 3.3 | 3 | douteux | `_GetSystemParamInt` n'ecrit jamais la sortie | `_cellSysutilGetSystemParamInt` | 0/4 | refus nomme (divergence deliberee avec RPCS3, D-002) | ferme (idem) | — |
| 3.4 | 3 | bloquant probable | `OskDialog` : `userdata` au mauvais argument | `post_event`, `call_guest` | ssx | corrige `6a95b351` | ferme (idem) | — |
| 3.5 | 3 | douteux | `CheckCallback` : file non bornee, dispatchers absents | `cellSysutilCheckCallback`, `RegisterCallbackDispatcher` | 4/4 | **OUVERT** | ferme `ebf1870c` | borner le producteur, garde d'arret PPU, 2 tests reels |
| 3.6 | 3 | douteux | `RegisterCallback` : slots 0..3 seulement | `cellSysutilRegisterCallback/UnregisterCallback` | 4/4 | conforme | ferme (idem) | — |
| 3.7 | 3 | douteux | `Avc*` : callbacks sans flux ᴿ | 19 `cellSysutilAvc*` | 0/4 | refus nomme (aucun handler AVC) | ferme (idem) | — |
| 3.8 | 3 | douteux | `NpEula` : `CELL_OK` sans callback ᴿ | `sceNpEulaShowCurrentEula` | 0/4 | refus nomme (module absent) | ferme (idem) | — |
| 4.1 | 4 | bloquant probable | `StRead*`/`Aio*` : statut jamais ecrit ᴿ | 12 `cellFsStRead*`, `cellFsAio*` | Aio : rc2, gta ; StRead 0/4 | LLE prouve (`libfs`, `start 0x340103c0`) | ferme (idem) | — |
| 4.2 | 4 | douteux | 28 `sys_fs_*` absents (Access, Fcntl…) ᴿ | `cellFsAccess`, `cellFsFcntl`, `Lsn*`, `Acl*` | 0/4 | refus nomme (`ENOSYS 0x80010003` nomme) | ferme (idem) | — |
| 4.3 | 4 | douteux | semantique `cellFs` dans la mauvaise couche | 54 fonctions `cellFs` → `sys_fs_*` | 25 imports | LLE prouve (cellFs absent de l'arbre) | ferme (idem) | — (ecarts reels : annexe A1-A4 de la fiche 3-4) |
| 4.4 | 4 | ‡ `verifie` (doc) | fcntl : `0xE0000017`/`0xE0000012` et `out_code` | `sys_fs_fcntl`, `cellFsStat`, `cellFsOpen` | 4/4 (817) | corrige `9438e10e` | ferme (idem) | — (classe a requalifier dans la doc) |
| 4.5 | 4 | douteux | `libfs_utility_init` : 8 FNID, faux fsck ᴿ | `fs_utility_init`, pseudo-fsck | 0/4 | refus nomme | ferme (idem) | — |
| 5.1 | 5 | bloquant probable | `RegisterContext` : TRP et TROPUSR a installer | `sceNpTrophyRegisterContext`, `install_trp` | 4/4 | conforme (verifie, log `registered (49 trophies, status 3)`) | ferme (idem) | — |
| 5.2 | 5 | douteux | ordre des callbacks trophees | `register_statuses` (5/6/7/8) | 4/4 | conforme (15 livraisons testees) | ferme (idem) | cadence 2 s non reproduite, assumee |
| 5.3 | 5 | douteux | hors ligne : synchro RPCN prematuree | `psn_status`, `sceNpTrophyNetworkSync` | 4/4 | conforme (aucun appel reseau) | ferme (idem) | RPCN absent, assume ; aucun titre ne le demande |
| 5.4 | 5 | cosmetique | `sceNpTus` : `INVALID_ONLINE_ID` hors ligne † | `sceNpTusInit/Term/CreateTitleCtx` | rc2 (3 imports) | corrige `c9db02ba` (3) + refus nomme (59) | ferme (idem) | — (le code `0x8002a1a4` vient de `sceNpLookup`, pas de `sceNpTus`) |
| 6.1 | 6 | douteux | `GetInfo` hors ligne : ids muets | `cellNetCtlGetInfo` | 3/3 portes | conforme (test + log : code 4 → `0x80130108`, 0 octet) | ferme (idem) | — (25 ids, pas 15 : corriger la doc) |
| 6.2 | 6 | bloquant probable | `LoadAsync` : callbacks resolus au post | `cellNetCtlNetStartDialogLoadAsync` | 3/3 portes | corrige `ce5c63c3` | ferme (idem) | delai 500 ms absent (residu R6) |
| 6.3 | 6 | douteux | `AddHandler` : `*hid` et enregistrement | `cellNetCtlAddHandler/DelHandler` | ssx | conforme (assume, documente, teste) | ferme (idem) | residu R7 : un seul slot, aucun evenement de transition |
| 6.4 | 6 | douteux | `cellHttp` : 123 squelettes `CELL_OK` ᴿ | `cellHttpInit`, getters `*clientId`… | 3/4 | **OUVERT** (module absent, refus nomme) | ferme (LLE prouve, `cd6f81b4` + lifts des ports) | LIFT `libhttp` (+ `libnet`, `librtc`, `libssl`) |
| 6.5 | 6 | douteux | `cellSsl` : 85/99 `UNIMPLEMENTED` ᴿ | `cellSslInit/End`, `_cellSslIsInitd` | 3/3 portes | **OUVERT** (module absent, refus nomme) | ferme (LLE prouve, `cd6f81b4` + lifts des ports) | LIFT `libssl` (114 exports, 3/3 NID) |
| 6.6 | 6 | cosmetique | `EscapeUri` n'echappe rien ᴿ | `cellHttpUtilParseUri` | lego | **OUVERT** (module absent, refus nomme) | ferme (LLE prouve, `cd6f81b4` + lifts des ports) | meme lift que 6.4 (`cellHttpUtil` vit dans `libhttp.prx`) |
| 7.1 | 7 | douteux | `cellPad` : `len`, repos, en-tete | `cellPadGetData`, `data_len` | 4/4 (module `sys_io`) | **OUVERT** (`len` jamais 0, deviation assumee) | ferme `d6756a55` (deviation `len != 0` figee par test) | figer par un test (`len = 8`) ou cache d'etat par port |
| 7.2 | 7 | douteux | `cellAudio` : ring 256, timestamps, rampe | `AddData`, `GetPortTimestamp`, `SetPortLevel` | 4/4 | conforme (216 checks) | ferme (idem) | — |
| 7.3 | 7 | douteux | `libsnd3`/`libsynth2` : 100 % stubs ᴿ | 50 + 17 fonctions | 0/4 | refus nomme (aucun handler) | ferme (idem) | — |
| 7.4 | 7 | bloquant probable | `cellSpurs`/`SpursJq` : stubs, `Finalize` vide †ᴿ | `Queue`, `Task2`, `cellSpursJq` | 3/4 (Jq 0/4) | LLE prouve 47/47 + refus nomme (Jq) | ferme (idem) | — (HLE `cellSpurs` = code mort) |
| 7.5 | 7 | bloquant probable | `cellFiber` : `CELL_OK`, `PpuSelf` NULL | create/run/switch/yield | 0/4 (rdr) | corrige `a1a99478`+`80c46445` (rdr 781 → 1201 flips) | ferme (idem) | — |
| 7.6 | 7 | douteux | `cellSync2` 28/32 stubs, `cellSheap` 18 †ᴿ | `cellSync2*`, `cellSheap*` | cellSync2 : gta | corrige `834cdd77`+`27740d35` + refus nomme (`cellSheap`) | ferme (idem) | — |
| 8.1 | 8 | bloquant probable | `DeviceInfo` 0x3A0 au lieu de 0x1C8 | `cellVideoOutGetDeviceInfo` | 2/4 | corrige `afb55738`+`7c57af9d` | ferme (idem) | — |
| 8.2 | 8 | douteux | `GetDeviceInfo` : valeurs non prouvees ᴿ | `cellVideoOutGetDeviceInfo` | 2/4 | **OUVERT** (sRGB, gamma 2200, 4 modes fixes) | ferme `d6756a55` | decider (recopier la reference ou garder) + `tests/videoout.cpp` |
| 8.3 | 8 | cosmetique | `GetConvertConfiguration`/`cellVpostOpenExt` absents | `cellVideoOutGetConvertConfiguration` | 0/4 | refus nomme (`0x8001003F` + nom) | ferme (idem) | — |
| 8.4 | 8 | douteux | `cellGcmSys` : 9 `*2`, curseur, handlers ᴿ | `cellGcmSet*2`, `SetGraphicsHandler` | 4/4 (40 NID) | LLE prouve 40/40 (HLE mort sauf 2 callbacks) | ferme (idem) | — (reformuler la ligne) |
| 8.5 | 8 | douteux | NV4097 : methode hors table ignoree | `rsx_renderer` dispatch (`default: break`) | FIFO des 4 | **OUVERT** | ferme `26c2926e` (drop du paquet en opt-in) | table des methodes connues + `LOG_ERROR` + `recover_fifo` |
| 8.6 | 8 | douteux | NV3089/NV0039 : transferts | `IMAGE_IN 0xC40C`, `BUFFER_NOTIFY 0x2328` | FIFO des 4 | conforme (+ NV308A) | ferme (idem) | — |
| 8.7 | 8 | douteux | NV406E : acquire/release du label | `semaphore_wait`, label 0x6C/0x1D70 | FIFO des 4 | conforme | ferme (idem) | — |
| 9.1 | 9 | douteux | variantes S et canaux illegaux avales | `process_mfc`, WRCH canal 9, canal 23 | sans objet (SPU) | **OUVERT** (log + abandon, pas de levee) | **OUVERT** (compte et logge, non fatal par defaut) | lever sur les 3 chemins (~20 lignes) + 3 cas de test |
| 9.2 | 9 | douteux | tags 32, 16 requetes, RCHCNT | `mfc_tag`, `channel_count_impl`, `RdTagStat` | sans objet | conforme (2 reserves : 16 au total, DMA en ligne) | ferme (idem) | — (corriger « par tag » dans la doc) |
| 9.3 | 9 | douteux | `GETLLAR`/`PUTLLC`/`PUTLLUC` | `0xD0`, `0xB4`, `0xB0/0xB8` | sans objet | conforme (128 octets, `EV_LR`) | ferme (idem) | — |
| 10.1 | 10 | cosmetique | decodeurs : HLE jamais atteint ᴿ† | `libavcdec`, `libmvcdec`, `libsmvd2/4`, `libsjvtd` | 0/4 (GoW : 8) | **OUVERT** (`libsmvd2` force HLE sans handler) + refus nomme (4) | ferme `f80ab8a5`+`ce72260a` | retirer `g_smvd2_override` (1 ligne) ou 21 refus nommes |
| 10.2 | 10 | douteux | `cellVdec` : codecs non MPEG-2 | `codec_ok`, `QueryAttr`, `Open` | 0/4 | **OUVERT** (AVC declare, jamais utilise ; `attr[0]=0` sur echec) | ferme `0908c791` | refus nomme par codec (`CELL_ENOSYS`, sans ecrire `attr`) ; AVC reel = lot |
| 10.3 | 10 | douteux | `Msg`/`OskDialog` : BUSY et `DRAWING_BEGIN` † | `cellOskDialogLoadAsync`, `sysutil_post` | 4/4 Msg ; ssx Osk | **OUVERT** (`0x8002b502` au lieu de `0x8002b105`) | ferme `d9325c24` | 1 constante + 1 cas ; propager `DRAWING_BEGIN` seulement si un titre le mesure |
| 10.4 | 10 | douteux | `cellFont` : 69/85 muets, sans handler ᴿ | `cellFont`, `cellFontFT`, `cell_FreeType2` | 0/4 | **OUVERT** (absent, `0x8001003F`) | **OUVERT** (absent, refus `CELL_ENOSYS` nomme) | lift `libfont*` le jour ou un titre importe ; sinon suffit O4 |
| 10.5 | 10 | cosmetique | `sceNp` : 36 `todo` + OFFLINE | `sceNpManagerGetOnlineId` | lego, rc2, ssx | conforme (80 handlers, `0x8002aa0c`) | ferme (idem) | 19 imports hors ligne, hors de cette ligne |
| 10.6 | 10 | bloquant probable | PRX/LLE : entree 0 et code de refus ᴿ | `ppu_runtime.cpp:1028`, `sys_prx_load_module` | sans objet | **OUVERT** (`0x8001003F`, pas `CELL_ENOSYS` ; resolution paresseuse) | ferme `e43b6400` | `0x8001003F` → `0x80010003` + 1 test |

---

## Lignes a trancher

- **4.4** — la colonne `classe` de la doc contient `verifie (fiche)`, qui n'est pas une
  classe (les trois autres valeurs sont bloquant/douteux/cosmetique). Le **verdict est
  net** (corrige, `9438e10e`, et la parenthèse de la doc sur `0xE0000012` est fausse) ;
  seule la classe manque. A requalifier — probablement `cosmetique`, puisque rien ne se
  voit a l'ecran.
- **6.3** — la fiche 5-6 ecrit `ECART ASSUME` et non l'un des cinq libelles. Je l'ai
  compte **conforme** (hors ligne, rien ne se passe, comme la reference) ; c'est une
  interpretation, pas une citation. Si le superviseur veut un libelle `assume`, la ligne
  bascule et `conforme` tombe a 13, `assume` a 1.
- **5.4, 7.6, 7.4, 2.5, 10.1, 10.3** portent **deux verdicts** dans une seule ligne de la
  doc (un module corrige, l'autre refuse). Ils sont complets, mais ils ne sont pas
  attribuables a un seul etat : ne pas les compter deux fois dans une somme par etat.

Aucune autre ligne n'est sans verdict : les 62 ont un etat nomme, avec fichier:ligne ou
commit quand l'etat est `corrige`, `LLE prouve` ou `conforme`.

---

## Les 18 ouverts, par ordre de cout

> Etat au HEAD : sur cette liste, seuls **9.1** (n° 7) et **10.4** (n° 18)
> restent ouverts, et **3.1** (n° 17) est le seul bloquant ; les quinze autres
> sont fermees (voir la colonne « etat au HEAD »). Le cout indique est celui de
> l'epoque : il ordonne la lecture, ce n'est plus une liste de travail.

1. **10.6** — `0x8001003F` → `CELL_ENOSYS`. *1 ligne + 1 test.* Debloque aussi 10.4 et rend
   lisibles tous les refus nommes (prealable R8 de la fiche 5-6).
2. **10.3** — constante BUSY d'`OskDialog` (`0x8002b502` → `0x8002b105`). *1 constante + 1 cas.*
3. **1.9** — `hddFreeSizeKB` a 256 KiB de trop. *1 ligne dans `fill_stat`.*
4. **10.1** — retirer `g_smvd2_override`. *1 ligne* (ou 21 refus nommes, plus cher).
5. **7.1** — figer `len = 8` par un test. *1 test* (ou cache d'etat par port, petit).
6. **1.6** — drapeau overlay + getter. *~6 lignes.*
7. **9.1** — lever sur commande/canal inconnus. *~20 lignes + 3 cas.*
8. **1.8** — NOSPACE/SIZEOVER : `statvfs` + constante `0x8002b40c`. *petit* — ou clore
   comme ecart partage avec RPCS3, ce qui est aussi legitime.
9. **1.10** — delais 200/630 ms. *petit code, mais exige la mesure d'un titre* (Jak II) :
   ne pas faire a l'aveugle.
10. **8.5** — table des methodes NV4097 + `recover_fifo` sur inconnue. *moyen.*
11. **8.2** — `cellVideoOutGetDeviceInfo` : decider les valeurs et ecrire
    `tests/videoout.cpp` (0x1C8, offsets, `availableModeCount`). *moyen.*
12. **3.5** — borner la file sysutil, garde d'arret PPU, 2 tests qui appellent vraiment
    `cellSysutilCheckCallback`. *moyen.*
13. **10.2** — `cellVdec` : refus nomme par codec, sans ecrire `attr`. *court* ; le support
    AVC/MPEG-4 reel est un lot separe.
14. **6.6** — `cellHttpUtil` : meme lift que 6.4, aucun fichier de plus. *inclus.*
15. **6.5** — lift `libssl` (114 exports, 3/3 NID). *lift.*
16. **6.4** — lift `libhttp` + `libnet`/`librtc`/`libssl` ; ne rend pas `cellHttpInit`
    fonctionnel tant que `sys_net_bnet_*` (700-716, flag 0) n'ont pas de corps. *lift +
    milestone separe.*
17. **3.1** — cxml : 35 symboles + parseur XML borne ecrivant dans le tampon de
    `CreateFromBuffer`. *lot* (bloquant hors parc).
18. **10.4** — `cellFont` : lift `libfont`/`libfontFT`/`libfreetype`. *lift, conditionnel*
    (aucun des 4 jeux ne l'importe ; O4 suffit en attendant).

Ordre de cout croissant ; les deux seuls **bloquants** de la liste sont 3.1 (lot) et 10.6
(1 ligne) — d'ou l'interet de commencer par 10.6, qui ne ferme pas 3.1 mais rend tous les
autres refus lisibles.

---

## §0 — les six corrections deja posees (hors compte, pour memoire)

| commit | module | ligne de la table | etat |
| --- | --- | --- | --- |
| `ca880504` | cellGame | 2.4 | corrige |
| `ce5c63c3` | cellNetCtl | 6.2 | corrige |
| `3939a9c6`+`89ad6f6e`+`c488281a` | cellSaveData | 1.1, 1.2, 1.3 | corrige |
| `6a031dcc` | cellGame | **aucune ligne** (`cellGameGetSizeKB` etait une absence pure, importee par 3 jeux) | corrige |
| `86b090d1` | cellStorage | 2.1 | corrige |
| `6a95b351` | cellOskDialog | 3.4 | corrige |

`6a031dcc` est le seul ecart de la doc qui n'apparait que dans §0 : il a un commit et un
test (82 checks), il n'a pas de ligne en §1-§10. Rien n'est donc laisse sans verdict.
