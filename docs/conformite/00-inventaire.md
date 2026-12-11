# 00 -- Inventaire des services systeme PS3

Carte de la console, generee par `tools/conformite_map.py` a partir de
trois sources : le registre HLE de RPCS3 (lu comme documentation du
comportement, aucun code repris), notre arbre `runtime/src`, et la table
d'imports de chaque EBOOT portee. **Ne pas editer a la main** : regenerer.

Chiffres du relevé :

| fait | valeur |
|---|---|
| modules declares dans le registre HLE de RPCS3 | 153 |
| fonctions enregistrees (REG_FUNC/REG_FNID) | 3823 |
| dont stubs chez RPCS3 (UNIMPLEMENTED_FUNC) | 2046 |
| fonctions cachees (REG_HIDDEN_FUNC, sans NID) | 69 |
| handlers HLE dans notre runtime | 561 |
| syscalls lv2 implementes chez nous | 193/454 |

Les etats `chez nous` comptent les fonctions que les jeux importent
reellement, pas les exports theoriques : une fonction absente que personne
n'appelle n'est pas un risque de boot.

## 1. Modules, par usage

`jeux` = nombre de nos quatre ports dont la table d'imports cite le module.
`chez nous` = fonctions importees servies / fonctions importees.

| module | RPCS3 | fns | stubs | vars | chez nous | jeux | risque |
|---|---|---|---|---|---|---|---|
| `cellSysutil` | stub | 220 | 48 | 1 | 48/48 | 4 | cosmétique |
| `cellGcmSys` | partial | 100 | 37 | 0 | 40/40 | 4 | cosmétique |
| `sysPrxForUser` | implemented | 129 | 9 | 9 | 40/40 | 4 | cosmétique |
| `sys_fs` | partial | 82 | 50 | 0 | 25/25 | 4 | cosmétique |
| `sys_io` | implemented | 52 | 0 | 0 | 19/19 | 4 | cosmétique |
| `sceNpTrophy` | implemented | 22 | 7 | 0 | 13/13 | 4 | cosmétique |
| `cellAudio` | implemented | 23 | 3 | 0 | 12/12 | 4 | cosmétique |
| `cellGame` | implemented | 15 | 2 | 4 | 12/12 | 4 | cosmétique |
| `cellSysmodule` | implemented | 18 | 3 | 1 | 6/6 | 4 | cosmétique |
| `sceNp` | stub | 239 | 77 | 0 | 49/49 | 3 | cosmétique |
| `cellSpurs` | partial | 141 | 44 | 0 | 47/47 | 3 | cosmétique |
| `sys_net` | partial | 95 | 56 | 0 | 25/25 | 3 | cosmétique |
| `cellHttp` | stub | 123 | 120 | 0 | 20/20 | 3 | cosmétique |
| `cellNetCtl` | partial | 27 | 20 | 0 | 8/8 | 3 | cosmétique |
| `cellRtc` | implemented | 40 | 0 | 0 | 8/8 | 3 | cosmétique |
| `cellSsl` | partial | 99 | 96 | 0 | 3/3 | 3 | cosmétique |
| `cellSaveData` | partial | 12 | 8 | 0 | 2/2 | 3 | cosmétique |
| `sceNpCommerce2` | partial | 52 | 44 | 0 | 42/42 | 2 | cosmétique |
| `cellSysutilAvconfExt` | partial | 21 | 12 | 0 | 2/2 | 2 | cosmétique |
| `cellSail` | stub | 124 | 82 | 0 | 37/37 | 1 | cosmétique |
| `cellVoice` | partial | 35 | 14 | 0 | 17/17 | 1 | cosmétique |
| `cellSync2` | stub | 32 | 28 | 6 | 13/13 | 1 | cosmétique |
| `cellUsbd` | stub | 29 | 29 | 0 | 11/11 | 1 | cosmétique |
| `cellSearchUtility` | partial | 21 | 0 | 0 | 10/10 | 1 | cosmétique |
| `cellMic` | implemented | 42 | 22 | 0 | 9/9 | 1 | cosmétique |
| `cellAdec` | implemented | 10 | 0 | 1 | 8/8 | 1 | cosmétique |
| `cellCelpEnc` | stub | 10 | 10 | 0 | 8/8 | 1 | cosmétique |
| `cellPamf` | implemented | 25 | 0 | 0 | 8/8 | 1 | cosmétique |
| `cellMusicDecodeUtility` | partial | 20 | 0 | 0 | 7/7 | 1 | cosmétique |
| `sceNpTus` | implemented | 62 | 0 | 0 | 3/3 | 1 | cosmétique |
| `sceNpClans` | implemented | 39 | 0 | 0 | 2/2 | 1 | cosmétique |
| `cellBGDLUtility` | stub | 4 | 4 | 0 | 1/1 | 1 | cosmétique |
| `cellHttpUtil` | partial | 20 | 14 | 0 | 1/1 | 1 | cosmétique |
| `cellL10n` | partial | 165 | 122 | 0 | 1/1 | 1 | cosmétique |
| `cellSync` | implemented | 42 | 6 | 0 | 1/1 | 1 | cosmétique |
| `RPCS3_HLE_LIBRARY` | implemented | 1 | 0 | 0 | - | 0 | cosmétique |
| `cellApostSrcMini` | absent | 1 | 0 | 0 | - | 0 | cosmétique |
| `cellAtrac` | stub | 24 | 24 | 0 | - | 0 | cosmétique |
| `cellAtracMulti` | stub | 25 | 25 | 0 | - | 0 | cosmétique |
| `cellAuthDialogUtility` | stub | 3 | 3 | 0 | - | 0 | cosmétique |
| `cellCamera` | partial | 43 | 18 | 0 | - | 0 | cosmétique |
| `cellCelp8Dec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellCelp8Enc` | stub | 9 | 9 | 0 | - | 0 | cosmétique |
| `cellCelpDec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellCrossController` | partial | 1 | 1 | 0 | - | 0 | cosmétique |
| `cellDDPdec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellDTSHDCOREdec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellDTSHDdec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellDTSLBRdec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellDTSdec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellDaisy` | stub | 52 | 0 | 0 | - | 0 | cosmétique |
| `cellDmux` | implemented | 21 | 0 | 0 | - | 0 | cosmétique |
| `cellDtcpIpUtility` | stub | 13 | 13 | 0 | - | 0 | cosmétique |
| `cellFiber` | partial | 47 | 43 | 0 | - | 0 | cosmétique |
| `cellFont` | implemented | 85 | 69 | 0 | - | 0 | cosmétique |
| `cellFontFT` | partial | 43 | 39 | 0 | - | 0 | cosmétique |
| `cellGameExec` | partial | 10 | 8 | 0 | - | 0 | cosmétique |
| `cellGamePs1Emu` | stub | 1 | 0 | 0 | - | 0 | cosmétique |
| `cellGifDec` | partial | 12 | 3 | 0 | - | 0 | cosmétique |
| `cellHttps` | absent | 1 | 0 | 0 | - | 0 | cosmétique |
| `cellImeJpUtility` | implemented | 42 | 0 | 0 | - | 0 | cosmétique |
| `cellJpgDec` | partial | 12 | 7 | 0 | - | 0 | cosmétique |
| `cellJpgEnc` | stub | 10 | 10 | 0 | - | 0 | cosmétique |
| `cellKey2char` | implemented | 5 | 5 | 0 | - | 0 | cosmétique |
| `cellLibprof` | stub | 4 | 4 | 0 | - | 0 | cosmétique |
| `cellM2AACdec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellM2BCdec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellM4AacDec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellM4AacDec2ch` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellM4AacDec2chmod` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellMP3Sdec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellMPL1dec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellMinisSaveData` | absent | 9 | 0 | 0 | - | 0 | cosmétique |
| `cellMp4` | absent | 1 | 0 | 0 | - | 0 | cosmétique |
| `cellMusicExportUtility` | partial | 5 | 0 | 0 | - | 0 | cosmétique |
| `cellMusicUtility` | partial | 22 | 0 | 0 | - | 0 | cosmétique |
| `cellNetAoi` | stub | 9 | 9 | 0 | - | 0 | cosmétique |
| `cellOskExtUtility` | partial | 17 | 0 | 0 | - | 0 | cosmétique |
| `cellOvis` | partial | 4 | 0 | 0 | - | 0 | cosmétique |
| `cellPesmUtility` | stub | 15 | 15 | 0 | - | 0 | cosmétique |
| `cellPhotoDecodeUtil` | implemented | 4 | 0 | 0 | - | 0 | cosmétique |
| `cellPhotoImportUtil` | implemented | 2 | 0 | 2 | - | 0 | cosmétique |
| `cellPhotoUtility` | partial | 9 | 0 | 0 | - | 0 | cosmétique |
| `cellPngDec` | partial | 29 | 17 | 0 | - | 0 | cosmétique |
| `cellPngEnc` | stub | 9 | 8 | 0 | - | 0 | cosmétique |
| `cellPrintUtility` | partial | 14 | 14 | 0 | - | 0 | cosmétique |
| `cellRec` | partial | 7 | 0 | 0 | - | 0 | cosmétique |
| `cellRemotePlay` | stub | 8 | 7 | 0 | - | 0 | cosmétique |
| `cellResc` | partial | 22 | 20 | 0 | - | 0 | cosmétique |
| `cellRtcAlarm` | stub | 5 | 5 | 0 | - | 0 | cosmétique |
| `cellRudp` | partial | 31 | 28 | 0 | - | 0 | cosmétique |
| `cellSailAvi` | absent | 1 | 0 | 0 | - | 0 | cosmétique |
| `cellSailRec` | stub | 58 | 58 | 0 | - | 0 | cosmétique |
| `cellScreenShotUtility` | implemented | 4 | 0 | 0 | - | 0 | cosmétique |
| `cellSheap` | stub | 18 | 18 | 0 | - | 0 | cosmétique |
| `cellSpudll` | partial | 2 | 1 | 0 | - | 0 | cosmétique |
| `cellSpursJq` | stub | 63 | 63 | 0 | - | 0 | cosmétique |
| `cellSubDisplay` | partial | 11 | 8 | 0 | - | 0 | cosmétique |
| `cellSysconfExtUtility` | stub | 1 | 1 | 0 | - | 0 | cosmétique |
| `cellSysconfPs1emu` | stub | 4 | 0 | 0 | - | 0 | cosmétique |
| `cellSysutilAp` | partial | 3 | 3 | 0 | - | 0 | cosmétique |
| `cellSysutilAvc2` | partial | 54 | 32 | 0 | - | 0 | cosmétique |
| `cellSysutilAvcExt` | stub | 30 | 28 | 0 | - | 0 | cosmétique |
| `cellSysutilMisc` | implemented | 1 | 0 | 0 | - | 0 | cosmétique |
| `cellSysutilNpEula` | partial | 3 | 1 | 0 | - | 0 | cosmétique |
| `cellTRHDdec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellUsbPspcm` | stub | 27 | 27 | 0 | - | 0 | cosmétique |
| `cellUserInfo` | implemented | 5 | 0 | 0 | - | 0 | cosmétique |
| `cellVideoExportUtility` | partial | 6 | 0 | 0 | - | 0 | cosmétique |
| `cellVideoPlayerUtility` | stub | 17 | 17 | 0 | - | 0 | cosmétique |
| `cellVideoUpload` | stub | 1 | 1 | 0 | - | 0 | cosmétique |
| `cellVpost` | implemented | 6 | 0 | 0 | - | 0 | cosmétique |
| `cellWMALSLdec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellWMAPROdec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cellWMAdec` | stub | 1 | 1 | 1 | - | 0 | cosmétique |
| `cell_FreeType2` | stub | 155 | 155 | 0 | - | 0 | cosmétique |
| `fs_utility_init` | stub | 8 | 0 | 0 | - | 0 | cosmétique |
| `libad_async` | stub | 6 | 6 | 0 | - | 0 | cosmétique |
| `libad_core` | stub | 7 | 7 | 0 | - | 0 | cosmétique |
| `libavcdec` | partial | 10 | 8 | 0 | - | 0 | cosmétique |
| `libdivx311dec` | stub | 9 | 9 | 0 | - | 0 | cosmétique |
| `libdivxdec` | stub | 9 | 9 | 0 | - | 0 | cosmétique |
| `libgem` | implemented | 38 | 0 | 0 | - | 0 | cosmétique |
| `libmedi` | stub | 10 | 10 | 0 | - | 0 | cosmétique |
| `libmixer` | partial | 27 | 5 | 0 | - | 0 | cosmétique |
| `libmvcdec` | partial | 9 | 7 | 0 | - | 0 | cosmétique |
| `libsjvtd` | partial | 19 | 18 | 0 | - | 0 | cosmétique |
| `libsmvd2` | partial | 21 | 20 | 0 | - | 0 | cosmétique |
| `libsmvd4` | partial | 18 | 17 | 0 | - | 0 | cosmétique |
| `libsnd3` | stub | 50 | 50 | 0 | - | 0 | cosmétique |
| `libsvc1d` | partial | 22 | 21 | 0 | - | 0 | cosmétique |
| `libsynth2` | stub | 17 | 17 | 0 | - | 0 | cosmétique |
| `libvdec` | partial | 20 | 5 | 1 | - | 0 | cosmétique |
| `sceNp2` | partial | 80 | 26 | 0 | - | 0 | cosmétique |
| `sceNpBasicLimited` | implemented | 1 | 0 | 0 | - | 0 | cosmétique |
| `sceNpMatchingInt` | partial | 14 | 3 | 0 | - | 0 | cosmétique |
| `sceNpPlus` | stub | 1 | 0 | 0 | - | 0 | cosmétique |
| `sceNpSns` | partial | 11 | 4 | 0 | - | 0 | cosmétique |
| `sceNpUtil` | partial | 4 | 0 | 0 | - | 0 | cosmétique |
| `static_hle` | absent | 1 | 0 | 0 | - | 0 | cosmétique |
| `sysBdMediaId` | stub | 1 | 1 | 0 | - | 0 | cosmétique |
| `sysConsoleId` | stub | 1 | 1 | 0 | - | 0 | cosmétique |
| `sysPs2Disc` | stub | 2 | 0 | 0 | - | 0 | cosmétique |
| `sys_crashdump` | partial | 2 | 0 | 0 | - | 0 | cosmétique |
| `sys_libc` | implemented | 4 | 0 | 0 | - | 0 | cosmétique |
| `sys_lv2coredump` | stub | 1 | 0 | 0 | - | 0 | cosmétique |
| `sys_lv2dbg` | stub | 35 | 0 | 0 | - | 0 | cosmétique |

## 2. Detail des modules utilises par au moins un jeu

Pour chaque module : les fonctions que nos titres importent, leur etat
chez RPCS3 et chez nous. `-` signifie qu'aucun de nos jeux ne l'importe.

### `cellSysutil` -- 4 jeu(x) : gta, lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellAudioOutConfigure` | gta,lego,rc2,ssx | implemented | implemented |
| `cellAudioOutGetConfiguration` | lego | implemented | implemented |
| `cellAudioOutGetDeviceInfo` | lego | partial | implemented |
| `cellAudioOutGetNumberOfDevice` | lego | implemented | implemented |
| `cellAudioOutGetSoundAvailability` | lego,rc2,ssx | partial | implemented |
| `cellAudioOutGetState` | lego | implemented | implemented |
| `cellMsgDialogAbort` | lego,rc2 | implemented | implemented |
| `cellMsgDialogClose` | gta,lego | implemented | implemented |
| `cellMsgDialogOpen2` | gta,lego,rc2,ssx | implemented | implemented |
| `cellMsgDialogProgressBarInc` | lego | implemented | implemented |
| `cellMsgDialogProgressBarSetMsg` | gta,lego | implemented | implemented |
| `cellOskDialogLoadAsync` | ssx | partial | implemented |
| `cellOskDialogSetKeyLayoutOption` | ssx | implemented | implemented |
| `cellOskDialogUnloadAsync` | ssx | implemented | implemented |
| `cellSaveDataAutoLoad2` | gta,lego,ssx | implemented | implemented |
| `cellSaveDataAutoSave2` | gta,lego | implemented | implemented |
| `cellSaveDataDelete2` | lego,ssx | implemented | implemented |
| `cellSaveDataEnableOverlay` | ssx | implemented | implemented |
| `cellSaveDataFixedDelete` | ssx | implemented | implemented |
| `cellSaveDataFixedSave2` | ssx | implemented | implemented |
| `cellSaveDataListAutoLoad` | lego,rc2,ssx | implemented | implemented |
| `cellSaveDataListAutoSave` | ssx | implemented | implemented |
| `cellSaveDataListLoad2` | gta,lego,ssx | stub | implemented |
| `cellSaveDataListSave2` | gta,lego,ssx | implemented | implemented |
| `cellSaveDataUserAutoLoad` | rc2 | implemented | implemented |
| `cellSaveDataUserAutoSave` | rc2 | implemented | implemented |
| `cellSaveDataUserListAutoLoad` | rc2 | implemented | implemented |
| `cellSaveDataUserListLoad` | rc2 | implemented | implemented |
| `cellSaveDataUserListSave` | rc2 | implemented | implemented |
| `cellSysCacheClear` | gta,ssx | implemented | implemented |
| `cellSysCacheMount` | gta,lego,ssx | implemented | implemented |
| `cellSysutilCheckCallback` | gta,lego,rc2,ssx | implemented | implemented |
| `cellSysutilDisableBgmPlayback` | ssx | partial | implemented |
| `cellSysutilEnableBgmPlayback` | ssx | implemented | implemented |
| `cellSysutilGetBgmPlaybackStatus` | ssx | implemented | implemented |
| `cellSysutilGetSystemParamInt` | gta,lego,rc2,ssx | partial | implemented |
| `cellSysutilGetSystemParamString` | ssx | implemented | implemented |
| `cellSysutilRegisterCallback` | gta,lego,rc2,ssx | implemented | implemented |
| `cellSysutilUnregisterCallback` | lego,ssx | implemented | implemented |
| `cellVideoOutConfigure` | gta,lego,rc2,ssx | partial | implemented |
| `cellVideoOutGetDeviceInfo` | gta,lego,rc2 | partial | implemented |
| `cellVideoOutGetNumberOfDevice` | gta | implemented | implemented |
| `cellVideoOutGetResolution` | gta,lego,rc2,ssx | implemented | implemented |
| `cellVideoOutGetResolutionAvailability` | gta,rc2,ssx | implemented | implemented |
| `cellVideoOutGetState` | gta,lego,rc2,ssx | implemented | implemented |
| `cellWebBrowserConfig2` | lego | partial | implemented |
| `cellWebBrowserConfigSetFunction2` | lego | partial | implemented |
| `cellWebBrowserEstimate2` | lego | partial | implemented |

### `cellGcmSys` -- 4 jeu(x) : gta, lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `_cellGcmFunc15` | gta,lego,rc2,ssx | stub | LLE |
| `_cellGcmInitBody` | gta,lego,rc2,ssx | partial | LLE |
| `_cellGcmSetFlipCommand` | gta,lego,rc2,ssx | partial | LLE |
| `_cellGcmSetFlipCommandWithWaitLabel` | gta,lego,rc2,ssx | partial | LLE |
| `cellGcmAddressToOffset` | gta,lego,rc2,ssx | implemented | LLE |
| `cellGcmBindTile` | lego,rc2,ssx | implemented | LLE |
| `cellGcmBindZcull` | gta,lego | implemented | LLE |
| `cellGcmDumpGraphicsError` | ssx | stub | LLE |
| `cellGcmGetConfiguration` | gta,lego,rc2,ssx | implemented | LLE |
| `cellGcmGetControlRegister` | gta,lego,rc2,ssx | implemented | LLE |
| `cellGcmGetDefaultCommandWordSize` | gta,lego,ssx | implemented | LLE |
| `cellGcmGetDefaultSegmentWordSize` | gta,lego,ssx | implemented | LLE |
| `cellGcmGetFlipStatus` | lego,ssx | implemented | LLE |
| `cellGcmGetLabelAddress` | gta,lego,rc2,ssx | implemented | LLE |
| `cellGcmGetLastFlipTime` | gta,lego,ssx | implemented | LLE |
| `cellGcmGetLastSecondVTime` | gta,ssx | stub | LLE |
| `cellGcmGetReport` | lego,ssx | implemented | LLE |
| `cellGcmGetReportDataAddress` | lego | implemented | LLE |
| `cellGcmGetTiledPitchSize` | gta,lego,rc2,ssx | implemented | LLE |
| `cellGcmGetTimeStamp` | lego | implemented | LLE |
| `cellGcmMapEaIoAddress` | rc2 | implemented | LLE |
| `cellGcmMapMainMemory` | gta,ssx | implemented | LLE |
| `cellGcmResetFlipStatus` | gta,lego,ssx | implemented | LLE |
| `cellGcmSetDefaultCommandBuffer` | gta,ssx | implemented | LLE |
| `cellGcmSetDefaultFifoSize` | gta,lego,ssx | stub | LLE |
| `cellGcmSetDisplayBuffer` | gta,lego,rc2,ssx | implemented | LLE |
| `cellGcmSetFlipHandler` | gta,ssx | implemented | LLE |
| `cellGcmSetFlipImmediate` | ssx | partial | LLE |
| `cellGcmSetFlipMode` | gta,lego,rc2,ssx | implemented | LLE |
| `cellGcmSetPrepareFlip` | ssx | implemented | LLE |
| `cellGcmSetSecondVFrequency` | gta,ssx | partial | LLE |
| `cellGcmSetSecondVHandler` | ssx | stub | LLE |
| `cellGcmSetTile` | rc2 | implemented | LLE |
| `cellGcmSetTileInfo` | lego,rc2,ssx | implemented | LLE |
| `cellGcmSetVBlankHandler` | gta,lego,rc2,ssx | implemented | LLE |
| `cellGcmSetZcull` | rc2,ssx | implemented | LLE |
| `cellGcmUnbindTile` | lego,rc2,ssx | implemented | LLE |
| `cellGcmUnbindZcull` | lego | implemented | LLE |
| `cellGcmUnmapEaIoAddress` | gta | implemented | LLE |
| `cellGcmUnmapIoAddress` | gta | implemented | LLE |

### `sysPrxForUser` -- 4 jeu(x) : gta, lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `_sys_heap_create_heap` | lego | implemented | LLE |
| `_sys_heap_delete_heap` | lego | implemented | LLE |
| `_sys_heap_free` | lego | implemented | LLE |
| `_sys_heap_malloc` | lego | implemented | LLE |
| `_sys_heap_memalign` | lego | implemented | LLE |
| `_sys_process_at_Exitspawn` | gta,lego,rc2,ssx | implemented | LLE |
| `_sys_process_atexitspawn` | gta,lego,rc2,ssx | implemented | LLE |
| `_sys_spu_printf_finalize` | ssx | implemented | LLE |
| `_sys_spu_printf_initialize` | ssx | implemented | LLE |
| `sys_game_process_exitspawn2` | ssx | implemented | LLE |
| `sys_initialize_tls` | gta,lego,rc2,ssx | partial | LLE |
| `sys_lwcond_create` | rc2 | implemented | LLE |
| `sys_lwcond_destroy` | rc2 | implemented | LLE |
| `sys_lwcond_signal` | rc2 | implemented | LLE |
| `sys_lwcond_signal_all` | rc2 | implemented | LLE |
| `sys_lwcond_wait` | rc2 | implemented | LLE |
| `sys_lwmutex_create` | gta,lego,rc2,ssx | implemented | LLE |
| `sys_lwmutex_destroy` | gta,lego,rc2,ssx | implemented | LLE |
| `sys_lwmutex_lock` | gta,lego,rc2,ssx | implemented | LLE |
| `sys_lwmutex_trylock` | gta,lego,rc2 | implemented | LLE |
| `sys_lwmutex_unlock` | gta,lego,rc2,ssx | implemented | LLE |
| `sys_mmapper_allocate_memory` | rc2,ssx | implemented | LLE |
| `sys_mmapper_free_memory` | rc2,ssx | implemented | LLE |
| `sys_mmapper_map_memory` | rc2,ssx | implemented | LLE |
| `sys_mmapper_unmap_memory` | rc2,ssx | implemented | LLE |
| `sys_ppu_thread_create` | gta,lego,rc2,ssx | implemented | LLE |
| `sys_ppu_thread_exit` | gta,lego,rc2,ssx | implemented | LLE |
| `sys_ppu_thread_get_id` | gta,lego,rc2,ssx | implemented | LLE |
| `sys_ppu_thread_once` | ssx | implemented | LLE |
| `sys_process_exit` | gta,lego,rc2,ssx | partial | LLE |
| `sys_process_is_stack` | rc2 | implemented | LLE |
| `sys_prx_exitspawn_with_level` | gta,lego,rc2,ssx | partial | LLE |
| `sys_prx_load_module` | rc2 | implemented | LLE |
| `sys_prx_load_module_by_fd` | rc2 | implemented | LLE |
| `sys_prx_load_module_on_memcontainer` | rc2 | implemented | LLE |
| `sys_prx_load_module_on_memcontainer_by_fd` | rc2 | implemented | LLE |
| `sys_prx_register_library` | gta,lego,rc2,ssx | implemented | LLE |
| `sys_spu_image_close` | lego | implemented | LLE |
| `sys_spu_image_import` | ssx | implemented | LLE |
| `sys_time_get_system_time` | gta,lego,rc2,ssx | implemented | LLE |

### `sys_fs` -- 4 jeu(x) : gta, lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellFsAioCancel` | rc2 | stub | LLE |
| `cellFsAioFinish` | rc2 | stub | LLE |
| `cellFsAioInit` | gta,rc2 | stub | LLE |
| `cellFsAioRead` | rc2 | partial | LLE |
| `cellFsAioWrite` | rc2 | partial | LLE |
| `cellFsClose` | gta,lego,rc2,ssx | implemented | LLE |
| `cellFsClosedir` | lego,rc2,ssx | implemented | LLE |
| `cellFsFstat` | gta,lego,rc2,ssx | implemented | LLE |
| `cellFsFsync` | rc2 | implemented | LLE |
| `cellFsFtruncate` | ssx | implemented | LLE |
| `cellFsGetFreeSize` | rc2,ssx | partial | LLE |
| `cellFsLseek` | gta,lego,rc2,ssx | implemented | LLE |
| `cellFsMkdir` | gta,lego,rc2,ssx | partial | LLE |
| `cellFsOpen` | gta,lego,rc2,ssx | partial | LLE |
| `cellFsOpendir` | lego,rc2,ssx | partial | LLE |
| `cellFsRead` | gta,lego,rc2,ssx | implemented | LLE |
| `cellFsReaddir` | lego,rc2,ssx | implemented | LLE |
| `cellFsRename` | gta,lego,ssx | partial | LLE |
| `cellFsRmdir` | lego,rc2,ssx | partial | LLE |
| `cellFsSdataOpen` | rc2,ssx | implemented | LLE |
| `cellFsSdataOpenByFd` | rc2 | implemented | LLE |
| `cellFsStat` | gta,lego,rc2,ssx | partial | LLE |
| `cellFsUnlink` | gta,lego,rc2,ssx | partial | LLE |
| `cellFsUtime` | lego | partial | LLE |
| `cellFsWrite` | gta,lego,rc2,ssx | implemented | LLE |

### `sys_io` -- 4 jeu(x) : gta, lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellKbClearBuf` | ssx | implemented | implemented |
| `cellKbEnd` | ssx | partial | implemented |
| `cellKbGetInfo` | ssx | implemented | implemented |
| `cellKbInit` | ssx | implemented | implemented |
| `cellKbRead` | ssx | implemented | implemented |
| `cellKbSetCodeType` | ssx | implemented | implemented |
| `cellKbSetLEDStatus` | ssx | implemented | implemented |
| `cellKbSetReadMode` | ssx | implemented | implemented |
| `cellMouseClearBuf` | ssx | implemented | implemented |
| `cellMouseEnd` | ssx | partial | implemented |
| `cellMouseGetDataList` | ssx | partial | implemented |
| `cellMouseGetInfo` | ssx | implemented | implemented |
| `cellMouseInit` | ssx | implemented | implemented |
| `cellPadEnd` | lego,rc2,ssx | implemented | implemented |
| `cellPadGetData` | gta,lego,rc2,ssx | implemented | implemented |
| `cellPadGetInfo2` | gta,lego,rc2,ssx | implemented | implemented |
| `cellPadInit` | gta,lego,rc2,ssx | implemented | implemented |
| `cellPadSetActDirect` | gta,lego,rc2,ssx | partial | implemented |
| `cellPadSetPortSetting` | gta,lego,rc2,ssx | implemented | implemented |

### `sceNpTrophy` -- 4 jeu(x) : gta, lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `sceNpTrophyAbortHandle` | ssx | stub | implemented |
| `sceNpTrophyCreateContext` | gta,lego,rc2,ssx | implemented | implemented |
| `sceNpTrophyCreateHandle` | gta,lego,rc2,ssx | implemented | implemented |
| `sceNpTrophyDestroyContext` | lego,rc2,ssx | implemented | implemented |
| `sceNpTrophyDestroyHandle` | lego,rc2,ssx | partial | implemented |
| `sceNpTrophyGetGameInfo` | rc2,ssx | partial | implemented |
| `sceNpTrophyGetRequiredDiskSpace` | gta,lego,rc2,ssx | implemented | implemented |
| `sceNpTrophyGetTrophyInfo` | rc2,ssx | implemented | implemented |
| `sceNpTrophyGetTrophyUnlockState` | lego | partial | implemented |
| `sceNpTrophyInit` | gta,lego,rc2,ssx | implemented | implemented |
| `sceNpTrophyRegisterContext` | gta,lego,rc2,ssx | partial | implemented |
| `sceNpTrophyTerm` | ssx | implemented | implemented |
| `sceNpTrophyUnlockTrophy` | gta,lego,rc2,ssx | partial | implemented |

### `cellAudio` -- 4 jeu(x) : gta, lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellAudioAddData` | gta | implemented | implemented |
| `cellAudioGetPortBlockTag` | lego | implemented | implemented |
| `cellAudioGetPortConfig` | gta,lego,rc2,ssx | implemented | implemented |
| `cellAudioGetPortTimestamp` | lego | implemented | implemented |
| `cellAudioInit` | gta,lego,rc2,ssx | implemented | implemented |
| `cellAudioPortClose` | gta,lego,rc2,ssx | implemented | implemented |
| `cellAudioPortOpen` | gta,lego,rc2,ssx | partial | implemented |
| `cellAudioPortStart` | gta,lego,rc2,ssx | implemented | implemented |
| `cellAudioPortStop` | gta,lego,rc2,ssx | implemented | implemented |
| `cellAudioQuit` | gta,lego,rc2,ssx | implemented | implemented |
| `cellAudioRemoveNotifyEventQueue` | lego,ssx | implemented | implemented |
| `cellAudioSetNotifyEventQueue` | lego,ssx | implemented | implemented |

### `cellGame` -- 4 jeu(x) : gta, lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellGameBootCheck` | gta,lego,rc2,ssx | partial | implemented |
| `cellGameContentErrorDialog` | gta,lego,rc2 | implemented | implemented |
| `cellGameContentPermit` | gta,lego,rc2,ssx | implemented | implemented |
| `cellGameCreateGameData` | gta,lego,rc2,ssx | implemented | implemented |
| `cellGameDataCheck` | gta,lego,rc2,ssx | partial | implemented |
| `cellGameDeleteGameData` | lego | implemented | implemented |
| `cellGameGetDiscContentInfoUpdatePath` | gta | stub | implemented |
| `cellGameGetParamInt` | gta,rc2,ssx | partial | implemented |
| `cellGameGetParamString` | gta,lego,rc2,ssx | partial | implemented |
| `cellGameGetSizeKB` | gta,rc2,ssx | partial | implemented |
| `cellGamePatchCheck` | gta,lego | partial | implemented |
| `cellGameSetParamString` | gta,lego,ssx | implemented | implemented |

### `cellSysmodule` -- 4 jeu(x) : gta, lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellSysmoduleFinalize` | lego | stub | LLE |
| `cellSysmoduleInitialize` | lego,rc2 | stub | LLE |
| `cellSysmoduleIsLoaded` | lego,ssx | implemented | LLE |
| `cellSysmoduleLoadModule` | gta,lego,rc2,ssx | implemented | LLE |
| `cellSysmoduleSetMemcontainer` | ssx | implemented | LLE |
| `cellSysmoduleUnloadModule` | lego,rc2,ssx | implemented | LLE |

### `sceNp` -- 3 jeu(x) : lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `sceNpBasicAddBlockListEntry` | rc2,ssx | implemented | implemented |
| `sceNpBasicAddFriend` | rc2,ssx | implemented | implemented |
| `sceNpBasicGetBlockListEntry` | rc2,ssx | stub | implemented |
| `sceNpBasicGetBlockListEntryCount` | rc2,ssx | partial | implemented |
| `sceNpBasicGetEvent` | rc2,ssx | implemented | implemented |
| `sceNpBasicGetFriendListEntry` | rc2,ssx | partial | implemented |
| `sceNpBasicGetFriendListEntryCount` | rc2,ssx | partial | implemented |
| `sceNpBasicGetFriendPresenceByNpId2` | rc2 | partial | implemented |
| `sceNpBasicRegisterContextSensitiveHandler` | rc2 | implemented | implemented |
| `sceNpBasicRegisterHandler` | ssx | implemented | implemented |
| `sceNpBasicSetPresenceDetails2` | rc2 | implemented | implemented |
| `sceNpBasicUnregisterHandler` | rc2,ssx | implemented | implemented |
| `sceNpDrmIsAvailable` | lego,ssx | implemented | implemented |
| `sceNpDrmIsAvailable2` | rc2 | partial | implemented |
| `sceNpInit` | lego,rc2,ssx | implemented | implemented |
| `sceNpLookupAbortTransaction` | ssx | implemented | implemented |
| `sceNpLookupCreateTitleCtx` | lego,rc2,ssx | implemented | implemented |
| `sceNpLookupCreateTransactionCtx` | lego,rc2,ssx | implemented | implemented |
| `sceNpLookupDestroyTitleCtx` | ssx | implemented | implemented |
| `sceNpLookupDestroyTransactionCtx` | lego,rc2,ssx | implemented | implemented |
| `sceNpLookupInit` | lego,rc2,ssx | implemented | implemented |
| `sceNpLookupNpIdAsync` | rc2,ssx | partial | implemented |
| `sceNpLookupPollAsync` | rc2,ssx | implemented | implemented |
| `sceNpLookupTerm` | lego,rc2,ssx | implemented | implemented |
| `sceNpLookupTitleSmallStorage` | lego | implemented | implemented |
| `sceNpLookupUserProfileWithAvatarSizeAsync` | ssx | implemented | implemented |
| `sceNpManagerGetAccountRegion` | rc2,ssx | implemented | implemented |
| `sceNpManagerGetChatRestrictionFlag` | rc2,ssx | partial | implemented |
| `sceNpManagerGetContentRatingFlag` | lego,rc2,ssx | partial | implemented |
| `sceNpManagerGetEntitlementById` | ssx | stub | implemented |
| `sceNpManagerGetEntitlementIdList` | ssx | stub | implemented |
| `sceNpManagerGetNetworkTime` | ssx | implemented | implemented |
| `sceNpManagerGetNpId` | lego,rc2,ssx | implemented | implemented |
| `sceNpManagerGetOnlineId` | ssx | implemented | implemented |
| `sceNpManagerGetSigninId` | ssx | stub | implemented |
| `sceNpManagerGetStatus` | lego,rc2,ssx | implemented | implemented |
| `sceNpManagerGetTicket` | rc2,ssx | implemented | implemented |
| `sceNpManagerGetTicketParam` | ssx | implemented | implemented |
| `sceNpManagerRegisterCallback` | lego,rc2,ssx | implemented | implemented |
| `sceNpManagerRequestTicket2` | rc2,ssx | implemented | implemented |
| `sceNpManagerSubSignin` | ssx | stub | implemented |
| `sceNpManagerSubSignout` | ssx | stub | implemented |
| `sceNpManagerUnregisterCallback` | lego,rc2,ssx | implemented | implemented |
| `sceNpProfileCallGui` | ssx | stub | implemented |
| `sceNpScoreCreateTitleCtx` | rc2 | implemented | implemented |
| `sceNpScoreInit` | rc2 | implemented | implemented |
| `sceNpScoreTerm` | rc2 | implemented | implemented |
| `sceNpTerm` | lego,ssx | partial | implemented |
| `sceNpUtilCmpNpId` | ssx | implemented | implemented |

### `cellSpurs` -- 3 jeu(x) : lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `_cellSpursAttributeInitialize` | lego,rc2 | implemented | LLE |
| `_cellSpursEventFlagInitialize` | lego,rc2 | implemented | LLE |
| `_cellSpursJobChainAttributeInitialize` | lego | implemented | LLE |
| `_cellSpursLFQueueInitialize` | lego,rc2 | partial | LLE |
| `_cellSpursLFQueuePushBody` | rc2 | stub | LLE |
| `_cellSpursSendSignal` | lego | implemented | LLE |
| `_cellSpursTaskAttribute2Initialize` | lego | implemented | LLE |
| `_cellSpursTasksetAttribute2Initialize` | lego | implemented | LLE |
| `_cellSpursTasksetAttributeInitialize` | rc2 | implemented | LLE |
| `_cellSpursWorkloadAttributeInitialize` | rc2,ssx | implemented | LLE |
| `cellSpursAddWorkloadWithAttribute` | rc2,ssx | implemented | LLE |
| `cellSpursAttachLv2EventQueue` | lego,ssx | implemented | LLE |
| `cellSpursAttributeSetNamePrefix` | lego,rc2 | implemented | LLE |
| `cellSpursCreateJobChainWithAttribute` | lego | implemented | LLE |
| `cellSpursCreateTask` | lego,rc2 | implemented | LLE |
| `cellSpursCreateTask2` | lego | stub | LLE |
| `cellSpursCreateTaskset` | lego | implemented | LLE |
| `cellSpursCreateTaskset2` | lego | partial | LLE |
| `cellSpursCreateTasksetWithAttribute` | rc2 | partial | LLE |
| `cellSpursDestroyTaskset2` | lego | stub | LLE |
| `cellSpursDetachLv2EventQueue` | lego,ssx | implemented | LLE |
| `cellSpursEventFlagAttachLv2EventQueue` | lego,rc2 | implemented | LLE |
| `cellSpursEventFlagClear` | rc2 | implemented | LLE |
| `cellSpursEventFlagDetachLv2EventQueue` | lego,rc2 | implemented | LLE |
| `cellSpursEventFlagWait` | lego,rc2 | implemented | LLE |
| `cellSpursFinalize` | rc2 | partial | LLE |
| `cellSpursGetInfo` | rc2 | partial | LLE |
| `cellSpursGetSpuThreadId` | ssx | implemented | LLE |
| `cellSpursGetWorkloadInfo` | rc2 | stub | LLE |
| `cellSpursInitializeWithAttribute` | lego,rc2 | implemented | LLE |
| `cellSpursJoinJobChain` | lego | implemented | LLE |
| `cellSpursJoinTask2` | lego | stub | LLE |
| `cellSpursJoinTaskset` | lego,rc2 | stub | LLE |
| `cellSpursLFQueueAttachLv2EventQueue` | rc2 | stub | LLE |
| `cellSpursLFQueueDetachLv2EventQueue` | rc2 | stub | LLE |
| `cellSpursReadyCountStore` | rc2,ssx | implemented | LLE |
| `cellSpursRemoveWorkload` | rc2,ssx | implemented | LLE |
| `cellSpursRequestIdleSpu` | rc2 | implemented | LLE |
| `cellSpursRunJobChain` | lego | implemented | LLE |
| `cellSpursSetExceptionEventHandler` | rc2 | stub | LLE |
| `cellSpursSetPriorities` | rc2 | partial | LLE |
| `cellSpursShutdownJobChain` | lego | implemented | LLE |
| `cellSpursShutdownTaskset` | lego,rc2 | implemented | LLE |
| `cellSpursShutdownWorkload` | rc2,ssx | implemented | LLE |
| `cellSpursTasksetAttributeSetName` | rc2 | implemented | LLE |
| `cellSpursWaitForWorkloadShutdown` | rc2,ssx | implemented | LLE |
| `cellSpursWorkloadAttributeSetName` | rc2 | implemented | LLE |

### `sys_net` -- 3 jeu(x) : lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `_sys_net_errno_loc` | lego,rc2,ssx | implemented | LLE |
| `accept` | lego,rc2,ssx | absent | LLE |
| `bind` | lego,rc2,ssx | absent | LLE |
| `connect` | lego,rc2,ssx | absent | LLE |
| `gethostbyname` | lego,rc2,ssx | absent | LLE |
| `getpeername` | lego,ssx | absent | LLE |
| `getsockname` | rc2,ssx | absent | LLE |
| `getsockopt` | rc2,ssx | absent | LLE |
| `inet_addr` | lego | absent | LLE |
| `inet_aton` | rc2 | absent | LLE |
| `listen` | lego,rc2,ssx | absent | LLE |
| `recv` | lego,rc2,ssx | absent | LLE |
| `recvfrom` | lego,rc2,ssx | absent | LLE |
| `send` | lego,rc2,ssx | absent | LLE |
| `sendto` | lego,rc2,ssx | absent | LLE |
| `setsockopt` | lego,rc2,ssx | absent | LLE |
| `shutdown` | lego,rc2,ssx | absent | LLE |
| `socket` | lego,rc2,ssx | absent | LLE |
| `socketclose` | lego,rc2,ssx | absent | LLE |
| `socketpoll` | rc2,ssx | absent | LLE |
| `socketselect` | rc2 | absent | LLE |
| `sys_net_abort_resolver` | ssx | stub | LLE |
| `sys_net_finalize_network` | rc2,ssx | partial | LLE |
| `sys_net_free_thread_context` | rc2,ssx | partial | LLE |
| `sys_net_initialize_network_ex` | lego,rc2,ssx | partial | LLE |

### `cellHttp` -- 3 jeu(x) : lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellHttpClientSetAutoRedirect` | lego | stub | LLE |
| `cellHttpClientSetSslCallback` | lego | stub | LLE |
| `cellHttpClientSetVersion` | lego | stub | LLE |
| `cellHttpCreateClient` | lego | stub | LLE |
| `cellHttpCreateTransaction` | lego | stub | LLE |
| `cellHttpDestroyClient` | lego | stub | LLE |
| `cellHttpDestroyTransaction` | lego | stub | LLE |
| `cellHttpEnd` | lego,ssx | implemented | LLE |
| `cellHttpEndCookie` | lego,ssx | stub | LLE |
| `cellHttpInit` | lego,rc2,ssx | implemented | LLE |
| `cellHttpInitCookie` | lego,ssx | stub | LLE |
| `cellHttpRecvResponse` | lego | stub | LLE |
| `cellHttpRequestAddHeader` | lego | stub | LLE |
| `cellHttpRequestSetContentLength` | lego | stub | LLE |
| `cellHttpResponseGetContentLength` | lego | stub | LLE |
| `cellHttpResponseGetHeader` | lego | stub | LLE |
| `cellHttpResponseGetStatusCode` | lego | stub | LLE |
| `cellHttpSendRequest` | lego | stub | LLE |
| `cellHttpsEnd` | lego,ssx | stub | LLE |
| `cellHttpsInit` | lego,rc2,ssx | partial | LLE |

### `cellNetCtl` -- 3 jeu(x) : lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellNetCtlAddHandler` | ssx | stub | implemented |
| `cellNetCtlDelHandler` | ssx | stub | implemented |
| `cellNetCtlGetInfo` | lego,rc2,ssx | stub | implemented |
| `cellNetCtlGetState` | rc2,ssx | implemented | implemented |
| `cellNetCtlInit` | lego,rc2,ssx | implemented | implemented |
| `cellNetCtlNetStartDialogLoadAsync` | lego,rc2,ssx | implemented | implemented |
| `cellNetCtlNetStartDialogUnloadAsync` | lego,rc2,ssx | implemented | implemented |
| `cellNetCtlTerm` | rc2,ssx | implemented | implemented |

### `cellRtc` -- 3 jeu(x) : lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellRtcConvertUtcToLocalTime` | ssx | implemented | LLE |
| `cellRtcGetCurrentClock` | lego,ssx | implemented | LLE |
| `cellRtcGetCurrentClockLocalTime` | lego,rc2,ssx | implemented | LLE |
| `cellRtcGetCurrentTick` | ssx | implemented | LLE |
| `cellRtcGetTick` | ssx | implemented | LLE |
| `cellRtcGetTime_t` | ssx | implemented | LLE |
| `cellRtcSetTick` | ssx | implemented | LLE |
| `cellRtcSetTime_t` | ssx | implemented | LLE |

### `cellSsl` -- 3 jeu(x) : lego, rc2, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellSslCertificateLoader` | lego,rc2,ssx | implemented | LLE |
| `cellSslEnd` | lego,rc2,ssx | partial | LLE |
| `cellSslInit` | lego,rc2,ssx | partial | LLE |

### `cellSaveData` -- 3 jeu(x) : gta, lego, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellSaveDataGetListItem` | lego,ssx | implemented | implemented |
| `cellSaveDataListDelete` | gta | implemented | implemented |

### `sceNpCommerce2` -- 2 jeu(x) : lego, ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `sceNpCommerce2AbortReq` | ssx | stub | implemented |
| `sceNpCommerce2CreateCtx` | lego,ssx | partial | implemented |
| `sceNpCommerce2CreateSessionAbort` | ssx | stub | implemented |
| `sceNpCommerce2CreateSessionFinish` | ssx | partial | implemented |
| `sceNpCommerce2CreateSessionStart` | ssx | implemented | implemented |
| `sceNpCommerce2DestroyCtx` | lego,ssx | implemented | implemented |
| `sceNpCommerce2DestroyGetCategoryContentsResult` | ssx | stub | implemented |
| `sceNpCommerce2DestroyGetProductInfoListResult` | ssx | stub | implemented |
| `sceNpCommerce2DestroyGetProductInfoResult` | ssx | stub | implemented |
| `sceNpCommerce2DestroyReq` | ssx | stub | implemented |
| `sceNpCommerce2DoCheckoutFinishAsync` | ssx | stub | implemented |
| `sceNpCommerce2DoCheckoutStartAsync` | ssx | stub | implemented |
| `sceNpCommerce2DoDlListFinishAsync` | ssx | stub | implemented |
| `sceNpCommerce2DoDlListStartAsync` | ssx | stub | implemented |
| `sceNpCommerce2DoProductBrowseFinishAsync` | lego,ssx | stub | implemented |
| `sceNpCommerce2DoProductBrowseStartAsync` | lego,ssx | stub | implemented |
| `sceNpCommerce2DoProductCodeFinishAsync` | ssx | stub | implemented |
| `sceNpCommerce2DoProductCodeStartAsync` | ssx | stub | implemented |
| `sceNpCommerce2ExecuteStoreBrowse` | lego | stub | implemented |
| `sceNpCommerce2GetBGDLAvailability` | ssx | stub | implemented |
| `sceNpCommerce2GetCategoryContentsCreateReq` | ssx | stub | implemented |
| `sceNpCommerce2GetCategoryContentsGetResult` | ssx | stub | implemented |
| `sceNpCommerce2GetCategoryContentsStart` | ssx | stub | implemented |
| `sceNpCommerce2GetCategoryInfo` | ssx | stub | implemented |
| `sceNpCommerce2GetCategoryInfoFromContentInfo` | ssx | stub | implemented |
| `sceNpCommerce2GetContentInfo` | ssx | stub | implemented |
| `sceNpCommerce2GetGameProductInfo` | ssx | stub | implemented |
| `sceNpCommerce2GetGameProductInfoFromContentInfo` | ssx | stub | implemented |
| `sceNpCommerce2GetGameProductInfoFromGetProductInfoListResult` | ssx | stub | implemented |
| `sceNpCommerce2GetGameSkuInfoFromGameProductInfo` | ssx | stub | implemented |
| `sceNpCommerce2GetProductInfoCreateReq` | ssx | stub | implemented |
| `sceNpCommerce2GetProductInfoGetResult` | ssx | stub | implemented |
| `sceNpCommerce2GetProductInfoListCreateReq` | ssx | stub | implemented |
| `sceNpCommerce2GetProductInfoListGetResult` | ssx | stub | implemented |
| `sceNpCommerce2GetProductInfoListStart` | ssx | stub | implemented |
| `sceNpCommerce2GetProductInfoStart` | ssx | stub | implemented |
| `sceNpCommerce2Init` | lego,ssx | implemented | implemented |
| `sceNpCommerce2InitGetCategoryContentsResult` | ssx | stub | implemented |
| `sceNpCommerce2InitGetProductInfoListResult` | ssx | stub | implemented |
| `sceNpCommerce2InitGetProductInfoResult` | ssx | stub | implemented |
| `sceNpCommerce2SetBGDLAvailability` | ssx | stub | implemented |
| `sceNpCommerce2Term` | ssx | implemented | implemented |

### `cellSysutilAvconfExt` -- 2 jeu(x) : gta, rc2

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellVideoOutGetScreenSize` | rc2 | implemented | implemented |
| `cellVideoOutSetGamma` | gta | implemented | implemented |

### `cellSail` -- 1 jeu(x) : lego

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellSailDescriptorClose` | lego | stub | LLE |
| `cellSailDescriptorOpen` | lego | stub | LLE |
| `cellSailDescriptorSetAutoSelection` | lego | implemented | LLE |
| `cellSailDescriptorSetEs` | lego | stub | LLE |
| `cellSailGraphicsAdapterFinalize` | lego | partial | LLE |
| `cellSailGraphicsAdapterGetFormat` | lego | implemented | LLE |
| `cellSailGraphicsAdapterGetFrame` | lego | partial | LLE |
| `cellSailGraphicsAdapterInitialize` | lego | implemented | LLE |
| `cellSailGraphicsAdapterPtsToTimePosition` | lego | stub | LLE |
| `cellSailGraphicsAdapterSetPreferredFormat` | lego | implemented | LLE |
| `cellSailGraphicsAdapterUpdateAvSync` | lego | stub | LLE |
| `cellSailMemAllocatorInitialize` | lego | implemented | LLE |
| `cellSailPlayerAddDescriptor` | lego | implemented | LLE |
| `cellSailPlayerBoot` | lego | partial | LLE |
| `cellSailPlayerCloseStream` | lego | stub | LLE |
| `cellSailPlayerCreateDescriptor` | lego | partial | LLE |
| `cellSailPlayerDestroyDescriptor` | lego | partial | LLE |
| `cellSailPlayerFinalize` | lego | partial | LLE |
| `cellSailPlayerInitialize` | lego | stub | LLE |
| `cellSailPlayerOpenStream` | lego | stub | LLE |
| `cellSailPlayerRegisterSource` | lego | stub | LLE |
| `cellSailPlayerSetGraphicsAdapter` | lego | implemented | LLE |
| `cellSailPlayerSetRepeatMode` | lego | implemented | LLE |
| `cellSailPlayerSetSoundAdapter` | lego | implemented | LLE |
| `cellSailPlayerStart` | lego | stub | LLE |
| `cellSailPlayerStop` | lego | stub | LLE |
| `cellSailSoundAdapterFinalize` | lego | implemented | LLE |
| `cellSailSoundAdapterGetFormat` | lego | implemented | LLE |
| `cellSailSoundAdapterGetFrame` | lego | partial | LLE |
| `cellSailSoundAdapterInitialize` | lego | implemented | LLE |
| `cellSailSoundAdapterSetPreferredFormat` | lego | implemented | LLE |
| `cellSailSoundAdapterUpdateAvSync` | lego | stub | LLE |
| `cellSailSourceFinalize` | lego | stub | LLE |
| `cellSailSourceInitialize` | lego | stub | LLE |
| `cellSailSourceNotifyCallCompleted` | lego | stub | LLE |
| `cellSailSourceNotifyInputEos` | lego | stub | LLE |
| `cellSailSourceNotifyStreamOut` | lego | stub | LLE |

### `cellVoice` -- 1 jeu(x) : rc2

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellVoiceConnectIPortToOPort` | rc2 | partial | implemented |
| `cellVoiceCreateNotifyEventQueue` | rc2 | implemented | implemented |
| `cellVoiceCreatePort` | rc2 | implemented | implemented |
| `cellVoiceDeletePort` | rc2 | implemented | implemented |
| `cellVoiceDisconnectIPortFromOPort` | rc2 | partial | implemented |
| `cellVoiceEnd` | rc2 | implemented | implemented |
| `cellVoiceGetMuteFlag` | rc2 | implemented | implemented |
| `cellVoiceGetPortInfo` | rc2 | stub | implemented |
| `cellVoiceInit` | rc2 | partial | implemented |
| `cellVoiceReadFromOPort` | rc2 | stub | implemented |
| `cellVoiceResetPort` | rc2 | stub | implemented |
| `cellVoiceSetMuteFlag` | rc2 | implemented | implemented |
| `cellVoiceSetNotifyEventQueue` | rc2 | implemented | implemented |
| `cellVoiceSetPortAttr` | rc2 | stub | implemented |
| `cellVoiceStart` | rc2 | implemented | implemented |
| `cellVoiceStop` | rc2 | implemented | implemented |
| `cellVoiceWriteToIPort` | rc2 | stub | implemented |

### `cellSync2` -- 1 jeu(x) : gta

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `_cellSync2MutexAttributeInitialize` | gta | implemented | implemented |
| `_cellSync2SemaphoreAttributeInitialize` | gta | implemented | implemented |
| `cellSync2MutexEstimateBufferSize` | gta | stub | implemented |
| `cellSync2MutexFinalize` | gta | stub | implemented |
| `cellSync2MutexInitialize` | gta | stub | implemented |
| `cellSync2MutexLock` | gta | stub | implemented |
| `cellSync2MutexUnlock` | gta | stub | implemented |
| `cellSync2SemaphoreAcquire` | gta | stub | implemented |
| `cellSync2SemaphoreFinalize` | gta | stub | implemented |
| `cellSync2SemaphoreGetCount` | gta | stub | implemented |
| `cellSync2SemaphoreInitialize` | gta | stub | implemented |
| `cellSync2SemaphoreRelease` | gta | stub | implemented |
| `cellSync2SemaphoreTryAcquire` | gta | stub | implemented |

### `cellUsbd` -- 1 jeu(x) : lego

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellUsbdClosePipe` | lego | stub | implemented |
| `cellUsbdControlTransfer` | lego | stub | implemented |
| `cellUsbdEnd` | lego | stub | implemented |
| `cellUsbdInit` | lego | stub | implemented |
| `cellUsbdInterruptTransfer` | lego | stub | implemented |
| `cellUsbdOpenPipe` | lego | stub | implemented |
| `cellUsbdRegisterExtraLdd` | lego | stub | implemented |
| `cellUsbdScanStaticDescriptor` | lego | stub | implemented |
| `cellUsbdSetPrivateData` | lego | stub | implemented |
| `cellUsbdSetThreadPriority2` | lego | stub | implemented |
| `cellUsbdUnregisterExtraLdd` | lego | stub | implemented |

### `cellSearchUtility` -- 1 jeu(x) : ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellSearchEnd` | ssx | partial | implemented |
| `cellSearchFinalize` | ssx | partial | implemented |
| `cellSearchGetContentInfoByContentId` | ssx | implemented | implemented |
| `cellSearchGetContentInfoByOffset` | ssx | implemented | implemented |
| `cellSearchGetMusicSelectionContext` | ssx | partial | implemented |
| `cellSearchGetOffsetByContentId` | ssx | implemented | implemented |
| `cellSearchInitialize` | ssx | implemented | implemented |
| `cellSearchStartContentSearch` | ssx | partial | implemented |
| `cellSearchStartContentSearchInList` | ssx | partial | implemented |
| `cellSearchStartListSearch` | ssx | partial | implemented |

### `cellMic` -- 1 jeu(x) : ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellMicClose` | ssx | implemented | implemented |
| `cellMicEnd` | ssx | partial | implemented |
| `cellMicGetSignalState` | ssx | partial | implemented |
| `cellMicInit` | ssx | implemented | implemented |
| `cellMicIsAttached` | ssx | partial | implemented |
| `cellMicOpen` | ssx | implemented | implemented |
| `cellMicRead` | ssx | implemented | implemented |
| `cellMicSetSignalAttr` | ssx | stub | implemented |
| `cellMicStart` | ssx | implemented | implemented |

### `cellAdec` -- 1 jeu(x) : ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellAdecClose` | ssx | implemented | refused |
| `cellAdecDecodeAu` | ssx | implemented | refused |
| `cellAdecEndSeq` | ssx | implemented | refused |
| `cellAdecGetPcm` | ssx | implemented | refused |
| `cellAdecGetPcmItem` | ssx | implemented | refused |
| `cellAdecOpen` | ssx | implemented | refused |
| `cellAdecQueryAttr` | ssx | implemented | refused |
| `cellAdecStartSeq` | ssx | implemented | refused |

### `cellCelpEnc` -- 1 jeu(x) : ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellCelpEncClose` | ssx | stub | refused |
| `cellCelpEncEncodeFrame` | ssx | stub | refused |
| `cellCelpEncEnd` | ssx | stub | refused |
| `cellCelpEncGetAu` | ssx | stub | refused |
| `cellCelpEncOpen` | ssx | stub | refused |
| `cellCelpEncQueryAttr` | ssx | stub | refused |
| `cellCelpEncStart` | ssx | stub | refused |
| `cellCelpEncWaitForOutput` | ssx | stub | refused |

### `cellPamf` -- 1 jeu(x) : lego

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellPamfGetHeaderSize` | lego | implemented | implemented |
| `cellPamfReaderGetNumberOfStreams` | lego | implemented | implemented |
| `cellPamfReaderGetPresentationEndTime` | lego | implemented | implemented |
| `cellPamfReaderGetStreamInfo` | lego | implemented | implemented |
| `cellPamfReaderGetStreamTypeAndChannel` | lego | implemented | implemented |
| `cellPamfReaderInitialize` | lego | implemented | implemented |
| `cellPamfReaderSetStreamWithIndex` | lego | implemented | implemented |
| `cellPamfStreamTypeToEsFilterId` | lego | implemented | implemented |

### `cellMusicDecodeUtility` -- 1 jeu(x) : ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellMusicDecodeFinalize2` | ssx | partial | implemented |
| `cellMusicDecodeGetContentsId2` | ssx | partial | implemented |
| `cellMusicDecodeGetDecodeStatus2` | ssx | partial | implemented |
| `cellMusicDecodeInitialize2` | ssx | implemented | implemented |
| `cellMusicDecodeRead2` | ssx | implemented | implemented |
| `cellMusicDecodeSetDecodeCommand2` | ssx | implemented | implemented |
| `cellMusicDecodeSetSelectionContext2` | ssx | partial | implemented |

### `sceNpTus` -- 1 jeu(x) : rc2

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `sceNpTusCreateTitleCtx` | rc2 | implemented | implemented |
| `sceNpTusInit` | rc2 | implemented | implemented |
| `sceNpTusTerm` | rc2 | implemented | implemented |

### `sceNpClans` -- 1 jeu(x) : rc2

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `sceNpClansInit` | rc2 | implemented | implemented |
| `sceNpClansTerm` | rc2 | implemented | implemented |

### `cellBGDLUtility` -- 1 jeu(x) : ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellBGDLGetInfo2` | ssx | stub | implemented |

### `cellHttpUtil` -- 1 jeu(x) : lego

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellHttpUtilParseUri` | lego | implemented | LLE |

### `cellL10n` -- 1 jeu(x) : rc2

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `L10nConvertStr` | rc2 | implemented | implemented |

### `cellSync` -- 1 jeu(x) : ssx

| fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|
| `cellSyncMutexInitialize` | ssx | implemented | LLE |

## 2bis. Fonctions importees par trois ou quatre jeux

Le meme tri que la section 1, mais au niveau de la fonction : c'est la
liste des points d'entree qu'un portage deplacerait s'il changeait de
titre. `chez nous` reprend la resolution reelle : export LLE, handler HLE,
ou rien.

| module | fonction | jeux | RPCS3 | chez nous |
|---|---|---|---|---|
| `cellAudio` | `cellAudioGetPortConfig` | 4 | implemented | implemented |
| `cellAudio` | `cellAudioInit` | 4 | implemented | implemented |
| `cellAudio` | `cellAudioPortClose` | 4 | implemented | implemented |
| `cellAudio` | `cellAudioPortOpen` | 4 | partial | implemented |
| `cellAudio` | `cellAudioPortStart` | 4 | implemented | implemented |
| `cellAudio` | `cellAudioPortStop` | 4 | implemented | implemented |
| `cellAudio` | `cellAudioQuit` | 4 | implemented | implemented |
| `cellGame` | `cellGameBootCheck` | 4 | partial | implemented |
| `cellGame` | `cellGameContentPermit` | 4 | implemented | implemented |
| `cellGame` | `cellGameCreateGameData` | 4 | implemented | implemented |
| `cellGame` | `cellGameDataCheck` | 4 | partial | implemented |
| `cellGame` | `cellGameGetParamString` | 4 | partial | implemented |
| `cellGcmSys` | `_cellGcmFunc15` | 4 | stub | LLE |
| `cellGcmSys` | `_cellGcmInitBody` | 4 | partial | LLE |
| `cellGcmSys` | `_cellGcmSetFlipCommand` | 4 | partial | LLE |
| `cellGcmSys` | `_cellGcmSetFlipCommandWithWaitLabel` | 4 | partial | LLE |
| `cellGcmSys` | `cellGcmAddressToOffset` | 4 | implemented | LLE |
| `cellGcmSys` | `cellGcmGetConfiguration` | 4 | implemented | LLE |
| `cellGcmSys` | `cellGcmGetControlRegister` | 4 | implemented | LLE |
| `cellGcmSys` | `cellGcmGetLabelAddress` | 4 | implemented | LLE |
| `cellGcmSys` | `cellGcmGetTiledPitchSize` | 4 | implemented | LLE |
| `cellGcmSys` | `cellGcmSetDisplayBuffer` | 4 | implemented | LLE |
| `cellGcmSys` | `cellGcmSetFlipMode` | 4 | implemented | LLE |
| `cellGcmSys` | `cellGcmSetVBlankHandler` | 4 | implemented | LLE |
| `cellSysmodule` | `cellSysmoduleLoadModule` | 4 | implemented | LLE |
| `cellSysutil` | `cellAudioOutConfigure` | 4 | implemented | implemented |
| `cellSysutil` | `cellMsgDialogOpen2` | 4 | implemented | implemented |
| `cellSysutil` | `cellSysutilCheckCallback` | 4 | implemented | implemented |
| `cellSysutil` | `cellSysutilGetSystemParamInt` | 4 | partial | implemented |
| `cellSysutil` | `cellSysutilRegisterCallback` | 4 | implemented | implemented |
| `cellSysutil` | `cellVideoOutConfigure` | 4 | partial | implemented |
| `cellSysutil` | `cellVideoOutGetResolution` | 4 | implemented | implemented |
| `cellSysutil` | `cellVideoOutGetState` | 4 | implemented | implemented |
| `sceNpTrophy` | `sceNpTrophyCreateContext` | 4 | implemented | implemented |
| `sceNpTrophy` | `sceNpTrophyCreateHandle` | 4 | implemented | implemented |
| `sceNpTrophy` | `sceNpTrophyGetRequiredDiskSpace` | 4 | implemented | implemented |
| `sceNpTrophy` | `sceNpTrophyInit` | 4 | implemented | implemented |
| `sceNpTrophy` | `sceNpTrophyRegisterContext` | 4 | partial | implemented |
| `sceNpTrophy` | `sceNpTrophyUnlockTrophy` | 4 | partial | implemented |
| `sysPrxForUser` | `_sys_process_at_Exitspawn` | 4 | implemented | LLE |
| `sysPrxForUser` | `_sys_process_atexitspawn` | 4 | implemented | LLE |
| `sysPrxForUser` | `sys_initialize_tls` | 4 | partial | LLE |
| `sysPrxForUser` | `sys_lwmutex_create` | 4 | implemented | LLE |
| `sysPrxForUser` | `sys_lwmutex_destroy` | 4 | implemented | LLE |
| `sysPrxForUser` | `sys_lwmutex_lock` | 4 | implemented | LLE |
| `sysPrxForUser` | `sys_lwmutex_unlock` | 4 | implemented | LLE |
| `sysPrxForUser` | `sys_ppu_thread_create` | 4 | implemented | LLE |
| `sysPrxForUser` | `sys_ppu_thread_exit` | 4 | implemented | LLE |
| `sysPrxForUser` | `sys_ppu_thread_get_id` | 4 | implemented | LLE |
| `sysPrxForUser` | `sys_process_exit` | 4 | partial | LLE |
| `sysPrxForUser` | `sys_prx_exitspawn_with_level` | 4 | partial | LLE |
| `sysPrxForUser` | `sys_prx_register_library` | 4 | implemented | LLE |
| `sysPrxForUser` | `sys_time_get_system_time` | 4 | implemented | LLE |
| `sys_fs` | `cellFsClose` | 4 | implemented | LLE |
| `sys_fs` | `cellFsFstat` | 4 | implemented | LLE |
| `sys_fs` | `cellFsLseek` | 4 | implemented | LLE |
| `sys_fs` | `cellFsMkdir` | 4 | partial | LLE |
| `sys_fs` | `cellFsOpen` | 4 | partial | LLE |
| `sys_fs` | `cellFsRead` | 4 | implemented | LLE |
| `sys_fs` | `cellFsStat` | 4 | partial | LLE |
| `sys_fs` | `cellFsUnlink` | 4 | partial | LLE |
| `sys_fs` | `cellFsWrite` | 4 | implemented | LLE |
| `sys_io` | `cellPadGetData` | 4 | implemented | implemented |
| `sys_io` | `cellPadGetInfo2` | 4 | implemented | implemented |
| `sys_io` | `cellPadInit` | 4 | implemented | implemented |
| `sys_io` | `cellPadSetActDirect` | 4 | partial | implemented |
| `sys_io` | `cellPadSetPortSetting` | 4 | implemented | implemented |
| `cellGame` | `cellGameContentErrorDialog` | 3 | implemented | implemented |
| `cellGame` | `cellGameGetParamInt` | 3 | partial | implemented |
| `cellGame` | `cellGameGetSizeKB` | 3 | partial | implemented |
| `cellGame` | `cellGameSetParamString` | 3 | implemented | implemented |
| `cellGcmSys` | `cellGcmBindTile` | 3 | implemented | LLE |
| `cellGcmSys` | `cellGcmGetDefaultCommandWordSize` | 3 | implemented | LLE |
| `cellGcmSys` | `cellGcmGetDefaultSegmentWordSize` | 3 | implemented | LLE |
| `cellGcmSys` | `cellGcmGetLastFlipTime` | 3 | implemented | LLE |
| `cellGcmSys` | `cellGcmResetFlipStatus` | 3 | implemented | LLE |
| `cellGcmSys` | `cellGcmSetDefaultFifoSize` | 3 | stub | LLE |
| `cellGcmSys` | `cellGcmSetTileInfo` | 3 | implemented | LLE |
| `cellGcmSys` | `cellGcmUnbindTile` | 3 | implemented | LLE |
| `cellHttp` | `cellHttpInit` | 3 | implemented | LLE |
| `cellHttp` | `cellHttpsInit` | 3 | partial | LLE |
| `cellNetCtl` | `cellNetCtlGetInfo` | 3 | stub | implemented |
| `cellNetCtl` | `cellNetCtlInit` | 3 | implemented | implemented |
| `cellNetCtl` | `cellNetCtlNetStartDialogLoadAsync` | 3 | implemented | implemented |
| `cellNetCtl` | `cellNetCtlNetStartDialogUnloadAsync` | 3 | implemented | implemented |
| `cellRtc` | `cellRtcGetCurrentClockLocalTime` | 3 | implemented | LLE |
| `cellSsl` | `cellSslCertificateLoader` | 3 | implemented | LLE |
| `cellSsl` | `cellSslEnd` | 3 | partial | LLE |
| `cellSsl` | `cellSslInit` | 3 | partial | LLE |
| `cellSysmodule` | `cellSysmoduleUnloadModule` | 3 | implemented | LLE |
| `cellSysutil` | `cellAudioOutGetSoundAvailability` | 3 | partial | implemented |
| `cellSysutil` | `cellSaveDataAutoLoad2` | 3 | implemented | implemented |
| `cellSysutil` | `cellSaveDataListAutoLoad` | 3 | implemented | implemented |
| `cellSysutil` | `cellSaveDataListLoad2` | 3 | stub | implemented |
| `cellSysutil` | `cellSaveDataListSave2` | 3 | implemented | implemented |
| `cellSysutil` | `cellSysCacheMount` | 3 | implemented | implemented |
| `cellSysutil` | `cellVideoOutGetDeviceInfo` | 3 | partial | implemented |
| `cellSysutil` | `cellVideoOutGetResolutionAvailability` | 3 | implemented | implemented |
| `sceNp` | `sceNpInit` | 3 | implemented | implemented |
| `sceNp` | `sceNpLookupCreateTitleCtx` | 3 | implemented | implemented |
| `sceNp` | `sceNpLookupCreateTransactionCtx` | 3 | implemented | implemented |
| `sceNp` | `sceNpLookupDestroyTransactionCtx` | 3 | implemented | implemented |
| `sceNp` | `sceNpLookupInit` | 3 | implemented | implemented |
| `sceNp` | `sceNpLookupTerm` | 3 | implemented | implemented |
| `sceNp` | `sceNpManagerGetContentRatingFlag` | 3 | partial | implemented |
| `sceNp` | `sceNpManagerGetNpId` | 3 | implemented | implemented |
| `sceNp` | `sceNpManagerGetStatus` | 3 | implemented | implemented |
| `sceNp` | `sceNpManagerRegisterCallback` | 3 | implemented | implemented |
| `sceNp` | `sceNpManagerUnregisterCallback` | 3 | implemented | implemented |
| `sceNpTrophy` | `sceNpTrophyDestroyContext` | 3 | implemented | implemented |
| `sceNpTrophy` | `sceNpTrophyDestroyHandle` | 3 | partial | implemented |
| `sysPrxForUser` | `sys_lwmutex_trylock` | 3 | implemented | LLE |
| `sys_fs` | `cellFsClosedir` | 3 | implemented | LLE |
| `sys_fs` | `cellFsOpendir` | 3 | partial | LLE |
| `sys_fs` | `cellFsReaddir` | 3 | implemented | LLE |
| `sys_fs` | `cellFsRename` | 3 | partial | LLE |
| `sys_fs` | `cellFsRmdir` | 3 | partial | LLE |
| `sys_io` | `cellPadEnd` | 3 | implemented | implemented |
| `sys_net` | `_sys_net_errno_loc` | 3 | implemented | LLE |
| `sys_net` | `accept` | 3 | - | LLE |
| `sys_net` | `bind` | 3 | - | LLE |
| `sys_net` | `connect` | 3 | - | LLE |
| `sys_net` | `gethostbyname` | 3 | - | LLE |
| `sys_net` | `listen` | 3 | - | LLE |
| `sys_net` | `recv` | 3 | - | LLE |
| `sys_net` | `recvfrom` | 3 | - | LLE |
| `sys_net` | `send` | 3 | - | LLE |
| `sys_net` | `sendto` | 3 | - | LLE |
| `sys_net` | `setsockopt` | 3 | - | LLE |
| `sys_net` | `shutdown` | 3 | - | LLE |
| `sys_net` | `socket` | 3 | - | LLE |
| `sys_net` | `socketclose` | 3 | - | LLE |
| `sys_net` | `sys_net_initialize_network_ex` | 3 | partial | LLE |

## 3. Syscalls lv2

La table RPCS3 est positionnelle : le numero est l'index. `absent` couvre
`null_func` (reserve) et `NULL_FUNC` (nomme, non implemente).

| num | nom | RPCS3 | chez nous | jeux |
|---|---|---|---|---|

Soit 0 numeros servis par un handler RPCS3, 112 reserves
ou absents, sur 112 entrees de table.

Chez nous, 0 des 0 handlers RPCS3 n'ont pas
d'equivalent declare dans `runtime/src/lv2/syscall_table.h`.

## 4. PRX charges en LLE plutot qu'en HLE

Le HLE est pose en defaut: ppu_initialize_modules inscrit pour chaque fonction HLE export_addr = adresse de son stub. Au chargement d'un PRX LLE, ppu_load_exports efface cette valeur par defaut, installe l'adresse de l'export du PRX et reecrit tous les imports deja enregistres (flink.imports). Une fonction marquee MFF_FORCED_HLE garde le HLE: un branchement vers le stub HLE est injecte a l'adresse de l'export LLE. Si ni HLE ni LLE ne fournit le NID, l'import pointe sur l'entree 0 du tableau HLE (index 0 = 'INVALID'); l'appel journalise 'Unregistered function called (LR=0x...)' puis retourne r3=0 et rend la main au LR.

| PRX | flag RPCS3 | sens | raison |
|---|---|---|---|
| /dev_flash/sys/internal/libfs_utility_init.sprx | 1 | HLE | flag 1 (ignore): le PRX n'est pas charge; les imports sont servis par le module HLE statique du meme nom |
| libaacenc.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libaacenc_spurs.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libac3dec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libac3dec2.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libadec.sprx | 1 | HLE | flag 1; HLE cellAdec |
| libadec2.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libadec_internal.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libad_async.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libad_billboard_util.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libad_core.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libapostsrc_mini.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libasfparser2_astd.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libat3dec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libat3multidec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libatrac3multi.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libatrac3plus.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libatxdec.sprx | 1 | HLE | flag 1; HLE cellAtracXdec |
| libatxdec2.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libaudio.sprx | 1 | HLE | flag 1; HLE cellAudio |
| libavcdec.sprx | 0 | LLE | LLE; decodeur H.264 du firmware, cellVdec HLE est une autre couche |
| libavcenc.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libavcenc_small.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libavchatjpgdec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libbeisobmf.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libbemp2sys.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libcamera.sprx | 1 | HLE | flag 1; HLE cellCamera |
| libcelp8dec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libcelp8enc.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libcelpdec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libcelpenc.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libddpdec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libdivxdec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libdmux.sprx | 1 | HLE | flag 1; HLE cellDmux |
| libdmuxpamf.sprx | 1 | HLE | flag 1; HLE cellDmuxPamf |
| libdtslbrdec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libfiber.sprx | 0 | LLE | LLE; fibres du firmware (libfiber, .opd dans son segment data) |
| libfont.sprx | 0 | LLE | LLE; rendu de police du firmware |
| libfontFT.sprx | 0 | LLE | LLE; FreeType du firmware |
| libfreetype.sprx | 0 | LLE | LLE; FreeType du firmware |
| libfreetypeTT.sprx | 0 | LLE | LLE; FreeType TrueType du firmware |
| libfs.sprx | 0 | LLE | LLE; plateau fichiers du firmware, sys_fs est le cote syscall |
| libfs_155.sprx | 0 | LLE | LLE; variante 1.55 de libfs |
| libgcm_sys.sprx | 0 | LLE | LLE; commandes RSX du titre; cellGcmSys HLE ne couvre que l'API de haut niveau |
| libgem.sprx | 1 | HLE | flag 1; HLE cellGem |
| libgifdec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libhttp.sprx | 0 | LLE | LLE; cellHttp HLE est la couche API, le transport est dans le PRX |
| libio.sprx | 1 | HLE | flag 1; HLE cellSysutil/cellIo |
| libjpgdec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libjpgenc.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libkey2char.sprx | 0 | LLE | LLE; table clavier du firmware |
| libl10n.sprx | 0 | LLE | LLE; cellL10n HLE existe mais le PRX reste charge |
| liblv2.sprx | 0 | LLE | LLE inconditionnel au demarrage (load_libs); liblv2_begin/end marquent sa plage de code; ses exports remplacent le HLE fonction par fonction |
| liblv2coredump.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| liblv2dbg_for_cex.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libm2bcdec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libm4aacdec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libm4aacdec2ch.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libm4hdenc.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libm4venc.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libmedi.sprx | 1 | HLE | flag 1; HLE cellMediator |
| libmic.sprx | 1 | HLE | flag 1; HLE cellMic |
| libmp3dec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libmp4.sprx | 0 | LLE | LLE; demux MP4 du firmware |
| libmpl1dec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libmvcdec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libnet.sprx | 0 | LLE | LLE; aucune implementation HLE de libnet, les syscalls passent par sys_net |
| libnetctl.sprx | 1 | HLE | flag 1; HLE cellNetCtl |
| libpamf.sprx | 1 | HLE | flag 1; HLE cellPamf |
| libpngdec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libpngenc.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libresc.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| librtc.sprx | 1 | HLE | flag 1; HLE cellRtc |
| librudp.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libsail.sprx | 0 | LLE | LLE; framework SAIL du firmware |
| libsail_avi.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libsail_rec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libsjvtd.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libsmvd2.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libsmvd4.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libspurs_jq.sprx | 0 | LLE | LLE; job queue SPURS du firmware, cellSpursJq HLE couvre l'API |
| libsre.sprx | 0 | LLE | LLE; moteur regex du firmware, aucun HLE equivalent |
| libssl.sprx | 0 | LLE | LLE; TLS du firmware |
| libsvc1d.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libsync2.sprx | 0 | LLE | LLE; cellSync2 HLE ne couvre qu'une partie de l'API |
| libsysmodule.sprx | 1 | HLE | flag 1, mais charge en LLE au demarrage quand liblv2.sprx est force en HLE; start/stop = sysmoduleModuleStart/Stop |
| libsysutil.sprx | 1 | HLE | flag 1; le chemin HLE cree un lv2_prx factice via sysutilModuleInit (aucun code du PRX n'est charge) |
| libsysutil_ap.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_authdialog.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_avc2.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_avconf_ext.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_avc_ext.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_bgdl.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_cross_controller.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_dec_psnvideo.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_dtcp_ip.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_game.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_game_exec.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_imejp.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_misc.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_music.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_music_decode.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_music_export.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_np.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_np2.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_np_clans.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_np_commerce2.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_np_eula.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_np_installer.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_np_sns.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_np_trophy.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_np_tus.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_np_util.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_oskdialog_ext.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_pesm.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_photo_decode.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_photo_export.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_photo_export2.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_photo_import.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_photo_network_sharing.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_print.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_rec.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_remoteplay.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_rtcalarm.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_savedata.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_savedata_psp.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_screenshot.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_search.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_storagedata.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_subdisplay.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_syschat.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_sysconf_ext.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_userinfo.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_video_export.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_video_player.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libsysutil_video_upload.sprx | 1 | HLE | flag 1 (famille sysutil): HLE, PRX non charge; les imports sont servis par les modules cell* statiques |
| libusbd.sprx | 0 | LLE | LLE; son chargement positionne libusbd_active |
| libusbpspcm.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |
| libvdec.sprx | 1 | HLE | flag 1; HLE cellVdec (decode video cote PPU) |
| libvoice.sprx | 1 | HLE | flag 1; HLE cellVoice |
| libvpost.sprx | 0 | LLE | LLE; post-traitement video du firmware |
| libvpost2.sprx | 0 | LLE | LLE; variante 2 du post-traitement video |
| libwmadec.sprx | 0 | LLE | flag 0 (LLE): le PRX est decrypte et charge depuis /dev_flash/sys/external, ses exports remplacent le HLE fonction par fonction |

## 5. Methodes RSX

| fiche | methodes | handled | ignored | unimplemented |
|---|---|---|---|---|
| rsx-4097-surface.json | 189 | 145 | 44 | 0 |
| rsx-blit.json | 70 | 24 | 46 | 0 |

Detail par classe : `docs/conformite/scan/rsx-*.json`.

## 6. Canaux et commandes MFC des SPU

| commande MFC | valeur | RPCS3 | note |
|---|---|---|---|
| MFC_PUT_CMD | 0x20 | implemented | Transfert LS->EA de size octets (0..0x4000); mis en file, complete quand il est retire, bit de fence sur son tag. |
| MFC_PUTB_CMD | 0x21 | implemented | PUT avec bit barriere (0x01): bloque tous les tags jusqu'a son achevement. |
| MFC_PUTF_CMD | 0x22 | implemented | PUT avec bit fence (0x02): ordonne par rapport aux commandes precedentes du meme tag. |
| MFC_PUTS_CMD | 0x28 | absent | Variante avec bit 0x08; aucun case, exception 'Unknown command'. |
| MFC_PUTBS_CMD | 0x29 | absent | Idem. |
| MFC_PUTFS_CMD | 0x2a | absent | Idem. |
| MFC_PUTR_CMD | 0x30 | implemented | Traitee comme PUT simple dans le meme case. |
| MFC_PUTRB_CMD | 0x31 | implemented | PUT + barriere. |
| MFC_PUTRF_CMD | 0x32 | implemented | PUT + fence. |
| MFC_GET_CMD | 0x40 | implemented | Transfert EA->LS de size octets (0..0x4000), meme file et meme fence que PUT. |
| MFC_GETB_CMD | 0x41 | implemented | GET + barriere. |
| MFC_GETF_CMD | 0x42 | implemented | GET + fence. |
| MFC_GETS_CMD | 0x48 | absent | Aucun case. |
| MFC_GETBS_CMD | 0x49 | absent | Aucun case. |
| MFC_GETFS_CMD | 0x4a | absent | Aucun case. |
| MFC_PUTL_CMD | 0x24 | implemented | Liste DMA: size octets d'elements (sb/ts/ea) lus depuis EAL, chaque element copie TS octets LS->EA; LSA avance de TS aligne a 16. |
| MFC_PUTLB_CMD | 0x25 | implemented | Liste + barriere. |
| MFC_PUTLF_CMD | 0x26 | implemented | Liste + fence. |
| MFC_PUTRL_CMD | 0x34 | implemented | Liste PUT, meme chemin. |
| MFC_PUTRLB_CMD | 0x35 | implemented | Liste PUT + barriere. |
| MFC_PUTRLF_CMD | 0x36 | implemented | Liste PUT + fence. |
| MFC_GETL_CMD | 0x44 | implemented | Liste DMA EA->LS, memes elements; un element avec bit stall positionne suspend la liste (voir MFC_RdListStallStat). |
| MFC_GETLB_CMD | 0x45 | implemented | Liste GET + barriere. |
| MFC_GETLF_CMD | 0x46 | implemented | Liste GET + fence. |
| MFC_SDCRT_CMD | 0x80 | stub | Acceptee, retour immediat sans effet (decrementer cache). |
| MFC_SDCRTST_CMD | 0x81 | stub | Acceptee, retour immediat sans effet. |
| MFC_SDCRZ_CMD | 0x89 | partial | Groupee avec les transferts PUT/GET simples (copie d'octets), donc executee comme un DMA et non comme l'operation de cache nommee. |
| MFC_SDCRS_CMD | 0x8d | absent | Declaree dans MFC.h, aucun case. |
| MFC_SDCRF_CMD | 0x8f | absent | Declaree dans MFC.h, aucun case. |
| MFC_SNDSIG_CMD | 0xa0 | implemented | Exige size==4; sinon exception. Sinon transfert 4 octets puis completion du tag (signal). |
| MFC_SNDSIGB_CMD | 0xa1 | implemented | SNDSIG + barriere, meme contrainte size==4. |
| MFC_SNDSIGF_CMD | 0xa2 | implemented | SNDSIG + fence, meme contrainte size==4. |
| MFC_PUTLLUC_CMD | 0xb0 | implemented | Ecriture 128 octets LS->EA inconditionnelle, immediate (hors file), statut atomique = 2 (PUTLLUC_SUCCESS). |
| MFC_PUTLLC_CMD | 0xb4 | implemented | Store conditionnel 128 octets; si la reservation est perdue ecrit 1 (PUTLLC_FAILURE), sinon 0 (SUCCESS) et invalide les reservations concurrentes. |
| MFC_PUTQLLUC_CMD | 0xb8 | implemented | PUTLLUC mis en file: differe tant que barrier/fence du meme tag est arme, puis do_putlluc. |
| MFC_BARRIER_CMD | 0xc0 | implemented | Si la file est vide: fence seq_cst immediate; sinon mise en file avec barriere sur tous les tags (mfc_barrier = -1). |
| MFC_EIEIO_CMD | 0xc8 | implemented | Meme chemin que BARRIER_CMD. |
| MFC_SYNC_CMD | 0xcc | implemented | Meme chemin que BARRIER_CMD. |
| MFC_GETLLAR_CMD | 0xd0 | implemented | Reserve 128 octets (adresse alignee -128), copie dans LS et ecrit 4 (GETLLAR_SUCCESS); la perte est signalee ensuite par l'evenement LR, jamais par le statut. |

| canal | numero | RPCS3 | note |
|---|---|---|---|
| MFC_WrMSSyncReq | 9 | absent | Declare dans SPUThread.h mais aucun case dans write_ch_value: WRCH sur ch9 leve 'Unknown/illegal channel in WRCH'. Aucun effet de synchronisation multisource. |
| MFC_RdTagMask | 12 | implemented | RDCH renvoie directement ch_tag_mask (masque courant, 32 bits). |
| MFC_LSA | 16 | implemented | Ecrit ch_mfc_cmd.lsa sans masque; le masque 0x3ffff/0x3ff80 est applique a l'usage. |
| MFC_EAH | 17 | implemented | Ecrit ch_mfc_cmd.eah (demi-mot haut de l'adresse effective). |
| MFC_EAL | 18 | implemented | Ecrit ch_mfc_cmd.eal. |
| MFC_Size | 19 | implemented | Ecrit ch_mfc_cmd.size, tronque a 0xffff; les commandes de transfert refusent > 0x4000 (16 Kio) par exception. |
| MFC_TagID | 20 | implemented | Ecrit ch_mfc_cmd.tag = value & 0x1f: 32 tags (0..31), pas 64. |
| MFC_Cmd | 21 | implemented | Ecrit cmd = value & 0xff puis execute process_mfc_cmd(); RCHCNT renvoie 16 - mfc_size (places libres dans la file). |
| MFC_WrTagMask | 22 | implemented | Ecrit ch_tag_mask; reevalue une attente ANY/ALL en cours et peut remplir ch_tag_stat. |
| MFC_WrTagUpdate | 23 | implemented | 0=IMMEDIATE publie tout de suite le masque complete, 1=ANY attend qu'un tag du masque finisse, 2=ALL attend que tout le masque finisse; >2 ignore (break). |
| MFC_RdTagStat | 24 | implemented | Renvoie ch_tag_stat (masque des tags completes) et remet la valeur a 0; si aucune mise a jour n'est armee la lecture bloque indefiniment. |
| MFC_RdListStallStat | 25 | implemented | Renvoie ch_stall_stat (bits des tags de liste suspendus), puis 0; bloque si vide. |
| MFC_WrListStallAck | 26 | implemented | value & 0x1f; efface le bit de stall du tag, enleve le marqueur 0x80 des entrees de file correspondantes et relance do_mfc. |
| MFC_RdAtomicStat | 27 | implemented | Renvoie le statut atomique (0/1/2/4) et le consomme; sans valeur disponible la lecture bloque indefiniment. |

## 7. Services absents chez nous, par frequence d'usage probable

Deux tableaux. Le premier est MESURE : les modules qu'aucun de nos
quatre ports n'importe et pour lesquels nous n'avons aucun handler. Le
second est une ESTIMATION assumee : l'ordre y vient de ce qu'un titre
PS3 appelle couramment, pas d'une mesure sur nos jeux. Il est la pour
qu'un prochain portage ne decouvre pas le manque en pleine session.

### 7.1 Modules importes par nos jeux et entierement non servis

_Aucun module importe n'est entierement absent._

### 7.2 Estimation : ce qu'un titre PS3 typique appelle

`RPCS3` = etat du module dans le registre RPCS3. `nous` = handlers HLE
que nous avons pour ce module, meme si aucun de nos quatre jeux ne
l'importe. `pourquoi` = la raison de la position, ecrite en clair.

| rang | module | fns RPCS3 | stubs RPCS3 | nous | jeux | pourquoi |
|---|---|---|---|---|---|---|
| 1 | `sys_fs` | 82 | 50 | 0 | 4 | toute lecture de fichier passe par lui ; nos jeux l'importent deja |
| 2 | `cellSysutil` | 220 | 48 | 64 | 4 | file de callbacks, cxml (31 symboles), resolution video |
| 3 | `cellGcmSys` | 100 | 37 | 10 | 4 | initialisation graphique ; deja importe par les quatre |
| 4 | `cellSaveData` | 12 | 8 | 2 | 3 | sauvegarde : premier ecran de presque tout titre |
| 5 | `cellGame` | 15 | 2 | 12 | 4 | PARAM.SFO, game data, disque |
| 6 | `sys_io` | 52 | 0 | 37 | 4 | cellPad/cellKb/cellMouse : toute entree ; contrat de CellPadData |
| 8 | `cellSpurs` | 141 | 44 | 15 | 3 | job system ; deja importe par trois ports |
| 9 | `cellFont` | 85 | 69 | 0 | 0 | texte a l'ecran hors GCM |
| 10 | `cellSearchUtility` | 21 | 0 | 10 | 1 | cellSearch : recherche de contenu / scenes |
| 11 | `cellMusicUtility` | 22 | 0 | 0 | 0 | lecteur de musique du menu |
| 12 | `sceNpTrophy` | 22 | 7 | 14 | 4 | trophees ; importe par trois ports |
| 13 | `cellHttp` | 123 | 120 | 0 | 3 | multijoueur, DLC, telemetrie |
| 14 | `cellSsl` | 99 | 96 | 0 | 3 | TLS au-dessus de cellHttp |
| 15 | `libvdec` | 20 | 5 | 11 | 0 | cellVdec : videos d'intro |
| 16 | `cellPamf` | 25 | 0 | 25 | 1 | demux des videos |
| 17 | `cellAdec` | 10 | 0 | 10 | 1 | audio des videos |
| 18 | `cellMic` | 42 | 22 | 9 | 1 | micro ; jeux de chant |
| 19 | `cellCamera` | 43 | 18 | 0 | 0 | camera ; jeux de danse |
| 20 | `libgem` | 38 | 0 | 0 | 0 | cellGem : PS Move |
| 21 | `cellL10n` | 165 | 122 | 5 | 1 | conversion de codepages japonais/chinois |
| 22 | `cellUsbd` | 29 | 29 | 11 | 1 | peripheriques USB |
| 23 | `cellDaisy` | 52 | 0 | 0 | 0 | cellFs asynchrone |
| 24 | `cellFiber` | 47 | 43 | 48 | 0 | fibres ; utilise par cellSpurs et les jeux Naughty Dog |
| 25 | `cellSync2` | 32 | 28 | 14 | 1 | synchronisation SPU/PPU de seconde generation |
| 26 | `cellSheap` | 18 | 18 | 0 | 0 | tas SPU |
| 27 | `cellVoice` | 35 | 14 | 25 | 1 | voix temps reel |
| 28 | `libsnd3` | 50 | 50 | 0 | 0 | synthese audio |
| 29 | `libsynth2` | 17 | 17 | 0 | 0 | synthese audio |
| 31 | `cellPrintUtility` | 14 | 14 | 0 | 0 | impression / captures |
| 32 | `cellBGDLUtility` | 4 | 4 | 1 | 1 | cellBgdl : telechargement en arriere-plan |
| 33 | `cellSubDisplay` | 11 | 8 | 0 | 0 | PSP/Vita comme second ecran |
| 34 | `cellCrossController` | 1 | 1 | 0 | 0 | Cross-Controller |
| 35 | `cellRtcAlarm` | 5 | 5 | 0 | 0 | reveils programmes |
| 36 | `cellSysconfExtUtility` | 1 | 1 | 0 | 0 | cellSysconf : configuration systeme |
| 37 | `cellSpursJq` | 63 | 63 | 0 | 0 | job queue SPURS |
| 38 | `cellSail` | 124 | 82 | 0 | 1 | lecteur multimedia haut niveau |

Le rang n'est pas une mesure : c'est un jugement sur la frequence
d'appel dans un titre PS3 commercial. La colonne `nous` et la colonne
`jeux` sont, elles, des comptes.

## 8. Limites de ce releve

- Les noms et NIDs viennent du registre RPCS3 ; un NID calcule a partir
  du nom ne prouve pas que la console exporte ce nom, seulement que
  RPCS3 le fait.
- `chez nous` compte une fonction presente, pas une fonction correcte :
  les ecarts de comportement sont dans `01-ecarts.md`.
- L'usage est mesure sur la table d'imports statique des EBOOT ; un
  appel atteint par pointeur de fonction n'y figure pas. Les sites `sc`
  mesures par `tools/inventory.py` donnent un second signal pour lv2.
- Aucune donnee de jeu, aucune cle, aucun `.rap`/`.rif` n'entre ici.

