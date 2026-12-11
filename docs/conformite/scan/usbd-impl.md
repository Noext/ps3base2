# cellUsbd — les 9 refus de lego, contrat réel de la console

> **Mis a jour le 2026-12-11** : les neuf refus ne sont plus des refus. Le
> contrat mesure ici a ete implemente : `cellUsbd.cpp` porte 11 handlers reels
> (bus vide, table de devices/pipes), les **11/11** imports de lego repondent, et
> `grep REFUSAL cellUsbd.cpp` = 0. Le document reste la reference du contrat ; sa
> presentation « les 9 refus de lego » est l'etat d'avant.
> Source : `runtime/src/hle/cellUsbd.cpp`, `console-map.json` (cellUsbd 11/11),
> commits `3d24fff7`, `f05b5325`.

Lecture seule. Aucun fichier du dépôt modifié, aucun build, aucun jeu lancé.
Sources : `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellUsbd.{cpp,h}` (lecture),
`refs/rpcs3/rpcs3/Emu/Cell/lv2/sys_usbd.{cpp,h}` (lecture),
`fw/4.91/libusbd.prx` (ELF PPC64-BE déchiffré, désassemblé par capstone
`CS_ARCH_PPC/CS_MODE_64|BIG_ENDIAN`), `runtime/src/lv2/syscall_table.h`.

---

## 0. Verdict en tête

**Les neuf refus sont faux, et l'audit a raison sur le fond : la console répond
une erreur déterministe, sans matériel et sans syscall, pour sept des neuf.**

La raison est mécanique : `libusbd.prx` tient sa propre table de périphériques.
Sur un bus vide elle est vide, donc tout identifiant de device ou de pipe est
inconnu, et la recherche échoue **avant** tout accès au matériel. Les codes sont
donc des constantes du chemin d'échec, pas des résultats de transfert :

| export | réponse de la console, bus vide | source (adresse dans libusbd.prx) |
|---|---|---|
| cellUsbdOpenPipe | `0x8011000a` DEVICE_NOT_FOUND | `0x2f54`→`0x2f74` |
| cellUsbdClosePipe | `0x8011000d` PIPE_NOT_FOUND | `0x9234`→`0x924c` |
| cellUsbdControlTransfer | `0x8011000d` PIPE_NOT_FOUND | `0x84c8`→`0x87e8`→`0x881c` |
| cellUsbdInterruptTransfer | `0x8011000d` PIPE_NOT_FOUND | idem, entrée commune `0x8384` |
| cellUsbdSetPrivateData | `0x8011000a` DEVICE_NOT_FOUND | `0x8c18`/`0x8c34` |
| cellUsbdScanStaticDescriptor | **`0` (CELL_OK)** | `0x8c8c`→`0x8c90` |
| cellUsbdRegisterExtraLdd | `0` (enregistrement en RAM ; `559` sur le chemin) | `0x6bd8`, `sc` à `0x6e2c` |
| cellUsbdUnregisterExtraLdd | `0x80110009` LDD_NOT_FOUND si rien n'est enregistré | `0x3520`/`0x3534` |
| cellUsbdSetThreadPriority2 | `0` si la plage est valide, sinon `0x80110004` | `0x696c` |

Le vrai correctif n'est donc pas « ENOSYS » mais **un état d'initialisation et
une table de devices/pipes vides**. Les trois fonctions qui touchent réellement
aux syscalls sur le chemin atteignable sont `RegisterExtraLdd` (`559`),
`UnregisterExtraLdd` (`536`, `558`) et `SetThreadPriority2` (`47`, `48`) ;
`Init`/`End` en touchent (`530`, `531`, threads, file d'événements).

Deux réserves, mesurées et non contournables :

1. **La signature exacte n'existe dans aucune référence du dépôt.**
   `refs/rpcs3/.../cellUsbd.cpp` déclare les 30 fonctions en `error_code f()`
   sans paramètres — ce n'est pas un oubli, RPCS3 lit les arguments par l'ABI
   au point d'appel. Le seul en-tête avec des prototypes dans l'arbre est
   `refs/ps3recomp/libs/hardware/cellUsbd.h`, et il est **faux** (voir piège 3).
   Ce qui est mesurable, c'est le *nombre* d'arguments et leur *usage* dans
   `libusbd.prx` ; les noms et les structures ne le sont pas.
2. `cellUsbdInit` ne peut pas être fidèle (il alloue 0x1c8 octets, crée deux
   threads, ouvre une file d'événements et appelle `sys_usbd_initialize`).
   Ce qui est fidèle et suffisant, c'est son **contrat observable** : un drapeau
   global, `0` au premier appel, `0x80110002` au second, et `0x80110001` rendu
   par tous les autres exports tant qu'il est à zéro.

---

## 1. Ce que fait la référence RPCS3, export par export

`refs/rpcs3/rpcs3/Emu/Cell/Modules/cellUsbd.cpp` : **aucune** des 30 fonctions
n'a de corps. Le fichier est intégralement :

```cpp
error_code cellUsbdInit()  { cellUsbd.warning("cellUsbdInit()");  return CELL_OK; }   // l.38
error_code cellUsbdEnd()   { cellUsbd.warning("cellUsbdEnd()");   return CELL_OK; }   // l.45
error_code cellUsbdXxx()   { UNIMPLEMENTED_FUNC(cellUsbd); return CELL_OK; }          // l.52-212
```

Les neuf exports demandés sont donc **`UNIMPLEMENTED_FUNC` + `return CELL_OK`**,
c'est-à-dire un succès sans contrat : RPCS3 ne valide rien, n'écrit rien, ne
touche aucun handle. Il n'y a **rien à porter** de `cellUsbd.cpp` ; la seule
référence utile est `sys_usbd.cpp`, qui est l'étage LV2 sous la bibliothèque.

| export | corps RPCS3 | corps `sys_usbd` correspondant (l.) | ce que fait vraiment `sys_usbd` |
|---|---|---|---|
| cellUsbdOpenPipe | `UNIMPLEMENTED_FUNC`, `CELL_OK` | `sys_usbd_open_pipe` l.1370 | `if (!is_init \|\| !handled_devices.count(device_handle)) return CELL_EINVAL;` puis `open_pipe` |
| cellUsbdClosePipe | idem | `sys_usbd_close_pipe` l.1406 | `if (!is_init \|\| !is_pipe(pipe_handle)) return CELL_EINVAL;` puis `close_pipe` |
| cellUsbdControlTransfer | idem | `sys_usbd_transfer_data` l.1515 | valide, alloue un `UsbTransfer`, pousse au handler, attend |
| cellUsbdInterruptTransfer | idem | `sys_usbd_transfer_data` l.1515 (même routine, `type_transfer=3`) | idem |
| cellUsbdSetPrivateData | idem | — (aucun équivalent LV2) | pure bibliothèque |
| cellUsbdScanStaticDescriptor | idem | `sys_usbd_get_descriptor{,_size}` l.1284/1302 | `if (!is_init \|\| !handled_devices.count(device_handle)) return CELL_EINVAL;` |
| cellUsbdRegisterExtraLdd | idem | `sys_usbd_register_extra_ldd` l.1244 | `if (!is_init) return CELL_EINVAL;` `add_ldd(...)` → `CELL_OK`/`CELL_EEXIST` |
| cellUsbdUnregisterExtraLdd | idem | `sys_usbd_unregister_extra_ldd` l.1264 | `remove_ldd(...)` → `CELL_OK`/`CELL_ESRCH` |
| cellUsbdSetThreadPriority2 | idem | — (syscalls `47`/`48` directement) | pure bibliothèque |

Point important : dans RPCS3, **bus vide = `handled_devices` vide = `CELL_EINVAL`
partout**, parce que le handle de device est vérifié contre la table. `CELL_EINVAL`
vaut `0x80010002` (`ErrorCodes.h:105`). La console, elle, répond
`0x8011000a`/`0x8011000d`. **Ce ne sont pas les mêmes codes** : recopier
`sys_usbd` donnerait `CELL_EINVAL` là où le titre attend un code `cellUsbd`.

---

## 2. La table complète des `CELL_USBD_ERROR_*`

`refs/rpcs3/rpcs3/Emu/Cell/Modules/cellUsbd.h:7-26`. Les dix-huit valeurs sont
aussi celles que construit `libusbd.prx` (scan des `lis r,-0x7fef` + `ori`, aucune
autre constante `0x8011xxxx` n'existe dans le module) :

| nom | valeur | construite dans libusbd.prx | rendue par un chemin atteignable bus vide |
|---|---|---|---|
| CELL_USBD_ERROR_NOT_INITIALIZED | `0x80110001` | oui, 59 sites | **oui** — tous les exports sauf Scan |
| CELL_USBD_ERROR_ALREADY_INITIALIZED | `0x80110002` | oui, 1 (`0x4d9c`) | oui — `Init` appelé deux fois |
| CELL_USBD_ERROR_NO_MEMORY | `0x80110003` | oui, 4 | oui — allocation 0x1c8 de `Init` |
| CELL_USBD_ERROR_INVALID_PARAM | `0x80110004` | oui, 32 | oui — pointeur NULL, plage de priorité |
| CELL_USBD_ERROR_INVALID_TRANSFER_TYPE | `0x80110005` | oui, 8 | non (type fixé par l'export) |
| CELL_USBD_ERROR_LDD_ALREADY_REGISTERED | `0x80110006` | oui, 6 | oui — double enregistrement |
| CELL_USBD_ERROR_LDD_NOT_ALLOCATED | `0x80110007` | oui, 6 | oui — corps de `RegisterExtraLdd` étendu |
| CELL_USBD_ERROR_LDD_NOT_RELEASED | `0x80110008` | oui, 2 | non (il faudrait un LDD encore attaché) |
| CELL_USBD_ERROR_LDD_NOT_FOUND | `0x80110009` | oui, 4 | **oui** — `UnregisterExtraLdd` sans enregistrement |
| CELL_USBD_ERROR_DEVICE_NOT_FOUND | `0x8011000a` | oui, 5 | **oui** — `OpenPipe`, `SetPrivateData` |
| CELL_USBD_ERROR_PIPE_NOT_ALLOCATED | `0x8011000b` | oui, 2 | non |
| CELL_USBD_ERROR_PIPE_NOT_RELEASED | `0x8011000c` | oui, 2 | non (il faudrait un pipe ouvert) |
| CELL_USBD_ERROR_PIPE_NOT_FOUND | `0x8011000d` | oui, 10 | **oui** — `ClosePipe`, `ControlTransfer`, `InterruptTransfer` |
| CELL_USBD_ERROR_IOREQ_NOT_ALLOCATED | `0x8011000e` | oui, 8 | non |
| CELL_USBD_ERROR_IOREQ_NOT_RELEASED | `0x8011000f` | oui, 2 | non — seulement si `sys_usbd_close_pipe` échoue |
| CELL_USBD_ERROR_IOREQ_NOT_FOUND | `0x80110010` | **non, 0 site** | non — jamais construit par 4.91 |
| CELL_USBD_ERROR_CANNOT_GET_DESCRIPTOR | `0x80110011` | oui, 1 (`0x1048`) | non |
| CELL_USBD_ERROR_FATAL | `0x801100ff` | oui, 45 | non (échec interne d'un transfert) |

Deux faits à retenir :

- **`0x80110010` n'existe pas dans le firmware** : RPCS3 le déclare, `libusbd.prx`
  ne le construit jamais. Ne pas l'implémenter « pour être complet ».
- `0x8011000f` est rendu quand **le syscall** `539` échoue, pas quand le pipe est
  inconnu (`0x8ff8` → `0x9080`). L'ordre est : pipe inconnu = `0x0d`,
  syscall en échec = `0x0f`.

---

## 3. Ce que répond une console **sans périphérique branché**

### 3.1 La réponse existe, mais pas chez RPCS3

RPCS3 n'a pas d'état « pas de device » distinct : il a une table vide et rend
`CELL_EINVAL`. La réponse de la console est dans **`fw/4.91/libusbd.prx`**, qui
est la bibliothèque Sony elle-même. Elle est déterministe et mesurable :

- `Init` (`0x4d44`) : alloue `0x1c8` octets (`li r3, 0x1c8` à `0x4df4`), arme un
  drapeau global `byte [r2-0x8000]` et un pointeur de contexte `[r2-0x7ffc]`,
  appelle `sys_usbd_initialize` (`sc 0x212` à `0x4f68`), `sys_ppu_thread_create`
  (`44`) et `sys_event_queue_create` (`138`). Deuxième appel : `0x80110002`
  (`0x4d9c`). Échec d'allocation : `0x80110003` (`0x4e0c`). `End` appelle
  `sys_usbd_finalize` (`sc 0x213` à `0x4ac0`), puis joint ses threads.
- Chaque export commence par `lbz r0, 0(r9)` sur ce drapeau et rend
  `0x80110001` s'il est nul — **avant** de regarder le moindre argument.
  L'exception est `ScanStaticDescriptor`, qui rend `0` dans ce cas (`0x8c90`).
- `OpenPipe` (`0x2ca0`) : verrou, puis parcours de `[inst+0x7c]` en comparant
  `entry+0x10` et `entry+0xc` aux deux mots du device. Liste vide → `0x2f54` →
  `0x8011000a`. **Aucun `sc` n'est exécuté sur ce chemin.**
- `ClosePipe` (`0x8ed0`) : recherche du pipe ; handle nul ou inconnu → `0x9234`
  → `0x8011000d`. Aucun `sc`.
- `Control`/`Interrupt` (`0x8384`) : `if (pipe_lookup == 0) return 0x8011000d`
  (`0x84c8` → `0x87e8`). Aucun `sc` atteint : le `sc 0x21f` (`543`) est après.
- `SetPrivateData` (`0x8a44`) : lookup device → `0x8011000a` (`0x8c18`).
- `ScanStaticDescriptor` (`0x8c3c`) : liste vide → libère le verrou et **rend 0**
  (`0x8e4c`). C'est le seul « succès » du lot et c'est bien celui de la console.
- `RegisterExtraLdd` (`0x6bd8`) : valide le pointeur (`0x6c94`, sinon
  `0x80110004`), insère dans une liste, puis `sc 559` (`0x6e2c`) → `0`.
- `UnregisterExtraLdd` (entrée `0x3598`) : absent de la liste → `0x80110009`
  (`0x3520`), encore référencé → `0x8011000c`, sinon `sc 536`/`558` → `0`.
- `SetThreadPriority2` (`0x696c`) : `cmpw r5,r4 ; bgt` — si le second argument
  n'est pas strictement supérieur au premier, `0x80110004` (`0x69ac`) ; sinon
  `sys_ppu_thread_get_priority` (`48`) / `set_priority` (`47`) et `0`.

### 3.2 Ce qui n'est PAS mesuré, et comment le mesurer

Le prx ne porte pas de symboles. Ce qui manque : les **noms** des paramètres, la
taille et le contenu des structures (`CellUsbdEndpoint`, contexte de device), et
la forme exacte de `RegisterExtraLdd` (le wrapper tronque deux champs en `u16`
et en duplique un — `0xa60`-`0xa68` — ce qui ne se lit pas sans les noms).

Trois mesures possibles, par ordre de valeur :

1. **Les sites d'appel de LEGO** dans son lift (absent de cette machine :
   `/root/Dev/ps3/ports/ps3-port-lego-avengers/Game/EBOOT.elf` est là, le lift
   non). C'est la seule source qui donne les formes telles que le titre les
   utilise : nombre d'arguments, contenu des structures, ordre des appels.
2. **Un run avec le log des imports** (`cellUsbd` en `LOG_WARN` avec `r3..r10`
   au premier appel de chaque export). Il ne donne pas le contrat mais il donne
   l'ordre réel et les valeurs, et il confirme que les 9 sont atteintes.
3. **Le lift de `libusbd.prx`** (fait ici, en lecture) : c'est la référence
   d'implémentation, et elle est plus précise que RPCS3 pour ce module.

---

## 4. `libusbd.prx` dans `fw/4.91`

Présent : `fw/4.91/libusbd.prx`, **47 296 octets**, ELF64 MSB
(`7f454c46`), pas de `prx_param`, **36 exports `cellUsbd`** — les 9 NIDs refusés
y sont tous. Importe `sysPrxForUser` (13 fonctions : `sys_lwmutex_*`,
`sys_ppu_thread_create/exit`, `_sys_malloc/free/memcpy/memset/memcmp/strlen`,
`_sys_printf`).

Syscalls distincts appelés (mesure `sc` sur le texte, 77 sites) :

```
30 44 47 48 128 129 130 134 135 136 137 138
530 531 532 533 534 535 536 537 538 539 540 542 543 544 545 546 547 548
549 550 551 552 556 558 559 563 564 565 566 567 568 569 578 579
```

soit **34 numéros distincts** dans la plage USB (l'audit dit « 25 syscalls
530-579 » : c'est le nombre de lignes du tableau, pas le nombre appelé).

État dans `runtime/src/lv2/syscall_table.h` :

```
$ rg -n "sys_usbd" runtime/src/lv2/syscall_table.h
296: { 530, "sys_usbd_initialize", 0 }            ...
319: { 559, "sys_usbd_register_extra_ldd", 0 }
```

- **25 lignes** `sys_usbd_*` existent, **toutes avec `implemented = 0`**.
- **9 numéros appelés n'ont aucune ligne** : `552`, `563`, `564`, `565`, `566`,
  `567`, `568`, `569`, `578`. RPCS3 les déclare aussi comme inconnus
  (`Emu/Cell/lv2/lv2.cpp:595-612,621` : `null_func,//BIND_SYSC(sys_usbd_...)`).
- `579` est appelé deux fois par `libusbd.prx` mais nommé
  `sys_bluetooth_aud_serial_get_event_579` dans le tableau — nom à vérifier.
- Aucun `LV2_SYSCALL` n'existe dans `runtime/src/lv2/` pour 530-579.

**Conséquence** : le LLE de `libusbd.prx` n'est pas une échappatoire, il déplace
9 refus nommés vers 34 syscalls dont 25 sont déclarés non implémentés et 9 ne
sont même pas déclarés. En revanche, il montre que **seuls 530, 531, 536, 558,
559, 47 et 48 sont sur le chemin d'un bus vide** ; 543 et les autres ne sont
atteints qu'après un lookup de device/pipe réussi.

---

## 5. Cinq pièges

**1. L'ordre des contrôles : l'état d'abord, les arguments ensuite.**
Tous les exports lisent le drapeau d'initialisation avant tout le reste. Un
`OpenPipe` avec un pointeur NULL **avant** `Init` rend `0x80110001`, pas
`0x80110004` et pas un déréférencement. Notre macro actuelle rend `ENOSYS` dans
les deux cas : faux avant comme après `Init`.

**2. Device et pipe sont deux espaces de noms, avec deux codes distincts.**
`OpenPipe` et `SetPrivateData` cherchent un *device* → `0x8011000a`.
`ClosePipe`, `ControlTransfer`, `InterruptTransfer` cherchent un *pipe* →
`0x8011000d`. Un même handle numérique passé aux deux familles donne deux codes
différents ; ne pas les unifier derrière `INVALID_PARAM`.

**3. Le seul en-tête « complet » de l'arbre est faux — ne pas s'en servir.**
`refs/ps3recomp/libs/hardware/cellUsbd.h:25-30` définit
`CELL_USBD_ERROR_INVALID_ARGUMENT 0x80110003` et `CELL_USBD_ERROR_NO_DEVICE
0x80110004`. Les valeurs réelles sont `0x80110003 = NO_MEMORY` et
`0x80110004 = INVALID_PARAM`, et « pas de device » vaut `0x8011000a`, qui n'y
figure pas. Ce fichier est une invention d'un autre projet ; s'en servir rendrait
`0x80110004` là où la console rend `0x8011000a`.

**4. Les structures et les tailles ne se devinent pas.**
`Init` alloue **`0x1c8`** octets. `ControlTransfer` lit `wLength` à
`+6` du paquet de setup (`lhz r7, 6(r12)` à `0x854`) : le second argument est le
packet USB de 8 octets, pas une structure maison. `OpenPipe` lit `+2`/`+3` de son
second argument (`0x2e24`) et `+0x2c` d'un descripteur de device (`0x8500`).
`OpenPipe(dev, NULL)` n'est pas une erreur : c'est le **tuyau par défaut**
(`0x2e1c` → `0x30c0` → `sc 538`). Toute structure retapée à la main ici finira
en écriture hors bornes, exactement comme `CellVideoOutDeviceInfo`.

**5. Ce qu'un `Init` doit laisser comme état, et ce que `End` défait.**
`Init` doit laisser : un drapeau « initialisé » et un contexte non nul ; c'est ce
que lisent les 9 autres. `Init` deux fois = `0x80110002` ; allocation ratée =
`0x80110003`. `End` **efface le drapeau avant** de joindre ses threads
(`0x48f8` : `stb r0, 0(r9)` puis `sc 138` et `sc 44`), donc après `End` tous les
appels rendent de nouveau `0x80110001`, et `End` lui-même rend `0x80110001` s'il
est appelé sans `Init`. Notre `End` actuel rend `0` dans tous les cas : un titre
qui ferme puis rouvre reçoit une réponse que la console ne donne pas.

---

## 6. Tableau de verdict

`args` = ce que le désassemblage de `libusbd.prx` établit (nombre et troncature) ;
les noms sont ceux de l'usage, pas d'un en-tête.

| fonction | args (mesurés) | corps de référence RPCS3 | réponse console (bus vide) | verdict |
|---|---|---|---|---|
| `cellUsbdInit` | aucun (`0x10` → `0x4d44`) | `warning` + `CELL_OK` | `0` puis `0x80110002` au 2ᵉ appel, `0x80110003` si alloc rate | **implémentable maintenant**, contrat = état seul : `0`/`0x80110002`. Ne pas prétendre créer les threads ; le log dit qu'il n'y a pas d'hôte USB. |
| `cellUsbdEnd` | aucun | `warning` + `CELL_OK` | `0` si initialisé, sinon `0x80110001` ; remet l'état à zéro | **implémentable maintenant** (contrat = état). |
| `cellUsbdOpenPipe` | 2 : `u32 deviceId`, `ptr` (NULL = tuyau par défaut ; sinon endpoint lue à +2/+3) | `UNIMPLEMENTED_FUNC` + `CELL_OK` | `0x8011000a` DEVICE_NOT_FOUND | **implémentable maintenant** : lookup dans une table de devices vide → `0x8011000a`, `0x80110001` avant `Init`. Aucun syscall atteint. |
| `cellUsbdClosePipe` | 1 : `u32 pipeId` (zéro-extendu) | idem | `0x8011000d` PIPE_NOT_FOUND | **implémentable maintenant** : table de pipes vide → `0x8011000d`. |
| `cellUsbdControlTransfer` | 5 : `int pipeId`, `ptr setup` (packet USB 8 o, `wLength` à +6), `ptr buf`, `u32 len`, 5ᵉ sur la pile | idem | `0x8011000d` PIPE_NOT_FOUND (le pipe est vérifié **avant** le pointeur setup) | **implémentable maintenant** : `0x8011000d`. Le `0x80110004` pour setup NULL n'arrive que si le pipe existe. |
| `cellUsbdInterruptTransfer` | 5 : `int pipeId`, `ptr buf`, `u32 len`, 4ᵉ/5ᵉ non identifiés (4ᵉ en `r10`, 5ᵉ sur la pile) | idem | `0x8011000d` PIPE_NOT_FOUND | **implémentable maintenant** : `0x8011000d`. |
| `cellUsbdSetPrivateData` | 2 : `int deviceId`, `u32 value` (zéro-extendu) | idem | `0x8011000a` DEVICE_NOT_FOUND | **implémentable maintenant** : `0x8011000a`. |
| `cellUsbdScanStaticDescriptor` | 3 : `int a`, `u32 b`, `u8 c` (3ᵉ tronqué à 8 bits, `0x3c8`) | idem | **`0`** | **implémentable maintenant** : `0` + log « bus vide, aucun descripteur ». C'est le seul cas où `CELL_OK` est la réponse de la console. |
| `cellUsbdRegisterExtraLdd` | 3 à 4 : `ptr` chaîne produit (non-NULL exigé), deux champs `u16` | idem | `0` après `sc 559` ; `0x80110004` si pointeur NULL ; `0x80110006` si déjà enregistré | **implémentable maintenant** en deux temps : soit on implémente `sys_usbd_register_extra_ldd` (559, valider + insérer + `CELL_OK`, comme RPCS3 l.1244), soit on garde `ENOSYS`. Rendre `0` sans 559 serait un faux succès de syscall. |
| `cellUsbdUnregisterExtraLdd` | 1 : `ptr`/id (zéro-extendu) | idem | `0x80110009` LDD_NOT_FOUND si rien d'enregistré ; `0` après un `Register` ; `0x8011000c` si encore référencé | **implémentable maintenant** : `0x80110009` est le cas d'un bus vide sans enregistrement. Le chemin `0` exige `536`/`558`. |
| `cellUsbdSetThreadPriority2` | 3 : `int a`, `int b`, `int c` ; `b > a` exigé (`0x696c`) | idem | `0x80110004` si `b <= a` ; sinon `0` après `sys_ppu_thread_get/set_priority` | **implémentable partiellement** : le refus `0x80110004` est exact et sans syscall. Le succès exige le handle du thread créé par `Init`, que nous ne créons pas — soit on implémente `Init` avec son thread, soit on garde `ENOSYS` sur ce seul export en le nommant. |

**Synthèse** : 7 des 9 (OpenPipe, ClosePipe, ControlTransfer, InterruptTransfer,
SetPrivateData, ScanStaticDescriptor, UnregisterExtraLdd) ont une réponse exacte,
constante, sans matériel et sans syscall — elles doivent sortir de `ENOSYS`.
`RegisterExtraLdd` dépend d'un choix (implémenter `559` ou refuser en le nommant).
`SetThreadPriority2` est le seul dont le succès dépend d'un état que nous n'avons
pas ; son refus, lui, est exact.

---

## 7. Ce qui reste faux dans le fichier actuel

`runtime/src/hle/cellUsbd.cpp` (worktree `hle-conformite`) :

- les 9 exports rendent `0x80010003` (`CELL_ENOSYS`) dans **tous** les cas, donc
  ni `0x80110001` avant `Init`, ni `0x8011000a`/`0x8011000d` après ;
- `cellUsbdInit` rend `0` même au deuxième appel (console : `0x80110002`) ;
- `cellUsbdEnd` rend `0` même sans `Init` (console : `0x80110001`) ;
- le commentaire d'en-tête du fichier dit « the nine transfer/pipe calls are
  `UNIMPLEMENTED_FUNC`, which answers `CELL_OK` as well » : c'est vrai de RPCS3 et
  faux de la console, qui répond une erreur de table vide. Le refus actuel est
  donc motivé par une lecture juste de RPCS3 et une conclusion fausse sur le
  matériel ;
- `tests/refusal_handlers.cpp:79-87` attend `TEST_ENOSYS` sur les 9 : le test
  devra changer avec le contrat, pas l'inverse.
