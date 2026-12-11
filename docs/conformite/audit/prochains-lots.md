# Prochains lots HLE — ordonnés par faisabilité mesurée

> **Mis a jour le 2026-12-11** : les six modules de la liste sont fermes.
> `sceNp` (49/49 imports), `sceNpTus` (3/3), `sceNpClans` (2/2), `cellUsbd`
> (11/11 : `cellUsbd.cpp` repond l'etat « bus vide », plus de refus) et
> `cellBGDLUtility` (1 refus nomme, en place) sont servis ; `cellAdec` reste
> 8 refus. Il n'y a donc plus « 42 paires actionnables » : les seuls imports
> encore refuses sont `cellAdec` 8 et `cellCelpEnc` 8, bloques par un codec non
> dechiffre, plus `cellBGDLUtility` 1 (refus nomme en place).
> Source : `console-map.json` (cle `games`), `runtime/src/hle/`, commits
> `24c0015a`, `2a3b3dd2`, `3d24fff7`.

Rôle : analyste. Aucun fichier du dépôt modifié, aucun build, aucun test, aucun jeu
lancé. Seules commandes : `timeout 60 rg`, `timeout 30 sed -n`, et
`ulimit -v 2000000 && timeout 60 python3` en lecture. Le script de jointure est
resté hors du dépôt, dans `/tmp/opencode/fiches/join-lots.py`.

Arbre mesuré : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`.
Référence lue : `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/` (lecture seule).

---

## 0. Résumé

Il reste **42 paires `(module, nom)` actionnables** (48 lignes d'import sur les
quatre jeux), réparties en **6 modules** :

| catégorie | modules | paires |
|---|---|---|
| **faisable maintenant** (corps réel, aucune dépendance absente) | `sceNp`, `sceNpTus`, `sceNpClans` | **24** |
| **faisable en refus nommé utile** (la console rend un code précis hors ligne) | `cellUsbd`, `cellBGDLUtility` | **10** |
| **bloqué** (sous-système absent) | `cellAdec` (codec CELP non déchiffré) | **8** |

Les cinq prochains lots, dans l'ordre retenu, puis le bloqué :

| rang | module | paires | jeux | catégorie | fichier cible |
|---|---|---|---|---|---|
| 1 | `sceNp` | 19 | rc2, ssx, lego | faisable maintenant | `runtime/src/hle/np.cpp` + `np_hle.h` |
| 2 | `sceNpTus` | 3 | rc2 | faisable maintenant | `runtime/src/hle/np.cpp` + `np_hle.h` |
| 3 | `sceNpClans` | 2 | rc2 | faisable maintenant | `runtime/src/hle/np.cpp` + `np_hle.h` |
| 4 | `cellUsbd` | 9 | lego | refus nommé utile | `runtime/src/hle/cellUsbd.cpp` |
| 5 | `cellBGDLUtility` | 1 | ssx | refus nommé utile | `runtime/src/hle/cellBGDLUtility.cpp` (nouveau) |
| — | `cellAdec` | 8 | ssx | **bloqué** (§ 6.1) | `runtime/src/hle/cellAdec.cpp` |

Les lots 1 à 3 servent **rc2** : sur les 48 lignes actionnables, 15 sont appelées
par rc2, 23 par ssx, 10 par lego.

---

## 1. Méthode, ce qui fait foi, et la fraîcheur de la mesure

1. **Les imports** : `docs/conformite/data/console-map.json`, clé `games`
   (rc2 242, ssx 336, lego 281, gta 116 = 975 lignes, 558 paires distinctes).
2. **Les handlers** : grep vivant sur `runtime/src/hle/*.cpp`, les trois formes
   d'enregistrement (`HLE_FUNC`, `hle::Reg`, macros `*_REFUSAL`). Le grep fait
   foi, pas la colonne `ours` de la carte — la carte est en retard sur cinq
   modules (`audit/imports-restants.md` § 1.4).
3. **La faisabilité** : 10 à 30 lignes lues par fonction dans la référence, avec
   le numéro de ligne cité.

**La mesure a été refaite en fin d'analyse.** Pendant sa rédaction, le lot
`cellVoice` a atterri sur la branche (`5209301d` « cellVoice: les quatre derniers
imports de rc2 », 18:07) : 4 handlers, 4 helpers dans `voice_hle.h` et 56 lignes
de test. Les chiffres ci-dessous sont ceux d'**après** ce commit, et `cellVoice`
sort de la liste. Ce n'est pas un détail de forme : le compte est passé de 46
paires actionnables à 42, `real` de 283 à 287, `none` de 258 à 254.

État mesuré :

| mesure | valeur |
|---|---|
| paires distinctes importées | 558 |
| … avec un handler réel | **287** |
| … avec un refus nommé (`CELL_ENOSYS`) | 17 (adec 8, usbd 9) |
| … sans rien (branche `r3 = 0`, `ppu_runtime.cpp:941-945`) | 254 |
| dont modules LLE / PRX non liftés | **229** (lift, pas HLE) |
| **actionnables** | **25 sans handler + 17 refus = 42** |

Les lots déjà atterris ont fermé **35 paires** depuis `imports-restants.md` :
`cellSysutil` 4, `cellGame` 2, `cellMic` 9, `cellVoice` 4, et les 16 refus de
`sceNpCommerce2` devenus 16 handlers réels. `cellFiber`, `cellPamf`, `cellRtc`,
`cellPad`, `cellMouse`, `cellSearchUtility`, `cellMusicDecodeUtility` n'ont plus
une seule paire actionnable.

---

## 2. Les modules restants, regroupés

| module | sans handler | refus nommé | jeux | fichier cible | état du fichier |
|---|---|---|---|---|---|
| `sceNp` | 19 | 0 | rc2 (10), ssx (14), lego (1) | `np.cpp` | 65 entrées `sceNp`/`sceNp2` déjà (47 + 18), `np_hle.h` 656 lignes |
| `cellAdec` | 0 | 8 | ssx (8) | `cellAdec.cpp` | 10 refus, aucune ligne de corps |
| `cellUsbd` | 0 | 9 | lego (9) | `cellUsbd.cpp` | `Init`/`End` réels + 9 refus |
| `sceNpTus` | 3 | 0 | rc2 (3) | `np.cpp` (pas de fichier propre) | aucun handler |
| `sceNpClans` | 2 | 0 | rc2 (2) | `np.cpp` (pas de fichier propre) | aucun handler |
| `cellBGDLUtility` | 1 | 0 | ssx (1) | `cellBGDLUtility.cpp` (nouveau) | aucun handler |

`cellUsbd` est décidé en LLE (`libusbd.prx`, `flag 0`) mais ses 9 refus sont sur
le chemin de démarrage de lego, et le LLE n'est pas une échappatoire : il
déplacerait 9 refus vers 25 syscalls `sys_usbd_*` tous `implemented = 0`
(`refus-chemin-reel.md` § 3.2). C'est pourquoi il compte ici.

Les 238 autres lignes en attente ne sont pas des lots HLE : `cellSpurs` 38,
`cellSail` 37, `cellGcmSys` 35, `sysPrxForUser` 35, `sys_fs` 25, `cellHttp` 20,
`sys_net` 19, `cellCelpEnc` 8, `cellSysmodule` 6, `cellSsl` 3, `cellL10n` 1,
`cellSync` 1, `cellHttpUtil` 1 (+ les 9 `cellUsbd` déjà comptés). Ce sont des
**lignes à faire entrer dans la table liftée**, pas des handlers
(`imports-restants.md` § 5).

---

## 3. Ce que dit la référence, module par module

### 3.0 `cellVoice` — fermé pendant la rédaction, et il valide la méthode

Le 4e import restant (`cellVoiceResetPort`) est la preuve que lire la référence
paie : la fiche `import-priority.md:130` le classait en **refus nommé**
(`0x80310809`, `CELL_VOICE_ERROR_NOT_IMPLEMENTED`), alors que
`cellVoice.cpp:493-510` a un corps réel qui rend `CELL_OK` après deux contrôles.
Le lot atterri implémente exactement ça (`voice_hle.h:498-502`) et le teste
(`tests/voice.cpp:489-497`, « ResetPort leaves the mute flag alone »). Un refus
aurait inventé une erreur que la console ne rend pas.

Les trois autres corps (20, 20 et 29 lignes) sont confirmés par le même commit,
avec une seule déviation documentée : `GetMuteFlag` refuse un pointeur non
mappé (`voice_hle.h:481`) là où RPCS3 déréférence sans test (`:305-310`).

### 3.1 `sceNp` — corps réels, la moitié des helpers existent

Lu : `sceNp.cpp:1769-1795`, `:1796-1829`, `:2083-2110`, `:2112-2138`,
`:2140-2164`, `:1905-1929`, `:755-773` (+ `npDrmIsAvailable` `:634-753`),
`:3397-3418`, `:3843-3889`, `:3724-3756`, `:4349-4381`, `:4444-4456`,
`:4458-4476`, `:4477-4497`, `:4498-4511`, `:4526-4540`, `:5416-5441`,
`:5477-5497`, `:5498-5523`.

**(i) Corps réel ?** Oui pour les 19, de 14 à 34 lignes. Quatre familles :

| famille | fonctions | ce que le corps fait hors ligne |
|---|---|---|
| block list | `AddBlockListEntry` (29), `GetBlockListEntryCount` (28), `GetBlockListEntry` (26) | `NOT_CONNECTED` **en `not_an_error`** (`:2106`), `ID_NOT_FOUND` (`:2131`, `:2160`) |
| friend list | `GetFriendListEntryCount` (27), `GetFriendListEntry` (34), `PresenceByNpId2` (25) | `ID_NOT_FOUND` (`:1788`) / `BUSY 0x8002a66f` (`:1815`), `PresenceByNpId2` délègue au handler NP (`:1929`) |
| manager | `RequestTicket2` (33), `GetEntitlementIdList` (14), `GetEntitlementById` (19), `GetSigninId` (21), `SubSignin` (14), `SubSignout` (15), `ProfileCallGui` (26) | `not_an_error(OFFLINE)` (`:4369`), `not_an_error(0)` sans rien écrire (`:4455`), `ID_NOT_FOUND` (`:4475`), zéro sur 64 octets (`:4495`), `CELL_OK` (`:4510`, `:4538`, `:5440`) |
| lookup / score / drm | `LookupAbortTransaction` (22), `LookupTitleSmallStorage` (6 + helper 40), `LookupUserProfileWithAvatarSizeAsync` (33), `ScoreCreateTitleCtx` (26), `ScoreTerm` (21), `DrmIsAvailable2` (19) | `INVALID_ID` (`0x8002a1a3`) si la transaction n'existe pas, `INVALID_ONLINE_ID` (`0x8002a1a4`) hors ligne, `not_an_error(id)` pour les ctx, verdict DRM déjà écrit chez nous |

Deux limites à écrire dans le code, pas à masquer :

- `sceNpManagerGetEntitlementIdList` rend `not_an_error(0)` **sans écrire la
  liste** (`:4444-4456`, TODO explicite dans la référence) : c'est un succès de
  la référence (« aucun droit »), pas la preuve d'un droit.
- `sceNpProfileCallGui` valide `handler`, lit son propre NpId, rend `CELL_OK` et
  **n'appelle jamais le handler** (`:5416-5441`) : un titre qui attend le
  callback attend indéfiniment. À journaliser comme tel.

**(ii) Dépendance absente ?** Non pour l'état hors ligne. `np_hle.h` porte déjà
`lookup_init/term/create_title_ctx/create_transaction_ctx/poll/`
`title_small_storage_async` (`:187-299`), `manager_*` (`:300-382`),
`basic_*` (`:398-478`), `score_init`/`score_term` (`:606-620`) et
`drm_verdict_for` (`:647`). Il manque **treize** helpers (block 3, friend 3,
entitlement 2, signin 1, ticket2 1, sub-signin 2, profile 1), pas un
sous-système. Aucun appel réseau n'est nécessaire : tous les chemins hors ligne
sortent avant.

**(iii) Jeux servis.** 3 (rc2 32, ssx 41, lego 14 imports du module) ; les 19
manquants font 25 lignes : 10 rc2, 14 ssx, 1 lego, dont 6 partagées rc2+ssx.

### 3.2 `sceNpTus` — corps réels, un état de plus à modéliser

Lu : `sceNpTus.cpp:35-54`, `:56-75`, `:77-101`.

**(i) Corps réel ?** Oui : `Init` 21 lignes (`ALREADY_INITIALIZED`,
`NP_ERROR_NOT_INITIALIZED`, puis `is_NP_TUS_init = true`), `Term` 21 lignes (les
deux mêmes contrôles, puis `false`), `CreateTitleCtx` 26 lignes
(`NOT_INITIALIZED`, arguments manquants → `INSUFFICIENT_ARGUMENT 0x8002a1a1`,
puis `not_an_error(id)` avec `id > 0`).

**(ii) Dépendance absente ?** Non, mais l'état TUS n'existe pas : `np_hle.h`
n'a ni `is_tus_init` ni table de contextes TUS. C'est un compteur d'ids à
ajouter, pas un sous-système.

**(iii) Jeux servis.** 1 (rc2, 3 imports).

### 3.3 `sceNpClans` — corps réels, gestionnaire à créer

Lu : `sceNpClans.cpp:83-110`, `:112-127` ; enum `sceNpClans.h:10-14`.

**(i) Corps réel ?** Oui : `Init` 29 lignes (`ALREADY_INITIALIZED 0x80022701`,
`commId`/`passphrase` nuls → `INVALID_ARGUMENT 0x80022705`, `flags != 0` →
`NOT_SUPPORTED 0x80022703`, allocation du client), `Term` 17 lignes
(`NOT_INITIALIZED 0x80022702`, remise à zéro).

**(ii) Dépendance absente ?** Non pour `Init`/`Term` : le client n'est qu'un
objet alloué, et aucune des deux fonctions ne parle au réseau. Le reste du
module (création de requêtes, envoi) n'est **pas** importé par nos titres.

**(iii) Jeux servis.** 1 (rc2, 2 imports).

### 3.4 `cellUsbd` — la référence n'a pas de corps

Lu : `cellUsbd.cpp:41-51` (`Init`/`End` → `CELL_OK` sans état), puis `:54-177` :
les neuf fonctions sont **six lignes identiques**, `UNIMPLEMENTED_FUNC(cellUsbd);
return CELL_OK;` — `SetThreadPriority2` `:58-63`, `RegisterExtraLdd` `:82-87`,
`UnregisterExtraLdd` `:106-111`, `OpenPipe` `:112-117`, `ClosePipe` `:118-123`,
`ControlTransfer` `:124-129`, `InterruptTransfer` `:136-141`,
`ScanStaticDescriptor` `:154-159`, `SetPrivateData` `:172-177`.

**(i) Corps réel ?** **Non.** Aucun corps, aucun état : `scan/fs.json:22` le dit
déjà (« 27 UNIMPLEMENTED_FUNC … aucune des 18 valeurs n'est jamais produite »).

**(ii) Dépendance absente ?** Aucune dépendance : il n'y a pas de bus, donc la
bonne réponse est « pas de périphérique ». `cellUsbd.h:8-25` donne les 18 codes
exacts, et le runtime n'a aucun `sys_usbd_*` (plage 530-579, `implemented = 0`),
donc **le LLE n'est pas une échappatoire** : il déplacerait 9 refus vers 25
syscalls vides.

**(iii) Jeux servis.** 1 (lego, 11 imports du module dont 9 manquants).

**Coût caché, mesuré :** la référence ne donne même pas les **prototypes**
(`error_code cellUsbdOpenPipe()` sans argument) et aucun en-tête SDK n'est dans
l'arbre. L'ABI doit venir des sites d'appel du titre. C'est ce qui classe ce lot
derrière trois lots à corps réel, malgré ses 9 paires.

### 3.5 `cellBGDLUtility` — la référence est un faux succès

Lu : `cellBgdl.cpp:8-19`.

**(i) Corps réel ?** Non : `cellBGDLGetInfo2` (et son jumeau `GetInfo`) font
`todo(...)` puis `return CELL_OK` **sans écrire `info`** — c'est le faux succès
que `AGENTS.md` interdit, cette fois dans la référence elle-même.

**(ii) Dépendance absente ?** Aucune : BGDL est un service de téléchargement de
boutique, et aucun PRX de `fw/4.91` n'exporte le module
(`refus-chemin-reel.md` § 2.1 : 0 paire). `libsysutil_bgdl.sprx` est `flag 1`
et jamais chargé : pas d'échappatoire LLE non plus.

**(iii) Jeux servis.** 1 (ssx, 1 import).

**Ce qu'on peut écrire :** un refus nommé, ou un état explicite « aucune entrée
BGDL » qui respecte `num`. Ce qui n'est **pas** possible : appeler la référence
« implémentée ». Le choix du code appartient au lot ; aucune fiche ne le donne.

### 3.6 `cellAdec` — corps réels, sous-système absent

Lu : `cellAdec.cpp:227` (LPCM inclus), `:1281-1325` (`get_core_ops`),
`:1449-1482` (`QueryAttr`), `:1484-1520` + `:1577-1649` (`Open`), `:1650-1681`
(`StartSeq`), `:2002-2029` (`GetPcmItem`), `:1520-1560` (création des files
mutex/cond de l'appelant).

**(i) Corps réel ?** Oui, mais **délégué**. Chaque entrée valide ses arguments
puis appelle `core_ops`, une table de fonctions qui vit dans un **autre
module** : `get_core_ops` lit la variable exportée `0xffe42c22` de
`cellCelpDec` (`:1296`), `0xf0190c6c` de `cellCelp8Dec` (`:1310`), etc. Le seul
codec écrit dans l'arbre RPCS3 est LPCM (`g_cell_adec_core_ops_lpcm`, `:227`).

**(ii) Dépendance absente ?** **Oui, deux.**
1. `libcelpdec.sprx` n'est pas déchiffré : `fw/4.91` ne contient que
   `libadec.prx` (vérifié), et la copie de devflash
   (`/root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external/libcelpdec.sprx`,
   35 360 o) commence par `53434500…` (`SCE\0`, chiffrée). Le chemin ssx est
   `ADEC_CELP` (`import-priority.md:129`), donc LPCM ne suffit pas.
2. Le modèle d'exécution : `adecOpen` construit un contexte avec deux files
   mutex/cond **côté invité** (`:1520-1560`) et un worker qui exécute `core_ops`
   en code invité ; notre runtime a les syscalls 100-110 (`sync.cpp:131-294`),
   mais pas de worker qui alterne invité/hôte sur ces files.

**(iii) Jeux servis.** 1 (ssx, 8 imports, tous des refus aujourd'hui).

---

## 4. Grille de faisabilité et tableau ordonné

Quatre critères, 0 à 2 points chacun :

| critère | 2 | 1 | 0 |
|---|---|---|---|
| **A** corps dans la référence | corps réel transcripible | corps partiel / délégué | aucun corps |
| **B** dépendance à un sous-système absent | aucune | état à modéliser | sous-système absent |
| **C** infrastructure déjà dans le runtime | helpers et état réutilisables | nouveau fichier d'état | rien |
| **D** testabilité sans appareil | test unitaire pur | vfs / état | device requis |

Départage à score égal : **nombre de paires fermées**, puis jeux servis.

| module | A | B | C | D | total | rang |
|---|---|---|---|---|---|---|
| `sceNp` | 2 | 1 | 2 | 2 | **7** | 1 |
| `sceNpTus` | 2 | 2 | 1 | 2 | **7** | 2 (départage : 3 paires > 2) |
| `sceNpClans` | 2 | 2 | 1 | 2 | **7** | 3 |
| `cellUsbd` | 0 | 2 | 1 | 2 | **5** | 4 |
| `cellBGDLUtility` | 0 | 2 | 0 | 1 | **3** | 5 |
| `cellAdec` | 2 | 0 | 0 | 0 | **2** | bloqué |

Le classement de `imports-restants.md` § 7 (nombre de jeux, puis de NID) donnait
déjà `sceNp` en tête ; il reste premier, mais pour une autre raison : ce n'est
pas sa taille, c'est le fait que six des dix-neuf corps ont déjà leur helper dans
`np_hle.h` (`score_term`, `lookup_title_small_storage_async`,
`lookup_create_transaction_ctx`, `manager_request_ticket`, `manager_get_np_id`,
`drm_verdict_for`) ; les treize autres sont des validateurs à écrire, pas des
machines à construire.

---

## 5. Les cinq prochains lots

### Lot 1 — `sceNp` : 19 paires (25 lignes), 3 jeux, faisable maintenant

Fichier : `runtime/src/hle/np.cpp` + `np_hle.h`. Test : `tests/np.cpp`.

Les six fonctions partagées rc2+ssx d'abord (elles prouvent la parité entre
titres, le point qui casse quand un handler est copié d'un jeu à l'autre) :

| # | fonction | contrat en une ligne |
|---|---|---|
| 1 | `sceNpBasicAddBlockListEntry(const SceNpId*)` | `!np_init` → `0x8002a662` ; handler non enregistré → `0x8002a66d` ; id nul/vide → `0x8002a665` ; hors ligne → `not_an_error(0x8002a678)` ; sinon `CELL_OK` (`sceNp.cpp:2083-2110`) |
| 2 | `sceNpBasicGetBlockListEntryCount(u32* count)` | `!np_init` → `0x8002a662` ; `count` nul → `0x8002a665` ; hors ligne → `ID_NOT_FOUND 0x8002aa06` ; sinon `*count` = nombre de blocages → `CELL_OK` (`:2112-2138`) |
| 3 | `sceNpBasicGetBlockListEntry(u32 index, SceNpId* npid)` | `!np_init` → `0x8002a662` ; `npid` nul → `0x8002a665` ; hors ligne → `ID_NOT_FOUND` ; sinon écrit l'entrée et rend `CELL_OK` (`:2140-2164`) |

Puis, par famille : friend list (`:1769-1829`, `:1905-1929`, `BUSY 0x8002a66f`
hors ligne pour `GetFriendListEntry`), manager (`RequestTicket2` `:4349-4381` :
`not_an_error(OFFLINE)` hors ligne, `INVALID_STATE` sinon ; `GetSigninId`
`:4477-4497` : 64 octets à zéro ; `GetEntitlementById` `:4458-4476` :
`ID_NOT_FOUND` ; `GetEntitlementIdList` `:4444-4456` : `not_an_error(0)` **sans
écrire**, à documenter ; `SubSignin`/`SubSignout` `:4498-4540` : `CELL_OK`),
lookup (`:3397-3418`, `:3843-3889`, `:3724-3756` : `INVALID_ID 0x8002a1a3`
pour une transaction absente, `INVALID_ONLINE_ID 0x8002a1a4` hors ligne), score
(`:5477-5497`, `:5498-5523` : la machine à états `is_NP_Score_init` existe déjà
dans `np_hle.h:606-620`), drm (`:755-773` : réutilise `np::drm_verdict_for`,
`np_hle.h:647`).

### Lot 2 — `sceNpTus` : 3 paires, 1 jeu (rc2), faisable maintenant

Fichier : `runtime/src/hle/np.cpp` + `np_hle.h` (état `is_tus_init` + compteur
de contextes). Test : section `tus` de `tests/np.cpp`.

| # | fonction | contrat en une ligne |
|---|---|---|
| 1 | `sceNpTusInit(s32 prio)` | déjà init → `ALREADY_INITIALIZED 0x8002a101` ; NP non init → `0x8002aa01` ; sinon `is_tus_init = true` → `CELL_OK` (`sceNpTus.cpp:35-54`) |
| 2 | `sceNpTusTerm()` | pas init TUS → `0x8002a102` ; NP non init → `0x8002aa01` ; sinon `false` → `CELL_OK` (`:56-75`) |
| 3 | `sceNpTusCreateTitleCtx(commId, passphrase, selfNpId)` | pas init TUS → `0x8002a102` ; argument nul → `INSUFFICIENT_ARGUMENT 0x8002a1a1` ; sinon `not_an_error(id)` avec `id > 0` (`:77-101`) |

### Lot 3 — `sceNpClans` : 2 paires, 1 jeu (rc2), faisable maintenant

Fichier : `runtime/src/hle/np.cpp` + `np_hle.h` (gestionnaire `is_clans_init`).
Test : section `clans` de `tests/np.cpp`.

| # | fonction | contrat en une ligne |
|---|---|---|
| 1 | `sceNpClansInit(commId, passphrase, pool, u32* poolSize, u32 flags)` | déjà init → `0x80022701` ; `commId`/`passphrase` nuls → `0x80022705` ; `flags != 0` → `0x80022703` ; sinon allocation + `is_clans_init = true` → `CELL_OK` (`sceNpClans.cpp:83-110`) |
| 2 | `sceNpClansTerm()` | pas init → `0x80022702` ; sinon libère et rend `CELL_OK` (`:112-127`) |

Le module n'a que deux imports : écrire les 20 autres fonctions n'est pas
demandé et ne serait pas testé.

### Lot 4 — `cellUsbd` : 9 paires, 1 jeu (lego), refus nommé utile

Fichier : `runtime/src/hle/cellUsbd.cpp` (remplacer les 9 `USBD_REFUSAL` par un
état « bus vide » réel). Test : `tests/usbd.cpp` (nouveau, ou section de
`tests/refusal_handlers.cpp`).

| # | fonction | contrat en une ligne |
|---|---|---|
| 1 | `cellUsbdOpenPipe(...)` | `!is_init` → `0x80110001` ; pas de bus → `DEVICE_NOT_FOUND 0x8011000a`, aucun handle écrit |
| 2 | `cellUsbdClosePipe(...)` | aucun tuyau n'a jamais été ouvert → `PIPE_NOT_FOUND 0x8011000d` (`cellUsbd.h:20`) |
| 3 | `cellUsbdControlTransfer(...)` | `!is_init` → `0x80110001` ; sinon `DEVICE_NOT_FOUND` |

Les six autres : `InterruptTransfer` → `DEVICE_NOT_FOUND` ;
`RegisterExtraLdd`/`UnregisterExtraLdd` → `LDD_NOT_FOUND 0x80110009` (ou
`CELL_OK` pour l'enregistrement : décision à écrire) ; `ScanStaticDescriptor` →
`CANNOT_GET_DESCRIPTOR 0x80110011` ; `SetPrivateData` → `PIPE_NOT_FOUND` ;
`SetThreadPriority2` → `CELL_OK` documenté (validation seule, comme `Init`).

**Deux réserves à écrire dans le fichier, pas à taire :**

1. la référence n'a **aucun** corps (`cellUsbd.cpp:54-177`), donc ces codes sont
   une **décision de contrat**, pas une transcription. Le log doit le dire ;
2. l'ABI des neuf fonctions est inconnue de la référence (`error_code
   cellUsbdOpenPipe()` sans arguments) et aucun en-tête SDK n'est dans l'arbre.
   Les signatures doivent être établies depuis les sites d'appel du titre
   **avant** d'écrire une ligne.

### Lot 5 — `cellBGDLUtility` : 1 paire, 1 jeu (ssx), refus nommé utile

Fichier : `runtime/src/hle/cellBGDLUtility.cpp` (nouveau). Test :
`tests/bgdl.cpp` (nouveau) ou section de `tests/refusal_handlers.cpp`.

| # | fonction | contrat en une ligne |
|---|---|---|
| 1 | `cellBGDLGetInfo2(const char* serviceId, CellBGDLInfo* info, s32 num)` | aucune entrée BGDL dans ce runtime : écrire zéro remplissage, journaliser, et rendre un code **choisi** — pas `CELL_OK` silencieux comme `cellBgdl.cpp:14-18` |

Une seule fonction : le lot tient en une décision de contrat et un test qui
prouve que `info` n'est pas écrit quand il ne peut pas l'être.

---

## 6. Bloqué, et pourquoi

### 6.1 `cellAdec` — 8 paires, ssx — bloqué par un PRX chiffré, pas par du code

Ce qu'il faudrait débloquer, dans cet ordre :

1. **Lift** : `libcelpdec.sprx` n'existe pas en clair. `fw/4.91` ne contient que
   `libadec.prx` ; la copie de devflash commence par `53434500` (`SCE\0`) et
   `tools/inventory.py` n'en tire `exports: []`. Sans ce PRX, il n'y a pas de
   `CellAdecCoreOps` CELP à appeler, et ssx ne décode pas une seconde de voix.
   **C'est du lift** (déchiffrement + entrée dans la table `files.firmware`),
   pas du handler.
2. **Code** : un worker qui exécute `core_ops` (code invité) tout en tenant les
   deux files mutex/cond du contexte (`cellAdec.cpp:1520-1560`). Les syscalls
   100-110 existent (`runtime/src/lv2/sync.cpp:131-294`) ; l'ordonnanceur
   invité/hôte de ce type n'existe pas.
3. **Périmètre** : LPCM est le seul codec écrit en dur (`:227`) ; un
   `cellAdec` LPCM-seul serait faisable en code pur mais ne servirait **aucun**
   des 8 imports de ssx, qui sont `ADEC_CELP`.

Tant que 1 n'est pas fait, le refus nommé actuel est la bonne réponse
(`refus-chemin-reel.md` § 3.3 et § 5 rang 5).

### 6.2 Le reste n'est pas « bloqué », c'est du lift

`cellSpurs` 38, `cellSail` 37, `cellGcmSys` 35, `sysPrxForUser` 35, `sys_fs` 25,
`cellHttp` 20, `sys_net` 19, `cellCelpEnc` 8, `cellSysmodule` 6, `cellSsl` 3,
`cellL10n` 1, `cellSync` 1, `cellHttpUtil` 1 : 229 paires décidées en LLE dont
le PRX n'est pas dans la table liftée. Elles tombent encore dans `r3 = 0`
aujourd'hui. Ce sont 229 lignes à faire entrer dans `files.firmware`, pas 229
handlers (`imports-restants.md` § 5). Le seul cas qui dépend d'une décision de
port est `cellSysmodule` (6), LLE chez nous, HLE si un port ne lifte pas
`libsysmodule.prx`.

---

## 7. Corrections aux fiches antérieures, mesurées en lisant la référence

| où | ce qui était écrit | ce que la référence dit |
|---|---|---|
| `import-priority.md:130`, `:147` | `cellVoiceResetPort` = refus nommé `0x80310809` | `cellVoice.cpp:493-510` : corps réel, `CELL_OK` après contrôle init/port — **confirmé** par le commit `5209301d` |
| `import-priority.md:123` | les 8 `sceNp` « stub » « n'ont aucune donnée RPCS3 » | 8 corps réels de 14 à 33 lignes (`sceNp.cpp:4444-4540`, `:5416-5441`) |
| `refus-chemin-reel.md` § 3.1 | « 13 refus sans corps » pour `sceNpCommerce2` | déjà corrigé et implémenté dans ce worktree (16 handlers réels) |
| `scan/fs.json:22` | — | `cellUsbd` ne donne même pas les prototypes : l'ABI est un prérequis du lot |

---

## 8. Reproduction

```sh
# handlers vivants (le grep fait foi)
rg -o 'HLE_FUNC\([^,]+, *\w+' runtime/src/hle/*.cpp | sort -u
rg -n 'hle::Reg \w+\("[a-zA-Z]+", "' runtime/src/hle/*.cpp
rg -n '_REFUSAL\(\w+\)' runtime/src/hle/*.cpp

# jointure et compteurs (script hors dépôt)
ulimit -v 2000000 && timeout 60 python3 /tmp/opencode/fiches/join-lots.py

# la référence, par fonction (exemple)
timeout 30 sed -n '2083,2110p'  /root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/sceNp.cpp
timeout 30 sed -n '35,101p'     /root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/sceNpTus.cpp
timeout 30 sed -n '83,127p'     /root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/sceNpClans.cpp
timeout 30 sed -n '54,177p'     /root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/cellUsbd.cpp
timeout 30 sed -n '8,19p'       /root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/cellBgdl.cpp
timeout 30 sed -n '1281,1325p'  /root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/cellAdec.cpp
```

Limites de ce document :

- La faisabilité est une **lecture de code**, pas une trace d'exécution. Aucun
  run n'a été fait : les codes cités viennent de la référence ou des en-têtes,
  jamais d'un journal de jeu.
- `console-map.json` ne couvre pas rdr ; les 42 paires ci-dessus sont donc
  celles des quatre titres qu'il décrit.
- La mesure est datée du commit `5209301d`. Si un lot atterrit pendant la
  lecture, les compteurs du § 1 doivent être refaits — c'est arrivé pour
  `cellVoice`, et c'est ce qui a changé le tableau de 46 à 42.
- Le lot 4 repose sur une ABI non documentée dans l'arbre : sa première tâche
  est une mesure (sites d'appel ou en-tête SDK), pas une écriture.
