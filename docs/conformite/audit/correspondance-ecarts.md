# Correspondance 01-ecarts.md -> etat du code

> **Mis a jour le 2026-12-11** : la colonne « etat code » est celle du registre a
> la generation ; plusieurs lignes ont change depuis — `GetEnableOverlay` a un
> handler, `ListSave2`/`ListLoad2` existent, les doublons `sceNpTrophy` de
> `np.cpp` sont supprimes, `cellHttp`/`cellSsl` passent en LLE, les codecs non
> MPEG-2 de `cellVdec` refusent en `CELL_ENOSYS`. Regenerer le script plutot que
> lire cette table comme l'etat courant.
> Source : `runtime/src/hle/`, `console-map.json`, commits `d3802eb1`,
> `98a0fb2f`, `f8eaf7be`, `d0d73f71`.

Genere par script depuis `01-ecarts.md` (lignes de tableau) et le registre
`runtime/src/hle/**` ; la colonne « jeux » vient de `console-map.json`.
`importe` = au moins un des 4 jeux importe une fonction citee dans la ligne.

| # | classe | ecart (debut) | fonctions citees | jeux | etat code |
|---|---|---|---|---|---|
| 1 | bloquant probable | `funcStat` : un `result` a 1 (`OK_LAST`) ou 2 (`OK_LAST_NOCONFIRM`) **... | funcStat, result, OK_LAST, OK_LAST_NOCONFIRM, funcFile | aucun | n/a |
| 2 | bloquant probable | `funcDone` n'etait **jamais** appele : `func_done` etait valide puis a... | funcDone, func_done, CellSaveDataDoneGet, fixedList | aucun | n/a |
| 3 | douteux | `cellSaveDataListDelete` ignorait `fixedList`. **Corrige partiellement... | cellSaveDataListDelete, fixedList, CELL_CANCEL | gta | corps |
| 4 | bloquant probable | Les 8 `cellSaveDataUserFixedImport/Export`, `...ListImport/Export`, `.... | CELL_OK | aucun | n/a |
| 5 | bloquant probable | Toute operation `LIST_*` passe par le dialogue bloquant `ShowSaveDataL... | ShowSaveDataList, CELL_CANCEL, ListSave, ListLoad | aucun | n/a |
| 6 | douteux | `cellSaveDataGetEnableOverlay` rend 0 (`todo` + constante), donc « ove... | cellSaveDataGetEnableOverlay, todo | aucun | absent |
| 7 | douteux | `cellSaveDataDelete/Delete2` ignorent le parametre `container` et ne l... | container | aucun | n/a |
| 8 | douteux | `CELL_SAVEDATA_ERROR_NOSPACE`, `SIZEOVER`, `NOTSUPPORTED` ne sont jama... | CELL_SAVEDATA_ERROR_NOSPACE, SIZEOVER, NOTSUPPORTED | aucun | n/a |
| 9 | douteux | `hddFreeSizeKB` est une constante : `ERR_NOSPACE` ne peut pas dependre... | hddFreeSizeKB, ERR_NOSPACE | aucun | n/a |
| 10 | cosmetique | Les minima de duree (200 ms / 630 ms) et les `DIRINFO` vides doivent e... | DIRINFO | aucun | n/a |
| 11 | douteux | `cellMinisSaveData` : `DECLARE` present, les 9 `REG_FUNC` sont comment... | cellMinisSaveData, DECLARE, REG_FUNC | aucun | absent |
| 12 | douteux | `cellStorageDataImport/ImportMove/Export` rendent `CELL_OK` et rappell... | CELL_OK | aucun | n/a |
| 13 | bloquant probable | `cellHddGameCheck` rend `CBRESULT_OK` alors que le PARAM.SFO n'est jam... | cellHddGameCheck, CBRESULT_OK | aucun | absent |
| 14 | bloquant probable | `cellGameGetDiscContentInfoUpdatePath` et `cellGameGetLocalWebContentP... | cellGameGetDiscContentInfoUpdatePath, cellGameGetLocalWebContentPath, CELL_OK | gta | absent, corps |
| 15 | douteux | `cellGameGetParamInt` ne sert que les ids 102/103/104 ; les autres ids... | cellGameGetParamInt | gta, rc2, ssx | corps |
| 16 | douteux | `cellGameExec` : 9 des 10 fonctions sont des stubs, 6 rendent `CELL_OK... | cellGameExec, CELL_OK, CELL_GAME_ERROR_NOAPP, CELL_OK | aucun | absent |
| 17 | douteux | `cellSysCacheMount` rend `RET_OK_RELAYED` (1) ou `RET_OK_CLEARED` (0),... | cellSysCacheMount, RET_OK_RELAYED, RET_OK_CLEARED, Clear, NOTMOUNTED | gta, lego, ssx | corps |
| 18 | bloquant probable | Toute la bibliotheque **cxml** (31 symboles C++ : `cxml::Document`, `N... | Node, Attribute, UNIMPLEMENTED_FUNC, CELL_OK | aucun | n/a |
| 19 | douteux | `cellSysutilGetSystemParamString` exige une taille **exactement** egal... | cellSysutilGetSystemParamString, CELL_SYSUTIL_ERROR_SIZE | ssx | corps |
| 20 | douteux | `_cellSysutilGetSystemParamInt` (variante non publique) rend `CELL_OK`... | _cellSysutilGetSystemParamInt, CELL_OK | aucun | absent |
| 21 | bloquant probable | `cellOskDialog` : `post_event` envoyait `(code, userdata)` au callback... | cellOskDialog, post_event, param, userdata | aucun | absent |
| 22 | douteux | `cellSysutilCheckCallback` : file FIFO, compteur incremente **avant** ... | cellSysutilCheckCallback, CELL_OK | gta, lego, rc2, ssx | corps |
| 23 | douteux | `cellSysutilRegisterCallback` n'accepte que les slots 0..3 ; au-dela, ... | cellSysutilRegisterCallback | gta, lego, rc2, ssx | corps |
| 24 | douteux | `cellSysutilAvc*` : les callbacks SUCCEEDED partent mais aucun flux n'... | - | aucun | n/a |
| 25 | douteux | `sceNpEulaShowCurrentEula` rend `CELL_OK` sans jamais appeler son call... | sceNpEulaShowCurrentEula, CELL_OK | aucun | absent |
| 26 | bloquant probable | Les 12 `cellFsStRead*` et les `cellFsAio*` valident le fd puis rendent... | CELL_OK, status, ringbuf, regid, rsize | aucun | n/a |
| 27 | douteux | 28 `UNIMPLEMENTED_FUNC` dont `cellFsFcntl`, `cellFsAccess`, `cellFsTru... | UNIMPLEMENTED_FUNC, cellFsFcntl, cellFsAccess, cellFsTruncate2, cellFsSetAttribute, cellFsLink, Chown, SymbolicLink, Access | aucun | absent |
| 28 | douteux | Les 54 fonctions de `cellFs` ne font que valider et deleguer aux sysca... | cellFs, CELL_EBADF, CELL_EFSSPECIFIC, EPERM, CELL_EINVAL, cellFs | aucun | absent |
| 29 | douteux | `libfs_utility_init` : 8 FNID, zero implementation ; les deux pseudo-f... | libfs_utility_init, CELL_OK | aucun | n/a |
| 30 | bloquant probable | `sceNpTrophyRegisterContext` cree et valide la sauvegarde : `TROPHY.TR... | sceNpTrophyRegisterContext, UnlockTrophy | gta, lego, rc2, ssx | corps |
| 31 | douteux | Ordre des callbacks : un appel synchrone `trp_status` (1 `NOT_INSTALLE... | trp_status, NOT_INSTALLED, INSTALLED, cellSysutilCheckCallback | gta, lego, rc2, ssx | corps |
| 32 | douteux | Hors ligne, l'installation reste locale et rend `CELL_OK` ; la synchro... | CELL_OK, NOT_SIGN_IN | aucun | n/a |
| 33 | cosmetique | `sceNpTus` rend `SCE_NP_COMMUNITY_ERROR_INVALID_ONLINE_ID` (0x8002a1a4... | sceNpTus, SCE_NP_COMMUNITY_ERROR_INVALID_ONLINE_ID | aucun | absent |
| 34 | douteux | `cellNetCtlGetInfo` hors ligne : seul `CELL_NET_CTL_INFO_ETHER_ADDR` r... | cellNetCtlGetInfo, CELL_NET_CTL_INFO_ETHER_ADDR, CELL_OK, CELL_NET_CTL_ERROR_NOT_CONNECTED, CELL_OK | lego, rc2, ssx | corps |
| 35 | bloquant probable | `cellNetCtlNetStartDialogLoadAsync` : LOADED et FINISHED etaient adres... | cellNetCtlNetStartDialogLoadAsync, ce5c63c3 | lego, rc2, ssx | corps |
| 36 | douteux | `cellNetCtlAddHandler` n'ecrit jamais `*hid` et n'enregistre rien : au... | cellNetCtlAddHandler | ssx | corps |
| 37 | douteux | `cellHttp` : 123 exports, tous des squelettes `todo` + `CELL_OK` ; `*c... | cellHttp, todo, CELL_OK, Init | aucun | absent |
| 38 | douteux | `cellSsl` : 85 des 99 fonctions sont `UNIMPLEMENTED_FUNC` ; `_cellSslI... | cellSsl, UNIMPLEMENTED_FUNC, false, cellHttpsEnd | lego, ssx | absent |
| 39 | cosmetique | `cellHttpUtil` : `EscapeUri` n'echappe rien (branche `if (false)`).... | cellHttpUtil, EscapeUri | aucun | absent |
| 40 | `CellPadData.len` en unites u16 (0/8/20/24), repos 128 et 512/399/512/512, en-tete `button[1] = 0x70 | `cellPad`... | cellPad | aucun | absent |
| 41 | ring buffer reel (256 f32/canal), `AddData` exige `samples == 256` aligne, `GetPortTimestamp = timestamp - (global_counter-tag)*period`, `SetPortLevel` rampe sur 624 periodes. `cellAudioGetPortTime` et `cellAudioSetPause` **n'existent pas** dans RPCS3 ; `cellAudioIn` n'a aucun handler. | `cellAudio`... | cellAudio | aucun | absent |
| 42 | 100 % stubs chez RPCS3 (50 et 17 fonctions) : la synthese audio n'existe pas, et un jeu qui l'utilise obtient du silence, pas une erreur. | `libsnd3`/`libsynth2`... | libsnd3, libsynth2 | aucun | n/a |
| 43 | `Queue`/`LFQueue`, `Task2`/`JoinTask2`, `ExitCode`, `Semaphore` sont des stubs, `Finalize` ne detruit rien. `cellSpursJq` est 63/63 stubs rendant `CELL_OK` : une job queue acceptee n'execute rien. | `cellSpurs`... | cellSpurs | aucun | absent |
| 44 | create/run/switch/yield valident et rendent `CELL_OK`, `cellFiberPpuSelf` rend NULL. Un jeu Naughty Dog qui fibre son boot n'avance pas. | `cellFiber`... | cellFiber | aucun | absent |
| 45 | 28 des 32 fonctions sont des stubs ; `cellSheap` 18 stubs. | `cellSync2`... | cellSync2 | aucun | absent |
| 46 | bloquant probable | `CellVideoOutDeviceInfo` fait **0x1C8** octets (12 + 20 + 256 + 168), ... | CellVideoOutDeviceInfo | aucun | n/a |
| 47 | douteux | `cellVideoOutGetDeviceInfo` ecrit des valeurs factices (HDMI, RGB, lat... | cellVideoOutGetDeviceInfo | gta, lego, rc2 | corps |
| 48 | cosmetique | `cellVideoOutGetConvertConfiguration` est absent du repertoire RPCS3 (... | cellVideoOutGetConvertConfiguration, cellVpostOpenExt | aucun | absent |
| 49 | douteux | `cellGcmSys` : les neuf fonctions `*2` sont `UNIMPLEMENTED_FUNC` ; cur... | cellGcmSys, UNIMPLEMENTED_FUNC, SetGraphicsHandler, SetSecondVHandler, SetVBlankFrequency | aucun | absent |
| 50 | douteux | RSX NV4097 : 210 noms, 145 traites, 44 laches et jamais lus, 0 non imp... | invalid_method, recover_fifo | aucun | n/a |
| 51 | douteux | NV3089 : seul `IMAGE_IN` (0xC40C) agit ; NV0039 : seul `BUFFER_NOTIFY`... | IMAGE_IN, BUFFER_NOTIFY | aucun | n/a |
| 52 | douteux | NV406E : acquire est une vraie boucle d'attente avec timeout, release ... | - | aucun | n/a |
| 53 | douteux | Les variantes « S » (`PUTS/PUTBS/PUTFS` 0x28/29/2a, `GETS/GETBS/GETFS`... | case, MFC_WrMSSyncReq | aucun | n/a |
| 54 | douteux | Tags sur 32 valeurs (`TagID & 0x1f`), 16 requetes max par tag, `MFC_Cm... | MFC_Cmd, MFC_RdTagStat | aucun | n/a |
| 55 | douteux | `GETLLAR` ecrit 4, `PUTLLC` 0 (succes) ou 1 (reservation perdue) sur 1... | GETLLAR, PUTLLC, PUTLLUC, SPU_EVENT_LR | aucun | n/a |
| 56 | ne produisent que `*GetVersionNumber` et des constantes ; mais `g_prx_list` les met a 0, donc RPCS3 charge le **PRX firmware en LLE** et ce HLE n'est jamais atteint. | `libavcdec`, `libmvcdec`, `libsmvd2/4`, `libsjvtd`, `libsvc1d`... | libavcdec, libmvcdec, libsjvtd, libsvc1d | aucun | n/a |
| 57 | QueryAttr/Open/DecodeAu/GetPicture reels pour MPEG2/AVC/MPEG4 ; VC1, JVT, MVC, DIVX3_11 passent QueryAttr puis levent a la construction du contexte. | `cellVdec` (module `libvdec`)... | cellVdec, libvdec | aucun | absent |
| 58 | `Open2` rend `CELL_OK` des l'overlay cree, le code bouton arrive par la file sysutil apres `DRAWING_END`, `Close(delay)` differe ; fenetre deja ouverte = `CELL_SYSUTIL_ERROR_BUSY`, et un `DRAWING_BEGIN` refuse propage l'erreur. | `cellMsgDialog`/`cellOskDialog`... | cellMsgDialog, cellOskDialog | aucun | absent |
| 59 | 69 des 85 fonctions de `cellFont` valident puis rendent `CELL_OK` sans ecrire (`GenerateCharGlyph` ne cree rien) ; `cellFontFT` 39/43 et `cell_FreeType2` 155/155 sont des stubs. | `cellFont` / `cellFontFT` / `cell_FreeType2`... | cellFont, cellFontFT, cell_FreeType2 | aucun | absent |
| 60 | 36 fonctions `todo` + `CELL_OK` ; hors ligne `sceNpManagerGetOnlineId` rend `0x8002aa0c` (`SCE_NP_ERROR_OFFLINE`) — la reponse de la console. | `sceNp` (ancien commerce)... | sceNp | aucun | absent |
| 61 | au demarrage, seul `liblv2.sprx` est charge en LLE (ou `libsysmodule.sprx` si liblv2 est force en HLE). Le HLE est pose par defaut, un export LLE l'ecrase par fonction ; sans ni l'un ni l'autre, l'import pointe l'entree 0 et rend r3=0 (`Unregistered function called`). | PRX / LLE... | - | aucun | n/a |
