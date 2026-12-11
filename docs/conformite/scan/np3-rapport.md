# np3 -- les trois derniers imports `sceNp` sans handler

Référence unique : `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/sceNp.cpp` (lecture seule).
État du runtime : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite` (lecture seule
pour cette tâche ; `sceNp_restants.cpp`, les onze du lot (a), y sont déjà landés).
Sources de cette tâche : `/tmp/opencode/work/np3/`.

**Compte : 3 handlers, 64 CHECK, 0 échec.** Détail en §6.

---

## 1. Contrat de chacune

### 1.1 `sceNpManagerRequestTicket2` -- NID `8297F1EC`, sceNp.cpp:4349-4380

```
error_code sceNpManagerRequestTicket2(cptr<SceNpId> npId, cptr<SceNpTicketVersion> version,
                                      cptr<char> serviceId, cptr<void> cookie, u32 cookieSize,
                                      cptr<char> entitlementId, u32 consumedCount)
```

Sept arguments, **tous en registres** : npId r3, version r4, serviceId r5, cookie r6,
**cookieSize r7** (cinquième argument -- la version s'est glissée devant, alors qu'elle est
quatrième dans `sceNpManagerRequestTicket`, :4318), entitlementId r8, consumedCount r9.

| # | contrôle | code | ligne |
|---|---|---|---|
| 1 | `!is_NP_init` | `0x8002aa01` | :4357-4360 |
| 2 | `!npId \|\| !serviceId \|\| cookieSize > 1024` | `0x8002a015` (AUTH_EINVALID_ARGUMENT) | :4362-4365 |
| 3 | `get_psn_status() == OFFLINE` | **`not_an_error(0x8002aa0c)`** -- une valeur, pas un rapport d'erreur | :4367-4370 |
| 4 | `!= LOGGING_IN && != ONLINE` | `0x8002aa0a` | :4372-4375 |
| 5 | `req_ticket(0x00020001, ...)` puis `CELL_OK` | `0` | :4377-4379 |

Hors ligne on s'arrête à 3, donc **le code hors ligne est `0x8002aa0c` porté par r3 comme
valeur**.

**Écritures invité : aucune.** Le seul effet de la référence est `req_ticket` (:4377), qui est
après le gate.

**Ce que la référence NE fait pas** :
- `version` n'est **jamais lu** (log à :4352-4353, dernière comparaison :4379) : un `version` nul
  passe. Ajouter un contrôle ferait rendre `0x8002a015` là où la console rend la valeur hors
  ligne.
- la version passée à `req_ticket` est la constante `0x00020001`, pas celle de l'appelant ;
- `cookie`, `entitlementId`, `consumedCount` ne sont pas validés ;
- rien n'est écrit, aucun callback, aucune transaction.

### 1.2 `sceNpLookupUserProfileWithAvatarSizeAsync` -- NID `1FDB3EC2`, sceNp.cpp:3724-3756

```
error_code sceNpLookupUserProfileWithAvatarSizeAsync(
    s32 transId, s32 avatarSizeType, cptr<SceNpId> npId, ptr<SceNpUserInfo> userInfo,
    ptr<SceNpAboutMe> aboutMe, ptr<SceNpMyLanguages> languages, ptr<SceNpCountryCode> countryCode,
    ptr<void> avatarImageData, u32 avatarImageDataMaxSize, ptr<u32> avatarImageDataSize,
    s32 prio, ptr<void> option)
```

Douze arguments : r3..r10 pour les huit premiers, **les quatre derniers sur la pile invitée**
(`sp+0x70` avatarImageDataMaxSize, `sp+0x78` avatarImageDataSize, `sp+0x80` prio, **`sp+0x88`
option**) -- PPU ABI, `gpr[1] + 0x30 + 8*(i-1)`, `PPUThread.cpp` `get_stack_arg`.

| # | contrôle | code | ligne |
|---|---|---|---|
| 1 | `!is_NP_Lookup_init` | `0x8002a102` | :3734-3737 |
| 2 | `!npId` | **`0x8002a1a1`** (INSUFFICIENT_ARGUMENT) | :3739-3742 |
| 3 | `option != null` | `0x8002a104` | :3744-3747 |
| 4 | `psn != ONLINE` | `0x8002a1a4` (INVALID_ONLINE_ID) | :3749-3752 |
| 5 | `lookup_user_profile` + `complete_lookup_async` | `0` | :3754-3755 |

Hors ligne on s'arrête à 4, **code `0x8002a1a4`**.

**Écritures invité : aucune.** Les six sorties (`userInfo`, `aboutMe`, `languages`,
`countryCode`, `avatarImageData`, `avatarImageDataSize`) ne sont touchées qu'à l'étape 5, que le
gate précède.

**Ce que la référence NE fait pas** :
- `transId` **n'est pas résolu** avant le gate : l'id n'est consulté que dans
  `complete_lookup_async` (:3214-3227, atteint à :3755), donc hors ligne un id bidon rend
  `0x8002a1a4` et jamais `0x8002a1a3`. `INVALID_ONLINE_ID` l'emporte sur `INVALID_ID` ;
- `avatarSizeType`, `avatarImageDataMaxSize` et `prio` ne sont pas validés ;
- `np_init` n'est pas consulté (seul `is_NP_Lookup_init` l'est) ;
- aucune transaction n'est créée, complétée ni avortée.

### 1.3 `sceNpManagerSubSignin` -- NID `442381F7`, sceNp.cpp:4498-4510

```
error_code sceNpManagerSubSignin(CellSysutilUserId userId, ptr<SceNpManagerSubSigninCallback> cb_func,
                                 ptr<void> cb_arg, s32 flag)
```

Quatre arguments en registres.

| # | contrôle | code | ligne |
|---|---|---|---|
| 1 | `!is_NP_init` | `0x8002aa01` | :4504-4507 |
| 2 | -- | `CELL_OK` | :4509 |

**Écritures invité : aucune.** `userId`, `cb_func`, `cb_arg`, `flag` ne sont ni lus ni validés.

**Ce que la référence NE fait pas -- et c'est le point de la classe (c)** : elle **n'arme pas
`cb_func`**. Le pointeur n'est pas seulement jamais appelé, il n'est **jamais stocké** (:4509 est
un `return` nu). Le contrat ABI est « ouvrir la GUI de sous-connexion puis appeler
`cb_func(userId, result, cb_arg)` » ; ni la GUI ni la session PSN qu'exige un sous-compte
n'existent ici. Conséquence pour un titre : `CELL_OK` rendu sans callback le laisse attendre
indéfiniment.

L'implémentation retenue est donc celle de la fiche : **rendre le code de la référence
(`CELL_OK`) et rendre le mensonge visible** par un `LOG_WARN` qui nomme le callback qui ne
partira pas. Inventer un code d'erreur aurait été un contrat que la console n'a pas.

---

## 2. Écriture -- `/tmp/opencode/work/np3/sceNp_3.cpp` (235 lignes)

Aucun fichier existant n'est modifié : `np_hle.h`, `np.cpp` et `sceNp_restants.cpp` sont
inchangés. Le fichier suit le style de `np.cpp` / `sceNp_restants.cpp` :

- **pont d'état** : `npdetail::np_state()` et `npdetail::np_psn_status()` sont **déclarés**
  exactement comme dans `runtime/src/hle/sceNp_restants.cpp:46-51` (définis dans `np.cpp:198` et
  `:137`) ; pas de seconde copie du drapeau du manager ;
- **règles** en `namespace np`, `inline`, dans le fichier, pour que le test pilote le même code
  que les imports. Deux réutilisent l'existant : `np::manager_request_ticket` (np_hle.h:376-383)
  et `np::lookup_gate` (np_hle.h:277-279) ;
- **aucune constante nouvelle** : les huit codes nécessaires sont déjà dans `np_hle.h`
  (`E_NOT_INITIALIZED`, `E_AUTH_INVALID_ARGUMENT`, `E_OFFLINE`, `E_INVALID_STATE`,
  `E_COMM_NOT_INITIALIZED`, `E_COMM_INSUFFICIENT_ARGUMENT`, `E_COMM_INVALID_ARGUMENT`,
  `E_COMM_INVALID_ONLINE_ID`) ;
- **lecture de `option`** : `np_stack_arg32(ctx, 12)` lit `sp + 0x30 + 8*11 = sp+0x88`, en
  big-endian, sous `vm::range_mapped`. Lire `a32(ctx, 8)` aurait pris **r11**, qui n'est pas un
  argument -- c'est exactement l'erreur qui a coûté une session à `cellSaveData.cpp:918-931`.
  Si le slot n'est pas lisible, le handler le dit (`LOG_WARN`) au lieu de prendre l'argument pour
  nul en silence ;
- **logs** : une ligne `LOG_INFO` par appel, qui nomme la fonction et porte le code (c'est la
  preuve attendue : elle remplace la ligne `unresolved ... (0x0)` du dispatch).

Deux `LOG_WARN` sur les branches **en ligne**, qui sont les seules où le code de la référence ne
suffit pas :

- `RequestTicket2` : `r == 0` -> aucun ticket n'est demandé (pas de RPCN ici), `GetTicket`
  continuera de lire un ticket vide ;
- `LookupUserProfile...` : `r == 0` -> aucune requête n'est mise en file, `PollAsync` ne complétera
  jamais la transaction. C'est l'écart partagé par toute la famille `sceNpLookup` déjà
  implémentée (`np.cpp:530`) ; il est nommé, pas silencieux.

---

## 3. Preuve

Compilation des sources du worktree (lecture seule) + la copie de test exacte du diff :

```
$ W=/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite
$ cd /tmp/opencode/work/np3/tree
$ g++ -std=c++20 -O1 -march=native \
    -I"$W/runtime/include" -I"$W/runtime/src" -I"$W/runtime/src/hle" \
    tests/np3_test.cpp \
    "$W/runtime/src/"{memory,regions,mem,reservation,codewatch,symbols,backtrace_port,host,log,vfs}.cpp \
    -o np3_test
$ ./np3_test > /tmp/opencode/work/np3/run.log 2>&1; echo $?
0
$ tail -1 /tmp/opencode/work/np3/run.log
64 checks, 0 failures
```

Le module compile aussi seul, sans warning, avec les drapeaux du projet :

```
$ g++ -std=c++20 -O2 -march=native -Wall -Wextra -Wno-unused-parameter \
    -I"$W/runtime/include" -I"$W/runtime/src" -I"$W/runtime/src/hle" \
    -c /tmp/opencode/work/np3/sceNp_3.cpp -o /tmp/opencode/work/np3/sceNp_3.o
$ nm -C --undefined-only sceNp_3.o | grep -E "npdetail|Reg|logging|vm::"
                 U vm::range_mapped(unsigned int, unsigned long)
                 U vm::g_base
                 U hle::Reg::Reg(char const*, char const*, void (*)(ppu::Context&, unsigned char*))
                 U hle::npdetail::np_psn_status()
                 U hle::npdetail::np_state()
                 U logging::write(logging::Level, char const*, char const*, ...)
```

Les deux seuls symboles de `npdetail` sont ceux que `np.cpp` définit : aucun doublon possible
(`tools/check_no_dup_symbols.sh` ne concerne que `gowa_stubs.cpp`, non touché). Aucune des trois
règles ni le helper de pile n'existe ailleurs dans `runtime/` ou `tests/` (grep vide).

Extraits de `run.log` (les lignes qui portent le contrat) :

```
I sceNp: ManagerRequestTicket2 npId=... version=0x00000000 service=... cookieSize=1024 ... -> 0x8002aa0c (OFFLINE, not_an_error: a value, not an error)
I sceNp: ManagerRequestTicket2 npId=0x00000000 ... -> 0x8002a015
I sceNp: ManagerRequestTicket2 npId=0x00000000 ... -> 0x8002aa01          # npId nul AVANT init
I sceNp: LookupUserProfileWithAvatarSizeAsync transId=2147483647 ... option=0x00000000 -> 0x8002a1a4 (no output written)
I sceNp: LookupUserProfileWithAvatarSizeAsync transId=0 ... npId=0x00000000 -> 0x8002a102
I sceNp: LookupUserProfileWithAvatarSizeAsync transId=0 ... npId=0x00000000 -> 0x8002a1a1
I sceNp: LookupUserProfileWithAvatarSizeAsync transId=0 ... option=0x22123450 -> 0x8002a104     # lu en pile
I sceNp: ManagerSubSignin userId=1 cb_func=0x22123450 cb_arg=0x22123480 flag=0 -> 0x00000000
W sceNp: ManagerSubSignin: cb_func 0x22123450 is NOT armed -- ...
```

Les 64 CHECK du test :

| section | ce qui est vérifié | CHECK |
|---|---|---|
| préalable | la mémoire invitée du test est bien projetée | 1 |
| 0 | les trois noms de registre (`sceNp::<name>`) + le v1 n'est pas ré-écrit | 4 |
| 1a | règle `RequestTicket2` : 8 codes, ordre init-avant-argument, `COOKIE_MAX_SIZE` à la borne | 8 |
| 1b | handler `RequestTicket2` : init/npId/serviceId/cookieSize hors ligne, `version` nul toléré, non-écriture de `npId` et du cookie, LOGGING_IN/ONLINE | 17 (10 contrôles + 7 appels) |
| 2a | règle profil : ordre des 4 contrôles, `0x8002a1a1` pour npId, `0x8002a104` pour option, `0x8002a1a4` hors ligne, 0 en ligne, pas de test `np_init` | 6 |
| 2b | handler profil hors ligne : `0x8002a1a4` avec un `transId` bidon, **les six sorties intactes** (canary 0xCD), aucun objet créé | 9 |
| 2c | handler profil : ordre, `option` lu à `sp+0x88`, npId avant option, pile illisible -> pas de faute | 10 |
| 3a | règle `SubSignin` : `0x8002aa01` puis 0 | 2 |
| 3b | handler `SubSignin` : `0x8002aa01` / 0, **aucun drapeau changé, cb_func/cb_arg stockés nulle part**, aucune écriture invité | 7 |
| **total** | | **64** |

Machine au moment de la preuve : `tools/machine_lock.sh status` -> `free` ; `cut -d' ' -f1-3
/proc/loadavg` -> `24.44 18.54 15.46` ; **un `ps3base --no-launcher` d'un autre travail tourne**
(pid 2659853, hors verrou). Le test est fonctionnel et déterministe (aucune mesure de temps), donc
la charge ne l'affecte pas ; c'est écrit ici pour que personne ne lise ces 64 CHECK comme une
mesure de performance.

---

## 4. Le diff à appliquer -- `/tmp/opencode/work/np3/np3.diff`

```
 CMakeLists.txt              |  12 +
 runtime/src/hle/sceNp_3.cpp | 235 ++++++++++
 tests/np3_test.cpp          | 457 +++++++++++++++++++++++++++++++++++++++++++
 3 files changed, 704 insertions(+)
```

- `runtime/src/hle/sceNp_3.cpp` : nouveau, ramassé par le GLOB existant
  (`runtime/src/hle/*.cpp`, `CMakeLists.txt:154`) -- **aucune autre modification du build** ;
- `tests/np3_test.cpp` : nouveau ; **identique octet pour octet** à
  `/tmp/opencode/work/np3/np3_test.cpp` sauf la ligne d'include, qui devient
  `#include "../runtime/src/hle/sceNp_3.cpp"` (forme de `tests/np_restants.cpp:36`). C'est
  **cette** copie, sous `tree/`, qui a été compilée et exécutée : 64/0 ;
- `CMakeLists.txt` : une cible `np3_test` (mêmes sources que `np_restants`
  -- memory/regions/mem/reservation/codewatch/symbols/backtrace_port/host/log/vfs --, mêmes
  includes, `PS3BASE_ARCH_FLAGS`, `add_test`), insérée juste après le bloc `np_restants`.

Vérification d'application sur le worktree, sans rien y écrire :

```
$ git -C /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite \
      apply --check /tmp/opencode/work/np3/np3.diff ; echo $?
0
```

Application :

```
cd /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite
git apply /tmp/opencode/work/np3/np3.diff
```

Rien de généré, aucune clé, aucune image : le diff ne touche que trois fichiers texte.

---

## 5. Écarts connus (et pourquoi ils sont laissés)

1. **Branche en ligne de `LookupUserProfileWithAvatarSizeAsync`** : la référence met la requête en
   file et la complète via le thread HTTP ; ici il n'y a pas de thread, donc `CELL_OK` est rendu
   sans completion et sans écriture. C'est le même écart que `lookup_npid_async`
   (`np.cpp:530`), déjà dans l'arbre. Il est signalé par un `LOG_WARN` sur cette branche ; le code
   retourné reste celui de la console.
2. **Branche en ligne de `RequestTicket2`** : `CELL_OK` rendu sans `req_ticket`, donc `GetTicket`
   lira un ticket vide (comportement déjà en place pour toute la famille `ManagerGetTicket`).
   Signalé par `LOG_WARN`.
3. **`SubSignin`** : `CELL_OK` sans callback, comme la référence. Ce n'est pas un écart à la
   référence -- c'est la référence. Rendre un autre code aurait été un écart.

Hors ligne -- le mode par défaut, `np_psn_status()` ne rend OFFLINE que si `PS3BASE_NP_ONLINE`
n'est pas posé (`np.cpp:137-149`) -- les trois handlers sont exacts.

---

## 6. Comptes

| | |
|---|---|
| handlers écrits | **3** |
| règles `namespace np` ajoutées | **3** (`manager_request_ticket2`, `lookup_user_profile_with_avatar_size_async`, `manager_sub_signin`) |
| constantes ajoutées | **0** (les huit nécessaires sont dans `np_hle.h`) |
| fichiers existants modifiés | **0** (`CMakeLists.txt` reçoit une cible de test, aucun code) |
| CHECK exécutés | **64** |
| échecs | **0** |
| appels de handler couverts | **15** |
| écritures invité produites par les 3 handlers | **0** |
