# Revue : les quatre commits `cellPad` — Ldd / RawData+IIR / PeriphGetInfo / GetDataExtra

Rôle auditeur : **aucun fichier de l'arbre modifié**. Les commits audités sont sur
la branche `hle-conformite`, worktree `.agents/worktrees/hle-conformite`, `HEAD`
= `88042444` :

| commit | sujet |
|---|---|
| `e6e96166` | les quatre Ldd refusent avec « le code de la console » |
| `51d97f36` | GetRawData, FilterIIRInit, FilterIIRFilter |
| `21e98941` | PeriphGetInfo — 180 octets, six tableaux, pclass à zéro |
| `faec5ed5` | GetDataExtra — la lecture ordinaire plus les mots BD/CEC |

Référence : `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/cellPad.cpp`,
`cellPad.h`, `Emu/Io/pad_types.h`, `Emu/Io/pad_config_types.h`,
`Input/pad_thread.cpp`.

> Note de périmètre : ces quatre commits ne sont **pas** dans le checkout
> principal (`runtime/src/hle/cellPad.cpp` y fait 525 lignes, 803 sur la
> branche). Tout ce qui suit porte sur la branche.

## Méthode et preuve

Les quatre diffs lus (`git show <sha> -- runtime/src/hle/cellPad.cpp
runtime/src/hle/sysio_hle.h tests/pad_handlers.cpp`), puis **la branche compilée
et lancée** — le contrat du module est un comportement, pas une lecture :

```
$ tools/machine_lock.sh run "pad_handlers audit compile" -- g++ -std=c++20 -O1 \
    -march=x86-64-v3 -Iruntime/include -Iout/include -Iruntime/src \
    -Iruntime/src/hle -I. -o /tmp/opencode/padbuild/pad_handlers \
    tests/pad_handlers.cpp runtime/src/{memory,regions,mem,reservation,codewatch,\
backtrace_port,host,log}.cpp -ldl -lpthread
$ /tmp/opencode/padbuild/pad_handlers
pad_handlers: 41 checks, 0 failures
```

Le « 41 checks 0 échec » annoncé par les messages de commit est donc **vrai**.
Un second binaire de mesure, `/tmp/opencode/padbuild/probe.cpp` (hors arbre), a
appelé les handlers avec les cas que la suite ne couvre pas ; ses sorties sont
citées ci-dessous. Aucun code du dépôt n'a été touché.

## Tableau

| # | Point | Verdict | Ligne(s) | Correctif en une phrase |
|---|-------|---------|----------|-------------------------|
| 1 | Ldd : `UNINITIALIZED` testé avant tout, les quatre | **VERIFIE** | nous `cellPad.cpp:513,519,525,531` ; ref `:1199-1200,1224-1225,1249-1250,1273-1274` | Aucun. Mesuré : `LddRegister` non initialisé → `0x80121104`. |
| 2 | `LddRegisterController` → `TOO_MANY_DEVICES` inconditionnel | **FAUX** (vs référence) | nous `:512-516` ; ref `:1204-1213` | Le message de commit dit « le code de la console » : la console rend **un handle 0..6** (`not_an_error(handle)`) et ne rend `0x80121109` que si `AddLddPad()` échoue. Le refus est légitime (`AGENTS.md`, refus explicite d'une faculté non implémentée) mais c'est `FATAL`/`UNSUPPORTED_GAMEPAD` qu'il faut nommer, pas « table pleine ». |
| 3 | `LddDataInsert` : handle < 0, `data == NULL` | **FAUX** | nous `:518-522` ; ref `:1230-1231` | La référence rend `0x80121102` (INVALID_PARAMETER) ; nous rendons `0x80121101`. Mesuré : `LddDataInsert(-1,data)` et `LddDataInsert(0,NULL)` → `0x80121101`. Ajouter le test `handle < 0 || handle >= 7 || !data` avant le refus. |
| 4 | `LddDataInsert` : handle valide, pad non LDD | **FAUX** | nous `:518-522` ; ref `:1233-1234` | La référence rend **`NO_DEVICE`** (`0x80121107`), pas `FATAL`. Mesuré : `LddDataInsert(0,data)` → `0x80121101`. |
| 5 | `LddGetPortNo` : handle 0 non LDD | **VERIFIE** | nous `:524-528` ; ref `:1258-1259` | Aucun : `FATAL` est bien le code de la référence ici (avec son propre commentaire « might be incorrect »). |
| 6 | `LddGetPortNo` : handle < 0 | **FAUX** | nous `:524-528` ; ref `:1255-1256` | `INVALID_PARAMETER` attendu ; mesuré `LddGetPortNo(-1)` → `0x80121101`. |
| 7 | `LddUnregisterController` : handle non LDD | **FAUX** | nous `:530-534` ; ref `:1282-1283` | La référence rend **`NO_DEVICE`** ; mesuré `LddUnregister(0)` → `0x80121101`. |
| 8 | `LddUnregisterController` : handle < 0 | **FAUX** | nous `:530-534` ; ref `:1279-1280` | `INVALID_PARAMETER` ; mesuré `LddUnregister(-1)` → `0x80121101`. |
| 9 | `GetRawData` : ordre, codes, **n'écrit rien** | **VERIFIE** | nous `:542-551` ; ref `:821-840` | Aucun. Mesuré : port 1 non connecté → `0x80121107` et le buffer garde `0x22222222` ; port 127 → `0x80121102` ; nul → `0x80121102`. |
| 10 | `FilterIIRInit` : NULL → `0x80121401` | **VERIFIE** | nous `:556-560` ; ref `:1295-1300` | Aucun. |
| 11 | `FilterIIRInit` : `cutoff` non validé | **VERIFIE** (et non un cas manquant) | ref `:1295` (`// TODO: does this check for cutoff > 2 ?`) | Aucun : la référence **ne teste pas** `cutoff`, donc un refus serait un écart. Mesuré : `Init(sos, 99)` → `0`. Le seul manque est un test qui épingle cette règle. |
| 12 | `FilterIIRFilter` : clamp [0,1023] | **VERIFIE** | nous `:565-569` ; ref `:1309` | Aucun. Sur un `u32` la borne basse est sans objet ; mesuré `0xFFFFFFFF`→1023, `1024`→1023, `300`→300. |
| 13 | `PeriphGetInfo` : 180 octets | **VERIFIE** | nous `sysio_hle.h:326` ; ref `cellPad.h:76-87` | Aucun : 12 + 6×7×4 = 180. |
| 14 | `PeriphGetInfo` : ordre `UNINITIALIZED` avant le pointeur nul | **VERIFIE** (code) / **A VERIFIER** (test) | nous `:580-582` ; ref `:737-741` | Aucun dans le handler ; aucun test ne l'exerce (la suite initialise une fois, `tests/pad_handlers.cpp:88`). |
| 15 | `PeriphGetInfo` : `max_connect` brut, `now_connect`, pclass à zéro | **VERIFIE** | nous `:584-593` ; ref `:748,772,769-770` | Aucun **pour un pad standard** : `pclass_*` valent 0 dans `reported_info` (`cellPad.h:32-40`) ; un périphérique spécialisé n'est pas modélisé. |
| 16 | `PeriphGetInfo` : `system_info = 1` | **FAUX** | nous `:585` ; ref `:749` | La référence écrit `rinfo.system_info`, qui vaut **0** par défaut (`pad_config_types.h:35`) et n'est posé à `1` que pendant une interception (`pad_thread.cpp:284-292`) ; or `1` = `CELL_PAD_INFO_INTERCEPTED`, et dans ce cas la référence rend `len = 0` et rien d'autre (`:365-369`) — nous rendons `1` **et** `len = 8`. Écrire 0, ou écrire 1 et cesser de servir les boutons. |
| 17 | Constantes d'offset pclass | **FAUX** | nous `sysio_hle.h:327-328` | `pclass_type` commence à **124** (12 + 4×28) et `pclass_profile` à **152**, pas 132 / 160 : le commentaire « 12 + 5*7*4 » vaut 152 et ne décrit pas la valeur écrite. Le test lit donc `pclass_type[2]` en croyant lire `[0]`. |
| 18 | `PeriphGetData` : 140 octets, règle de port à 7, pclass à zéro | **VERIFIE** | nous `:484-503` ; ref `:780-810` | Aucun. Mesuré : port 7 → `0x80121102` (et non `NO_DEVICE`), `len` de la `CellPadData` imbriquée à `+8`. |
| 19 | `GetDataExtra` : ordre erreur → `device_type` → `button[24..25]` | **VERIFIE** | nous `:608-626` ; ref `:850-862` | Aucun. Mesuré : port 1 non connecté → `0x80121107` et `*device_type` reste à son germe `0xDEADBEEF` (donc l'erreur sort avant l'écriture, comme `:850-853`). |
| 20 | `GetDataExtra` : `button[24]`/`button[25]` aux offsets 52/54 | **VERIFIE** | nous `:621-624` ; ref `:861-862` | Aucun : `CellPadData` = `s32 len` + `u16 button[64]`, donc `4 + 24*2 = 52` et `54`. |
| 21 | `GetDataExtra` : `device_type` NULL accepté | **VERIFIE** (code) / non testé | nous `:620` ; ref `:855` | Aucun dans le handler ; ajouter le cas NULL au test. |
| 22 | `GetDataExtra` : écriture conditionnée à `range_mapped` | **A VERIFIER** (écart assumé) | nous `:620-624` | La référence écrit sans tester le mapping ; ici un pointeur non nul non mappé rend `CELL_OK` **sans rien écrire** — un succès qui n'a pas eu lieu. Écrire et laisser faulter, ou journaliser. |
| 23 | Les tests vérifient-ils la RÈGLE ? | **FAUX** (2 cas sur 4 Ldd) | `tests/pad_handlers.cpp:187-192` | `LddDataInsert(0,0)` attend `FATAL` : la référence rend `INVALID_PARAMETER` (le `!data` de `:1230`) — le test passe pour la mauvaise raison. `LddUnregister(0)` attend `FATAL` alors que la référence rend `NO_DEVICE`. Les deux tests gravent la substitution, pas le contrat. |
| 24 | Cas manquants | **FAUX** | `tests/pad_handlers.cpp` | Aucun test de : handle négatif, `data == NULL` seul, port non connecté pour `GetRawData`/`GetDataExtra`/`PeriphGetData`/`GetData`, `PeriphGetInfo(NULL)`, ordre `UNINITIALIZED`/`INVALID_PARAMETER`, `cutoff` ignoré, `GetRawData(127)`, `device_type` NULL. `cutoff > 2` n'est **pas** un cas à ajouter (la référence ne le teste pas). |

## Détail

### `e6e96166` — les quatre Ldd

Les conditions d'entrée sont justes : les quatre handlers font exactement le
`if (!config.max_connect) return CELL_PAD_ERROR_UNINITIALIZED` de `:1199`,
`:1224`, `:1249`, `:1273`, et c'est mesuré (`LddRegister` avant `cellPadInit` →
`0x80121104`).

Le reste du commit repose sur une phrase fausse : « la réponse honnête est celle
de la console quand il n'y a plus de slot ». La console ne rend
`TOO_MANY_DEVICES` que si `AddLddPad()` échoue (`:1204-1207`) ; sinon elle rend
le handle (`:1213`). Et surtout, **deux des trois « FATAL » ne sont pas les codes
de la référence** :

```c
// cellPad.cpp:1230-1234 — cellPadLddDataInsert
if (handle < 0 || static_cast<u32>(handle) >= pads.size() || !data) // data == NULL stalls on decr
    return CELL_PAD_ERROR_INVALID_PARAMETER;
if (!pads[handle]->ldd)
    return CELL_PAD_ERROR_NO_DEVICE;
```

```c
// cellPad.cpp:1279-1283 — cellPadLddUnregisterController
if (handle < 0 || static_cast<u32>(handle) >= pads.size())
    return CELL_PAD_ERROR_INVALID_PARAMETER;
if (!pads[handle]->ldd)
    return CELL_PAD_ERROR_NO_DEVICE;
```

`FATAL` n'apparaît qu'une fois dans les quatre fonctions, à `:1259`
(`GetPortNo`), avec le commentaire `// might be incorrect` de RPCS3 lui-même.
Le commit a généralisé ce cas unique aux quatre entrées. Mesure :

```
LddRegister()            = 0x80121109  ref: un handle 0..6, ou 0x80121109 si plein
LddDataInsert(-1, data)  = 0x80121101  ref 1230-1231: 0x80121102
LddDataInsert(0, 0)      = 0x80121101  ref 1230-1231: 0x80121102 (!data)
LddDataInsert(0, data)   = 0x80121101  ref 1233-1234: 0x80121107
LddGetPortNo(-1)         = 0x80121101  ref 1255-1256: 0x80121102
LddGetPortNo(0)          = 0x80121101  ref 1258-1259: 0x80121101  (correct)
LddUnregister(0)         = 0x80121101  ref 1282-1283: 0x80121107
LddUnregister(-1)        = 0x80121101  ref 1279-1280: 0x80121102
```

Le refus d'implémenter LDD est défendable et journalisé (`AGENTS.md` :
« Reserve explicit refusals for what genuinely is not implemented, and name it »).
Ce qui ne l'est pas, c'est de rendre un code qui décrit un état faux (table
pleine) et de sauter la validation d'arguments que la référence fait avant son
propre refus : un titre qui appelle `DataInsert(-1, ...)` pour sonder l'API
apprend « pas de pad » au lieu de « argument invalide ». correctif : faire les
deux tests d'arguments de la référence, puis refuser avec un code nommé.

### `51d97f36` — GetRawData, FilterIIRInit, FilterIIRFilter

Le seul des quatre qui est **exact**, et il est exact pour la bonne raison : il
reproduit un vide documenté (`:837-838`, le `memcpy` commenté) au lieu de
l'inventer. Trois mesures le confirment : port 0 → `CELL_OK` buffer intact, port
1 non connecté → `NO_DEVICE` buffer intact, port 127 → `INVALID_PARAMETER`,
nul → `INVALID_PARAMETER`.

`FilterIIRInit` : `!pSos` → `0x80121401`, sinon `CELL_OK` sans écrire, comme
`:1295-1300`. Le `cutoff` n'est pas validé — et c'est **correct** : la référence
ne le valide pas non plus (`// TODO: does this check for cutoff > 2 ?`). Un refus
de `cutoff > 2` aurait été l'écart. Mesuré : `Init(sos, 99)` → `0`.

`FilterIIRFilter` : `std::clamp(filterIn, 0u, 1023u)` sur un `u32` n'a qu'une
borne utile, et `in > 1023 ? 1023 : in` est la même fonction. Mesuré :
`0xFFFFFFFF` → 1023, `1024` → 1023, `300` → 300.

### `21e98941` — PeriphGetInfo

La taille est bonne et pour la bonne raison : elle est dérivée du header
(`cellPad.h:76-87`, six tableaux de `CELL_PAD_MAX_PORT_NUM = 7`), 12 + 168 = 180,
et non recopiée d'un commentaire. L'ordre des deux premiers tests est celui de
`:737-741`. Mesuré : les 180 octets sont écrits, `max_connect` brut = 2,
`now_connect` = 1, `pclass_*` à zéro.

Deux défauts, dont un qui vient d'ailleurs :

1. **`system_info = 1`** (`:585`). La référence écrit `rinfo.system_info`
   (`:749`), qui vaut 0 par défaut (`pad_config_types.h:35`) et n'est mis à
   `CELL_PAD_INFO_INTERCEPTED` que pendant une interception
   (`pad_thread.cpp:284-292`). Or `1` **signifie** « interception » : dans ce cas
   `pad_get_data` rend `len = 0` et n'écrit rien d'autre (`:365-369`). Ce runtime
   annonce donc l'interception et sert quand même huit mots de boutons, ce qui se
   contredit. L'audit précédent (`audit/pad.md`, ligne 9) avait lu « 0x1 =
   INTERCEPTED » comme une **valeur** à écrire alors que la fiche décrit la
   **sémantique du bit** ; `21e98941` a propagé cette lecture dans un handler neuf.
2. **`PAD_PERIPH_PCLASS_TYPE = 132` / `PROFILE = 160`**
   (`sysio_hle.h:327-328`). Les offsets réels sont 124 (12 + 4×28) et 152. Le
   commentaire `12 + 5*7*4` vaut 152, la valeur écrite est 132 : la ligne ne
   s'accorde ni avec le header ni avec elle-même. Conséquence : le test
   `tests/pad_handlers.cpp:137` lit `pi + 132`, c'est-à-dire `pclass_type[2]`, en
   annonçant `pclass_type[0]`. Les deux valent zéro aujourd'hui, donc pas de faux
   vert — mais l'assertion ne mesure pas la règle qu'elle nomme et ne verrait pas
   une écriture dans `pclass_type[0]`.

Écart mineur, hors périmètre du commit : la référence efface
`CELL_PAD_STATUS_ASSIGN_CHANGES` dans l'état après copie (`:760`, « ce qui rend
l'appel non idempotent ») ; nous ne touchons pas l'état. Sans effet ici (le bit
n'est jamais posé) mais ce n'est pas la même machine à états.

### `faec5ed5` — GetDataExtra

L'ordre est celui de `:850-862`, et il est mesuré sur le cas qui compte — celui
où l'erreur doit sortir **avant** l'écriture : port 1 non connecté rend
`0x80121107` et laisse `*device_type` à son germe, exactement comme
`if (auto err = cellPadGetData(...)) return err;`. Le chemin « ré-entre dans
GetData » est correct ici parce que `cellPadGetData` ne fait que lire `r3/r4` et
écrire `r3` ; les deux registres sont sauvegardés et rendus, et le `base` passé à
`nullptr` est inutilisé dans ce module. C'est une fragilité (un futur handler qui
lirait `base` casserait la ré-entrance en silence), pas un bug.

Les offsets sont bons : `4 + 24*2 = 52`, `4 + 25*2 = 54`, dans les 132 octets
validés par `GetData` juste avant.

Reste l'écart du `range_mapped` (`:620-624`). La référence n'a pas ce test : un
pointeur non nul non mappé y provoquerait un défaut, ici il produit `CELL_OK`
avec zéro octet écrit. C'est la forme que `AGENTS.md` interdit (« un succès qui
n'a pas eu lieu »), même si elle est plus difficile à atteindre que les autres
cas de ce fichier.

## Ce que les tests prouvent, et ce qu'ils ne prouvent pas

Le compte annoncé est exact (41 checks, 0 échec, mesuré). Mais deux checks
**gravent une valeur fausse** :

```c
CHECK(low32(call(ctx, hle::hle_sys_io_cellPadLddDataInsert, 0, 0)) ==
          static_cast<uint32_t>(hle::sysio::PAD_ERROR_FATAL),
      "LddDataInsert(0) -> FATAL");           // ref: INVALID_PARAMETER (!data)
CHECK(low32(call(ctx, hle::hle_sys_io_cellPadLddUnregisterController, 0)) ==
          static_cast<uint32_t>(hle::sysio::PAD_ERROR_FATAL),
      "LddUnregisterController(0) -> FATAL");  // ref: NO_DEVICE
```

Ces deux lignes passent sur l'implémentation et **échoueraient** sur la
référence : elles vérifient la substitution, pas le contrat.

Deux autres sont faibles sans être fausses : `GetDataExtra` vérifie
`button[1] != 0` (donc « la lecture a eu lieu ») mais pas que les 132 octets sont
ceux de `GetData` ; `PeriphGetInfo` vérifie `pclass_type` à un offset faux.

Manquent, par ordre d'utilité : handle négatif, `data == NULL` seul, port non
connecté pour `GetRawData`/`GetDataExtra`/`PeriphGetData`/`GetData`,
`PeriphGetInfo(NULL)` et l'ordre `UNINITIALIZED`/`INVALID_PARAMETER` (le commit
`21e98941` l'affirme sans le mesurer), `GetRawData(127)`, `device_type == NULL`,
et un check qui épingle que `cutoff` est **ignoré** (99 → `CELL_OK`). En revanche
`cutoff > 2` n'a pas à être testé : la référence ne le traite pas, et le traiter
serait l'écart.
