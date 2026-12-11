# Documents de `docs/conformite/` perimes par les lots recents

Releve du **2026-12-11**, sur `.agents/worktrees/hle-conformite` a HEAD `2bca3e0a`
(20:13). Lecture seule : aucun fichier du depot n'a ete modifie. Le correctif est
`/tmp/opencode/work/docs2/docs2.patch` (33 fichiers, une note datee par fichier,
`git apply -p1` depuis la racine du worktree).

## Methode

Pour chaque document : extraction des affirmations chiffrees (`N imports`,
`N handlers`, `N/M`, `absent`, `present`, `pas de PRX`) puis confrontation a
trois sources de verite :

1. **le code** : `runtime/src/hle/*.cpp` (enregistrements `HLE_FUNC`, macros
   `*_REFUSAL`, `hle::Reg`), recompte avec les regex de
   `tools/conformite_map.py` (`scan_ours_hle`) ;
2. **`docs/conformite/data/console-map.json`** (regenere a 19:35 par
   `tools/conformite_map.py`, `ours_hle = 561`) pour la resolution des 558
   imports distincts des quatre jeux ;
3. **les tables des ports** : `ports/ps3-port-{rc2,ssx,lego-avengers}/port.json`
   (`files.firmware`), `Game/fw/*.elf` et `lift/ppu/table.cpp` (`images[]`,
   exports par module).

Critere de retenue : une affirmation presentee comme l'etat courant, et
contredite aujourd'hui. Les registres datés (tableau commit par commit) et les
rapports de run ne sont pas annotes : ils sont scopes par construction. La liste
des documents examines et non retenus est en fin de fiche.

## Liste

| # | fichier | affirmation du document | etat reel (2026-12-11) | source |
|---|---|---|---|---|
| 1 | `audit/pamf-coverage.md` | « 8/18 », « 10 refus dans le perimetre », « 17 refus au total », « 25 = 8 `HLE_FUNC` + 17 `PAMF_REFUSAL` » | **18/18** : 18 corps `HLE_FUNC` (8 lego + 10 libsail), 0 refus dans le perimetre ; 7 refus seulement, hors perimetre ; 25 NIDs = 18 corps + 7 refus. Le fichier fait 682 lignes, refus a 674-680 | `runtime/src/hle/cellPamf.cpp:49-680` ; commit `1507fff9` |
| 2 | `scan/sail-decision.md` §4 | `cellPamf` « pas de PRX dans fw/4.91, 0 handler » ; `cellAdec` « 0 handler » ; `cellApostSrcMini`, `cellVpost`, `cellMp4`, `cellSailAvi` « module absent, pas de PRX » | Les `.sprx` sont dans `dev_flash/sys/external/` (SELF) et **dechiffres** dans le port lego : `libpamf`, `libapostsrc_mini`, `libvpost`, `libmp4`, `libsail_avi`, `libsail` sont dans `files.firmware` et charges (19 images). `cellPamf` a 18 corps HLE ; `cellAdec` 10 refus HLE | `ls /root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external` ; `ports/ps3-port-lego-avengers/{port.json,Game/fw/,lift/ppu/table.cpp:56-77}` |
| 3 | `audit/ecarts-etat-final.md` | 10.1 « l'override `libsmvd2` est toujours la » ; 10.2 « AVC refuse en `VDEC_ERROR_ARG`, `attr[0]=0` » ; « les cinq ouverts » | Override supprime (`d59122e4`, 20:11) ; codecs non MPEG-2 refuses en `CELL_ENOSYS` sans ecrire `attr` (`d0d73f71`, 20:01) ; il reste 3 ouverts (3.1, 9.1, 10.4) | `runtime/src/hle/cellVdec.cpp:436-482,580-599` ; `git log` |
| 4 | `audit/couverture-finale.md` | 528 cles / 469 `HLE_FUNC` / 55 refus ; 558 imports = 287 corps / 22 refus / **249 absents** ; carte « datee de 17h26, plus a jour » | Carte regeneree 19:35 : 561 cles, 505 `HLE_FUNC`, 56 refus macro ; 558 imports, **0 absent** ; refus restants : adec 8, celp 8, bgdl 1 | `runtime/src/hle/*.cpp` recompte ; `console-map.json` (`games`) |
| 5 | `audit/imports-restants.md` | 273 sans handler, 223 LLE, 44 a coder, 68 charge utile ; 498 enregistrements / 418 `HLE_FUNC` / 76 refus / 31 modules | 0 import sans reponse ; refus restants adec 8 + celp 8 + bgdl 1 ; sources : 505 `HLE_FUNC`, 56 refus | `console-map.json` ; `runtime/src/hle/*.cpp` |
| 6 | `audit/import-priority.md` | Carte du 15:55, « 52 lignes de retard », 216 lignes encore absentes, 165 ouvert ; §2 `cellAdec` « 13 refus, codec en LLE » | Carte 19:35, **0 absent** ; `cellAdec` a 10 refus et `libcelpdec` n'est pas dechiffre ; l'ordre de travail est sans objet | `console-map.json` ; `cellAdec.cpp` ; `scan/adec-justification.md` |
| 7 | `audit/prochains-lots.md` | 42 paires actionnables : sceNp 19, sceNpTus 3, sceNpClans 2, cellUsbd 9, BGDL 1, adec 8 | Tous fermes sauf les refus : adec 8, celp 8, bgdl 1. `sceNp` 49/49, `sceNpTus` 3/3, `sceNpClans` 2/2, `cellUsbd` 11/11 | `console-map.json` ; `cellUsbd.cpp` ; commits `24c0015a`, `2a3b3dd2`, `3d24fff7` |
| 8 | `audit/refus-chemin-reel.md` | 68 refus dans 5 modules (adec 10, usbd 9, com2 23, pamf 7, fiber 19) ; classe 1 = 30, classe 3 = 38 | **57** refus (56 macro + BGDL) : adec 10, celp 10, fiber 19, pamf 7, com2 10, **usbd 0** ; classe 1 = 17, classe 3 = 40 | `runtime/src/hle/*.cpp` ; `cellUsbd.cpp` ; `console-map.json` |
| 9 | `audit/resolve-fallback.md` | La branche « non implemente » pose `r3 = 0` ; recommande `0x8001003F` | Depuis `d4a62e5d` : `CELL_ENOSYS` `0x80010003`, nomme, une fois par slot ; `0x8001003F` n'est pas dans l'enumeration console | `runtime/src/ppu_runtime.cpp:1017-1030` ; `hle_unresolved.cpp` |
| 10 | `audit/sysutil.md` | « 10 fonctions enregistrees sous ce nom », « aucune des 45 `stubs[]` » | `cellSysutil` : **64 handlers**, 48/48 imports servis (dialogues, OSK, savedata) ; dispatcher toujours absent | `runtime/src/hle/cellSysutil.cpp` (+ `cellSaveData.cpp`) ; `console-map.json` |
| 11 | `audit/game.md` | #14 `GetParamInt`, #15 `GetSizeKB`, #17 `DeleteGameData` : « manquant / absent » | Les trois existent ; `cellGame` 12 handlers, **12/12** imports | `runtime/src/hle/cellGame.cpp` |
| 12 | `audit/net.md` | E4 : `*hid` jamais ecrit, handler perdu ; E10 : `cellHttp`/`cellSsl` absents, `r3 = 0` | E4 ferme : `*hid` ecrit, handler stocke ; E10 : `cellHttp` 20/20 et `cellSsl` 3/3 en LLE (`libhttp.elf`, `libssl.elf`) ; E5 reste | `runtime/src/hle/cellNetCtl.cpp:143-178` ; `ports/*/Game/fw/` |
| 13 | `audit/pad.md` | #4 `GetDataExtra` absent ; #20 `cellMouse*` « fichier inexistant, 10 importations r3=0 » | `GetDataExtra` enregistre (`:585`) ; `cellMouse.cpp` 5 handlers, les 5 imports ssx servis | `runtime/src/hle/cellPad.cpp:585` ; `cellMouse.cpp` |
| 14 | `audit/save.md` | `cellSaveDataGetEnableOverlay` : « aucun handler dans le fichier audite » | Handler `:1188-1196`, rend le drapeau memorise `:1175-1185` ; `UserGetListItem`/`UserListDelete` restent absents ; `hddFreeSizeKB` reste constant | `runtime/src/hle/cellSaveData.cpp` ; `savedata_hle.h:318` |
| 15 | `audit/ui-policy-review.md` | D5 : `LIST_SAVE`/`LIST_LOAD` sans handler, `ListLoad2` en stub ; D1 : `ListLoad2` rend NODATA | `ListSave2` `:1540`, `ListLoad2` `:1558`, `UserListSave` `:1571`, `UserListLoad` `:1593`, tous via `list_save_load_op` | `runtime/src/hle/cellSaveData.cpp:1306-1600` |
| 16 | `audit/trophy-duplicates.md` | 8 cles `sceNpTrophy::*` enregistrees deux fois dans `np.cpp` | `np.cpp` : **0** occurrence de `sceNpTrophy` ; les 22 enregistrements sont dans `sceNpTrophy.cpp` | `runtime/src/hle/np.cpp`, `sceNpTrophy.cpp` ; `f8eaf7be`, `845458ce` |
| 17 | `audit/trophy.md` | Deux jeux de handlers, 8 doublons ; `GetTrophyUnlockState`/`GetGameProgress` a reecrire | 14 handlers reels, unicite ; `UnlockState:710` et `GameProgress:756` lisent `TROPUSR.DAT` | `runtime/src/hle/sceNpTrophy.cpp` |
| 18 | `audit/lle-preuve-fs-net-http.md` | `cellHttp` (20), `cellSsl` (3), `cellHttpUtil` (1) « ne sont en LLE nulle part » | LLE 20/20, 3/3, 1/1 ; `sys_fs` 25/25 et `sys_net` 25/25 aussi | `console-map.json` ; `ports/*/Game/fw/` |
| 19 | `audit/lle-preuve-spurs-sail.md` | « 75 imports sans handler HLE » ; `cellSail` « 0/137 dans la table, 37 non liftes » | `cellSail` lifte (lego) : 37/37 en LLE ; `cellSpurs` : 47 imports, 9 avec handler, 38 sans handler HLE — ce chiffre reste exact | `ports/ps3-port-lego-avengers/lift/ppu/table.cpp:69` ; `console-map.json` |
| 20 | `audit/fs.md` | Ecarts 4 (`chmod`), 5 et 6 (`utime`), 29 (`block_size` 821/822) | Corriges par `deb43d5d` ; 821/822 definis `fs.cpp:708-735` (la table de spec `syscall_table.h:425-426` porte encore `0` : retard de la table) | `runtime/src/lv2/fs.cpp` ; `deb43d5d` |
| 21 | `audit/storage-decision.md` | `cellSysutil` « 220 fns, 48 importees, 39 chez nous » | 48 importees, **48 servies** ; les 3 `cellStorageData*` inchangees | `console-map.json` (`modules.cellSysutil`) |
| 22 | `audit/correspondance-finale.md` | OUVERT 18 (HEAD `2c8f23ce`) | 5 apres `ecarts-etat-final` (`d4a62e5d`), 3 apres `d0d73f71`/`d59122e4` | `ecarts-etat-final.md` |
| 23 | `audit/correspondance-ecarts.md` | Colonne « etat code » du registre a la generation | Plusieurs lignes ont change : overlay, `ListSave2`/`ListLoad2`, doublons trophy, http/ssl LLE, codecs vdec | `runtime/src/hle/` ; `console-map.json` |
| 24 | `scan/celp-justification.md` | « 8 imports ssx, aucun handler » | 10 exports enregistres en `CELL_ENOSYS` (`CELP_REFUSAL`), dont les 8 imports ssx | `runtime/src/hle/cellCelpEnc.cpp:77-150` ; `24c0015a` |
| 25 | `scan/usbd-impl.md` | « les 9 refus de lego » | 11 handlers reels (etat « bus vide »), 11/11 imports, 0 `REFUSAL` dans le fichier | `runtime/src/hle/cellUsbd.cpp` ; `3d24fff7`, `f05b5325` |
| 26 | `scan/npcommerce-impl.md` | « les 16 refus » | 42/42 imports servis par des corps ; 10 refus restants sur des NIDs non importes | `runtime/src/hle/sceNpCommerce2.cpp:683-692` ; `console-map.json` |
| 27 | `scan/npcommerce-detail.md` | « les 9 fonctions restantes » | Les 9 ont un corps reel (`GetProductInfoList*`, `InitGetProductInfoListResult`, `DoCheckoutFinishAsync`, ...) | `runtime/src/hle/sceNpCommerce2.cpp` |
| 28 | `scan/listload2-impl.md` | `cellSaveDataListLoad2` « stub » a ecrire | Vrai handler `:1558`, partage `list_save_load_op` | `runtime/src/hle/cellSaveData.cpp` |
| 29 | `scan/music-port.md` | « la carte est perimee des le port », `00-inventaire` dit `absent` et `0/7` | Carte 19:35 : `cellMusicDecodeUtility` 7/7, 7 handlers ; `00-inventaire.md:58` = `7/7` | `console-map.json` ; `00-inventaire.md:58` |
| 30 | `scan/sysnet-resolution.md` | « le trou est reel pour les trois ports », ils « ne chargent pas `libnet` en LLE » | `libnet.elf` charge par les trois ports ; 25/25 imports en LLE | `ports/*/Game/fw/libnet.elf` ; `console-map.json` |
| 31 | `scan/http-decision.md` | « `r3 = 0` est exactement `CELL_OK` aujourd'hui », `CreateClient` doit ecrire | `libnet`, `librtc`, `libssl`, `libhttp` liftes : 20/20, 3/3, 1/1 en LLE | `ports/*/Game/fw/` ; `console-map.json` |
| 32 | `scan/reasons-rapport.md` | `cellCelpEnc` « libcelpenc.sprx encore chiffre » ; `cellSail`/`cellHttp` « pas charge » | `libcelpenc` se dechiffre (ELF 93 632 o, 10 exports) ; les raisons sail/http corrigees par `2bca3e0a` ; la ligne celp reste fausse | `runtime/src/hle_unresolved.cpp:103-124` ; `scan/celp-justification.md` |
| 33 | `01-ecarts.md` | Ecarts overlay, `LIST_*`, `AddHandler`, `cellHttp`/`cellSsl`, `cellVdec` AVC | Fermes (voir la note du patch) ; restent cxml, StRead/Aio, spurs Queue/LFQueue, MFC | commits `d3802eb1`, `98a0fb2f`, `f8eaf7be`, `d0d73f71`, `d59122e4`, `deb43d5d` |

## Documents examines et non retenus

- `00-inventaire.md` et `data/console-map.json` : **generes** par
  `tools/conformite_map.py`, deja regeneres a 19:35. Non edites a la main.
- `audit/etat-preuves.md`, `audit/sandbox-suites.md` : registres dates
  (snapshot `2b1a606b`, run a `b3b93408`). Le second compte 133 `add_test` ; le
  `CMakeLists.txt` en porte 139 aujourd'hui, mais c'est un compte rendu de run,
  pas un etat affirme.
- `audit/spurs.md`, `audit/fiber-refusals.md`, `audit/pamf-review2.md`,
  `audit/adec-justification.md`, `audit/mic-rapport.md`, `audit/guards-rapport.md` :
  chiffres verifies exacts (15 handlers cellSpurs et 38 restants, 19 refus
  cellFiber, 18 corps pamf et 7 refus hors perimetre, 10 refus adec).
- `audit/save-review.md`, `userlist-review.md`, `sizekb-review.md`,
  `pad-lld-review.md`, `msgdialog-review.md`, `usbd-review.md` : revues de
  commits precis, dont les defauts ont ete corriges par le commit revu lui-meme.
- `scan/np3-rapport.md`, `nprest-rapport.md`, `redisp-rapport.md`,
  `rvdec2-rapport.md`, `spu91-rapport.md`, `sync-rapport.md`, `bgdl-rapport.md`,
  `rtc-impl.md`, `search-impl.md`, `mouse-impl.md`, `mic-impl.md` : rapports
  d'integration de lots deja landes, scopes par leur commit.
- `scan/lle-path.md`, `scan/sysmodule-justification.md`, `decisions/ui-systeme.md` :
  pas d'affirmation chiffree contredite (le premier decrit le mecanisme, pas un
  compte).

## Observations hors documents

1. **`runtime/src/lv2/syscall_table.h:425-426`** porte le drapeau `0` pour
   `sys_fs_fget_block_size` (821) et `sys_fs_get_block_size` (822), alors que
   `LV2_SYSCALL(821/822)` est enregistre dans `runtime/src/lv2/fs.cpp:708-735`.
   Le dispatch fonctionne ; c'est la table de specification qui est en retard, et
   `scan_ours_syscalls` la lit, donc le compte « 193/454 syscalls » sous-estime.
   A corriger dans la table (hors perimetre de ce patch).
2. **`tools/conformite_map.py` compte 561 cles HLE** dont une pseudo-cle
   `("cellCelpEnc","export")` lue dans le gabarit `CELP_REFUSAL` ; les
   enregistrements reels sont 560. Tous les documents citent 561 : les notes du
   patch le disent « au comptage du generateur ».
3. **`fw/4.91/` n'existe pas dans ce worktree** : la phrase de `sail-decision.md`
   « pas de PRX dans fw/4.91/ » n'a pas pu etre verifiee a la lettre. Elle est en
   revanche contredite au niveau qui compte : `dev_flash/sys/external/` contient
   les SELF et le port lego les a dechiffres et charges.
4. **`libdmux.sprx`** existe dans `dev_flash` mais n'est lifté par aucun port :
   la ligne `cellDmux` de `sail-decision.md` (« 0 handler ») reste vraie cote
   HLE, et le PRX n'est pas disponible pour un lift sans dechiffrement.

## Application du patch

```
cd /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite
git apply --check -p1 /tmp/opencode/work/docs2/docs2.patch   # verifie
git apply -p1 /tmp/opencode/work/docs2/docs2.patch
```

Chaque note commence par `> **Mis a jour le 2026-12-11**` et ne reecrit pas la
fiche : elle dit l'etat mesure et sa source. 33 fichiers, 571 lignes de patch.
