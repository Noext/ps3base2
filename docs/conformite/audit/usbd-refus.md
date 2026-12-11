# cellUsbd — les deux derniers refus : vérification

Rôle : vérificateur. Rien modifié, aucun build, aucun jeu lancé.
Lecture seule sur `runtime/src/hle/cellUsbd.cpp`, `runtime/src/lv2/`, `fw/4.91/libusbd.prx`
et `refs/rpcs3` (lecture des seules signatures et sémantiques).

---

## 0. Pièce vérifiée, et un écart avec le brief

Le fichier **n'est pas sur `main`** :

```
$ git cat-file -e main:runtime/src/hle/cellUsbd.cpp
fatal: path 'runtime/src/hle/cellUsbd.cpp' does not exist in 'main'
$ git cat-file -e origin/main:runtime/src/hle/cellUsbd.cpp
fatal: ...
$ git merge-base --is-ancestor f05b5325 origin/main ; echo $?
1
```

Il vit sur `f05b5325` (« cellUsbd: deux defauts mesures par l'audit du prx ») et sur les
branches qui la contiennent : `bgdl-impl`, `hle-conformite`, `hle-reb7`, `unifie`.
Les copies de `.agents/worktrees/unifie` et `.agents/worktrees/hle-conformite` sont
**identiques** (`diff` vide) et identiques à `git show f05b5325:...` (148 lignes).
C'est cette version qui est vérifiée ci-dessous.

Comptage réel, par `grep -c HLE_FUNC` : **11 exports**, dont **9 rendent la réponse
mesurée de la console** et **2 refusent** (`USBD_ENOSYS` aux lignes 136 et 145).
Le brief annonce « 10 exports, 2 refus, les 7 autres implémentés ». Les deux chiffres
ne tombent pas : 9 + 2 = 11. La lecture qui réconcilie est celle du scan
(`scan/usbd-impl.md` §6) : **9 exports** mesurés (les transferts/pipes/LDD/priorité),
dont 7 répondent et 2 refusent — `cellUsbdInit` et `cellUsbdEnd` venant en plus.
Autrement dit : 11 exports, 9 réponses de console, 2 refus. Rien de plus.

---

## 1. Contrat des deux refus, relu ligne par ligne

Les deux sont dans `namespace hle`, sans état, et **commencent par la porte** :

`cellUsbd.cpp:56-60` — `gate()` rend `0x80110001` sans regarder un argument. C'est
l'ordre du firmware (stub d'export puis porte interne ; `audit/usbd-review.md` §2),
donc correct pour les deux refus.

### SetThreadPriority2 (`cellUsbd.cpp:122-137`)

```cpp
if (!gate(ctx)) return;
const int32_t arg1 = s32(ctx, 0), arg2 = s32(ctx, 1), arg3 = s32(ctx, 2);
if (arg2 <= arg1 || arg2 >= arg3) return ret(ctx, E_INVALID_ARGUMENT);
LOG_WARN(...) ; ret(ctx, USBD_ENOSYS);
```

- Les **deux** comparaisons du firmware y sont : `0x69ac` (`cmpw r5,r4`, `bgt`) et
  `0x69dc` (`cmpw r5,r6`, `bge 0x69a8`). Vérifié sur le prx dans ce contrôle :
  `0x696c cmpw cr7,r5,r4` / `0x69a4 bgt 0x69dc` / `0x69dc cmpw cr7,r5,r6` /
  `0x69e0 bge 0x69a8`, et `0x69a8-0x69ac` construit `0x80110004`.
- Les arguments sont lus **après** la porte et **avant** le refus : un appel
  hors plage reçoit la réponse de la console, pas ENOSYS. C'est le bon ordre.
- Le refus ne couvre donc **que** le chemin de succès (plage valide), où le prx
  exécute `sc 48` puis deux `sc 47` (voir §3). Contrat : exact sur ce qu'il peut
  l'être, honnête sur le reste.

### RegisterExtraLdd (`cellUsbd.cpp:139-146`)

```cpp
if (!gate(ctx)) return;
LOG_WARN("cellUsbd", "cellUsbdRegisterExtraLdd: sys_usbd_register_extra_ldd is absent -> CELL_ENOSYS");
ret(ctx, USBD_ENOSYS);
```

- Le commentaire du refus est exact : le 0 de la console vient **après** `sc 559`.
- **Un défaut d'ordre subsiste** : le refus précède la validation d'argument. Le prx
  (`0x6c94 cmpwi r4,0` → `0x6c9c ori …,4` ; puis `0x6ca8/0x6cb4/0x6cc0/0x6ccc` :
  les quatre mots à `+0/+4/+8/+c` doivent être non nuls, sinon encore `0x80110004`)
  rend `0x80110004` pour un pointeur nul **sans jamais atteindre 559**. Ce chemin est
  donc répondable **aujourd'hui, sans 559**, et le refus actuel le perd. C'est déjà
  la remarque §3.ii de l'audit, elle n'a pas été appliquée.
- Même famille, non demandée mais à côté : `cellUsbdUnregisterExtraLdd` (`:117-120`)
  rend `0x80110009` pour **tout** argument, alors que `0x3640-0x3674` rend
  `0x80110004` sur pointeur nul ou champs nuls.

---

## 2. `sys_usbd_register_extra_ldd` (559) : présent, non implémenté

**Oui, dans la table**, avec `implemented = 0` :

```
runtime/src/lv2/syscall_table.h:320    { 559, "sys_usbd_register_extra_ldd", 0 },   (main)
.agents/worktrees/unifie/.../syscall_table.h:322  idem, 0
```

Les deux copies de la table diffèrent de trois lignes sans rapport (149, 462, 988) ;
559 vaut 0 des deux côtés. `558` (unregister) est là aussi, à 0.

**Aucun handler** : `grep -rn "LV2_SYSCALL(5[3-7][0-9]" runtime/src/lv2/` ne rend rien.
La table 530-579 entière est à 0 — les 25 lignes `sys_usbd_*` sont déclarées, aucune
n'est dispatchée.

Le drapeau `implemented` est **généré**, pas écrit à la main :
`tools/lv2/gen_syscall_table.py:31-49` cherche `LV2_SYSCALL(<num>,` ou
`MMAPPER_SYSCALL(<num>,` dans `runtime/src/lv2/*.cpp`. Écrire le handler suffit donc
à faire passer 559 à 1 à la régénération ; il n'y a pas de liste à tenir à la main.

### Ce qu'il faudrait, concrètement

La sémantique est petite et entièrement en RAM — aucune structure inconnue, aucun
matériel :

1. **Signature** (mesurée, et pas reprise de mémoire) :
   `refs/rpcs3/rpcs3/Emu/Cell/lv2/sys_usbd.cpp:1244`
   `sys_usbd_register_extra_ldd(u32 handle, cptr<char> s_product, u16 slen_product,
   u16 id_vendor, u16 id_product_min, u16 id_product_max)` — 6 arguments.
   Le désassemblage du prx la confirme argument par argument à `0x6e00-0x6e2c` :
   `r3` = instance (`lwz r28,0x68(r30)`), `r4` = pointeur de chaîne, `r5` = longueur,
   `r6/r7/r8` = `clrldi …,0x30` = les trois `u16`.
2. **État** : `is_init` + une table `map<string, Ldd{u16 vid, u16 pid_min, u16 pid_max}>`
   (`sys_usbd.h:127-128` ; `add_ldd` `sys_usbd.cpp:797-816` : `try_emplace` → vrai,
   sinon faux → `CELL_EEXIST`). Sur un bus vide la boucle `connect_usb_device` de
   `add_ldd` ne parcourt **rien** (`usb_devices` vide) : zéro effet de bord.
3. **Les deux voisins** si on veut que le 0 soit complet : `558` et `536`
   (`remove_ldd`, `sys_usbd.cpp:818` → `CELL_OK`/`CELL_ESRCH`), plus `530/531`
   pour `is_init`.
4. **Le partage avec le HLE** : deux options propres. Soit `runtime/src/lv2/usbd.cpp`
   porte l'état et expose une fonction non-syscall (le motif existe déjà :
   `hle/cellAudio.cpp:274` appelle `lv2::create_queue_by_key`), soit `cellUsbd.cpp`
   tient sa propre table et n'appelle pas 559 du tout. La première est la bonne si un
   jour `libusbd.prx` est exécuté en LLE ; la seconde est plus petite mais duplique
   l'état.
5. **Le HLE** : valider (`0x6c94`, quatre champs) → `0x80110004`, puis appeler ;
   `CELL_OK` → `0`, doublon → le code de doublon.

Ordre de grandeur : ~60 lignes côté `lv2`, ~25 côté HLE, régénération de la table,
et le test `refusal_handlers` à mettre à jour. Rien de structurel.

### Une réserve mesurée : le code de doublon n'est pas établi

`scan/usbd-impl.md:285` annonce « `0x80110006` si déjà enregistré ». Or, dans le
corps de `RegisterExtraLdd` (`0x6bd8-0x700c`), **`0x80110006` n'est construit nulle
part** : les six sites du prx sont `0x3ad0, 0x3af0, 0x42f8, 0x4318, 0x7094, 0x70b4`,
tous hors de cette plage, et les seuls appels internes du corps sont `0x21a4`
(insertion en liste, `b 0x2078`) et `0x1738` (chemin d'échec). Ce que le prx montre
sur un `sc 559` en erreur :

- `0x6e34/0x6e38` : `blt` (r3 négatif) → `0x6fa8` → `0x6ffc-0x7008` construit
  **`0x801100ff` (FATAL)**, ou `0` par `0x6edc` selon le retour de `0x1738` ;
- `0x6e78` : repli par `sc 558` → `0x6f6c ori r3,7` = **`0x80110007`**
  (LDD_NOT_ALLOCATED) si le repli échoue.

Donc : **le chemin de succès (0 après 559) est solide**, le mapping d'échec ne l'est
pas. Fermer le refus « proprement » demande de mesurer d'abord ce que fait la console
sur un double enregistrement ; répondre `0x80110006` sur la foi du scan serait une
valeur inventée du même genre que celles que le fichier combat.

---

## 3. SetThreadPriority2 : les threads sont recréables, et ce ne sont pas des threads par device

### Ce que fait le prx (mesuré)

`0x69e4-0x6a48`, désassemblé ici :

```
0x69e4 ld r3, 8(r3)          ; instance+8  (thread 1)
0x69ec li r11,0x30 ; sc      ; 48 = get_priority  (sauvegarde de l'ancienne valeur)
0x6a04 ld r3, 8(r29)         ; instance+8
0x6a08 li r11,0x2f ; sc      ; 47 = set_priority
0x6a20 ld r3, 0x10(r29)      ; instance+0x10 (thread 2)
0x6a24 li r11,0x2f ; sc      ; 47 = set_priority
0x6a38-0x6a48                ; restauration du thread 1 si le second échoue
```

Deux threads **fixes**, aux slots `instance+8` et `instance+0x10`. **Pas un thread par
device** : le brief suppose « un thread host par device », le firmware ne fait pas ça.
Ce sont les deux threads de service que `cellUsbdInit` met en place.

Ces deux threads ne sont pas créés par `sc 52` : balayage des 77 sites `sc` du prx,
`r11` suivi instruction par instruction, ne donne **aucun** `0x34` — les créations
passent par les imports de `sysPrxForUser` (`scan/usbd-impl.md:189-191`), ce qui est
cohérent avec le fait qu'`Init` n'appelle en direct que `530` (`0x4f68`), les objets
d'événements `128/129/130/134/135/136/137/138` (`0x50c4-0x5454`), puis `531`
(`0x517c`), `532` (`0x5454`) et les jointures `44` (`0x55d4`, `0x560c`).

### Ce que le runtime peut fournir

Les deux syscalls du succès sont **déjà implémentés** : `LV2_SYSCALL(47, …)` et
`LV2_SYSCALL(48, …)` à `runtime/src/lv2/ppu_thread.cpp:61` et `:68`, `implemented = 1`
dans la table. Ils ne touchent que `t->prio` d'un `guest::Thread` trouvé par `find()`.

Et un thread guest se crée **sans point d'entrée invité** :
`guest::spawn_host(name, prio, stack, tls, fn)` (`runtime/src/thread.cpp:321`) fabrique
un vrai `guest::Thread` (pile, TLS, `id`, `prio`) avec un thread hôte qui exécute un
`std::function` ; `join_host` (`:345`) le détruit. Deux précédents HLE existent déjà :
`hle/cellGcmSys.cpp:253` (callback RSX) et `hle/cellVdec.cpp:465` (thread natif de
décodage), ce dernier utilisant `guest::process_tls()` comme `cellGcmSys` le fait.

Donc **oui**, les deux threads sont recréables : deux `spawn_host` inactifs (attente sur
une condition jusqu'à `End`), dont les ids sont rangés dans un contexte `usbd`, suffisent
à rendre les `sc 47/48` réels — la priorité change vraiment et reste observable par
`sc 48`. Sur un bus vide, deux threads qui ne font rien est exactement ce qu'il y a à
faire.

### Ce que ça coûte, sans le maquiller

1. Le fichier n'a **aucun état** hors une `bool g_usbd_init` (`:52`) : il faut un
   contexte (threads, et joignabilité), donc un `struct`.
2. `End` doit joindre (`join_host`) et une ré-`Init` doit recréer : le contrat
   `0`/`0x80110002`/`0x80110001` est déjà juste, il faut le tenir avec des ressources.
3. **Le vrai coût est le test** : `refusal_handlers` (CMakeLists.txt:1389) lie
   `memory/regions/mem/reservation/codewatch/symbols/backtrace_port/host/log`, **pas
   `thread.cpp`**. Or `thread.cpp` tire `placement`, `start_gate`, `stacks`, `kernel`,
   `loader`, `lv2/event` — presque le runtime. Le motif du dépôt pour ça est une
   interface injectable : `hle/audio_hle.h:199` et `hle/voice_hle.h:220` disent
   explicitement « a unit test supplies its own ». Il faut donc une couture
   (pointeurs de fonction « créer deux threads » / « joindre ») pour garder la cible
   de test légère, ou déplacer le test vers une cible qui lie le runtime.
4. Le refus n'est donc **pas définitif** : ~100-150 lignes, aucune sous-système
   manquant, mais une décision de conception (état + couture) qui dépasse ce module.

---

## 4. Les codes rendus et le log

### Hors de l'espace d'erreurs du module : oui, mesuré

- `CELL_ENOSYS = 0x80010003` : `runtime/include/runtime/kernel.h:14`, et
  `refs/rpcs3/.../ErrorCodes.h:106`.
- L'espace du module est `0x8011_00xx` (le fichier déclare `0x80110001`…`0x8011000d`,
  `:44-49`).
- Contrôle indépendant sur le prx, plus fort que la lecture des docs : balayage des
  197 `addis rX,0,imm` du texte, **tous** valent `0x8011`, **zéro** valent `0x8001`
  ou `0x8002`. Aucun `0x8001xxxx` n'est constructible par `libusbd.prx`, donc
  `0x80010003` ne peut pas être confondu par l'appelant avec une erreur du module.
- Corollaire utile : `0x80110010` n'est pas construit non plus (absent de l'inventaire),
  ce qui confirme que le fichier a raison de ne pas le déclarer.

### Le log nomme la fonction : oui

```
:134  LOG_WARN("cellUsbd", "cellUsbdSetThreadPriority2: the target threads do not exist here "
:144  LOG_WARN("cellUsbd", "cellUsbdRegisterExtraLdd: sys_usbd_register_extra_ldd is absent -> CELL_ENOSYS");
```

Le nom de l'export est dans le message, pas seulement dans l'espace de noms. Conforme
au texte d'AGENTS.md (« Reserve explicit refusals for what genuinely is not implemented,
and name it in the log »).

Deux remarques, mineures mais réelles :

- **Le log est inconditionnel** : un appelant qui boucle sur cet export écrit une ligne
  par appel. Le dispatcher LV2, lui, journalise **une fois** (`ppu_runtime.cpp:1012-1018`,
  `g_warned[n].exchange(1)`). L'écart est un choix discutable, pas une faute ; le
  garde-fou `once` existe et est trivial à réutiliser.
- **Le dispatcher LV2 n'utilise pas la même constante** : `ppu_runtime.cpp:1025` rend
  `0x8001003F` sous le nom « ENOSYS ». Or `CELL_ENOSYS` vaut `0x80010003` et
  `0x8001003F` n'est défini nulle part dans `ErrorCodes.h` (la table s'arrête à
  `0x8001003E`). Le HLE emploie la **bonne** valeur ; c'est le dispatcher qui est
  incohérent avec son propre commentaire. Hors périmètre de cette fiche, mais à
  corriger un jour, et à ne pas imiter.

---

## 5. Verdict : fermables ou définitifs ?

| refus | définitif ? | coût | ce qu'il faudrait | risque si on ferme |
|---|---|---|---|---|
| `RegisterExtraLdd` | **non** | faible (~85 lignes + régénération de la table) | table LDD en RAM (`map<string,{vid,pid_min,pid_max}>`) + `LV2_SYSCALL(559)` ; `558`/`536` pour l'autre sens ; partage de l'état avec le HLE | le code de **doublon** n'est pas mesuré : `0x80110006` n'apparaît pas dans le corps du prx. À mesurer avant de le rendre. |
| `SetThreadPriority2` | **non** | moyen (~100-150 lignes) | contexte `usbd` + deux `guest::spawn_host` (ids aux slots `+8`/`+0x10`), `join_host` dans `End`, couture injectable pour que `refusal_handlers` ne lie pas tout `thread.cpp` | un `0` n'est légitime qu'une fois les threads réels ; sans eux c'est le faux succès que l'audit a eu raison de retirer |

**Les deux refus sont fermables.** Aucun des deux ne se heurte à du matériel, à un
firmware manquant ou à une structure inconnue : ce sont deux états en mémoire (une
table, deux threads). Le refus actuel n'est donc pas un mur, c'est un report assumé,
et il est **exact** dans ce qu'il préserve : il ne prétend ni qu'un LDD est enregistré,
ni qu'une priorité a changé.

Deux corrections à coût quasi nul, à faire même si on ne ferme rien :

1. **`RegisterExtraLdd` : valider avant de refuser.** Quatre `lwz`/`cmpwi` sur
   `+0/+4/+8/+c` et un test de pointeur nul, `0x80110004` — c'est le prx (`0x6c94`,
   `0x6ca8-0x6cd4`), c'est atteignable sans 559, et ça rend le refus plus étroit qu'il
   ne l'est. ~8 lignes.
2. **`UnregisterExtraLdd` : distinguer `0x80110004` de `0x80110009`** (`0x3640-0x3674`
   contre `0x37f4`). Le test actuel passe un tampon bien formé et atteint bien
   `0x80110009`, mais tout pointeur nul reçoit aujourd'hui le code de « pas trouvé »,
   que la console ne rend pas là.

---

## 6. Reproduire

```sh
cd /root/Dev/ps3/moteur/ps3base2
git show f05b5325:runtime/src/hle/cellUsbd.cpp | diff - \
  .agents/worktrees/unifie/runtime/src/hle/cellUsbd.cpp          # vide
grep -n "559\|558" runtime/src/lv2/syscall_table.h               # 319-320, 0
grep -rn "LV2_SYSCALL(5[3-7][0-9]" runtime/src/lv2/               # rien
grep -n "LV2_SYSCALL(47\|LV2_SYSCALL(48" runtime/src/lv2/ppu_thread.cpp
grep -n "spawn_host\|join_host" runtime/src/thread.cpp           # 321, 345
grep -n "refusal_handlers" CMakeLists.txt                        # 1389 : pas de thread.cpp
# prx : 77 sites sc, r11 suivi (aucun 0x34) ; addis rX,0,0x8011 = 197, 0x8001 = 0
# sc 48 sur instance+8 à 0x69ec, sc 47 sur +8 et +0x10 à 0x6a0c/0x6a28
```
