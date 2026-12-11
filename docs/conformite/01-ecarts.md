# 01 -- Ecarts de comportement, module par module

> **Mis a jour le 2026-12-11** : plusieurs lignes de cette table sont fermees et
> ne doivent plus etre lues comme des ecarts ouverts. L'ecart overlay
> (`cellSaveDataGetEnableOverlay`) a un handler et rend le drapeau
> (`cellSaveData.cpp:1188`) ; `LIST_SAVE`/`LIST_LOAD` ont un handler (`:1540`,
> `:1558`) ; `cellNetCtlAddHandler` ecrit `*hid` et enregistre
> (`cellNetCtl.cpp:143`) ; `cellHttp`/`cellSsl`/`cellHttpUtil` sont servis en LLE
> (`libhttp`, `libssl`), donc « 123 squelettes » ne decrit plus le chemin ;
> `cellVdec` ne traite que MPEG-2 et les autres codecs rendent `CELL_ENOSYS`
> nomme (`cellVdec.cpp:436-482`), l'override `libsmvd2` est supprime. Le reste
> (cxml, sys_fs StRead/Aio, spurs Queue/LFQueue, MFC) tient.
> Source : `runtime/src/hle/`, `runtime/src/lv2/`, commits `d3802eb1`,
> `98a0fb2f`, `d0d73f71`, `d59122e4`, `deb43d5d`.
>
> **2026-12-11 -- 9.1 (canal/commande SPU inconnus) ferme par decision** : aucun
> journal conserve ne montre un titre sur ces chemins et les deux lifts SPU ne
> touchent jamais le canal 9 ; le defaut journalise et compte,
> `PS3BASE_SPU_STRICT_CHANNELS=1` reproduit l'arret de la reference. Details et
> preuve au §9.

Chaque ligne vient d'une fiche de comportement ecrite par un lecteur RPCS3
(`docs/conformite/scan/*.json`) et, quand il existe, d'un audit de notre
implementation (`docs/conformite/audit/*.md`). La colonne `classe` suit la
regle du dossier : `bloquant probable` empeche le boot, la sauvegarde ou le
premier ecran ; `douteux` passe mais laisse un etat faux ; `cosmetique` ne se
voit qu'a l'ecran ou dans un log.

Deux etats sont distingues partout : **verifie** (le lecteur a lu le corps de
la fonction RPCS3 ou l'auditeur a lu notre ligne) et **suppose** (deduit d'un
nom ou d'un commentaire). Le doute est ecrit, pas masque.

Ordre de lecture : ce qui touche le boot et les sauvegardes d'abord.

## 0. Corrections deja posees sur cette branche

| commit | module | ecart corrige | test |
| --- | --- | --- | --- |
| `ca880504` | cellGame | `cellGameGetParamInt` absent (id invalide rendait OK) : ids 102/103/104, INVALID_ID 0x8002cb25, cle absente -> 0 + OK, pas de Check -> FAILURE | `tests/cellgame.cpp`, 76 checks |
| `ce5c63c3` | cellNetCtl | le slot de callback etait fige au post : un titre qui s'enregistre apres `NetStartDialogLoadAsync` ne recevait ni LOADED ni FINISHED | `tests/cellNetCtl.cpp`, 141 checks |
| `3939a9c6` + `89ad6f6e` + `c488281a` | cellSaveData | `funcStat` : le `result` ecrit par le callback etait ignore (`OK_LAST` n'arretait pas la boucle fichier) ; `funcDone` n'etait jamais appele ; `ListDelete` ignorait `fixedList`. La revue (`audit/save-review.md`) a refute la suppression directe : `fixedList` est une preselection, la console confirme par dialogue. Suppression desormais **desactivee par defaut** (`PS3BASE_SAVEDATA_DELETE=1`), `sizeKB` mesure avant `remove_all`, `stat_outcome` n'accepte que 1 comme fin | `tests/savedata.cpp`, 80 checks |
| `6a031dcc` | cellGame | `cellGameGetSizeKB` absente (import par 3 jeux) : `*size` zero avant tout test, PARAM, FAILURE, dossier temporaire prioritaire, OK+0 si absent, ACCESS_ERROR, 200 ms / 1 ms | `tests/cellgame.cpp`, 82 checks |
| `86b090d1` | cellStorage | les 3 exports absents : l'import non resolu rendait 0 **sans** callback. Desormais `CELL_OK` + un `funcFinish(CELL_OK)` differe, `PARAM` si callback nul | `tests/cellstorage.cpp`, 21 checks |
| `6a95b351` | cellOskDialog | `call_guest(code, arg)` envoyait le userdata du titre dans `param` et NULL dans `userdata` ; slot resolu au vidage | `tests/osk_event.cpp`, 14 checks |

Les trois passent dans le sandbox dedie `hle-conformite-xl` (g++, sources du
runtime liees, aucun jeu, aucun GPU).

---

## 1. cellSaveData -- sauvegarde

Fiche : `scan/save-cellsavedata.json` (40 fonctions, 9 stubs, 10 absentes).
Audit de notre code : `audit/save.md`.

| ecart | classe | etat |
| --- | --- | --- |
| `funcStat` : un `result` a 1 (`OK_LAST`) ou 2 (`OK_LAST_NOCONFIRM`) **n'arretait pas** la boucle fichier ; nous appelions `funcFile` quand la console n'appelait rien. **Corrige** par `3939a9c6`. | bloquant probable | corrige |
| `funcDone` n'etait **jamais** appele : `func_done` etait valide puis abandonne. Il est desormais rempli (`CellSaveDataDoneGet`, sizeKB arrondi au KiB) et delivre par entree de `fixedList`. **Corrige** par `3939a9c6`. | bloquant probable | corrige |
| `cellSaveDataListDelete` ignorait `fixedList`. **Corrige partiellement** : la preselection est validee et le nom doit appartenir a la liste enumeree ; la suppression reste derriere `PS3BASE_SAVEDATA_DELETE=1` parce que la console confirme par dialogue et que ce runtime n'en a pas. Reponse par defaut : `CELL_CANCEL`, rien de detruit. | douteux | corrige (gated) |
| Les 8 `cellSaveDataUserFixedImport/Export`, `...ListImport/Export`, `...FixedImport/Export`, `...UserListImport/Export` valident les arguments puis rendent `CELL_OK` **sans copier un octet**. Un jeu qui fait un cross-save croit le transfert fait et lit ensuite un fichier absent. | bloquant probable | verifie |
| Toute operation `LIST_*` passe par le dialogue bloquant `ShowSaveDataList`. Sans GUI (mode headless, ou overlay refuse), le selecteur vaut `-2` et l'appel rend `CELL_CANCEL` : un `ListSave`/`ListLoad` au demarrage echoue, et le code n'est pas un `CELL_SAVEDATA_*`. | bloquant probable | verifie |
| `cellSaveDataGetEnableOverlay` rend 0 (`todo` + constante), donc « overlay desactive » en permanence, quelle que soit la configuration du jeu. | douteux | verifie |
| `cellSaveDataDelete/Delete2` ignorent le parametre `container` et ne listent que les repertoires prefixes par l'ID du titre courant. Chercher une sauvegarde d'un autre titre ne trouve rien. | douteux | verifie |
| `CELL_SAVEDATA_ERROR_NOSPACE`, `SIZEOVER`, `NOTSUPPORTED` ne sont jamais renvoyes ; ils ne sont que formatables. Une 2e sauvegarde en espace plein reussit donc en apparence. | douteux | verifie |
| `hddFreeSizeKB` est une constante : `ERR_NOSPACE` ne peut pas dependre de l'espace reel. | douteux | verifie |
| Les minima de duree (200 ms / 630 ms) et les `DIRINFO` vides doivent etre respetes ; un jeu qui mesure le temps de sauvegarde et en deduit un echec les voit differents. | cosmetique | verifie |
| `cellMinisSaveData` : `DECLARE` present, les 9 `REG_FUNC` sont commentees avec leur NID. **Absent** par choix chez RPCS3. Un titre PS1 classics ne sauvegarde pas. | douteux | verifie |

Ce que la console fait et que la fiche fixe, pour la correction a venir :
`funcStat` recoit `result = 1` quand l'entree examinee est la derniere
(`OK_LAST`), `0` pour `OK_NEXT` ; l'ordre est `funcList` puis `funcStat` par
entree puis `funcDone`. C'est exactement l'ecart observe au boot de LEGO
(`funcStat returned result=1` chez RPCS3, `funcFixed returned 0` chez nous).

## 2. cellGame / cellGameExec / cellSysCache / cellStorage -- boot

Fiche : `scan/boot-cellgame.json` (13 stubs, 0 absente). Audit : `audit/game.md`.

| ecart | classe | etat |
| --- | --- | --- |
| `cellStorageDataImport/ImportMove/Export` rendent `CELL_OK` et rappellent `funcFinish(CELL_OK)` **sans aucune I/O** : le titre croit sa sauvegarde importee puis lit un fichier inexistant. Chez nous, avant `86b090d1`, le cas etait pire : succes rendu **et** callback jamais arme. La copie reelle reste non documentee (milestone separe). | douteux | corrige (comportement de reference) |
| `cellHddGameCheck` rend `CBRESULT_OK` alors que le PARAM.SFO n'est jamais ecrit. Au premier boot HDD, le game data n'est pas persiste et apparait casse au boot suivant. | bloquant probable | verifie |
| `cellGameGetDiscContentInfoUpdatePath` et `cellGameGetLocalWebContentPath` rendent `CELL_OK` sans ecrire le chemin : le titre construit une chaine de boot sur un buffer non initialise. | bloquant probable | verifie |
| `cellGameGetParamInt` ne sert que les ids 102/103/104 ; les autres ids valides rendent la valeur par defaut au lieu du PARAM.SFO. | douteux | verifie |
| `cellGameExec` : 9 des 10 fonctions sont des stubs, 6 rendent `CELL_OK` sans ecrire leurs sorties et 4 rendent `CELL_GAME_ERROR_NOAPP` — l'inverse du contrat (sortie ecrite + `CELL_OK` quand l'app existe). | douteux | verifie |
| `cellSysCacheMount` rend `RET_OK_RELAYED` (1) ou `RET_OK_CLEARED` (0), `Clear` rend `NOTMOUNTED` (0x8002bc04) si non monte : a reproduire tel quel, pas un simple 0. | douteux | verifie |

## 3. cellSysutil et ses callbacks

Fiche : `scan/sysutil.json` (125 stubs, 0 absente). Audit : `audit/sysutil.md`.

| ecart | classe | etat |
| --- | --- | --- |
| Toute la bibliotheque **cxml** (31 symboles C++ : `cxml::Document`, `Node`, `Attribute`, `sysutil_cxmlutil::FixedMemory`) est en `UNIMPLEMENTED_FUNC` puis `CELL_OK`. Un titre qui lit sa configuration XML au boot obtient un document vide et continue avec des valeurs par defaut. | bloquant probable | verifie |
| `cellSysutilGetSystemParamString` exige une taille **exactement** egale a celle de l'id (0x80, 0x40, 0x400 selon l'id) ; toute autre taille rend `CELL_SYSUTIL_ERROR_SIZE` = 0x8002b103. Un « au moins » accepte laisse le jeu croire que son buffer est rempli. | douteux | verifie |
| `_cellSysutilGetSystemParamInt` (variante non publique) rend `CELL_OK` sans jamais ecrire la sortie. | douteux | verifie |
| `cellOskDialog` : `post_event` envoyait `(code, userdata)` au callback, donc `param` recevait le pointeur du titre et `userdata` valait NULL. Contrat : `func(u64 status, u64 param, void* userdata)`. **Corrige** par `6a95b351`. | bloquant probable | corrige |
| `cellSysutilCheckCallback` : file FIFO, compteur incremente **avant** l'appel, `CELL_OK` quand la file est vide, et il ignore la table des dispatchers (`0x8002b004` si pleine, `0x8002b005` si absente). Toute autre implementation change l'ordre vu par le jeu. | douteux | verifie |
| `cellSysutilRegisterCallback` n'accepte que les slots 0..3 ; au-dela, code d'erreur. | douteux | verifie |
| `cellSysutilAvc*` : les callbacks SUCCEEDED partent mais aucun flux n'existe et aucune sortie `Get*` n'est ecrite. | douteux | verifie |
| `sceNpEulaShowCurrentEula` rend `CELL_OK` sans jamais appeler son callback : un jeu qui attend la callback bloque. A ne pas reproduire a l'identique sans le noter. | douteux | verifie |

## 4. cellFs (sys_fs) -- fichiers

Fiche : `scan/fs.json` (114 stubs). Audit : `audit/fs.md`.

| ecart | classe | etat |
| --- | --- | --- |
| Les 12 `cellFsStRead*` et les `cellFsAio*` valident le fd puis rendent `CELL_OK` **sans ecrire** `status`, `ringbuf`, `regid`, `rsize`. La memoire invitee reste non initialisee — c'est le pire cas : ni erreur, ni donnee. | bloquant probable | verifie |
| 28 `UNIMPLEMENTED_FUNC` dont `cellFsFcntl`, `cellFsAccess`, `cellFsTruncate2`, `cellFsSetAttribute`, `cellFsLink`, les 6 `Lsn*`, les 3 `Acl*`, `Chown`, `SymbolicLink`, `Mapped*`. Un titre qui sonde `Access` avant de lire reçoit un refus au lieu de la reponse de la console. | douteux | verifie |
| Les 54 fonctions de `cellFs` ne font que valider et deleguer aux syscalls `sys_fs_*` de liblv2 ; la semantique reelle (plage fd [3,255] -> `CELL_EBADF`, `CELL_EFSSPECIFIC` pour une lecture partielle non-erreur, `EPERM`->`CELL_EINVAL`) est dans la couche lv2, pas dans `cellFs`. Un ecart corrige au mauvais endroit ne se voit pas. | douteux | verifie |
| **Correction d'une affirmation precedente** : `sys_fs_fcntl` qui rend `CELL_OK` sur un op inconnu **n'est pas un ecart**. La fiche `scan/lv2-fcntl.json` etablit qu'il n'y a aucun `default:` chez RPCS3 : le switch tombe dans l'epilogue, logue `Unknown operation` et rend `CELL_OK` sans toucher `arg`. Notre code fait de meme, et les 33 ops `0xE00000xx` sont des `break` nus cote console : `cellFsMkdir`/`cellFsStat` par fcntl « reussissent » sans rien faire chez elle aussi. Restent les ops ou la console ecrit `out_code` et pas nous (`0xE0000017`, `0xE0000012` une entree par appel) : c'est la que se trouve le vrai ecart. | verifie | fiche |
| `libfs_utility_init` : 8 FNID, zero implementation ; les deux pseudo-fsck rendent `CELL_OK` inconditionnellement. Un titre croit son disque verifie. | douteux | verifie |

## 5. Trophees -- sceNpTrophy

Fiche : `scan/np.json` (161 stubs sur 12 modules). Notre implementation
`runtime/src/hle/sceNpTrophy.cpp` a un test dedie (`tests/nptrophy.cpp`).

| ecart | classe | etat |
| --- | --- | --- |
| `sceNpTrophyRegisterContext` cree et valide la sauvegarde : `TROPHY.TRP` installe vers `/dev_hdd0/home/<usr>/trophy/<COMMID_NN>/`, puis `TROPUSR.DAT` et `TROPCONF.SFM`. Sans ce fichier, `UnlockTrophy` echoue et le jeu peut refuser de demarrer. | bloquant probable | verifie |
| Ordre des callbacks : un appel synchrone `trp_status` (1 `NOT_INSTALLED`, 3 `INSTALLED`), puis un par `cellSysutilCheckCallback` : `SETUP(5)` pour 0..3, `PROGRESS(6)` pour 0..n-1, `FINALIZE(7)`, `COMPLETE(8)`. Un ordre different fait tourner l'ecran de trophees a vide. | douteux | verifie |
| Hors ligne, l'installation reste locale et rend `CELL_OK` ; la synchro RPCN n'existe que si `psn_status == rpcn`. Un `NOT_SIGN_IN` premature casse les trophees solo. | douteux | verifie |
| `sceNpTus` rend `SCE_NP_COMMUNITY_ERROR_INVALID_ONLINE_ID` (0x8002a1a4) hors ligne : c'est la reponse de la console, pas un echec de notre part. | cosmetique | verifie |

## 6. cellNetCtl / cellHttp / cellSsl -- reseau

Fiche : `scan/net.json` (330 stubs). Audit : `audit/net.md`.

| ecart | classe | etat |
| --- | --- | --- |
| `cellNetCtlGetInfo` hors ligne : seul `CELL_NET_CTL_INFO_ETHER_ADDR` rend `CELL_OK` et ecrit `FF:FF:FF:FF:FF:FF` ; les 15 autres ids rendent `0x80130108` (`CELL_NET_CTL_ERROR_NOT_CONNECTED`) **sans ecrire un octet**. Repondre `CELL_OK` avec des zeros fait croire a une adresse IP nulle. | douteux | verifie |
| `cellNetCtlNetStartDialogLoadAsync` : LOADED et FINISHED etaient adresses aux callbacks enregistres **au moment du post** ; le delai de 500 ms de netstart_hack existe pour qu'un titre s'enregistre apres l'appel, et ce titre ne recevait rien. **Corrige** par `ce5c63c3`. | bloquant probable | corrige |
| `cellNetCtlAddHandler` n'ecrit jamais `*hid` et n'enregistre rien : aucun handler n'est jamais appele, ni sur changement d'etat, ni sur cable debranche. | douteux | verifie |
| `cellHttp` : 123 exports, tous des squelettes `todo` + `CELL_OK` ; `*clientId`, `*transId`, `*sent`, `*recvd` et tous les getters ne sont jamais ecrits. `Init` n'echoue que sur pool nul (`0x80710004`), rien n'echoue « a cause du reseau ». | douteux | verifie |
| `cellSsl` : 85 des 99 fonctions sont `UNIMPLEMENTED_FUNC` ; `_cellSslIsInitd()` rend `false` en dur, donc `cellHttpsEnd` rend toujours `0x80740001`. | douteux | verifie |
| `cellHttpUtil` : `EscapeUri` n'echappe rien (branche `if (false)`). | cosmetique | verifie |

## 7. Entrees, audio, spurs

| module | ecart | classe | etat |
| --- | --- | --- | --- |
| `cellPad` | `CellPadData.len` en unites u16 (0/8/20/24), repos 128 et 512/399/512/512, en-tete `button[1] = 0x70 | min(len/2,15)` ; un port deconnecte rend `not_an_error(0x80121107)` et n'ecrit pas la data. `GetDataList`, `SetActuator`, `Info`, `SetInfo` n'existent pas chez RPCS3. | douteux | verifie |
| `cellAudio` | ring buffer reel (256 f32/canal), `AddData` exige `samples == 256` aligne, `GetPortTimestamp = timestamp - (global_counter-tag)*period`, `SetPortLevel` rampe sur 624 periodes. `cellAudioGetPortTime` et `cellAudioSetPause` **n'existent pas** dans RPCS3 ; `cellAudioIn` n'a aucun handler. | douteux | verifie |
| `libsnd3`/`libsynth2` | 100 % stubs chez RPCS3 (50 et 17 fonctions) : la synthese audio n'existe pas, et un jeu qui l'utilise obtient du silence, pas une erreur. | douteux | verifie |
| `cellSpurs` | `Queue`/`LFQueue`, `Task2`/`JoinTask2`, `ExitCode`, `Semaphore` sont des stubs, `Finalize` ne detruit rien. `cellSpursJq` est 63/63 stubs rendant `CELL_OK` : une job queue acceptee n'execute rien. | bloquant probable | verifie |
| `cellFiber` | create/run/switch/yield valident et rendent `CELL_OK`, `cellFiberPpuSelf` rend NULL. Un jeu Naughty Dog qui fibre son boot n'avance pas. | bloquant probable | verifie |
| `cellSync2` | 28 des 32 fonctions sont des stubs ; `cellSheap` 18 stubs. | douteux | verifie |

## 8. Graphique : cellGcmSys, cellVideoOut, RSX

Fiche : `scan/gcm.json`, `scan/rsx-4097-surface.json`, `scan/rsx-blit.json`.

| ecart | classe | etat |
| --- | --- | --- |
| `CellVideoOutDeviceInfo` fait **0x1C8** octets (12 + 20 + 256 + 168), pas 0x3A0 : ecrire 0x3A0 dans la structure de l'appelant ecrase 472 octets et la faute apparait plusieurs fonctions plus loin. | bloquant probable | verifie (deja corrige dans notre arbre) |
| `cellVideoOutGetDeviceInfo` ecrit des valeurs factices (HDMI, RGB, latency 100, colorInfo 0xFFFF, gamma 100) et remplit `availableModes[]` depuis la configuration ; ce sont ces valeurs que le jeu compare. | douteux | verifie |
| `cellVideoOutGetConvertConfiguration` est absent du repertoire RPCS3 (ni declaration, ni handler) ; `cellVpostOpenExt` (0x9f1795df) est exporte mais non enregistre. | cosmetique | verifie |
| `cellGcmSys` : les neuf fonctions `*2` sont `UNIMPLEMENTED_FUNC` ; curseur, `SetGraphicsHandler`, `SetSecondVHandler`, `SetVBlankFrequency` ne memorisent rien. `BindZcull/SetZcull` passent par `sys_rsx_context_attribute(0x301)` et remontent l'erreur du syscall. | douteux | verifie |
| RSX NV4097 : 210 noms, 145 traites, 44 laches et jamais lus, 0 non implemente. Une methode hors table frappe `invalid_method` (log + `recover_fifo`), ce n'est pas un no-op. | douteux | verifie |
| NV3089 : seul `IMAGE_IN` (0xC40C) agit ; NV0039 : seul `BUFFER_NOTIFY` (0x2328). NV3067 n'existe pas chez RPCS3 et aucune methode `NV4097_SET_TRANSFER_*` n'existe : les transferts passent par NV3089/NV0039. | douteux | verifie |
| NV406E : acquire est une vraie boucle d'attente avec timeout, release ecrit le label (alignement 4). Un release qui n'ecrit pas bloque le PPU suivant. | douteux | verifie |

## 9. SPU : canaux et commandes MFC

Fiche : `scan/spu-mfc.json` (39 commandes, 14 canaux).

| ecart | classe | etat |
| --- | --- | --- |
| Les variantes « S » (`PUTS/PUTBS/PUTFS` 0x28/29/2a, `GETS/GETBS/GETFS` 0x48/49/4a) et `SDCRS/SDCRF` (0x8d/0x8f) n'ont aucun `case` chez RPCS3 et tombent dans `throw_exception("Unknown command")` ; `MFC_WrMSSyncReq` (canal 9) leve sur WRCH. Un portage qui les utilise doit lever, pas ignorer. | douteux | verifie, **ferme par decision le 2026-12-11** (voir ci-dessous) |
| Tags sur 32 valeurs (`TagID & 0x1f`), 16 requetes max par tag, `MFC_Cmd` RCHCNT = 16 - queued ; `MFC_RdTagStat` bloque tant qu'une attente ANY/ALL n'est pas satisfaite. | douteux | verifie |
| `GETLLAR` ecrit 4, `PUTLLC` 0 (succes) ou 1 (reservation perdue) sur 128 octets, `PUTLLUC` 2 ; la perte se signale par `SPU_EVENT_LR`, jamais par le statut. | douteux | verifie |

**2026-12-11 -- 9.1 ferme par decision, pas par silence.** Ce que l'arbre
conserve ne montre aucun titre sur ces chemins : les 8 journaux de run GoW ne
contiennent ni `unknown MFC command`, ni `to unknown channel`, ni
`unknown WrOutIntrMbox`, ni `REFUSED channel` (les seules lignes `REFUSED` sont
les refus DMA, motif distinct) ; RDR, GTA et MC n'ont **aucun journal de run
conserve** (les leurs vivaient dans `/tmp`) et GTA/MC n'ont pas de lift SPU
(manifeste vide, SPU interprete), donc pour eux la mesure vaut « pas de trace »,
pas « jamais ». En revanche les deux seuls lifts SPU de l'arbre (GoW, 170
fichiers, 4 139 `WRCH` ; RDR, 130 fichiers, 2 939 `WRCH`), dans les blocs qu'ils
couvrent, ne touchent **jamais** le canal 9 en WRCH/RDCH/RCHCNT -- canaux vus :
1, 2, 8, 11-13, 16-24, 27, 28, 30 : la commande `MFC_WrMSSyncReq` n'apparait
dans aucune image liftee. Le defaut journalise et compte les 6 motifs
(`spu::ChannelFaults`, 8 lignes par motif, compteur qui continue de monter,
`PS3BASE_SPU_REFUSAL_DUMP` imprime le tableau) et ne change ni valeur de retour
ni file MFC ; `PS3BASE_SPU_STRICT_CHANNELS=1`
reproduit l'arret de la reference au meme point (RCHCNT exclu, RPCS3 n'y leve
pas : `SPUThread.cpp:5555`). Le strict reste **opt-in** pour deux raisons, dont
aucune n'est l'oubli : (1) meme regle que `event_unimplemented` --
`SPUThread.cpp:5406` leve, nous nommons et continuons, parce que tuer le fil SPU
sur une demande qu'on ne sait pas servir eloigne la panne de sa cause ; (2) la
semantique de ces commandes n'est pas dans la reference : `PUTS/PUTBS/PUTFS` et
`GETS/GETBS/GETFS` sont declarees par son `MFC.h` et **executees par son chemin
RawSPU** (`RawSPUThread.cpp:149-172`) comme le meme transfert que `PUT/GET`,
tandis que `MFC_WrMSSyncReq`, `SDCRS` et `SDCRF` n'ont aucun corps nulle part.
Arreter par defaut affirmerait donc « illegal » la ou la reference execute, sans
preuve, et sur trois motifs dont personne n'a la semantique. Cout du choix,
mesure : nul sur les titres dont on a la trace ; le strict est a un `export`
pres pour une passe de conformite. Preuve et raisonnement :
`/tmp/opencode/fiches/spu91-decision.md`.

## 10. Decodeurs, UI, NP, PRX

| module | ecart | classe | etat |
| --- | --- | --- | --- |
| `libavcdec`, `libmvcdec`, `libsmvd2/4`, `libsjvtd`, `libsvc1d` | ne produisent que `*GetVersionNumber` et des constantes ; mais `g_prx_list` les met a 0, donc RPCS3 charge le **PRX firmware en LLE** et ce HLE n'est jamais atteint. | cosmetique | verifie |
| `cellVdec` (module `libvdec`) | QueryAttr/Open/DecodeAu/GetPicture reels pour MPEG2/AVC/MPEG4 ; VC1, JVT, MVC, DIVX3_11 passent QueryAttr puis levent a la construction du contexte. | douteux | verifie |
| `cellMsgDialog`/`cellOskDialog` | `Open2` rend `CELL_OK` des l'overlay cree, le code bouton arrive par la file sysutil apres `DRAWING_END`, `Close(delay)` differe ; fenetre deja ouverte = `CELL_SYSUTIL_ERROR_BUSY`, et un `DRAWING_BEGIN` refuse propage l'erreur. | douteux | verifie |
| `cellFont` / `cellFontFT` / `cell_FreeType2` | 69 des 85 fonctions de `cellFont` valident puis rendent `CELL_OK` sans ecrire (`GenerateCharGlyph` ne cree rien) ; `cellFontFT` 39/43 et `cell_FreeType2` 155/155 sont des stubs. | douteux | verifie |
| `sceNp` (ancien commerce) | 36 fonctions `todo` + `CELL_OK` ; hors ligne `sceNpManagerGetOnlineId` rend `0x8002aa0c` (`SCE_NP_ERROR_OFFLINE`) — la reponse de la console. | cosmetique | verifie |
| PRX / LLE | au demarrage, seul `liblv2.sprx` est charge en LLE (ou `libsysmodule.sprx` si liblv2 est force en HLE). Le HLE est pose par defaut, un export LLE l'ecrase par fonction ; sans ni l'un ni l'autre, l'import pointe l'entree 0 et rend r3=0 (`Unregistered function called`). | bloquant probable | verifie |

---

## Ordre de correction retenu

1. **cellSaveData, contrat des callbacks `LIST_*`/`AUTO`** : c'est le premier
   ecran de la plupart des titres et l'ecart LEGO est deja identifie.
2. **cellSaveData, Import/Export sans transfert** : faux succes qui ressort en
   fichier absent.
3. **cellSysutil, cxml** : 31 symboles, un parseur XML minimal suffit a
   sortir beaucoup de jeux de leurs valeurs par defaut.
4. **cellGame, chemins non ecrits + cellStorage sans I/O** : faux succes au
   boot.
5. **cellFs, StRead/Aio sans ecriture de statut** : memoire invitee non
   initialisee, donc comportement non deterministe.
6. **cellNetCtl hors ligne** : peu couteux, evite un faux `CELL_OK`.
7. **cellSpurs Queue/LFQueue et cellFiber** : bloque les titres qui en
   dependent, mais aucun des notres ne l'importe aujourd'hui.
