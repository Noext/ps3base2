# État des preuves — branche `hle-conformite`

Greffier : relevé factuel, **aucun build, aucun lancement**. Toutes les affirmations
ci-dessous viennent de `git log/show`, `rg`, `ls` et de la lecture des fichiers.

- worktree : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`
- snapshot : **HEAD `2b1a606b`**, 2026-12-11 17:50
- ⚠️ **la branche bougeait pendant l'audit** : HEAD est passé de `1507fff9` (89 commits)
  à `a4c796ac` puis `2b1a606b` (91 commits) en cours de relevé. Les tableaux portent sur
  le snapshot `2b1a606b` ; un commit de plus peut être arrivé depuis.
- `origin/main` = `1b6168af`, `main` = `78853439` (origin/main est **1 commit derrière**
  main, qui porte `78853439 gpu: WGSL-target`). Les deux sont ancêtres de HEAD.
- **Il n'y a aucun CI dans ce dépôt** (pas de `.github/`, aucun `*.yml` de pipeline).
  « Enregistré au CTest » signifie donc *rejouable par `ctest` en local*, jamais exécuté
  automatiquement. La colonne CMake est renseignée dans ce sens.
- `git status --porcelain` : l'arbre **bouge aussi sous l'audit**. À 17:49, 2 fichiers
  modifiés (`runtime/src/hle/cellSysutil.cpp`, `tests/sysutil_handlers.cpp`), 0 non suivi.
  À 17:52, `runtime/src/hle/cellFiber.cpp` modifié et **`tests/cellfiber_handlers.cpp`
  non suivi (517 lignes)** — un test cellFiber en cours d'écriture par un autre agent.
  Rien de tout cela n'est dans les 91 commits ni dans mes tableaux ; je n'y ai pas touché.

---

## 1. Tableau par commit (série conformité, 90 commits)

« CMake » : `reg. (ce commit)` = le `add_test` du test apparaît dans le même commit ;
`déjà reg.` = le test était déjà enregistré avant ; `pas encore` = le test tournait mais
n'était pas dans CMakeLists à ce moment-là.

| service | commit | test touché | CMake | preuve citée |
|---|---|---|---|---|
| cellPamf | `6ac5e9e7` | — | — | — |
| cellPamf | `30878bc4` | pamf_handlers.cpp | **reg. (ce commit)** | pamf_handlers 10 checks 0 echec, enregistre dans CMakeLists.txt. |
| cellPamf | `6cb60332` | pamf_handlers.cpp | déjà reg. | pamf_handlers 20 checks 0 echec (10 + 10), dont un en-tete synthetique avec |
| cellPamf | `1e4bd0b1` | pamf_handlers.cpp | déjà reg. | cellPamf.cpp compile (g++ -fsyntax-only, 0 diagnostic). |
| cellPamf | `0e6b970e` | pamf_handlers.cpp | déjà reg. | pamf_handlers 28 checks 0 echec, dont frameMbsOnly x2>>7, frameRateInfo |
| cellPamf | `8a1fd4d0` | — | — | — |
| cellPamf | `53c5f87b` | pamf_handlers.cpp | déjà reg. | pamf_handlers 28 checks 0 echec, avec la fixture alignee sur |
| cellPamf | `93fecbf3` | pamf_handlers.cpp | déjà reg. | pamf_handlers 28 checks 0 echec ; cellPamf.cpp et cellRtc.cpp compilent. |
| cellPamf | `bbc8c1a1` | — | — | cellPamf.cpp compile ; pamf_handlers 28 checks 0 echec. |
| cellPamf | `b8f95bc0` | pamf_handlers.cpp | déjà reg. | pamf_handlers 35 checks 0 echec (28 + 7). |
| cellPamf | `1507fff9` | pamf_handlers.cpp | déjà reg. | pamf_handlers 76 checks 0 echec (48 nouveaux : les deux tailles, les cinq |
| cellRtc | `4747e9d1` | — | — | cellRtc.cpp compile (g++ -fsyntax-only, 0 diagnostic). |
| cellRtc | `d2517f67` | rtc_handlers.cpp | **reg. (ce commit)** | rtc_handlers 18 checks 0 echec, enregistre dans CMakeLists.txt. |
| cellSearchUtility | `a62e47ef` | — | — | — |
| cellSearchUtility | `f2bbb254` | search_handlers.cpp | **reg. (ce commit)** | search_handlers 18 checks 0 echec, enregistre dans CMakeLists.txt. |
| cellMouse | `5ec93514` | mouse_handlers.cpp | **reg. (ce commit)** | mouse_handlers 13 checks 0 echec, enregistre dans CMakeLists.txt. |
| cellMusicDecode / Utility | `72c31787` | — | — | — |
| cellMusicDecode / Utility | `c1573b9c` | — | — | — (fiche : « preuve manquante, dite dans la fiche ») |
| cellMusicDecode / Utility | `864773ca` | musicdecode_handlers.cpp | déjà reg. | musicdecode_handlers 44 checks 0 echec. |
| cellMusicDecode / Utility | `e631dd4c` | musicdecode_handlers.cpp | **reg. (ce commit)** | musicdecode_handlers 44 checks 0 echec (events 2/4/5 verifies par capture |
| cellAdec | `4d6a7cd4` | — | — | cellAdec.cpp compile (g++ -fsyntax-only, 0 diagnostic). |
| cellSail | `8344a4c8` | — | — | — (décision : pas de code) |
| cellPad | `b5ce8fb1` | — | — | cellPad.cpp, g++ -fsyntax-only, 0 erreur (sandbox hle-conformite-xl) |
| cellPad | `b4eec26e` | sysio.cpp | déjà reg. | tests/sysio.cpp, 126 verifications, 0 echec (sandbox hle-conformite-xl) |
| cellPad | `653707ca` | sysio.cpp | déjà reg. | sysio 128 checks 0 echec (2 nouvelles verifications de taille/offset). |
| cellPad | `591a35d3` | sysio.cpp | déjà reg. | sysio 129 checks 0 echec (taille verifiee). cellPad.cpp compile, |
| cellPad | `9d5c78ea` | pad_handlers.cpp | **reg. (ce commit)** | pad_handlers: 18 checks, 0 failures. Enregistre dans CMakeLists.txt. |
| cellPad | `faec5ed5` | pad_handlers.cpp | déjà reg. | pad_handlers 22 checks 0 echec (18 + 4) : device_type == STANDARD et non la |
| cellPad | `21e98941` | pad_handlers.cpp | déjà reg. | pad_handlers 27 checks 0 echec (22 + 5) : max_connect brut, now_connect, |
| cellPad | `51d97f36` | pad_handlers.cpp | déjà reg. | pad_handlers 37 checks 0 echec (31 + 6) : RawData n'ecrit pas (0xEEEEEEEE |
| cellPad | `e6e96166` | pad_handlers.cpp | déjà reg. | pad_handlers 41 checks 0 echec (37 + 4). Verifie aussi dans le sandbox : |
| cellPad | `e76be55c` | pad_handlers.cpp | déjà reg. | pad_handlers 43 checks 0 echec (41 + 2, dont DataInsert(0,NULL) et |
| cellGame / GetSizeKB | `6a031dcc` | cellgame.cpp | déjà reg. | tests/cellgame.cpp, 82 verifications, 0 echec (sandbox hle-conformite-xl) |
| cellGame / GetSizeKB | `5dfc7b19` | — | — | cellGame.cpp compile (g++ -fsyntax-only, 0 diagnostic). |
| cellGame / GetSizeKB | `1f588e24` | — | — | cellGame.cpp compile (g++ -fsyntax-only, 0 diagnostic). |
| cellGame / GetSizeKB | `7d338824` | cellgame.cpp | déjà reg. | tests/cellgame.cpp, 86 verifications, 0 echec (sandbox hle-conformite-xl) |
| cellGame / GetSizeKB | `ca880504` | cellgame.cpp | déjà reg. | tests/cellgame.cpp, 76 verifications, 0 echec (sandbox hle-conformite-xl) |
| cellGame / GetSizeKB | `4d159833` | game_handlers.cpp | **reg. (ce commit)** | game_handlers 7 checks 0 echec, enregistre dans CMakeLists.txt. |
| cellSaveData | `3939a9c6` | savedata.cpp | déjà reg. | tests/savedata.cpp, 72 verifications, 0 echec (sandbox hle-conformite-xl) |
| cellSaveData | `89ad6f6e` | savedata.cpp | déjà reg. | tests/savedata.cpp, 77 verifications, 0 echec (sandbox hle-conformite-xl) |
| cellSaveData | `c488281a` | savedata.cpp | déjà reg. | tests/savedata.cpp, 80 verifications, 0 echec (sandbox hle-conformite-xl) |
| cellSaveData | `6e949c19` | savedata.cpp | déjà reg. | tests/savedata.cpp, 91 verifications, 0 echec (sandbox hle-conformite-xl) |
| cellSaveData | `ed4d0924` | — | — | cellSaveData.cpp compile (g++ -fsyntax-only, 0 diagnostic). |
| cellSaveData | `991f23f4` | listsave2.cpp | pas encore | — (message : rc=1, 14 checks, 5 failures, WIP) |
| cellSaveData | `676b392f` | listsave2.cpp | pas encore | — (message : rc=139 dans run_op, WIP) |
| cellSaveData | `0928e2ee` | — | — | — (message : « verifiee par la trace du handler ») |
| cellSaveData | `5e2162fd` | listsave2.cpp | **reg. (ce commit)** | listsave2: 14 checks, 0 failures (sandbox hle-conformite-xl, rc=0) |
| cellSaveData | `7770a382` | — | — | cellSaveData.cpp compile (g++ -fsyntax-only, 0 diagnostic). |
| cellSaveData | `3cdbb222` | — | — | cellSaveData.cpp compile (g++ -fsyntax-only, 0 diagnostic). |
| cellSaveData | `fcffa3d1` | — | — | listsave2 14 checks 0 echec et savedata_arity 7 checks 0 echec |
| cellSaveData | `44269fda` | savedata_arity.cpp | **reg. (ce commit)** | savedata_arity: 7 checks, 0 failures. Enregistre dans CMakeLists.txt. |
| cellSaveData | `23e9da3a` | listsave2.cpp | déjà reg. | listsave2: 22 checks, 0 failures (etaient 14). Enregistre dans |
| cellSaveData | `51457339` | listsave2.cpp | déjà reg. | listsave2 27 checks 0 echec, dont un cas FixedSave2 ou funcFixed ecrit |
| cellSaveData | `7eaff6c1` | listsave2.cpp | déjà reg. | listsave2: 32 checks, 0 failures (etaient 27). Deja enregistre dans |
| cellSaveData | `cd1ac201` | listsave2.cpp | déjà reg. | listsave2 27 checks 0 echec. |
| cellSaveData | `49fbb5b9` | — | — | cellSaveData.cpp compile ; listsave2 36 checks 0 echec |
| cellSaveData | `88042444` | listsave2.cpp | déjà reg. | listsave2 38 checks 0 echec (36 + 2). |
| cellSaveData | `fc09700e` | listsave2.cpp | déjà reg. | listsave2 36 checks 0 echec, dont un compte sans sauvegarde ou funcFixed ne |
| sceNpTrophy | `5a5ff697` | — | — | — |
| sceNpTrophy | `2cee6fbb` | — | — | np.cpp compile (g++ -fsyntax-only, 0 diagnostic) ; il ne reste que |
| sceNpTrophy | `0e523d1d` | — | — | sceNpTrophy.cpp et np.cpp compilent (g++ -fsyntax-only, 0 diagnostic). |
| sceNpTrophy | `1bec8f58` | nptrophy.cpp | déjà reg. | tests/nptrophy.cpp, 210 verifications, 0 echec -- dont 2/3 -> 67 (pas 66), |
| sceNpTrophy | `68bf3e9d` | nptrophy.cpp | déjà reg. | nptrophy 216 checks 0 echec (210 + 6). Compile et lance en local. |
| sceNpCommerce2 | `0f120562` | — | — | sceNpCommerce2.cpp compile (g++ -fsyntax-only, 0 diagnostic). |
| cellUsbd | `c080b298` | — | — | cellUsbd.cpp compile (g++ -fsyntax-only, 0 diagnostic). |
| cellFiber | `5924db5d` | — | — | cellFiber.cpp, g++ -fsyntax-only, 0 erreur (sandbox hle-conformite-xl) |
| cellFiber | `a1a99478` | — | — | — (correction de commentaire) |
| cellSync2 | `27740d35` | sync2_deadlk.cpp | **reg. (ce commit)** | tests/sync2_deadlk.cpp, 9 verifications, 0 echec (sandbox hle-conformite-xl) |
| cellStorage | `86b090d1` | cellstorage.cpp | **reg. (ce commit)** | tests/cellstorage.cpp, 21 verifications, 0 echec (sandbox hle-conformite-xl) |
| cellOskDialog | `6a95b351` | osk_event.cpp | **reg. (ce commit)** | tests/osk_event.cpp, 14 verifications, 0 echec (sandbox hle-conformite-xl) |
| cellNetCtl | `ce5c63c3` | cellNetCtl.cpp | déjà reg. | tests/cellNetCtl.cpp, 141 verifications, 0 echec (sandbox hle-conformite-xl) |
| cellAudio | `4d43912a` | — | — | cellAudio.cpp compile (g++ -fsyntax-only, 0 diagnostic). + « NON verifie : aucun test handler » |
| cellAudio | `762c4ac3` | — | — | — (audit, aucun code) |
| cellAudio | `5067c8d1` | cellAudio.cpp | déjà reg. | cellAudio: 219 checks, 0 failures. Deja enregistre dans CMakeLists.txt. |
| cellSysutil | `a4c796ac` | sysutil_handlers.cpp | déjà reg. | sysutil_handlers 162 checks 0 echec (7 nouveaux). |
| cellSysutil | `2b1a606b` | sysutil_handlers.cpp | déjà reg. | sysutil_handlers 167 checks 0 echec (5 nouveaux). |
| sys_net | `8950da9f` | — | — | np.cpp, g++ -fsyntax-only, 0 erreur (sandbox hle-conformite-xl) |
| lv2 / sys_fs | `94f2cb80` | — | — | ppu_runtime.cpp, g++ -fsyntax-only, 0 erreur (sandbox hle-conformite-xl) |
| lv2 / sys_fs | `df53d25b` | — | — | — (fiche seulement) |
| cartes + inventaire | `94140f7e` | — | — | python3 tools/conformite_map.py ... (regenere 00-inventaire.md a |
| cartes + inventaire | `b1b8460a` | — | — | — |
| cartes + inventaire | `ffdbeaa5` | — | — | — |
| cartes + inventaire | `5693e997` | — | — | — |
| cartes + inventaire | `15f758b5` | — | — | — |
| cartes + inventaire | `7f7055c3` | — | — | — |
| cartes + inventaire | `3c9501be` | — | — | — |
| cartes + inventaire | `93bd0872` | — | — | — |
| cartes + inventaire | `31cefbff` | — | — | — |
| cartes + inventaire | `4527ee77` | — | — | — |
| cartes + inventaire | `10a48c62` | — | — | — |

(`78853439 gpu: WGSL-target` est sur `main`, pas dans la série conformité : exclu.)

**Profils de preuve** sur les 91 commits : 53 citent un test exécuté avec son compte de
checks/verifications (44 comme seule preuve, 9 en plus d'une compilation) ; 16 n'ont
qu'une preuve de compilation (`g++ -fsyntax-only`) ; 22 n'ont aucune ligne de preuve,
dont 18 commits de documentation/inventaire et **3 commits de code** : `72c31787`
(cherry-pick), `a1a99478` (commentaire), `5a5ff697` (taille 1176) — plus `78853439`
(gpu, hors série). 14 commits écrivent explicitement « NON verifie ».

---

## 2. Synthèse par service

| service | test handler | au CTest | exécution prouvée | fiche `scan/` |
|---|---|---|---|---|
| cellPamf | `pamf_handlers` | oui (`30878bc4`) | oui, 76 checks | `pamf-impl.md` ✔ |
| cellRtc | `rtc_handlers` | oui (`d2517f67`) | oui, 18 checks | **`rtc-impl.md` absente** |
| cellSearchUtility | `search_handlers` | oui (`f2bbb254`) | oui, 18 checks | `search-impl.md` ✔ (refaite) |
| cellMouse | `mouse_handlers` | oui (`5ec93514`) | oui, 13 checks | **`mouse-impl.md` absente** |
| cellMusicDecode / Utility | `musicdecode_handlers` | oui (`e631dd4c`) | oui, 44 checks | `music-port.md` ✔ |
| cellAdec | **aucun** | — | non (compile seul) | **`adec-impl.md` absente** |
| cellSail | aucun (pas de code) | — | — | `sail-decision.md` ✔ |
| cellPad | `pad_handlers` + `sysio` | oui (`9d5c78ea`) | oui, 43 + 129 | `input.json` ✔ / **`pad-remaining.json` absente** |
| cellGame / GetSizeKB | `game_handlers` + `cellgame` | oui (`4d159833`) | oui, 7 + 86 | `boot-cellgame.json`, `gamedata.json` ✔ |
| cellSaveData | `listsave2`, `savedata`, `savedata_arity` | oui | oui, 38 / 91 / 7 | `save-cellsavedata.json`, `savedata-*` ✔ |
| sceNpTrophy | `nptrophy` (pré-existant) | oui | oui, 216 checks | `np.json` ✔ / **`trophy-state.md` absente** |
| sceNpCommerce2 | **aucun ajouté** | `commerce2_hle` **contredit** | non (compile seul) | **aucune** |
| cellUsbd | **aucun** | — | non (compile seul) | **aucune** |
| cellFiber (19 refus) | **aucun** (`cellfiber_contract` ne couvre pas) | — | non (compile seul) | `fiber-exports.json` ✔ |
| cellSync2 | `sync2_deadlk` | oui (`27740d35`) | oui, 9 checks | `spurs.json` ✔ |
| cellStorage | `cellstorage` | oui (`86b090d1`) | oui, 21 checks | `storage.json` ✔ |
| cellOskDialog | `osk_event` | oui (`6a95b351`) | oui, 14 checks | `sysutil.json` ✔ |
| cellNetCtl | `cellNetCtl` → `netctl` | oui (pré-existant) | oui, 141 checks | `net.json` ✔ |
| cellAudio | `cellAudio` (pré-existant) | oui | oui, 219 checks | `audio.json` ✔ / **`audio-ring.json` absente** |
| cellSysutil | `sysutil_handlers` (pré-existant) | oui | oui, 162 → 167 | `sysutil.json` ✔ |
| sys_net (alias) | **aucun** | — | non (compile seul) | `sysnet-resolution.md` ✔ |
| lv2 (ENOSYS) | `lv2_enosys` pré-existant **n'assortit pas la valeur** | oui | non pour ce changement | `lv2-*.json` ✔ |

---

## 3. Ce qui n'a aucun test, ou n'est pas dans CMakeLists

### 3.1 Services dont le commit n'a AUCUN test au niveau handler

1. **cellAdec** (`4d6a7cd4`) — 10 NIDs rendus `CELL_ENOSYS`. Preuve = `g++ -fsyntax-only`.
   `rg cellAdec tests/` ne renvoie **rien**.
2. **cellUsbd** (`c080b298`) — 9 refus `ENOSYS` + `Init/End`. Preuve = syntax-only.
   Aucun `tests/` ne mentionne `cellUsbd`.
3. **sceNpCommerce2** (`0f120562`) — 16 `ENOSYS` ajoutés. Aucun test ajouté, et voir §3.3.
4. **cellFiber** (`5924db5d`) — 19 exports rendus `ENOSYS`. `tests/cellfiber_contract.cpp`
   existe et est enregistré, mais il ne contient **aucune occurrence de `ENOSYS` /
   `0x80010003`** et n'exerce que 6 fonctions (`CheckStackLimit`, `Exit`, `JoinFiber`,
   `RunFibers`, `WaitFlag`, `Yield`). ⚠️ au moment du relevé, un `tests/cellfiber_handlers.cpp`
   non suivi (517 lignes) était en cours d'écriture : la lacune est peut-être en train
   d'être comblée, mais elle l'est **hors des 91 commits**.
5. **sys_net** (`8950da9f`) — les 4 alias d'enregistrement (`socket`, `bind`,
   `setsockopt`, `socketclose`) n'ont aucun cas ; preuve = syntax-only.
6. **lv2 ENOSYS** (`94f2cb80`) — `tests/lv2_enosys.cpp` **ne vérifie pas la valeur de
   retour** : il ne teste que la table (nom présent, count > 400, pas de doublon). Son
   propre commentaire renvoie à `tests/lv2_dispatch.cpp`, **qui n'existe pas**.

### 3.2 Tests existants mais jamais dans CMakeLists

À l'état final : **aucun**. Les 7 tests handler ajoutés dans la branche sont tous
enregistrés le jour de leur création (tableau §1). Deux réserves :

- `listsave2` est resté **hors CMakeLists pendant 4 commits** (`991f23f4`, `676b392f`,
  `0928e2ee`, `ed4d0924`) ; les deux premiers le disent explicitement
  (« toujours absent de CMakeLists.txt », « NON enregistre »). Il a été enregistré à
  `5e2162fd`.
- `tests/audio_ring.cpp` possède un `add_executable` (CMakeLists:456) mais **aucun
  `add_test`** : il est construit, jamais exécuté. Pré-existant à la branche, hors
  périmètre conformité, cité pour mémoire.

### 3.3 Contradiction statique trouvée : `commerce2_hle` contre `0f120562`

`tests/commerce2_hle.cpp` (enregistré au CTest, ligne 698) inclut le module
(`#include "../runtime/src/hle/sceNpCommerce2.cpp"`, ligne 30) et affirme :

```cpp
/* The funcs this disc does NOT import must stay unregistered ... */
CHECK(stray == 0, "no unimported Commerce2 entry point is registered");
```

Sa liste `not_imported` (26 noms) contient **les 16 noms** que `0f120562` vient
d'enregistrer sous `"sceNpCommerce2"` (`COM2_REFUSAL`, sceNpCommerce2.cpp:417-434) :
`DoCheckoutStart/FinishAsync`, `DoDlListStart/FinishAsync`,
`DoProductBrowseStart/FinishAsync`, `DoProductCodeStart/FinishAsync`,
`GetProductInfoListCreateReq/Start/GetResult`, `InitGetProductInfoListResult`,
`DestroyGetProductInfoListResult`, `GetGameProductInfoFromGetProductInfoListResult`,
`GetBGDLAvailability`, `SetBGDLAvailability`.

Conséquence statique : `stray == 16`, le `CHECK` échoue, le test sort en 1. Le message de
commit dit pourtant « Couverture mesurée après coup : 42/42 imports ont un handler,
0 absent » — l'inverse de l'invariant que le test protège. **Je n'ai pas exécuté le
build** (consigne) ; c'est une contradiction lue dans le code, pas un run.

---

## 4. Fiches `docs/conformite/scan/` : une par service ?

45 entrées dans `scan/`, 20 dans `audit/`. Les services traités **sans fiche dédiée** :

| fiche citée dans le code/les messages | existe ? | citée à |
|---|---|---|
| `rtc-impl.md` (cellRtc) | **NON** | `cellRtc.cpp:82,109`, `rtc_handlers.cpp:3` |
| `mouse-impl.md` (cellMouse) | **NON** | `CMakeLists.txt:784`, `cellMouse.cpp:3`, `mouse_handlers.cpp:3` |
| `adec-impl.md` (cellAdec) | **NON** | `cellAdec.cpp:3` |
| `trophy-state.md` (sceNpTrophy) | **NON** | `sceNpTrophy.cpp:670,711`, `nptrophy_hle.h:154`, `nptrophy.cpp:565,861` |
| `audio-ring.json` (cellAudio) | **NON** | `audio_hle.h:612`, `cellAudio.cpp:268` |
| `pad-remaining.json` (cellPad) | **NON** | `cellPad.cpp:640`, `sysio_hle.h:318`, `sysio.cpp:248`, `pad_handlers.cpp:9` |
| `pamf-offsets.md` (cellPamf) | **NON** | `cellPamf.cpp:248,321,373` |

Aucune de ces 7 fiches n'a **jamais** existé dans aucune branche :
`git log --all --diff-filter=A -- docs/conformite/scan/<nom>` est vide pour chacune.
Elles sont citées par des commentaires de code compilé et par le CMakeLists.

Services traités **sans aucune fiche, même citée** : `cellUsbd` (seul l'audit générique
`audit/resolve-fallback.md`), `sceNpCommerce2` (idem). `cellFiber` a en revanche
`fiber-exports.json`, `cellSync2` a `spurs.json`.

Cas déjà survenu et corrigé : la fiche `cellSearchUtility` avait disparu ; `a62e47ef`
la refait et la commite (« La fiche precedente n'existait plus dans aucun arbre »). Le
même mécanisme est donc encore à l'œuvre pour 7 autres fiches.

---

## 5. Comptes

- `git rev-list --count origin/main..HEAD` = **91** (snapshot `2b1a606b`) ;
  `main..HEAD` = **90** ; `HEAD..origin/main` = 0.
- `origin/main` est 1 commit derrière `main` (`78853439`), qui fait partie de la branche.
- Fichiers non suivis : **0 dans les commits** ; **1 sur le disque** à 17:52
  (`tests/cellfiber_handlers.cpp`, travail en vol). Modifiés non commités : 2 puis 1
  selon l'instant (§ en-tête).
- `add_test` : 47 à `origin/main` → **59** maintenant (+12 : 7 tests handler,
  `listsave2`, `savedata_arity`, `sync2_deadlk`, `cellstorage`, `osk_event`).
- 59 commits de la série touchent `runtime/src/` (60 en comptant `78853439`), 48 touchent
  `tests/`, 18 ne touchent ni l'un ni l'autre.

---

## 6. Les trois preuves les plus faibles

1. **`0f120562` (sceNpCommerce2, 16 ENOSYS)** — seule preuve = `g++ -fsyntax-only`, et le
   test enregistré qui définit l'invariant du module (`commerce2_hle`) affirme
   explicitement l'inverse : les 16 noms doivent rester non enregistrés. Le commit casse
   la seule preuve qui existe sur ce module, sans le voir (aucun CI).
2. **`5924db5d` + `a1a99478` (cellFiber, 19 refus)** — un contrat de refus dont la preuve
   est une compilation, et le test présent (`cellfiber_contract`) ne contient pas une
   seule assertion sur `ENOSYS` : la promesse « 19 exports répondent ENOSYS » n'a aucun
   témoin exécuté.
3. **`4d6a7cd4` (cellAdec) / `c080b298` (cellUsbd)** — 19 refus nommés entre eux, zéro
   test, zéro occurrence dans `tests/`, et la fiche citée (`adec-impl.md`) n'existe pas ;
   seule trace : le compilateur a vu le fichier.

(Mention : `94f2cb80` lv2 — le test cité comme garde (`lv2_enosys`) n'assertit pas la
valeur remplacée, et le test qui le ferait (`lv2_dispatch.cpp`) n'existe pas.)

## 7. Les trois preuves les plus solides

1. **`1507fff9` (cellPamf, 10 NIDs + itérateur EP)** — le compte annoncé (76) est
   exactement le nombre de sites `CHECK` du fichier (77 moins la macro), le test est
   enregistré depuis `30878bc4`, et la fiche `pamf-impl.md` existe : message, code et
   test se recoupent sans reste.
2. **`86b090d1` (cellStorage)** — 21 checks annoncés = 16 sites + 2 tours × 3 checks
   (Export/ImportMove) + 3 noms × 1 check (enregistrement), arithmétique exacte ;
   test enregistré dans le même commit (`cellstorage`), fiche `storage.json` présente.
3. **`5067c8d1` (cellAudio)** — il ferme une dette explicite : `4d43912a` disait
   « NON verifie » ; ce commit écrit 3 dans le slot invité et prouve que les
   échantillons atterrissent dans le bloc 3 (219 checks, test déjà enregistré). Une
   affirmation antérieure non vérifiée devient un cas exécuté, au lieu d'être répétée.
