# Audit sysutil — cellSysutil, dialogs, OSK, cxml/Packet

> **Mis a jour le 2026-12-11** : `cellSysutil` compte aujourd'hui **64 handlers**
> (`HLE_FUNC`), et **48/48** des imports des quatre jeux sont servis : les 45
> entrees `stubs[]` de la fiche ne sont plus toutes absentes — dialogues, OSK et
> savedata sont en place. Les lignes de cet audit qui datent l'etat a « 10
> fonctions enregistrees » et « aucune des 45 stubs » sont perimees ; la
> description des slots 0..3 et de la file FIFO reste valable. Aucun handler
> `cellSysutilRegisterCallbackDispatcher` n'existe toujours.
> Source : `runtime/src/hle/cellSysutil.cpp` (+ `cellSaveData.cpp`),
> `console-map.json` (`cellSysutil` 48/48).

Rôle : auditeur. Aucune lecture de RPCS3 hors de la fiche
`docs/conformite/scan/sysutil.json`, aucun code modifié, aucun build, aucun test
lancé, aucune recherche hors des six chemins imposés.

| rôle | chemin | lignes |
|---|---|---|
| fiche | `docs/conformite/scan/sysutil.json` | 125 stubs, 6 modules |
| nous | `runtime/src/hle/cellSysutil.cpp` | 829 |
| nous | `runtime/src/hle/sysutil_hle.h` | 907 |
| nous | `runtime/src/hle/msgdialog.cpp` | 274 |
| nous | `runtime/src/hle/cellOskDialog.cpp` | 236 |
| nous | `tests/sysutil.cpp` | 521 |
| nous | `tests/sysutil_handlers.cpp` | 549 |

Les références « fiche » sont les clés `extra.cellSysutil`, `modules.*` et les
entrées de `stubs[]`. La fiche décrit 6 modules ; nous n'en implémentons qu'un
(`cellSysutil` : 10 fonctions enregistrées sous ce nom, celles que la fiche décrit
comme réelles, et **aucune** des 45 entrées `stubs[]`), plus `cellSysutilAvconfExt`,
qui n'est pas dans cette fiche.

---

## 0. Constat de périmètre : le contrat des callbacks n'est peut-être jamais atteint

Ce n'est pas un écart de conformité, c'est ce qui décide si le reste de cet audit
est observable. `resolve()` (`runtime/src/ppu_runtime.cpp:186-198`) cherche
d'abord un export **LLE** de même `(nid, module)` dans une image chargée, et ne
tombe sur l'HLE qu'en second. Si `libsysutil.sprx` est chargé, **tous** ses
exports gagnent — `cellSysutilRegisterCallback` comme `cxml::Document` et
`cellSysutilPacketBegin`.

Or `docs/decisions.md:88-91` (D-007) dit que `libsysutil` est forcé en HLE par un
`ModuleOverride` enregistré dans `hle/support.cpp`, et `hle/support.cpp:45-55` dit
exactement le contraire : « DELIBERATELY ABSENT: an override forcing
libsysutil.sprx to HLE ». `rg ModuleOverride runtime/src` ne trouve que
`libvdec`, `libsmvd2` et `libfiber`. **Il n'y a plus d'override pour
`libsysutil.sprx`.**

Conséquence, vérifiable dans le code seul : avec le PRX chargé, notre
`cellSysutilCheckCallback` n'est jamais appelé, donc la file `g_pending`
(`cellSysutil.cpp:34`) n'est **jamais vidée** et tous les callbacks que nous y
postons (msgdialog, OSK, np, trophées, netctl) ne partent pas. Inversement, si le
PRX n'est pas chargé, nous avons le dispatcher mais aucun `cxml` — et les 35
symboles cxml/Packet d'un titre qui parse du XML tombent sur le `r3 = 0` de
`ppu_runtime.cpp:945`.

Les deux ne se partagent pas : c'est tout ou rien par PRX. Une seule mesure tranche
(`prx: load '…/libsysutil.sprx' -> … (HLE|LLE)`), et elle doit précéder toute
correction d'un autre écart de ce fichier.

---

## 1. Contrat des callbacks

| # | fonction | ligne | fiche | nous | classe | correctif minimal |
|---|---|---|---|---|---|---|
| S1 | `cellSysutilCheckCallback` | `cellSysutil.cpp:106-119` | vide la file FIFO ; `func(status, param, userdata)` ; `CELL_OK` quand vide ; s'arrête si le PPU est stoppé ; ne lit jamais la table des dispatchers | `pop_front` + appel jusqu'à vide (`:110-116`), rend 0 (`:118`) | conforme, une réserve | aucune garde d'arrêt : un `Emu.IsStopped()` avant chaque appel |
| S2 | idem, garde d'arrêt | `:110-116` | « s'arrête net si le PPU est stoppe » | la boucle appelle du code invité même si un arrêt a été demandé pendant le drain | cosmétique | une condition dans la boucle, trois lignes |
| S3 | `cellSysutilRegisterCallback` | `:74-92` | slot ≥ 4 → `0x8002b102` ; remplace l'entrée ; n'appelle rien | `slot > 3` → `SYSUTIL_ERR_VALUE`, `g_callbacks[slot] = {func, arg}` (`:76-79`) | conforme | — |
| S4 | `cellSysutilUnregisterCallback` | `:94-104` | slot ≥ 4 → `0x8002b102` ; efface l'entrée seulement, les callbacks déjà en file restent armés | identique ; les entrées en file sont des closures déjà liées, donc elles partent encore | conforme | — |
| S5 | `cellSysutilRegisterCallbackDispatcher` / `…Unregister…` | absent | table de 0x20, plein → `0x8002b004`, absent → `0x8002b005`, **jamais lue par CheckCallback** | rien ; import non résolu → `r3=0` | cosmétique | inutile tant qu'aucun titre ne l'importe ; sinon deux handlers de 20 lignes, sans effet |
| S6 | `sysutil_send_system_cmd` (DRAWING_BEGIN/END) | `main.cpp:407-432` | un callback par slot occupé avec le même `(status, param)` ; BEGIN deux fois → `ERROR_BUSY` ; END sans BEGIN → `-1` ; `REQUEST_EXITGAME` (0x0101) avant | un thread horloge de 16 ms poste BEGIN puis END si le compteur de flips a bougé, **derrière `PS3BASE_SYSUTIL_EVENTS`**, sans aucune des deux gardes ; aucun producteur de 0x0101 | douteux | armer les deux événements depuis le thread RSX et tenir un booléen `drawing_open` pour les gardes |
| S7 | file `g_pending` | `cellSysutil.cpp:34,36-39` | la console n'a pas de producteur qui ne soit pas le PPU | `main.cpp:407-432` poste 2 entrées par frame sans vérifier que la file est vidée ; `main.cpp:404` constate que ce titre **n'appelle jamais** CheckCallback → croissance sans borne (≈125 entrées/s, chacune retenant un `std::function`) | douteux | ne poster que si `g_pending` a été vidée depuis le dernier tick, ou borner la file |
| S8 | preuve FIFO / file vide / ordre | `tests/sysutil_handlers.cpp:27,52` | — | le test remplace `namespace msgdialog` et `namespace osk` par des stubs et n'appelle **jamais** `cellSysutilCheckCallback` : ni l'ordre, ni le retour à vide, ni la survie d'un événement après `Unregister` n'est prouvé | douteux (preuve) | trois tests : deux événements dans l'ordre, file vide → 0, désenregistrement avant drain |

---

## 2. `cellSysutilGetSystemParamInt` / `…String`

| # | fonction | ligne | fiche | nous | classe | correctif minimal |
|---|---|---|---|---|---|---|
| S9 | `GetSystemParamInt` | `:127-139` | pointeur nul → `0x8002b102` ; id inconnu → `0x8002b102` ; valeur écrite sinon | identique (`:129`, `:135`, `:137`) | conforme | — |
| S10 | idem, `LICENSE_AREA` | `sysutil_hle.h:698,709-713` | refusée en `0x8002b102` **si `sdk_ver > 0x23FFFF`** | `SDK_VERSION` est une constante de compilation `0x330000`, donc refusée **toujours** ; un titre SDK ≤ 0x23FFFF reçoit un refus là où la console rend sa zone de licence | douteux | lire `PS3_SYSTEM_VER` dans PARAM.SFO (`vfs::disc_sfo()`) au lieu de la constante |
| S11 | idem, LANG / ENTER_BUTTON / DATE / TIME | `sysutil_hle.h:702-705` | « viennent de la config » | 1 / 1 / 1 / 1 codés en dur, avec un commentaire qui cite une config que rien ne lit | cosmétique | passer la config, ou écrire que 1/1/1/1 **est** la config par défaut de ce runtime |
| S12 | idem, TIMEZONE / SUMMERTIME / parental / CAMERA_PLFREQ / PAD_RUMBLE / PAD_AUTOOFF / MAGNETOMETER / JP / CN | `sysutil_hle.h:706-726` | 180, 0, OFF, OFF, DISABLED, ON, OFF, OFF, ROMAJI, ZHUYIN | 180, 0, 0, 0, 0, 1, 0, 0, 0, 0 ; couvert par `tests/sysutil.cpp:394-428` | conforme | — |
| S13 | `GetSystemParamString`, tailles | `:146-157`, `sysutil_hle.h:732-751` | buf nul → `0x8002b102` ; **taille exactement** égale sinon `0x8002b103` ; NICKNAME 0x80, CURRENT_USERNAME 0x40, x1008 4, x1011/x1012 0x400, x1024 0x100 ; id inconnu → `0x8002b102` | identique, dans cet ordre ; `tests/sysutil_handlers.cpp:384-392` prouve `0x81 → 0x8002b103`, `0 → 0x8002b102`, id inconnu → `0x8002b102` | conforme | — |
| S14 | idem, NICKNAME | `sysutil_hle.h:758` | lu dans la config | `"PS3BASE"` en dur | cosmétique | lire le pseudo de la config ; un titre qui nomme un fichier d'après le pseudo ne verra jamais de changement |
| S15 | idem, CURRENT_USERNAME | `cellSysutil.cpp:159` | `…/home/<usrid>/localusername`, repli « Unknown » | `/dev_hdd0/home/00000001/localusername` en dur, repli « Unknown » | cosmétique | dériver l'`usrid` du profil configuré (un seul utilisateur ici, donc à documenter sinon) |
| S16 | idem, famille x1008…x1024 | `sysutil_hle.h:756-763` | écrivent « Unknown » **et loguent une erreur** | écrivent « Unknown », sans log | cosmétique | un `LOG_WARN` nommant l'id |
| S17 | `_cellSysutilGetSystemParamInt` | absent | stub RPCS3 : log puis `CELL_OK`, n'écrit rien | import non résolu → `r3=0`, n'écrit rien | conforme par accident | rien : l'observable est déjà celui de la fiche, seul le texte du log diffère |

---

## 3. System commands : exit / reboot / turnoff

| # | fonction | ligne | fiche | nous | classe | correctif minimal |
|---|---|---|---|---|---|---|
| S18 | `cellSysutilGameDataExit` | absent | `todo` ; `unk > 4` → `CELL_GAMEDATA_ERROR_PARAM`, sinon `CELL_OK` **sans quitter** | aucun handler : import non résolu → `r3=0` pour **tout** `unk`, donc `unk=7` reçoit CELL_OK au lieu du refus ; le journal dit `unimplemented` une fois | douteux | un handler de 4 lignes avec la validation et le log |
| S19 | `cellSysutilGameExit_I` / `GamePowerOff_I` / `GameReboot_I` | absent | délèguent à `GameDataExit(0 / 1 / 4)` | absents ; `r3=0` par la branche non résolue | douteux | trois handlers d'une ligne qui appellent la même fonction que S18 |
| S20 | `cellSysutilGameDataAssignVmc` | absent | `todo`, `CELL_OK` | absent, `r3=0` | cosmétique | rien (aucune carte mémoire dans ce runtime) |
| S21 | `REQUEST_EXITGAME` (0x0101) | aucun producteur | armé par `sysutil_send_system_cmd` pour tous les slots, après avoir coupé le watchdog lv2 | jamais émis : rien ne dit jamais à un titre de sortir proprement, la sortie est un signal hôte | cosmétique | émettre 0x0101 quand le runtime décide de s'arrêter |

Ce qu'un titre attend réellement d'`exit`/`reboot`/`turnoff`, et que nous ne
fournissons pas : **rien de plus** que la fiche, qui ne quitte pas non plus. La
différence utile est le code d'erreur pour `unk > 4` et le nom dans le journal.

---

## 4. BGM, syscache, dialogs, OSK

| # | fonction | ligne | fiche | nous | classe | correctif minimal |
|---|---|---|---|---|---|---|
| S22 | `GetBgmPlaybackStatus` | `:461-467`, `sysutil_hle.h:772-777` | pointeur nul → `0x8002b101` ; recopie l'état interne (32 octets), initialisé `enableState=DISABLE`, `playerState=STOP` | identique ; `enable_state=1`, `player_state=1` par défaut (`sysutil_hle.h:259-260`) ; testé, y compris « rien au-delà de 32 octets » | conforme | — |
| S23 | `EnableBgmPlayback` / `Disable` | `:474-484` | déplacent `enableState` seulement | `bgm_enable_state = 0 / 1` | conforme | — |
| S24 | `GetBgmPlaybackStatus2` / `EnableBgmPlaybackEx` / `DisableBgmPlaybackEx` / `SetBgmPlaybackExtraParam` | absents | validation des quatre durées de fondu hors [-1, 60000] → `0x8002d301` ; Status2 écrit `playerState` et zérote `reserved` | absents ; `r3=0` | douteux | Status2 est 6 lignes et réutilise `write_bgm_status` ; les Ex n'ont d'intérêt que si un titre envoie un fondu hors plage |
| S25 | `cellSysCacheMount` / `Clear` | `:503-542`, `sysutil_hle.h:783-833` | param nul ou id invalide → `0x8002bc03` ; chemin invité `/dev_hdd1` ; même id → `RET_OK_RELAYED`, sinon `RET_OK_CLEARED` ; Clear avant tout mount → `0x8002bc04` | identique, path écrit à `+32`, titre id lu dans PARAM.SFO | conforme | — (le commentaire `:495-501` dit honnêtement que le mount lui-même n'existe pas) |
| S26 | `cellMsgDialogProgressBarInc/SetMsg/Reset` | `:554-582`, `sysutil_hle.h:844-857` | index ≥ nombre de barres (bits 12-13) → `0x8002b301` ; pas de dialogue → `0x8002b302` ; SetMsg vérifie le message **avant** l'état | identique, et le test vérifie les deux ordres | conforme | — |
| S27 | `cellMsgDialogOpen2` / `OpenErrorCode` / `Close` / `Abort` | `:660-691`, `msgdialog.cpp:110-175` | hors fiche ; le callback est `void(s32 button, void* userData)` | `call_guest(cb, button, userdata)` → r3=button, r4=userdata | conforme | — |
| S28 | `cellMsgDialogClose` délai | `msgdialog.cpp:138-160` et `:225-252` | la console ferme depuis son propre thread | l'échéance n'est évaluée que dans `on_pad`, appelé seulement par `cellPadGetData` (`cellPad.cpp:388`) ; le commentaire `:242-243` affirme l'inverse de ce que fait le code (« must not be starved by a title that stops calling cellPadGetData ») | douteux | évaluer l'échéance dans le drain de `CheckCallback` (ou un tick indépendant) et corriger le commentaire |
| S29 | `cellOskDialogAbort` | `:618-632` | pas de dialogue → `0x8002b302` ; sinon ABORT + `CELL_SYSUTIL_OSKDIALOG_FINISHED` | identique via `su::osk_abort_check` + `osk::abort()` | conforme | — |
| S30 | `cellOskDialogSetDeviceMask` / `SetKeyLayoutOption` | `:634-641`, `cellOskDialog.cpp:184-198` | 0xff seul valide → sinon `0x8002b504` ; option 1..3 | identique | conforme | — |
| S31 | **`cellOskDialog` `post_event` : nombre d'arguments** | `cellOskDialog.cpp:106-117`, appel `:114` | `func(status, param, userdata)` — trois arguments, `param` = 0 pour un événement OSK | `call_guest(c, fn, code, arg)` avec `a2` par défaut à 0 (`common.h:44`) → r3=code, **r4=userdata**, r5=0 | **bloquant probable** | `call_guest(c, fn, code, 0, arg)` |
| S32 | `cellOskDialogLoadAsync` / `UnloadAsync` | `cellOskDialog.cpp:120-182` | hors fiche | LOADED puis FINISHED (si `PS3BASE_OSK_TEXT`) armés au même instant ; Unload écrit `result` (2 = ABORT), `numChars`, la chaîne UTF-16BE | douteux (S32a) / conforme (S32b) | différer FINISHED au drain suivant ; rien pour Unload |
| S33 | événement `OSKDIALOG_UNLOADED` (0x0504) | absent | hors fiche | jamais émis après `UnloadAsync` | à vérifier | voir §6 |

Le motif de S31 est mesurable dans le tree : `cellNetCtl.cpp:74-82` fait le
contraire et le documente (« the EVENT is the first argument and the caller's
pointer THIRD »). Deux producteurs, deux conventions ; c'est l'OSK qui s'écarte
de la fiche.

---

## 5. Les 45 stubs de la fiche et ce qu'un jeu qui parse du XML attend

`stubs[]` compte 125 entrées ; **45** appartiennent au module `cellSysutil`, dont
**35** sont la bibliothèque cxml (`cxml::Document/Element/Attribute/File`,
`cxmlutil::*`, `sysutil_cxmlutil::FixedMemory/PacketWriter`) et 4 les
`cellSysutilPacket*`. **Aucune n'est enregistrée dans ce tree** :
`rg -n "cxml|cellSysutilPacket|GameDataExit|GameExit_I|SharedMemoryAlloc|cellSysutilNotification|E1EC7B6A" runtime/`
ne rend qu'une ligne, le commentaire `support.cpp:49`. Toutes tombent donc sur la
branche « unimplemented » de `ppu_runtime.cpp:941-945`, qui **écrit `r3 = 0`**.

Ce qu'un titre attend, fonction par fonction, et pourquoi un no-op est pire qu'une
absence :

- `Document::CreateFromBuffer(buf, size, be)` construit l'arbre **dans** le
  tampon ; rend 0 sans rien construire, et le `GetDocumentElement()` suivant lit
  un objet qui n'existe pas — l'appel suivant saute dans une adresse non
  initialisée, très loin du `CELL_OK` qui l'a causé.
- `GetDocumentElement()` rend un `Element*`, `GetFirstChild`/`GetNextSibling`
  marchent l'arbre, `GetAttribute(name, Attribute*)` cherche par nom,
  `Attribute::GetInt(&v)` convertit : une sauvegarde dont les champs sortent à 0
  est une sauvegarde corrompue, pas une sauvegarde vide.
- `cxmlutil::SetString/SetInt/SetFloat/SetFile` et leurs `Get*` sont la couche que
  le jeu appelle réellement ; `FindChildElement` est la recherche par nom de
  chemin.
- `FixedMemory::Begin/End/Allocate` installe l'arène bornée que le parseur
  consomme ; sans elle un parse réel n'a pas d'allocateur.
- `PacketWriter` et `Document::Write(funcWrite, arg)` sont le **seul** chemin par
  lequel des octets arrivent dans un fichier de sauvegarde : le document est
  sérialisé à travers le callback du titre, qui écrit dans `cellSaveData`.

Conclusion : la liste de la fiche décrit le trou de RPCS3, pas un modèle à
recopier. Deux réponses sont défendables, aucune ne l'est à moitié — soit
`libsysutil.sprx` en LLE et le vrai cxml travaille (§0), soit on lève cxml. Ce qui
n'est pas défendable est l'état actuel : `CELL_OK` (r3 = 0) sur un constructeur.

---

## 6. Modules de la fiche absents de ce tree

| # | module / fonction | fiche | nous | classe | correctif minimal |
|---|---|---|---|---|---|
| S34 | `cellSysutilMisc::cellSysutilGetLicenseArea` | **implemented** : rend l'enum de zone de licence de la config, pas un code d'erreur | absent, `r3=0` | douteux | 5 lignes : rendre l'enum de la config (ou refuser comme S10 si SDK > 0x23FFFF) |
| S35 | `cellSysutilApGetRequiredMemSize` | constante 1 Mo | absent, `r3=0` → un titre qui dimensionne un tampon avec cette valeur demande 0 octet | douteux | constante, une ligne |
| S36 | `cellSysutilApOn` / `Off` | `todo`, `CELL_OK` | absents → `r3=0` | cosmétique | rien |
| S37 | `sceNpEulaCheckEulaStatus` / `Abort` / `ShowCurrentEula` | CheckEulaStatus répond **ALREADY_ACCEPTED par callback différé** | absent : `r3=0` et aucun callback → un titre NP qui attend le callback attend indéfiniment | douteux | enregistrer CheckEulaStatus : armer un événement qui répond (1, 0, version 1) et rendre `CELL_OK` |
| S38 | `cellSysutilAvc` (16 stubs) / `Avc2` (32) / `AvcExt` (28) | `partial` : validation réelle, codes `0x8002b701/2/4/5`, callbacks LOAD/JOIN/BYE par la file sysutil | absents → `r3=0` : un titre croit le chat vocal chargé | cosmétique ici (aucun titre du parc ne l'importe), douteux en général | ne pas les stubber ; si un titre les importe, `0x8002b705` explicite vaut mieux que 0 |
| S39 | `cellSysutilSharedMemoryAlloc/Free`, `cellSysutilNotification`, `cellSysutil_E1EC7B6A` | `todo`, `CELL_OK` (E1EC7B6A écrit 0 dans le pointeur) | absents → `r3=0`, pointeur non écrit | cosmétique | rien |
| S40 | `OSKDIALOG_UNLOADED` (0x0504) | hors fiche | jamais émis | à vérifier | un `post_event(0x0504)` en fin d'`UnloadAsync`, si la fiche d'un autre module le confirme |

---

## 7. À corriger d'abord (5)

1. **S31** — `cellOskDialog.cpp:114` : `call_guest(c, fn, code, arg)` au lieu de
   `call_guest(c, fn, code, 0, arg)`. C'est le seul endroit du contrat des
   callbacks où les **arguments** sont faux : le pointeur de contexte du titre
   arrive dans `param` et `userdata` vaut `NULL`. Une ligne, et deux producteurs
   du même arbre (ours et `cellNetCtl.cpp:74-82`) cessent de se contredire.
2. **§0** — décider par une mesure, pas par un raisonnement, si `libsysutil.sprx`
   est chargé LLE : `docs/decisions.md:88-91` et `hle/support.cpp:45-57` se
   contredisent, et selon la réponse tout le reste de cet audit est soit actif,
   soit mort (`g_pending` jamais vidée). C'est le seul écart qui peut annuler les
   autres.
3. **S6 + S7** — `main.cpp:407-432` : la file des événements système est alimentée
   par un thread de 16 ms derrière une variable d'environnement, sans les gardes
   `ERROR_BUSY`/`-1` de la fiche et sans borne ; avec un titre qui n'appelle
   jamais `CheckCallback` (le cas que `main.cpp:401-406` décrit) elle croît sans
   fin. La brancher sur le thread RSX et borner la file.
4. **S18/S19** — `cellSysutilGameDataExit` et les trois `_I` : quatre handlers de
   quelques lignes donnent le refus `unk > 4` de la fiche et un nom dans le
   journal, au lieu d'un `r3=0` muet sur un `unk=7`.
5. **S8** — `tests/sysutil_handlers.cpp:27,52` stubbent la file et les dialogs :
   aucun test ne prouve l'ordre FIFO, le retour `CELL_OK` à vide, la survie d'un
   événement après `Unregister`, ni les trois arguments d'un événement OSK. Tant
   que ces trois tests n'existent pas, S1 et S31 sont des affirmations.

## 8. Résumé (3 lignes)

Le contrat des callbacks est **presque** conforme : slots 0..3 et `0x8002b102`
exacts, remplacement sans appel, file FIFO vidée avec `CELL_OK` à vide, événement
déjà en file survivant à `Unregister` ; il manque la garde d'arrêt du PPU, une
borne sur la file des événements système, et **les trois arguments d'un événement
OSK sont faux** (`userdata` livré dans `param`).

`GetSystemParamInt`/`String` est le morceau le plus fidèle de la fiche : tailles
exactes (`0x8002b103` sinon), id inconnu refusé, `TIMEZONE=180`, `PAD_RUMBLE=ON`,
`currUserHasNpAccount=0` ; les seuls écarts sont des valeurs figées là où la fiche
lit la config (LICENSE_AREA dépend d'un `sdk_ver` constant à `0x330000`, nickname
`"PS3BASE"`).

Les 45 stubs (`35` cxml/Packet, exit/reboot/turnoff, shared memory, notification)
ne sont pas des no-ops chez nous : ils ne sont pas enregistrés, et c'est la bonne
réponse — sauf que le repli de `ppu_runtime.cpp:941-945` répond `r3=0`, donc un
constructeur `cxml::Document` « réussit » sans construire d'objet ; la seule sortie
honnête est `libsysutil` en LLE (§0), qui rend alors notre dispatcher HLE
inatteignable — le choix est binaire et doit être fait explicitement.
