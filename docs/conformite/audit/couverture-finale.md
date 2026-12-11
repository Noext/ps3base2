# Couverture HLE des imports des quatre jeux -- chiffre final

> **Mis a jour le 2026-12-11** : ces chiffres sont ceux de `ddc6a5db` (18h13).
> Depuis, la carte a ete regeneree (19:35) et sa cle `games` ne contient plus une
> seule ligne `absent` : les 558 imports distincts ont tous une reponse (image
> liftee ou handler). Le releve des sources donne **56 refus par macro** et
> **561 cles au comptage du generateur** (dont la pseudo-cle
> `cellCelpEnc::export` lue dans un gabarit). Les colonnes A/B/C de §2
> (287 / 22 / 249) ne s'appliquent plus : **C = 0**. Les refus nommes qui
> subsistent sur des imports sont `cellAdec` (8), `cellCelpEnc` (8) et
> `cellBGDLUtility` (1).
> Source : `runtime/src/hle/*.cpp` recompte, `docs/conformite/data/console-map.json`.

Document de verification. Aucun fichier du depot n'a ete modifie.

| | |
|---|---|
| Arbre mesure | `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite` |
| Commit | `ddc6a5db` (`sceNp: les cinq appels Basic de liste que rc2 et ssx importent`) |
| Date du releve | 2026-12-11 environ 18h13 CET |
| Source de verite | `runtime/src/**/*.cpp` extrait par `git archive HEAD`, pas `console-map.json` |
| Imports | `docs/conformite/data/console-map.json`, cle `games` (rc2, ssx, lego, gta) |

`console-map.json` est date de 17h26 et **n'est plus a jour** : 108 des 558 imports y ont un verdict different de celui du code a `ddc6a5db` (il ignore les handlers ajoutes apres 17h26 : cellMic, cellSearchUtility, cellRtc, sceNpCommerce2, les 5 sceNp, cellVoice, les refus de cellAdec, etc.). Les chiffres ci-dessous viennent du code, pas du map.

Le releve a commence a `db4acdc4` ; la branche a avance pendant la mesure (4 handlers cellVoice au commit `5209301d`, 5 handlers sceNp au commit `ddc6a5db`). Les chiffres ci-dessous sont ceux de `ddc6a5db`, arbre propre.

## 1. Regles de classement

Le registre HLE est une `std::map` clee `module::name` exactement (`runtime/src/ppu_runtime.cpp:84-92`), et `resolve()` ne tente que cette cle (`ppu_runtime.cpp:195`). Le classement utilise donc la meme cle exacte ; aucun repli sur le nom seul.

| classe | definition appliquee |
|---|---|
| **(a) corps reel** | une entree `HLE_FUNC`/`hle::Reg` existe sous la cle exacte et son corps n'est pas un refus : il ecrit dans le guest (`pgw::`, `vm::write*`, `memcpy`, `fill`), ou change un etat (`g_xxx =`, membre), ou appelle un helper autre qu'un log |
| **(b) refus nomme** | une entree existe mais c'est un refus : macro `*_REFUSAL` (5 macros : `ADEC`, `PAMF`, `FIBER`, `USBD`, `COM2`), ou corps dont toutes les sorties sont un code d'erreur, sans ecriture guest ni changement d'etat |
| **(c) absent** | aucune entree sous la cle exacte `module::name` |

Releve des enregistrements a HEAD : 528 cles, 469 `HLE_FUNC`, 55 refus par macro, 4 alias `hle::Reg` (`sys_net::socket/bind/setsockopt/socketclose`, `np.cpp:77-80`). **0 cle en double** (une collision ecraserait silencieusement un handler dans la map).

Variables : les quatre jeux n'en importent aucune (0 ligne `variable` dans `games`), donc l'exclusion demandee ne retire rien.

Modules decides LLE : les six bibliotheques exportees par les images liftées du port (`files.firmware` : liblv2, libsysmodule, libsre, libgcm_sys, libfs) et donc servies par le firmware et non par le HLE : `sysPrxForUser`, `cellSysmodule`, `cellSpurs`, `cellSync`, `cellGcmSys`, `sys_fs` (`scan/lle-path.md` section 2). Verification independante : la table liftée rc2 (`/root/Dev/ps3/ports/ps3-port-rc2/lift/ppu/table.cpp`, 781 exports) exporte ces six modules, et **140/140** des imports absents de ces modules y sont presents par NID. Ils sont servis, mais ce n'est pas du travail HLE.

## 2. Comptes globaux

| | imports distincts |
|---|---:|
| **N** total | **558** |
| **A** corps reel | **287** |
| **B** refus nomme | **22** |
| **C** absent | **249** |
| dont C sur un module LLE | 140 |
| dont C hors module LLE | 109 |
| dont B sur un module LLE | 0 |

Imports non servis par un corps reel : **271** sur 558 (22 refus nommes + 249 absents), dont 140 absents sont servis par le firmware LLE. Imports sans reponse d'aucune sorte (ni HLE, ni LLE) : **109**.

Par jeu (un import compte dans chaque jeu qui l'importe) :

| jeu | imports | corps | refus | absents |
|---|---:|---:|---:|---:|
| rc2 | 242 | 124 | 1 | 117 |
| ssx | 336 | 204 | 11 | 121 |
| lego | 281 | 116 | 11 | 154 |
| gta | 116 | 72 | 1 | 43 |

## 3. Par module (seulement ceux qui ont au moins un (b) ou un (c))

Tries par nombre de jeux servis, puis par nombre de refus.

| module | jeux | (a) corps | (b) refus | (c) absents | LLE |
|---|---:|---:|---:|---:|:--:|
| `sys_io` | 4 | 17 | 2 | 0 | non |
| `cellGame` | 4 | 11 | 1 | 0 | non |
| `cellSysutil` | 4 | 47 | 1 | 0 | non |
| `cellGcmSys` | 4 | 5 | 0 | 35 | oui |
| `sysPrxForUser` | 4 | 5 | 0 | 35 | oui |
| `sys_fs` | 4 | 0 | 0 | 25 | oui |
| `cellSysmodule` | 4 | 0 | 0 | 6 | oui |
| `cellSpurs` | 3 | 9 | 0 | 38 | oui |
| `cellHttp` | 3 | 0 | 0 | 20 | non |
| `sys_net` | 3 | 6 | 0 | 19 | non |
| `sceNp` | 3 | 35 | 0 | 14 | non |
| `cellSsl` | 3 | 0 | 0 | 3 | non |
| `cellSysutilAvconfExt` | 2 | 1 | 1 | 0 | non |
| `cellUsbd` | 1 | 2 | 9 | 0 | non |
| `cellAdec` | 1 | 0 | 8 | 0 | non |
| `cellSail` | 1 | 0 | 0 | 37 | non |
| `cellCelpEnc` | 1 | 0 | 0 | 8 | non |
| `sceNpTus` | 1 | 0 | 0 | 3 | non |
| `sceNpClans` | 1 | 0 | 0 | 2 | non |
| `cellBGDLUtility` | 1 | 0 | 0 | 1 | non |
| `cellHttpUtil` | 1 | 0 | 0 | 1 | non |
| `cellL10n` | 1 | 0 | 0 | 1 | non |
| `cellSync` | 1 | 0 | 0 | 1 | oui |

Modules des jeux entierement couverts par un corps reel (aucun b/c) : `cellAudio`, `cellMic`, `cellMusicDecodeUtility`, `cellNetCtl`, `cellPamf`, `cellRtc`, `cellSaveData`, `cellSearchUtility`, `cellSync2`, `cellVoice`, `sceNpCommerce2`, `sceNpTrophy`.

## 4. Les (b), refus nommes, par module

### `sys_io` -- 2 refus

| fonction | jeux | forme du refus |
|---|---|---|
| `cellMouseClearBuf` | ssx | corps qui rend `MOUSE_ERROR_NO_DEVICE` sans ecrire |
| `cellMouseGetDataList` | ssx | corps qui rend `MOUSE_ERROR_NO_DEVICE` sans ecrire |

### `cellGame` -- 1 refus

| fonction | jeux | forme du refus |
|---|---|---|
| `cellGameDeleteGameData` | lego | corps qui rend `static_cast<int32_t>(0x80010003)` sans ecrire |

### `cellSysutil` -- 1 refus

| fonction | jeux | forme du refus |
|---|---|---|
| `cellSaveDataListLoad2` | gta, lego, ssx | corps qui rend `static_cast<int32_t>(0x8002b40b)` sans ecrire |

### `cellSysutilAvconfExt` -- 1 refus

| fonction | jeux | forme du refus |
|---|---|---|
| `cellVideoOutGetScreenSize` | rc2 | corps qui rend `static_cast<int32_t>(0x8002b222)`, `static_cast<int32_t>(0x8002b225)`, `static_cast<int32_t>(0x8002b228)` sans ecrire |

### `cellUsbd` -- 9 refus

| fonction | jeux | forme du refus |
|---|---|---|
| `cellUsbdClosePipe` | lego | macro `USBD_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellUsbdControlTransfer` | lego | macro `USBD_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellUsbdInterruptTransfer` | lego | macro `USBD_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellUsbdOpenPipe` | lego | macro `USBD_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellUsbdRegisterExtraLdd` | lego | macro `USBD_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellUsbdScanStaticDescriptor` | lego | macro `USBD_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellUsbdSetPrivateData` | lego | macro `USBD_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellUsbdSetThreadPriority2` | lego | macro `USBD_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellUsbdUnregisterExtraLdd` | lego | macro `USBD_REFUSAL` -> CELL_ENOSYS (0x80010003) |

### `cellAdec` -- 8 refus

| fonction | jeux | forme du refus |
|---|---|---|
| `cellAdecClose` | ssx | macro `ADEC_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellAdecDecodeAu` | ssx | macro `ADEC_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellAdecEndSeq` | ssx | macro `ADEC_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellAdecGetPcm` | ssx | macro `ADEC_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellAdecGetPcmItem` | ssx | macro `ADEC_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellAdecOpen` | ssx | macro `ADEC_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellAdecQueryAttr` | ssx | macro `ADEC_REFUSAL` -> CELL_ENOSYS (0x80010003) |
| `cellAdecStartSeq` | ssx | macro `ADEC_REFUSAL` -> CELL_ENOSYS (0x80010003) |

## 5. Les (c), absents, par module

Chaque nom est absent du registre sous la cle exacte `module::name`.

### `cellGcmSys` -- 35 absents (gta, lego, rc2, ssx) -- module LLE : servis par l'image liftée

`_cellGcmFunc15`, `_cellGcmSetFlipCommand`, `_cellGcmSetFlipCommandWithWaitLabel`, `cellGcmAddressToOffset`, `cellGcmBindTile`, `cellGcmBindZcull`, `cellGcmDumpGraphicsError`, `cellGcmGetControlRegister`, `cellGcmGetDefaultCommandWordSize`, `cellGcmGetDefaultSegmentWordSize`, `cellGcmGetFlipStatus`, `cellGcmGetLabelAddress`, `cellGcmGetLastFlipTime`, `cellGcmGetLastSecondVTime`, `cellGcmGetReport`, `cellGcmGetReportDataAddress`, `cellGcmGetTimeStamp`, `cellGcmResetFlipStatus`, `cellGcmSetDefaultCommandBuffer`, `cellGcmSetDefaultFifoSize`, `cellGcmSetDisplayBuffer`, `cellGcmSetFlipHandler`, `cellGcmSetFlipImmediate`, `cellGcmSetFlipMode`, `cellGcmSetPrepareFlip`, `cellGcmSetSecondVFrequency`, `cellGcmSetSecondVHandler`, `cellGcmSetTile`, `cellGcmSetTileInfo`, `cellGcmSetVBlankHandler`, `cellGcmSetZcull`, `cellGcmUnbindTile`, `cellGcmUnbindZcull`, `cellGcmUnmapEaIoAddress`, `cellGcmUnmapIoAddress`

### `sysPrxForUser` -- 35 absents (gta, lego, rc2, ssx) -- module LLE : servis par l'image liftée

`_sys_heap_create_heap`, `_sys_heap_delete_heap`, `_sys_heap_free`, `_sys_heap_malloc`, `_sys_heap_memalign`, `_sys_process_at_Exitspawn`, `_sys_process_atexitspawn`, `_sys_spu_printf_finalize`, `_sys_spu_printf_initialize`, `sys_game_process_exitspawn2`, `sys_initialize_tls`, `sys_lwcond_create`, `sys_lwcond_destroy`, `sys_lwcond_signal`, `sys_lwcond_signal_all`, `sys_lwcond_wait`, `sys_mmapper_allocate_memory`, `sys_mmapper_free_memory`, `sys_mmapper_map_memory`, `sys_mmapper_unmap_memory`, `sys_ppu_thread_create`, `sys_ppu_thread_exit`, `sys_ppu_thread_get_id`, `sys_ppu_thread_once`, `sys_process_exit`, `sys_process_is_stack`, `sys_prx_exitspawn_with_level`, `sys_prx_load_module`, `sys_prx_load_module_by_fd`, `sys_prx_load_module_on_memcontainer`, `sys_prx_load_module_on_memcontainer_by_fd`, `sys_prx_register_library`, `sys_spu_image_close`, `sys_spu_image_import`, `sys_time_get_system_time`

### `sys_fs` -- 25 absents (gta, lego, rc2, ssx) -- module LLE : servis par l'image liftée

`cellFsAioCancel`, `cellFsAioFinish`, `cellFsAioInit`, `cellFsAioRead`, `cellFsAioWrite`, `cellFsClose`, `cellFsClosedir`, `cellFsFstat`, `cellFsFsync`, `cellFsFtruncate`, `cellFsGetFreeSize`, `cellFsLseek`, `cellFsMkdir`, `cellFsOpen`, `cellFsOpendir`, `cellFsRead`, `cellFsReaddir`, `cellFsRename`, `cellFsRmdir`, `cellFsSdataOpen`, `cellFsSdataOpenByFd`, `cellFsStat`, `cellFsUnlink`, `cellFsUtime`, `cellFsWrite`

### `cellSysmodule` -- 6 absents (gta, lego, rc2, ssx) -- module LLE : servis par l'image liftée

`cellSysmoduleFinalize`, `cellSysmoduleInitialize`, `cellSysmoduleIsLoaded`, `cellSysmoduleLoadModule`, `cellSysmoduleSetMemcontainer`, `cellSysmoduleUnloadModule`

### `cellSpurs` -- 38 absents (lego, rc2, ssx) -- module LLE : servis par l'image liftée

`_cellSpursAttributeInitialize`, `_cellSpursJobChainAttributeInitialize`, `_cellSpursSendSignal`, `_cellSpursTaskAttribute2Initialize`, `_cellSpursTasksetAttribute2Initialize`, `_cellSpursTasksetAttributeInitialize`, `_cellSpursWorkloadAttributeInitialize`, `cellSpursAddWorkloadWithAttribute`, `cellSpursAttachLv2EventQueue`, `cellSpursAttributeSetNamePrefix`, `cellSpursCreateJobChainWithAttribute`, `cellSpursCreateTask`, `cellSpursCreateTask2`, `cellSpursCreateTaskset`, `cellSpursCreateTaskset2`, `cellSpursCreateTasksetWithAttribute`, `cellSpursDestroyTaskset2`, `cellSpursDetachLv2EventQueue`, `cellSpursFinalize`, `cellSpursGetInfo`, `cellSpursGetSpuThreadId`, `cellSpursGetWorkloadInfo`, `cellSpursInitializeWithAttribute`, `cellSpursJoinJobChain`, `cellSpursJoinTask2`, `cellSpursJoinTaskset`, `cellSpursReadyCountStore`, `cellSpursRemoveWorkload`, `cellSpursRequestIdleSpu`, `cellSpursRunJobChain`, `cellSpursSetExceptionEventHandler`, `cellSpursSetPriorities`, `cellSpursShutdownJobChain`, `cellSpursShutdownTaskset`, `cellSpursShutdownWorkload`, `cellSpursTasksetAttributeSetName`, `cellSpursWaitForWorkloadShutdown`, `cellSpursWorkloadAttributeSetName`

### `cellHttp` -- 20 absents (lego, rc2, ssx)

`cellHttpClientSetAutoRedirect`, `cellHttpClientSetSslCallback`, `cellHttpClientSetVersion`, `cellHttpCreateClient`, `cellHttpCreateTransaction`, `cellHttpDestroyClient`, `cellHttpDestroyTransaction`, `cellHttpEnd`, `cellHttpEndCookie`, `cellHttpInit`, `cellHttpInitCookie`, `cellHttpRecvResponse`, `cellHttpRequestAddHeader`, `cellHttpRequestSetContentLength`, `cellHttpResponseGetContentLength`, `cellHttpResponseGetHeader`, `cellHttpResponseGetStatusCode`, `cellHttpSendRequest`, `cellHttpsEnd`, `cellHttpsInit`

### `sys_net` -- 19 absents (lego, rc2, ssx)

`_sys_net_errno_loc`, `accept`, `connect`, `gethostbyname`, `getpeername`, `getsockname`, `getsockopt`, `inet_addr`, `inet_aton`, `listen`, `recv`, `recvfrom`, `send`, `sendto`, `shutdown`, `socketpoll`, `socketselect`, `sys_net_abort_resolver`, `sys_net_free_thread_context`

### `sceNp` -- 14 absents (lego, rc2, ssx)

`sceNpBasicGetFriendPresenceByNpId2`, `sceNpDrmIsAvailable2`, `sceNpLookupAbortTransaction`, `sceNpLookupTitleSmallStorage`, `sceNpLookupUserProfileWithAvatarSizeAsync`, `sceNpManagerGetEntitlementById`, `sceNpManagerGetEntitlementIdList`, `sceNpManagerGetSigninId`, `sceNpManagerRequestTicket2`, `sceNpManagerSubSignin`, `sceNpManagerSubSignout`, `sceNpProfileCallGui`, `sceNpScoreCreateTitleCtx`, `sceNpScoreTerm`

### `cellSsl` -- 3 absents (lego, rc2, ssx)

`cellSslCertificateLoader`, `cellSslEnd`, `cellSslInit`

### `cellSail` -- 37 absents (lego)

`cellSailDescriptorClose`, `cellSailDescriptorOpen`, `cellSailDescriptorSetAutoSelection`, `cellSailDescriptorSetEs`, `cellSailGraphicsAdapterFinalize`, `cellSailGraphicsAdapterGetFormat`, `cellSailGraphicsAdapterGetFrame`, `cellSailGraphicsAdapterInitialize`, `cellSailGraphicsAdapterPtsToTimePosition`, `cellSailGraphicsAdapterSetPreferredFormat`, `cellSailGraphicsAdapterUpdateAvSync`, `cellSailMemAllocatorInitialize`, `cellSailPlayerAddDescriptor`, `cellSailPlayerBoot`, `cellSailPlayerCloseStream`, `cellSailPlayerCreateDescriptor`, `cellSailPlayerDestroyDescriptor`, `cellSailPlayerFinalize`, `cellSailPlayerInitialize`, `cellSailPlayerOpenStream`, `cellSailPlayerRegisterSource`, `cellSailPlayerSetGraphicsAdapter`, `cellSailPlayerSetRepeatMode`, `cellSailPlayerSetSoundAdapter`, `cellSailPlayerStart`, `cellSailPlayerStop`, `cellSailSoundAdapterFinalize`, `cellSailSoundAdapterGetFormat`, `cellSailSoundAdapterGetFrame`, `cellSailSoundAdapterInitialize`, `cellSailSoundAdapterSetPreferredFormat`, `cellSailSoundAdapterUpdateAvSync`, `cellSailSourceFinalize`, `cellSailSourceInitialize`, `cellSailSourceNotifyCallCompleted`, `cellSailSourceNotifyInputEos`, `cellSailSourceNotifyStreamOut`

### `cellCelpEnc` -- 8 absents (ssx)

`cellCelpEncClose`, `cellCelpEncEncodeFrame`, `cellCelpEncEnd`, `cellCelpEncGetAu`, `cellCelpEncOpen`, `cellCelpEncQueryAttr`, `cellCelpEncStart`, `cellCelpEncWaitForOutput`

### `sceNpTus` -- 3 absents (rc2)

`sceNpTusCreateTitleCtx`, `sceNpTusInit`, `sceNpTusTerm`

### `sceNpClans` -- 2 absents (rc2)

`sceNpClansInit`, `sceNpClansTerm`

### `cellBGDLUtility` -- 1 absents (ssx)

`cellBGDLGetInfo2`

### `cellHttpUtil` -- 1 absents (lego)

`cellHttpUtilParseUri`

### `cellL10n` -- 1 absents (rc2)

`L10nConvertStr`

### `cellSync` -- 1 absents (ssx) -- module LLE : servis par l'image liftée

`cellSyncMutexInitialize`

## 6. Cas ambigus, comptes separes

### 6.1 Un handler existe mais rend une erreur sans ecrire

C'est le « faux corps » demande : present dans le registre, donc (b) par la regle. **Cinq imports** des jeux sont dans ce cas ; le tableau separe ce qui est fidele a la console de ce qui est un ecart :

| import | jeux | code rendu | verdict |
|---|---|---|---|
| `cellSysutil::cellSaveDataListLoad2` | gta, lego, ssx | 0x8002b40b NODATA | **ecart reel** : `scan/savedata-variants.json` dit que la console rend CELL_CANCEL apres avoir appele `funcList` ; le corps ne remplit pas `listGet` et n'appelle jamais le callback |
| `cellGame::cellGameDeleteGameData` | lego | 0x80010003 | refus explicite assume ; `scan/game-delete-impl.md` liste ce qui manque |
| `cellSysutilAvconfExt::cellVideoOutGetScreenSize` | rc2 | 0x8002b222 / 0x8002b225 / 0x8002b228 | **fidele a la console** : RPCS3 `cellAvconfExt.cpp:553-577` rend VALUE_IS_NOT_SET et n'ecrit rien ; c'est le comportement documente, pas un manque |
| `sys_io::cellMouseClearBuf` | ssx | MOUSE_ERROR_NO_DEVICE | fidele : pas de souris, la console rend NO_DEVICE |
| `sys_io::cellMouseGetDataList` | ssx | MOUSE_ERROR_NO_DEVICE | idem |

Les 17 autres refus sont des macros ENOSYS assumees : 8 `cellAdec` (ssx, codec dans un PRX non lifte) et 9 `cellUsbd` (lego, pas de pile USB).

### 6.2 Un handler existe, rend CELL_OK et n'ecrit rien

Comptes en (a) par la regle (ce ne sont pas des refus), mais ils ne prouvent pas un corps reel. **19 imports** ne font qu'ecrire une valeur de retour : 18 rendent CELL_OK, 1 rend 3 (`socket`) :

| import | jeux | lecture |
|---|---|---|
| `sys_net::socket`, `bind`, `setsockopt`, `socketclose` | lego, rc2, ssx | pile reseau hors ligne, valeurs RPCS3 (0, socket=3) |
| `sys_net::sys_net_initialize_network_ex`, `sys_net_finalize_network` | lego, rc2, ssx | idem, `CELL_OK` hors ligne |
| `sys_io::cellMouseEnd`, `cellUsbd::cellUsbdInit`, `cellUsbd::cellUsbdEnd` | ssx / lego | arret/init sans peripherique ; `CELL_OK` volontaire |
| `cellSysutil::cellSaveDataEnableOverlay` | ssx | setter sans effet, `CELL_OK` |
| `cellSysutil::cellWebBrowserConfig2`, `cellWebBrowserConfigSetFunction2` | lego | **repond OK sans rien faire** : faux succes au sens de AGENTS.md, importe par lego |
| `sceNpCommerce2::sceNpCommerce2DestroyGetProductInfoListResult` | ssx | « ne touche a rien » documente dans le corps |
| `_cellGcmInitBody`, `_cellSpursLFQueueInitialize`, `_cellSpursLFQueuePushBody`, `cellSpursEventFlagDetachLv2EventQueue`, `cellSpursLFQueueAttachLv2EventQueue`, `cellSpursLFQueueDetachLv2EventQueue` | gta/lego/rc2 | modules LLE : le corps HLE n'est pas atteint quand l'image est chargee |

Deux autres handlers rendent `CELL_CANCEL` sans ecrire et sont comptes en (a) : `cellSaveDataDelete2` (lego, ssx) et `cellSaveDataFixedDelete` (ssx). C'est le comportement console quand rien n'est selectionnable (`decisions/ui-systeme.md`), donc pas un faux corps.

### 6.3 Un handler existe mais sous une cle que le jeu n'importe jamais

Un cas mesure, de la meme famille que l'alias `sys_net` corrige dans `np.cpp:70-80` : rc2 importe `cellL10n::L10nConvertStr` (NID `931FF25A`), alors que le runtime enregistre `cellL10n::l10n_convert_str` (`runtime/src/hle/cellL10n.cpp:160`). Ce sont deux exports distincts de la console : RPCS3 declare `L10nConvertStr` NID `931FF25A` et `l10n_convert_str` NID `A298CAD2`, avec des signatures differentes. L'import tombe donc dans le `kNone` de `resolve()` et rend r3=0 ; il est compte (c) absent, a juste titre. C'est un ecart reel, pas un faux positif du releve. Aucun autre import absent n'a de handler homonyme a la casse ou a la ponctuation pres (verifie sur les 249).

### 6.4 Modules decides LLE

X = **0** refus sur un module LLE. Y = **140** absents sur un module LLE, tous servis par l'image liftée (140/140 exportes par la table rc2).

Cas limite a connaitre : les refus de `cellAdec` (8, ssx) disent que le codec vit dans son PRX firmware (`libcelpdec`/`libatxdec`, LLE), mais `cellAdec` **n'est pas** dans `files.firmware` des ports de ces quatre jeux. Avec le critere `files.firmware`, X=0. Si le superviseur decide de compter `cellAdec` comme LLE sur la foi de ce commentaire, X=8 et il ne resterait que 14 refus hors LLE.

## 7. Verifications faites

| verification | resultat |
|---|---|
| cles de registre en double | 0 sur 528 |
| import absent qu'un handler du meme nom, sous un autre module, servirait | 0 (le repli par nom de `conformite_map.py:367-376` ne masque rien ici, et ne correspond de toute facon pas a `hle::find`) |
| imports des 4 jeux marques `variable` | 0 |
| imports absents sur les 6 modules LLE, presents dans la table liftée rc2 | 140 / 140 |
| lignes du map contredites par le code | 108 / 558, toutes expliquees par les commits posterieurs a 17h26 |

## 8. Phrase pour le rapport

> sur 558 imports distincts des 4 jeux, 287 ont un corps réel, 22 sont des refus nommés (dont 0 sur un module décidé LLE), 249 sont absents (dont 140 sur un module décidé LLE)

Somme de controle : 287 + 22 + 249 = 558 = N. Part hors module LLE : 109 absents, 22 refus.

Ce que le chiffre dit : **131 imports sur 558** (22 refus nommes + 109 absents hors LLE) ne sont pas servis par un corps HLE. Les 140 autres absents sont servis par le firmware LLE : **109 imports n'ont donc aucune reponse, ni HLE ni LLE**.

Ce que le chiffre ne dit pas, refus par refus : sur les 22 refus, 3 sont le comportement documente de la console (GetScreenSize et les deux mouse), 17 sont des ENOSYS explicites (8 cellAdec, 9 cellUsbd) et 2 sont des refus de fonctions manquantes documentees (`cellGameDeleteGameData`, `cellSaveDataListLoad2`), dont **1 ecart reellement bloquant** : `cellSaveDataListLoad2`, importe par gta, lego et ssx, pour lequel `scan/savedata-variants.json` ecrit « chemin le plus important a corriger ».

La phrase « tous les ecarts bloquants/douteux des fonctions importees par au moins un des 4 jeux sont corriges » est donc **fausse** a ce commit.
