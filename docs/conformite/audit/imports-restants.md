# Priorité — les imports de jeu sans handler HLE

> **Mis a jour le 2026-12-11** : **aucun import ne reste sans reponse**. Sur les
> 558 paires distinctes, la cle `games` de la carte ne porte plus aucune ligne
> `absent` ; les refus nommes qui subsistent sur des imports sont `cellAdec` (8),
> `cellCelpEnc` (8) et `cellBGDLUtility` (1). Les comptes de §0 (« 273 sans
> handler », « 223 LLE », « 44 a coder », « 68 charge utile ») et de §1.3
> (« 418 `HLE_FUNC` », « 76 refus », « 498 enregistrements, 31 modules ») sont
> perimes : les sources comptent 505 `HLE_FUNC` et 56 refus par macro.
> Source : `runtime/src/hle/*.cpp`, `console-map.json` cle `games`.

Rôle : analyste. Aucune modification du dépôt, aucun build, aucun test, aucun
jeu lancé. Seules commandes exécutées : `timeout 60 rg` sur `runtime/src/hle/`
et `ulimit -v 2000000 && timeout 60 python3` en lecture sur
`docs/conformite/data/console-map.json` (2,1 Mo). Le script de jointure est
resté hors du dépôt, dans `/tmp/opencode/final.py`.

Arbre : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`.

---

## 0. Résumé

**975 lignes d'import, 0 variable, 558 imports distincts `(module, nom)`,
273 sans handler.** Sur ces 273, **223 relèvent d'un module décidé en LLE** et
6 de `cellSysmodule` (carte LLE) : il reste **44 imports réellement à coder**.
En ajoutant les **24 imports servis seulement par un refus explicite**
(`ENOSYS`) dans des modules HLE, la charge utile est de **68 imports, répartis
en 10 modules**.

Le classement ci-dessous ne suit pas les 196 imports distincts que la carte dit
« absents » : il suit le grep vivant des handlers, parce que la carte est en
retard sur cinq modules (§ 1.4). Trois lots suffisent à couvrir les deux tiers des NID
actionnables : `sceNp` (19), `sceNpCommerce2` (16), `cellMic` (9).

---

## 1. Méthode et provenance

### 1.1 Les imports

Source : `docs/conformite/data/console-map.json`, clé `games`, quatre jeux.

| jeu | lignes d'import |
|---|---|
| `rc2` | 242 |
| `ssx` | 336 |
| `lego` | 281 |
| `gta` | 116 |
| **total** | **975** |

### 1.2 Les variables sont un ensemble vide

Vérifié deux fois : les quatre inventaires d'origine (`/tmp/opencode/inv/*.json`)
portent `variables: 0` pour chacun des quatre EBOOT, et les 975 lignes de la
carte ont toutes exactement cinq clés (`module`, `name`, `nid`, `ours`,
`where`) — le champ `variable` que `tools/conformite_map.py:318-320` ajoute
n'apparaît nulle part. **Aucune ligne n'a donc été écartée au titre des
variables** ; la consigne est satisfaite par constat, pas par filtrage.

### 1.3 Les handlers

Le grep ne se fie pas au nom du fichier. Trois formes d'enregistrement existent
dans `runtime/src/hle/*.cpp` :

| forme | occurrences | exemple |
|---|---|---|
| `HLE_FUNC(module, nom)` | **418** (419 chaînes, 1 dans un commentaire de `np.cpp`) | `cellGame.cpp` |
| macros de refus `FIBER/PAMF/ADEC/USBD/COM2_REFUSAL(nom)` | 76 | `cellUsbd.cpp:47-55` |
| `hle::Reg hreg_…("module","nom",fn)` direct | 4 | `np.cpp:77-80` (`sys_net`) |

Soit 498 enregistrements, 494 noms distincts, 31 modules enregistrés.
La jointure se fait d'abord sur le couple `(module, nom)`, puis sur le nom seul
comme la consigne le demande ; **les deux donnent le même résultat** : aucun
handler n'est enregistré sous un autre module que celui de l'import.

Les refus explicites sont comptés **à part** : un `*_REFUSAL` est un handler
(il nomme l'import et rend `ENOSYS`, conformément à « never a fake success »)
mais il n'implémente pas la fonction. Un import « sans handler » ci-dessous
n'a donc **ni** `HLE_FUNC`, **ni** `hle::Reg`, **ni** refus.

### 1.4 Deux réserves de lecture, mesurées

**La carte est en retard sur le grep vivant.** 30 imports que la carte dit
`absent` ont un handler réellement enregistré :

| module | imports | carte | grep vivant |
|---|---|---|---|
| `cellSearchUtility` | 10 | absent | `cellSearchUtility.cpp:61-130` |
| `cellMusicDecodeUtility` | 7 | absent | `cellMusicDecode.cpp:56-205` |
| `sys_io` | 5 | absent | `cellPad.cpp`, `cellKb.cpp`, `cellMouse.cpp` |
| `sys_net` | 4 | absent | `np.cpp:77-80` |
| `cellRtc` | 4 | absent | `cellRtc.cpp` |

Ces cinq modules ne figurent donc pas dans la liste des sans-handler. C'est le
grep qui fait foi, comme demandé.

**Le « 137 » de `audit/resolve-fallback.md` n'est pas reproductible sur cette
carte.** Le document d'audit annonce 268 lignes `absent` dont 137
`implemented` ; la carte actuelle donne **251 lignes `absent` (196 distinctes)**.
La jointure `(module, nom)` — et la jointure par NID donnent le même résultat —
classe ces 251 lignes en : **72 `implemented`**, 44 `partial`, 85 `stub`,
50 sans ligne RPCS3. L'écart est une différence de version de la carte, pas une
erreur de méthode ; le classement ci-dessous ne dépend d'aucun de ces totaux.

---

## 2. Compteurs exacts

| mesure | valeur |
|---|---|
| lignes d'import (4 jeux) | **975** |
| variables | **0** |
| imports distincts `(module, nom)` | **558** |
| … avec un handler réel | **252** |
| … avec un refus explicite seulement | **33** |
| … sans aucun handler | **273** |
| dont module décidé LLE | **223** |
| dont `cellSysmodule` (carte LLE, PRX flag 1) | **6** |
| **sans handler, hors décision LLE** | **44** |
| refus explicites dans un module HLE | **24** |
| **à implémenter réellement** | **68** |
| exclus au titre du LLE | **238** (229 sans handler + 9 refus) |

Répartition des 68 par jeu (un import compte dans chaque jeu qui l'importe) :

| jeu | imports actionnables |
|---|---|
| `ssx` | 48 |
| `rc2` | 19 |
| `lego` | 7 |
| `gta` | 2 |

---

## 3. Les 44 imports sans handler, hors décision LLE

Tri : nombre de jeux importateurs décroissant, puis module alphabétique, puis
nom. Le fichier cible est celui qui porte déjà le module ; « nouveau fichier »
signifie qu'aucun `HLE_FUNC` de ce module n'existe.

| # | module | nom | NID | jeux | fichier cible |
|---|---|---|---|---|---|
| 1 | `sceNp` | `sceNpBasicAddBlockListEntry` | `1AE8A549` | rc2, ssx | `np.cpp` |
| 2 | `sceNp` | `sceNpBasicGetBlockListEntry` | `F2B3338A` | rc2, ssx | `np.cpp` |
| 3 | `sceNp` | `sceNpBasicGetBlockListEntryCount` | `73931BD0` | rc2, ssx | `np.cpp` |
| 4 | `sceNp` | `sceNpBasicGetFriendListEntry` | `04372385` | rc2, ssx | `np.cpp` |
| 5 | `sceNp` | `sceNpBasicGetFriendListEntryCount` | `AFEF640D` | rc2, ssx | `np.cpp` |
| 6 | `sceNp` | `sceNpManagerRequestTicket2` | `8297F1EC` | rc2, ssx | `np.cpp` |
| 7 | `cellBGDLUtility` | `cellBGDLGetInfo2` | `2AB0D183` | ssx | nouveau fichier |
| 8 | `cellGame` | `cellGameDeleteGameData` | `B367C6E3` | lego | `cellGame.cpp` |
| 9 | `cellGame` | `cellGameGetDiscContentInfoUpdatePath` | `2A8E6B92` | gta | `cellGame.cpp` |
| 10 | `cellMic` | `cellMicClose` | `8D229F8E` | ssx | nouveau fichier |
| 11 | `cellMic` | `cellMicEnd` | `C6328CAA` | ssx | nouveau fichier |
| 12 | `cellMic` | `cellMicGetSignalState` | `B30780EB` | ssx | nouveau fichier |
| 13 | `cellMic` | `cellMicInit` | `8325E02D` | ssx | nouveau fichier |
| 14 | `cellMic` | `cellMicIsAttached` | `1B42101B` | ssx | nouveau fichier |
| 15 | `cellMic` | `cellMicOpen` | `DD1B59F0` | ssx | nouveau fichier |
| 16 | `cellMic` | `cellMicRead` | `07E1B12C` | ssx | nouveau fichier |
| 17 | `cellMic` | `cellMicSetSignalAttr` | `323DEB41` | ssx | nouveau fichier |
| 18 | `cellMic` | `cellMicStart` | `DD724314` | ssx | nouveau fichier |
| 19 | `cellSysutil` | `cellVideoOutGetNumberOfDevice` | `75BBB672` | gta | `cellSysutil.cpp` |
| 20 | `cellSysutil` | `cellWebBrowserConfig2` | `7FB3C6A5` | lego | `cellSysutil.cpp` |
| 21 | `cellSysutil` | `cellWebBrowserConfigSetFunction2` | `E22ED55D` | lego | `cellSysutil.cpp` |
| 22 | `cellSysutil` | `cellWebBrowserEstimate2` | `6D087930` | lego | `cellSysutil.cpp` |
| 23 | `cellVoice` | `cellVoiceGetMuteFlag` | `474609E2` | rc2 | `cellVoice.cpp` |
| 24 | `cellVoice` | `cellVoiceResetPort` | `FF0FA43A` | rc2 | `cellVoice.cpp` |
| 25 | `cellVoice` | `cellVoiceSetMuteFlag` | `DDE35A0C` | rc2 | `cellVoice.cpp` |
| 26 | `cellVoice` | `cellVoiceSetNotifyEventQueue` | `35D84910` | rc2 | `cellVoice.cpp` |
| 27 | `sceNp` | `sceNpBasicGetFriendPresenceByNpId2` | `260CAEDD` | rc2 | `np.cpp` |
| 28 | `sceNp` | `sceNpDrmIsAvailable2` | `F042B14F` | rc2 | `np.cpp` |
| 29 | `sceNp` | `sceNpLookupAbortTransaction` | `3D1760DC` | ssx | `np.cpp` |
| 30 | `sceNp` | `sceNpLookupTitleSmallStorage` | `CA39C4B2` | lego | `np.cpp` |
| 31 | `sceNp` | `sceNpLookupUserProfileWithAvatarSizeAsync` | `1FDB3EC2` | ssx | `np.cpp` |
| 32 | `sceNp` | `sceNpManagerGetEntitlementById` | `A1709ABD` | ssx | `np.cpp` |
| 33 | `sceNp` | `sceNpManagerGetEntitlementIdList` | `B66D1C46` | ssx | `np.cpp` |
| 34 | `sceNp` | `sceNpManagerGetSigninId` | `4210C462` | ssx | `np.cpp` |
| 35 | `sceNp` | `sceNpManagerSubSignin` | `442381F7` | ssx | `np.cpp` |
| 36 | `sceNp` | `sceNpManagerSubSignout` | `000E53CC` | ssx | `np.cpp` |
| 37 | `sceNp` | `sceNpProfileCallGui` | `CEEEBC7A` | ssx | `np.cpp` |
| 38 | `sceNp` | `sceNpScoreCreateTitleCtx` | `B9F93BBB` | rc2 | `np.cpp` |
| 39 | `sceNp` | `sceNpScoreTerm` | `9851F805` | rc2 | `np.cpp` |
| 40 | `sceNpClans` | `sceNpClansInit` | `9B820047` | rc2 | nouveau fichier |
| 41 | `sceNpClans` | `sceNpClansTerm` | `42332CB7` | rc2 | nouveau fichier |
| 42 | `sceNpTus` | `sceNpTusCreateTitleCtx` | `7CAF58EE` | rc2 | nouveau fichier |
| 43 | `sceNpTus` | `sceNpTusInit` | `8F87A06B` | rc2 | nouveau fichier |
| 44 | `sceNpTus` | `sceNpTusTerm` | `225AED26` | rc2 | nouveau fichier |

Note : `sceNpClans` et `sceNpTus` n'ont pas de fichier propre, mais `np.cpp`
porte déjà `sceNp` et `sceNp2` — les y ajouter évite un troisième fichier NP.
Idem `cellBGDLUtility` (famille `libsysutil_bgdl`) : un fichier
`cellBGDLUtility.cpp` est plus propre qu'un ajout à `cellSysutil.cpp`.

---

## 4. Regroupement par module — ce qui décide d'un lot

Les 68 imports actionnables, refus compris. Tri : jeux servis décroissant,
puis nombre d'imports.

| module | imports | jeux servis | fichier existant | état des imports |
|---|---|---|---|---|
| `sceNp` | **19** | rc2, ssx (et lego pour 1) | `np.cpp` (47 `sceNp` déjà) | aucun handler |
| `sceNpCommerce2` | **16** | lego, ssx | `sceNpCommerce2.cpp` (43) | refus `ENOSYS` |
| `cellSysutil` | 4 | gta, lego | `cellSysutil.cpp` (35) | aucun handler |
| `cellGame` | 2 | lego, gta | `cellGame.cpp` (10) | aucun handler |
| `cellMic` | **9** | ssx | **nouveau** | aucun handler |
| `cellAdec` | 8 | ssx | `cellAdec.cpp` (11) | refus `ENOSYS` |
| `cellVoice` | 4 | rc2 | `cellVoice.cpp` (21) | aucun handler |
| `sceNpTus` | 3 | rc2 | **nouveau** | aucun handler |
| `sceNpClans` | 2 | rc2 | **nouveau** | aucun handler |
| `cellBGDLUtility` | 1 | ssx | **nouveau** | aucun handler |

Deux de ces dix modules figurent dans la liste de démarrage
(`BOOT_MODULES`, `tools/conformite_map.py:344-350`) : `cellGame` et
`cellSysutil`. Leurs imports manquants sont des services — navigateur web,
nombre de sorties vidéo, suppression de données — et le runtime couvre déjà
leurs appels de démarrage (`cellGame.cpp`, 10 entrées ; `cellSysutil.cpp`,
35 entrées).

---

## 5. Les modules exclus : décision LLE

Source : `docs/conformite/scan/prx-lle.json`, table des 143 PRX firmware avec
leur drapeau (`librtc`, `libnet`, `libhttp`, `libssl`, `libsysutil` et `libl10n`
y figurent tous les six). `docs/conformite/decisions/` ne contient que
`ui-systeme.md`, qui traite des dialogues et ne dit rien du LLE. `flag 0` =
PRX chargé en LLE, `flag 1` = PRX ignoré, HLE.

| module | imports exclus | PRX | flag | carte (`ours` des lignes) | raison |
|---|---|---|---|---|---|
| `cellSpurs` | 38 | `libsre.sprx` | 0 | 66 lignes, toutes LLE | LLE ; `cellSpurs` HLE ne couvre que 15 entrées |
| `cellSail` | 37 | `libsail.sprx` | 0 | 37 lignes, toutes absent | LLE décidé (`scan/sail-decision.md`) |
| `cellGcmSys` | 35 | `libgcm_sys.sprx` | 0 | 101 lignes, toutes LLE | LLE ; commandes RSX du titre |
| `sysPrxForUser` | 35 | `liblv2.sprx` | 0 | 88 lignes, toutes LLE | LLE inconditionnel au démarrage |
| `sys_fs` | 25 | `libfs.sprx` | 0 | 65 lignes, toutes LLE | LLE ; `sys_fs` est le côté syscall |
| `cellHttp` | 20 | `libhttp.sprx` | 0 | 28 lignes, toutes absent | LLE (`scan/http-decision.md`) |
| `sys_net` | 19 | `libnet.sprx` | 0 | 61 lignes : 5 impl., 56 absent | LLE ; aucune implémentation HLE de libnet |
| `cellUsbd` | 9 | `libusbd.sprx` | 0 | 11 lignes : 2 impl., 9 absent | LLE ; les 9 imports sont déjà des refus `ENOSYS` |
| `cellCelpEnc` | 8 | `libcelpenc.sprx` | 0 | 8 lignes, toutes absent | LLE ; PRX du firmware |
| `cellSysmodule` | 6 | `libsysmodule.sprx` | **1** | 13 lignes, toutes LLE | **voir la réserve ci-dessous** |
| `cellSsl` | 3 | `libssl.sprx` | 0 | 9 lignes, toutes absent | LLE ; TLS du firmware |
| `cellL10n` | 1 | `libl10n.sprx` | 0 | 1 ligne, absent | LLE ; le PRX reste chargé |
| `cellSync` | 1 | `libsync2.sprx` | 0 | 1 ligne, LLE | LLE |
| `cellHttpUtil` | 1 | `libhttp.sprx` | 0 | 1 ligne, absent | LLE, même PRX que `cellHttp` |
| **total** | **238** | | | | 14 modules |

`librtc` et `libsysutil` **ne sont pas exclus** : `librtc` est `flag 1` (HLE
`cellRtc`, et ses 4 imports que la carte dit absents ont déjà un handler vivant
dans `cellRtc.cpp`), et `libsysutil` est `flag 1` (les `libsysutil_*` sont des
modules HLE statiques). `libnet`, `libhttp`, `libssl` et `libl10n` sont bien
exclus, comme demandé.

**Réserve sur `cellSysmodule`.** `prx-lle.json` donne `libsysmodule` en
`flag 1` (choix de RPCS3), mais la carte classe **13 lignes sur 13 en LLE** et
notre `loader::load_image` charge tout PRX présent. C'est donc un module LLE
*chez nous*, et ses 6 imports sans handler sont exclus. Si un port ne lifte pas
`libsysmodule.prx`, ces 6 redeviennent HLE : c'est le seul cas de la liste où
la décision dépend du port.

**Une exclusion n'est pas un travail fait.** Sur les 238 exclus, **89 tombent
encore aujourd'hui dans la branche `r3 = 0`** parce que le PRX n'est pas dans
la table liftée de la carte :

| module | imports qui tombent encore | état aujourd'hui |
|---|---|---|
| `cellSail` | 37 | `r3=0` |
| `cellHttp` | 20 | `r3=0` |
| `sys_net` | 19 | `r3=0` (`_sys_net_errno_loc` rend un `int*` NULL) |
| `cellCelpEnc` | 8 | `r3=0` |
| `cellSsl` | 3 | `r3=0` |
| `cellL10n` | 1 | `r3=0` |
| `cellHttpUtil` | 1 | `r3=0` |

Ces 89 imports ne sont pas un lot HLE : ce sont **89 lignes à faire entrer dans
`files.firmware`** (lift), pas 89 handlers à écrire. Tant que le PRX n'est pas
lifté, la décision LLE ne protège de rien.

---

## 6. Les refus explicites — 24 imports actionnables

Ils sont déjà conformes à « never a fake success » (code `ENOSYS`, nom logué)
mais ne rendent pas ce que la console rend. Ils ne sont donc pas « sans
handler », et ils ne sont pas « faits » non plus.

| module | imports | jeux | fichier | remarque |
|---|---|---|---|---|
| `sceNpCommerce2` | **16** | lego, ssx | `sceNpCommerce2.cpp:417` | checkout, product info, BGDL |
| `cellAdec` | 8 | ssx | `cellAdec.cpp:42-51` | décodeur audio absent du runtime |

Pour mémoire, `cellUsbd` (9 refus, lego, `cellUsbd.cpp:47-55`) est **hors
compte** : `libusbd` est `flag 0`, LLE (§ 5).

Détail `sceNpCommerce2` : `DoCheckoutStart/FinishAsync`,
`DoProductBrowseStart/FinishAsync`, `DoDlListStart/FinishAsync`,
`DoProductCodeStart/FinishAsync`, `GetProductInfoListStart/GetResult/CreateReq/
Init…/Destroy…`, `GetGameProductInfoFromGetProductInfoListResult`,
`GetBGDLAvailability`, `SetBGDLAvailability`.

---

## 7. Les 5 prochains lots

Critère mécanique : **jeux servis décroissant**, puis **nombre de NID
décroissant**. Chaque lot est un module, ses NID, le fichier, la fiche à lire
avant d'écrire, et le test. Les codes exacts viennent de la fiche : ils ne sont
pas inventés ici.

### Lot 1 — `sceNp` : 19 NID, 2 jeux (rc2, ssx)

NID : `1AE8A549`, `F2B3338A`, `73931BD0`, `04372385`, `AFEF640D`, `8297F1EC`,
`260CAEDD`, `F042B14F`, `3D1760DC`, `CA39C4B2`, `1FDB3EC2`, `A1709ABD`,
`B66D1C46`, `4210C462`, `442381F7`, `000E53CC`, `CEEEBC7A`, `B9F93BBB`,
`9851F805`.

Fichier : `runtime/src/hle/np.cpp` (47 entrées `sceNp` déjà) et les règles dans
`np_hle.h`, qui porte déjà l'état hors-ligne, le ticket et `basic_add_friend`.
Fiche : `docs/conformite/scan/np.json`, module `sceNp`.

Test : étendre `tests/np.cpp`. Six NID sont partagés par rc2 **et** ssx — le
test doit prouver qu'ils rendent le même code sur les deux jeux, ce qui est le
point qui casse en premier quand un handler est copié d'un jeu à l'autre. Puis
une section par famille : block list (liste vide → compte 0 et pointeur non
écrit, pas `CELL_OK` avec un pointeur nul), entitlements (id absent → code de
la fiche), signin id hors ligne (le code de la fiche, pas 0),
`RequestTicket2` (mêmes règles que `RequestTicket`, déjà testé),
`ScoreCreateTitleCtx`/`ScoreTerm` (machine à états).

Justification : 19 NID et 2 jeux, le plus gros lot ; 6 NID partagés et une
partie des règles déjà dans `np_hle.h`, donc le coût par NID est le plus bas de
la liste.

### Lot 2 — `sceNpCommerce2` : 16 NID, 2 jeux (lego, ssx)

NID : `B23E3BD1`, `9825A0FC`, `F6139B58`, `D43A130E`, `104551A6`, `410D42BE`,
`6CA9EFD4`, `A9F945B3`, `DE7AB33D`, `3D627D81`, `D9956CE7`, `E1E7B5AC`,
`146618DF`, `9CDE07CC`, `E0F90E44`, `A5A863FE`.

Fichier : `runtime/src/hle/sceNpCommerce2.cpp` (43 entrées) et
`commerce2_hle.h` (existant). Fiche : `scan/np.json`, module `sceNpCommerce2`.

Test : étendre `tests/commerce2.cpp`. Il doit couvrir les deux formes qui ne
sont pas de simples refus : `InitGetProductInfoListResult` /
`Destroy…` (double init, destroy sans init, résultat vidé), et les
`Do*StartAsync` hors ligne (code asynchrone de la fiche, **aucun callback
armé**, aucune structure de résultat écrite). `GetBGDLAvailability` /
`SetBGDLAvailability` ferment le lot.

Justification : 16 NID, 2 jeux, et aujourd'hui le refus `ENOSYS` tue les
branches boutique de lego et ssx aussi sûrement qu'un `r3=0`, mais avec un code
que la console ne rend pas.

### Lot 3 — `cellSysutil` : 4 NID, 2 jeux (gta, lego)

NID : `75BBB672` (`cellVideoOutGetNumberOfDevice`), `7FB3C6A5`
(`cellWebBrowserConfig2`), `E22ED55D` (`cellWebBrowserConfigSetFunction2`),
`6D087930` (`cellWebBrowserEstimate2`).

Fichier : `runtime/src/hle/cellSysutil.cpp` (35 entrées, dont les
`cellVideoOut*` déjà présents). Fiche : `scan/ui.json` (navigateur) et
`scan/system.json` (sorties vidéo).

Test : `tests/avconf.cpp` pour le nombre de devices — il doit rendre le compte
que `avconf_hle.h` déduit de la configuration, jamais 0 par défaut — et un
nouveau `tests/webbrowser.cpp` pour les trois `cellWebBrowser*` : sur un runtime
sans navigateur, `Config2`/`Estimate2` rendent le code documenté et **n'écrivent
pas** le pointeur de sortie.

Justification : 4 NID mais 2 jeux, et `gta` n'a que **2 imports actionnables
au total** : un ici, un dans `cellGame` (lot 4). Sans ces deux lots, `gta` n'a
aucune couverture nouvelle.

### Lot 4 — `cellGame` : 2 NID, 2 jeux (lego, gta)

NID : `B367C6E3` (`cellGameDeleteGameData`), `2A8E6B92`
(`cellGameGetDiscContentInfoUpdatePath`).

Fichier : `runtime/src/hle/cellGame.cpp` (10 entrées). Fiche :
`scan/boot-cellgame.json`, modules `cellGame`.

Test : `tests/cellgame.cpp`, sur un répertoire temporaire (pas de donnée de
jeu) : `DeleteGameData` absent → le code `NODATA` de la fiche, présent →
suppression effective ; un fichier encore ouvert → le code `BUSY` documenté.
`GetDiscContentInfoUpdatePath` écrit le chemin dans le buffer de l'appelant et
rend sa taille ; buffer trop court → le code de buffer insuffisant de la fiche.
Les deux fonctions sont du `vfs` pur, donc testables sans GPU.

Justification : 2 NID seulement, mais 2 jeux et une logique sans dépendance
externe — c'est le lot le moins risqué et il ferme `gta` avec le lot 3.

### Lot 5 — `cellMic` : 9 NID, 1 jeu (ssx)

NID : `8D229F8E`, `C6328CAA`, `B30780EB`, `8325E02D`, `1B42101B`, `DD1B59F0`,
`07E1B12C`, `323DEB41`, `DD724314`.

Fichier : `runtime/src/hle/cellMic.cpp` (nouveau) et `mic_hle.h` (nouveau,
même forme que `voice_hle.h`). Fiche : `scan/audio.json`.

Test : `tests/mic.cpp` (nouveau) : `IsAttached` → 0, `Init` puis `Init` →
`ALREADY_INITIALIZED`, `Open` sans device → code « device absent » de la fiche,
`Read` avant `Open` → `NOT_OPEN`, `End` sans `Init` → `NOT_INITIALIZED`,
`Start`/`Stop` sur un port non ouvert. Aucun device n'est nécessaire : le sujet
est l'état, pas le son.

Justification : 9 NID, le plus gros lot mono-jeu. `libmic` est `flag 1` (HLE),
donc il n'y a pas d'alternative LLE : si ssx appelle le micro et que le runtime
rend 0, le titre croit le device présent.

### Ce qui n'est pas dans les cinq lots, et pourquoi

- `cellAdec` (8 NID, ssx, refus) : décodeur audio complet, coût sans rapport
  avec les quatre autres ; à traiter après `cellMic` si ssx bloque sur le son.
- `cellVoice` (4 NID, rc2) : petit et isolé, bon lot de fin de série.
- `sceNpTus` (3), `sceNpClans` (2), `cellBGDLUtility` (1) : à fusionner avec le
  lot 2 (même famille NP) plutôt qu'à ouvrir séparément.
- Les 89 imports des modules LLE non liftés : lift, pas HLE (§ 5).
- `cellUsbd` (9 refus, lego) : `libusbd` est LLE ; ne rien coder, lifter.

---

## 8. Reproduction

```sh
# handlers vivants (le grep fait foi, pas le nom du fichier)
rg -n 'HLE_FUNC\([^,]+, <nom>\)' runtime/src/hle/*.cpp
rg -n '(_REFUSAL|hle::Reg)' runtime/src/hle/*.cpp

# jointure et compteurs (script hors dépôt)
ulimit -v 2000000 && timeout 60 python3 /tmp/opencode/final.py
```

Le script applique : lecture des 975 lignes `games`, dédoublonnage
`(module, nom)`, extraction des trois formes d'enregistrement, puis
classification en `real` / `refusal` / `none`, et exclusion LLE par
`scan/prx-lle.json` (`flag 0`) plus la réserve `cellSysmodule`. Il imprime les
compteurs du § 2 et les listes des § 3, 5 et 6.
