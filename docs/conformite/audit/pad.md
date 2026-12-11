# Audit de conformité — `cellPad` (`sys_io`, moitié « pad »)

> **Mis a jour le 2026-12-11** : les deux lignes « absent » de la table ont
> change. `cellPadGetDataExtra` est enregistre (`cellPad.cpp:585`). `cellMouse`
> n'est plus un fichier inexistant : `runtime/src/hle/cellMouse.cpp` porte 5
> handlers et les 5 imports `cellMouse` de ssx (`Init`, `End`, `GetInfo`,
> `ClearBuf`, `GetDataList`) sont servis — le « 10 importations a r3=0 » et le
> module « a ecrire » ne sont plus l'etat.
> Source : `runtime/src/hle/cellPad.cpp:585`, `cellMouse.cpp`,
> `console-map.json` (ssx, module `sys_io`).

Fiche : `docs/conformite/scan/input.json`, `modules.cellPad` + `extra.cellPad`
(27 entrées de comportement).
Nous : `runtime/src/hle/cellPad.cpp` (525 lignes, 7 handlers),
`runtime/src/hle/sysio_hle.h:260-466` (`PadState`, la logique de décision),
dispatch `runtime/src/ppu_runtime.cpp:187-195` et `:941-944`.
Périphérie lue : `runtime/src/host_input.cpp:387-441` (`poll_pad`),
`runtime/src/host_input_port.cpp:11-33` (chemin wasm), `tests/sysio.cpp:201-290`.
Rôle auditeur : aucun code modifié, aucun build, aucun test lancé. Chaque
affirmation est une lecture de fichier avec sa ligne.

Classes : **bloquant probable** = un titre obtient un succès qui n'a pas eu
lieu, ou une structure qu'il va lire ; **douteux** = valeur ou état faux mais
sans conséquence connue sur les quatre titres ; **cosmétique** = écart réel
mais invisible pour l'invité, ou d'intention seulement.

## 1. Couverture : 7 exports sur 24

La fiche décrit les 24 exports `cellPad*` du PRX `sys_io` — 23 nommés plus le
NID nu `0x3733EA3C` (`docs/conformite/data/console-map.json`, 24 lignes sur les
52 du module `sys_io`).
Nous en enregistrons 7, tous dans `cellPad.cpp` :

`cellPadInit` (415), `cellPadEnd` (430), `cellPadGetInfo2` (442),
`cellPadGetData` (470), `cellPadClearBuf` (484), `cellPadSetPortSetting` (496),
`cellPadSetActDirect` (508).

Les 17 autres n'ont aucun handler. Ce n'est pas neutre : une importation qui ne
résout rien tombe dans `ppu_runtime.cpp:941-944`, qui journalise **une fois**
`unimplemented sys_io::<nom>` puis écrit `r3 = 0`. Un `cellPad*` non écrit
répond donc `CELL_OK` avec la structure de l'appelant intacte. C'est la forme
que `AGENTS.md` interdit (« Never a fake success »), et c'est le premier écart
de ce module — avant tout désaccord de valeur.

Les quatre titres de l'inventaire (`00-inventaire.md:356-378`) n'importent que
six de nos sept handlers — `cellPadInit`, `cellPadEnd`, `cellPadGetData`,
`cellPadGetInfo2`, `cellPadSetPortSetting`, `cellPadSetActDirect` — donc aucune
des 17 absences n'est exercée aujourd'hui. Elles restent des pièges pour le
prochain titre.

## 2. Écarts

| # | Fonction | Nous (ligne) | Fiche | Écart | Classe | Correctif minimal |
|---|---|---|---|---|---|---|
| 1 | `cellPadSetPressMode` / `cellPadSetSensorMode` | absent | Équivalents SDK de `cellPadSetInfo` (nom absent de RPCS3) : init, port≥127 ou `mode>1` → 0x80121102, port≥7 `CELL_OK` sans effet, capacité absente → 0x80121108, sinon pose/efface `PRESS_ON`/`SENSOR_ON` | Non enregistrés → `r3=0`, rien n'est stocké : le titre croit le mode press actif et n'obtiendra **jamais** `len=20` ni les pressions | bloquant probable | Deux handlers de ~20 lignes sur `capability()` + `port_setting[port]`. |
| 2 | `cellPadGetInfo` (v1) | absent | memset de toute la structure, `max_connect` brut, `system_info=0x1`, `port_status` avec `ASSIGN_CHANGES` effacé, `vendor_id`/`product_id` si `CONNECTED`, `now_connect` | `r3=0`, structure de l'appelant non touchée : le titre lit l'ancien contenu comme un état valide | bloquant probable | Handler de ~25 lignes sur `PadState` (3 en-têtes + 4 tableaux de 7, 124 octets). |
| 3 | `cellPadGetCapabilityInfo` | absent | memset des 32 `u32`, `info[0]=capability` (0x1F sur notre pad), déconnecté → 0x00121107 | `r3=0` et les 32 mots intacts : le titre lit une capability au hasard, souvent 0 → « pas de capteur, pas d'actuateur » | douteux | Handler de ~15 lignes ; `memset` puis un seul mot. |
| 4 | `cellPadGetDataExtra` | absent | Appelle GetData, écrit `CELL_PAD_DEV_TYPE_STANDARD` (0) dans `device_type` si non NULL, force `button[24]=button[25]=0` | Absent. Et `0x3733EA3C`, que la fiche dit exporté par `sys_io` et utilisé par l'ému PS1 du firmware, est **inatteignable par construction** : `hle::Reg` est indexé par nom (`runtime/include/runtime/hle.h:14-16`) et cet export n'en a pas | douteux | Écrire GetDataExtra, puis une résolution par NID pour `0x3733EA3C`. |
| 5 | `cellPadPeriphGetInfo` / `cellPadPeriphGetData` | absent | Structures périphériques ; GetData réutilise `pad_get_data` puis remplit les offsets 24+ (guitare/batterie/DJ/tapis), neutres documentés (whammy 0x80, platter 0x80, effet 0x0019) | `r3=0` : un titre qui interroge un périphérique lit des zéros comme un succès | douteux | Refuser explicitement avec une erreur nommée tant que les profils ne sont pas écrits. |
| 6 | `cellPadLddRegisterController` / `DataInsert` / `GetPortNo` / `Unregister` | absent | Register → handle positif en `not_an_error` (échec 0x80121109) ; DataInsert copie un `CellPadData` ; GetPortNo rend le handle | `r3=0` = handle 0 ; `DataInsert(0)` répondra ensuite 0x80121102 et le titre ne saura pas que rien n'est enregistré | douteux | Refuser explicitement (0x80121101/0x80121102 nommés) ou ajouter un pad LDD à `PadState`. |
| 7 | `cellPadSetActDirect` — rumble | 508-523 | `SetRumble(port, motor[1], motor[0])`, `motor[1]` = gros moteur | Aucun appel : les octets `motor` ne sont jamais lus, seuls les 6 `reserved` sont testés | cosmétique | Hook hôte `SDL_RumbleGamepad` ; sans lui le retour reste correct. |
| 8 | `cellPadSetActDirect` — ordre | 514-521 | Init testé avant tout | La validation du pointeur (8 octets mappés) est faite **avant** `set_act_direct` : param non nul non mappé + pad non initialisé → 0x80121102 au lieu de 0x80121104 | cosmétique | Tester `max_connect` avant de lire `param`, ou valider dans le handler après l'appel. |
| 9 | `cellPadGetInfo2` — `system_info` | 452 | 0x1 (`CELL_PAD_INFO_INTERCEPTED`), explicite pour GetInfo et « même schéma » pour GetInfo2 | Écrit 0 | douteux | Écrire `1`. |
| 10 | Valeurs au repos des capteurs | 299-300 | X,Y,Z,G = **512, 399, 512, 512** | `b[20..23] = 512,512,512,512` : Y vaut 512 au lieu de 399 | douteux | `b[21] = 399`. |
| 11 | `CellPadData.len` = 0 | 395 ; `sysio_hle.h:447-451` | Hors `SENSOR_ON`, `len=0` tant que l'état n'a pas bougé ; `ClearBuf` force un renvoi | `len` vaut toujours 8/20/24. Déviation **déjà documentée** (`sysio_hle.h:441-446`) : pas de cache d'état à comparer, et un pad neutre rapporterait « rien » à chaque frame | douteux | Garder (le titre serait affamé sinon), mais la fiche de module doit la nommer. |
| 12 | Zone 8..19 de l'appelant en `PRESS_OFF` | 398-405 | « la zone 8..20 (offsets 8-19) est mise à zéro et la copie s'arrête à 8 » | Le zéro est écrit dans `b[]` **local** puis seuls `len` mots sont recopiés : les offsets 8..19 du buffer appelant gardent leurs valeurs précédentes (un titre qui réutilise son `CellPadData` relit de vieilles pressions) | douteux | Après la boucle, `vm::write16(out+4+2*i, 0)` pour `i` de `len` à 20. |
| 13 | `cellPadClearBuf` | 484-491 | Remet `data` à zéro, analogiques à 128, capteurs aux défauts, marque le buffer vidé pour forcer un renvoi | Ne touche rien (ce runtime n'a pas de buffer) ; les valeurs de repos sont refaites à chaque `fill()`, donc seul l'effet « force un renvoi » manque — et il est sans objet puisque `len` n'est jamais 0 | cosmétique | Rien, ou porter `m_buffer_cleared` si l'écart 11 est corrigé. |
| 14 | `cellPadInit` | 415-425 | `sys_config_start` + un événement `sys_io` de connexion par pad réel | Ni l'un ni l'autre (assumé et commenté 410-414) | cosmétique | Rouvrir seulement si un titre attend l'événement. |
| 15 | `cellPadGetInfo2` — `port_status` | 349, 454 | `port_status` avec `ASSIGN_CHANGES` (0x2) effacé après copie | Toujours 0x1 ou 0 ; le bit 0x2 n'est jamais posé | cosmétique | RAS : configuration statique, aucun changement d'affectation. |
| 16 | Bouton PS | 87-94 | `digital1` bit 0x100 | Absent de `button_of` et de `host_input.cpp` : aucun chemin ne peut le poser, et une ligne `ps` de `PS3BASE_INPUT_CMD` est ignorée sans message | cosmétique | Ajouter `{"ps", 2, 0x100, 0}` à la table. |
| 17 | `fill()` — port codé en dur | 395 | La longueur vient du port demandé | `data_len(g_pad.port_setting[0])` : inatteignable aujourd'hui (seul le port 0 est connecté), faux dès qu'un deuxième pad existe | cosmétique | Passer `port` à `fill()`. |
| 18 | `cellPadGetRawData` | absent | RPCS3 partiel (todo) : valide init/port/device puis `CELL_OK` en laissant `data` non écrit | Absent → `r3=0` et `data` intacte : le comportement observable est **le même** que celui de RPCS3, qui ne recopie rien non plus | cosmétique | Aucun. Ne pas l'écrire pour faire mieux que la fiche : ce serait un contrat inventé. |
| 19 | `cellPadFilterIIRInit` / `FilterIIRFilter` | absent | RPCS3 partiel : Init ne teste que le pointeur, Filter renvoie `filterIn` clampé 0..1023 | Absents → `r3=0`, soit exactement ce que produit le stub RPCS3 (aucun filtre appliqué) | cosmétique | Aucun : l'absence et le stub se valent côté invité. |
| 20 | `cellMouse*` (hors périmètre pad) | fichier inexistant | 10 exports `sys_io` | Aucun `runtime/src/hle/cellMouse.cpp` : 10 importations répondent `r3=0` avec la structure intacte ; `ssx` les importe (`00-inventaire.md:360-370`) | bloquant probable | Hors audit : module entier à écrire ou à refuser explicitement. |

## 3. Les cinq points prioritaires, un par un

### 3.1 `CellPadData.len` — unités u16, 0/8/20/24

Conforme sur les unités. `sysio_hle.h:447-451` rend 24 si `SENSOR_ON`, sinon 20
si `PRESS_ON`, sinon 8, `SENSOR_ON` prioritaire — c'est l'ordre de la fiche.
`cellPad.cpp:395-405` écrit `len` comme un `s32` puis `len` mots `u16` à partir
de `out+4`, donc 8 mots = offsets 0..7, 20 = 0..19, 24 = 0..23 : les offsets de
la fiche sont couverts exactement (`tests/sysio.cpp:270-278` verrouille les
trois valeurs).

Deux écarts :

- **`len=0` n'arrive jamais** (écart 11). Conséquence : un titre qui se sert de
  `len` comme « rien de neuf » retraite le même état à chaque frame, et
  `cellPadClearBuf` perd son seul effet observable. La déviation est écrite et
  justifiée (pas de cache à comparer), mais elle n'est pas dans la fiche.
- **La zone 8..19 n'est pas effacée chez l'appelant en `PRESS_OFF`** (écart 12).

### 3.2 `digital1` / `digital2` et pressions

Conforme, bit pour bit. `cellPad.cpp:88-94` :

- offset 2 : `select 0x01, l3 0x02, r3 0x04, start 0x08, up 0x10, right 0x20,
  down 0x40, left 0x80` — identique à la fiche ; **PS 0x100 manque** (écart 16).
- offset 3 : `l2 0x01, r2 0x02, l1 0x04, r1 0x08, triangle 0x10, circle 0x20,
  cross 0x40, square 0x80` — identique à la fiche.
- offsets 8..19 : `right 8, left 9, up 10, down 11, triangle 12, circle 13,
  cross 14, square 15, l1 16, r1 17, l2 18, r2 19` — identique à la fiche, dans
  son ordre. `host_input.cpp:26-29` écrit 0xFF dans le champ de pression du
  bouton pressé, donc « 0..255, 255 si enfoncé » est tenu pour un pad digital ;
  L2/R2 reçoivent en plus la valeur analogique réelle (ligne 404-412).
- `PRESS_ON` actif est bien la seule condition qui fait lire ces champs, et
  `PRESS_OFF` les remet à zéro côté local (398-400).

### 3.3 Valeurs au repos

Analogiques conformes : `b[4..7] = 0x80` (128) aux offsets de la fiche
(R X=4, R Y=5, L X=6, L Y=7), posés avant `poll_pad` pour survivre à un pad
absent (`cellPad.cpp:298`).
Capteurs : un seul écart, Y=512 au lieu de 399 (écart 10), ligne 299-300.
Les pressions au repos valent 0 et non 255 — conforme, 255 est réservé au
bouton enfoncé.

### 3.4 En-tête `button[1] = 0x70 | min(len/2, 15)`

Conforme (`cellPad.cpp:396-397`), y compris `button[0]=0`. Valeurs produites :
`0x74` (len 8), `0x7A` (len 20), `0x7C` (len 24). La formule est appliquée après
`poll_pad`, donc l'écrasement de `b[0..1]` par le chemin wasm
(`host_input_port.cpp:26`) ne peut pas la corrompre. Rien à corriger.

### 3.5 Port déconnecté → `NO_DEVICE` sans écrire la data

Conforme sur le fond, et c'est le point où la fiche est en tort sur la valeur.

`sysio_hle.h:377-383` applique l'ordre exact de la fiche : init (0x80121104),
`port>=127` ou data nul (0x80121102), `port>=get_max_connect()` (0x80121107),
puis connexion. `cellPad.cpp:472-474` retourne **avant** `fill()` : la
`CellPadData` de l'appelant n'est pas touchée, ce que `tests/sysio.cpp:230-238`
verrouille pour l'ordre et `cellPad.cpp:464-469` documente pour l'écriture.

En revanche la fiche dit que `not_an_error` « efface le bit d'erreur » et rend
`0x00121107`. C'est faux : `not_an_error` ne change pas la valeur, il empêche
seulement de la journaliser comme une faute. Le dépôt le dit déjà ailleurs —
`tests/voice.cpp:342` attend `0x80310812` (négatif) pour un `not_an_error`, et
`np_hle.h:308` : « the value is the code, the sign bit is not an error report ».
`tests/sysio.cpp:58-59` attend `PAD_ERROR_NO_DEVICE == 0x80121107`. Notre retour
est donc correct et **c'est la fiche qui doit être corrigée**. Il reste qu'aucun
mécanisme ne distingue « pas de périphérique » d'une vraie faute côté invité —
exactement comme chez RPCS3, où la distinction n'existe que dans le log.

Cas non atteignable aujourd'hui : `connected[1..6]` est faux (`sysio_hle.h:332`),
donc `cellPadGetData(1..6)` rend 0x80121107 (erreur) là où RPCS3, avec un port
configuré mais sans pad, rendrait la même valeur en non-erreur. Valeur identique,
intention différente : aucun titre ne peut les distinguer.

### 3.6 Les noms que la fiche dit absents de RPCS3

Vérifié : `cellPadGetDataList`, `cellPadSetActuator`, `cellPadInfo` et
`cellPadSetInfo` n'apparaissent **nulle part** dans `runtime/src`
(`rg` sur ces quatre noms : zéro résultat). C'est correct — ces noms n'existent
pas dans le PRX, et les inventer créerait un contrat que la console n'a pas.

Mais la fiche dit aussi quels exports RPCS3 en tient lieu, et c'est là que le
bât blesse : sur les quatre familles d'équivalents, **une seule est écrite**.

| nom SDK absent | équivalent RPCS3 | chez nous |
|---|---|---|
| `cellPadGetDataList` | `cellPadGetDataExtra`, `cellPadPeriphGetData` | absents (écarts 4, 5) |
| `cellPadSetActuator` | `cellPadSetActDirect` | écrit (508), rumble absent (écart 7) |
| `cellPadInfo` | `cellPadInfoPressMode`, `cellPadInfoSensorMode` | absents (écart 2) |
| `cellPadSetInfo` | `cellPadSetPressMode`, `cellPadSetSensorMode` | absents (écart 1) |

## 4. Fiche à corriger

1. `cellPadGetData` : remplacer « not_an_error (bit d'erreur effacé, valeur
   positive 0x00121107) » par `0x80121107` tel quel. Preuves locales :
   `tests/sysio.cpp:58-59`, `tests/voice.cpp:342`, `np_hle.h:308`.
2. `cellPadGetInfo2` : « même schéma » ne dit pas `system_info`. Écrire
   explicitement s'il vaut `CELL_PAD_INFO_INTERCEPTED` (0x1) comme pour
   GetInfo — c'est la seule façon d'auditer la ligne 452.
3. `CellPadData` : la fiche dit « len compte des u16 » puis donne
   `0x7<<4 | min(len/2,15)`. Préciser que `len` est le nombre total de mots
   *en-tête compris* (8 mots = offsets 0..7), sinon la moitié des lecteurs
   comprendra un compte d'octets.
4. `cellPadGetData_pressions` : « hors mode press, 255 si le bouton est enfoncé
   et 0 sinon » contredit « si PRESS_OFF, la zone 8..20 est mise à zéro ». La
   seconde phrase est la bonne ; la première décrit la valeur de pression d'un
   bouton digital, pas le cas `PRESS_OFF`.
5. `cellPadSetActuator` / `GetDataList` / `Info` / `SetInfo` : la note de module
   est exacte, mais elle gagnerait à nommer les sept handlers RPCS3 qui les
   remplacent (GetDataExtra, PeriphGetData, SetActDirect, InfoPressMode,
   InfoSensorMode, SetPressMode, SetSensorMode), pour qu'un audit de couverture
   ne les compte pas comme « rien ».

## 5. Ce qui est conforme (vérifié ligne à ligne)

- Erreurs : les dix codes `0x8012110x` sont exacts (`sysio_hle.h:265-274`),
  `PADFILTER_ERROR_INVALID_PARAMETER` n'est pas utilisé puisque le filtre est
  absent.
- `cellPadInit` : refus de 0 et de >127, `ALREADY_INITIALIZED` sur un second
  appel, `port_setting` remis à `PRESS_OFF|SENSOR_OFF` (`sysio_hle.h:356-362`) ;
  `max_connect` garde la valeur brute et n'est borné qu'à la lecture.
- `cellPadEnd` : `0x80121104` sans init, remise à 0 sinon (`sysio_hle.h:366-370`).
- `cellPadSetPortSetting` : `port>=127` → 0x80121102, `port>=7` → `CELL_OK`
  sans effet, seuls PRESS/SENSOR conservés (`sysio_hle.h:389-402`) — le cas
  « 100 » est testé (`tests/sysio.cpp:258-260`).
- `cellPadSetActDirect` : ordre init → param → `reserved` conditionné à
  `sdk_ver > 0x1FFFFF` en comparaison **signée** → `max_connect` → capacité
  (`sysio_hle.h:409-423`), et `sdk_ver` vient bien des paramètres de process
  (`cellPad.cpp:70`).
- `cellPadGetInfo2` : `memset` de 124 octets, `max_connect` clampé à 7,
  `capability`/`device_type` nuls hors connexion, `now_connect` = 1
  (`cellPad.cpp:447-460`, `sysio_hle.h:342-355`), capacité 0x1F = les cinq bits
  de la fiche.
- `cellPadGetData` : aucun octet écrit quand la fonction refuse.

## 6. À corriger d'abord

1. Enregistrer `cellPadSetPressMode` et `cellPadSetSensorMode` : aujourd'hui ils
   rendent `CELL_OK` sans rien stocker, et le titre n'obtiendra jamais `len=20`.
2. Enregistrer `cellPadGetInfo` : `r3=0` avec une structure intacte est le pire
   cas de la règle « never a fake success » de ce module.
3. Enregistrer `cellPadGetCapabilityInfo` (memset 32 `u32` + un mot) et
   `cellPadGetDataExtra` (+ résolution par NID pour `0x3733EA3C`).
4. Trois valeurs fausses, trois lignes : `system_info=0x1` (452), capteur Y=399
   (299), zéros 8..19 écrits chez l'appelant en `PRESS_OFF` (398-405).
5. Remplacer, pour les 9 exports qu'on ne veut pas écrire (GetRawData, Periph*,
   Ldd*, FilterIIR*), le `r3=0` du dispatch par une erreur nommée — sinon
   l'absence se lit comme un succès.
