# `sys_net` : LLE, syscall ou handler ? -- resolution des 25 imports

> **Mis a jour le 2026-12-11** : le trou n'est plus reel. `libnet.elf` est
> dechiffre, declare dans `files.firmware` et charge par les trois ports ; les
> **25/25** imports `sys_net` repondent en LLE (`console-map.json`,
> `ours = LLE`), et `sys_net` ne garde que 6 handlers HLE. La carte n'attribue
> plus `absent` a ces 23 NIDs. Le raisonnement de cette fiche — ce sont des
> exports de `libnet`, pas des syscalls — reste la raison pour laquelle la ligne
> LLE, et non un handler, est la reponse.
> Source : `ports/ps3-port-*/Game/fw/libnet.elf`, `console-map.json`.

Question posee : les imports `sys_net` marques « absent » dans
`docs/conformite/00-inventaire.md` sont-ils un vrai trou, ou un artefact de
resolution (nom d'import different du nom du handler) ?

Reponse courte : **le trou est reel pour les trois ports, mais la carte en donne
une image fausse.** `socket`, `bind`, ... ne sont pas des syscalls : ce sont des
exports de `libnet.sprx`, que nos trois ports ne chargent pas en LLE. En plus,
`tools/conformite_map.py` lit mal `REG_FNID` et croit que RPCS3 ne connait pas
ces exports (30 enregistres, 20 importes chez nous), alors qu'il les implemente
tous sous un autre nom de fonction.

## 1. Ce que contient la carte

`console-map.json` -> `modules.sys_net` : 95 fonctions RPCS3, 63 stubs, 25
imports mesures, `ours` = 2, `ours_absent` = 23, jeux lego/rc2/ssx.

Extraction complete des imports (union des tables d'imports des 4 EBOOT) :

| import | NID | jeux | `ours` carte |
|---|---|---|---|
| `_sys_net_errno_loc` | 6005CDE1 | lego,rc2,ssx | absent |
| `accept` | C94F6939 | lego,rc2,ssx | absent |
| `bind` | B0A59804 | lego,rc2,ssx | absent |
| `connect` | 64F66D35 | lego,rc2,ssx | absent |
| `gethostbyname` | 71F4C717 | lego,rc2,ssx | absent |
| `getpeername` | F9EC2DB6 | lego,ssx | absent |
| `getsockname` | 13EFE7F5 | rc2,ssx | absent |
| `getsockopt` | 5A045BD1 | rc2,ssx | absent |
| `inet_addr` | DABBC2C0 | lego | absent |
| `inet_aton` | A9A079E0 | rc2 | absent |
| `listen` | 28E208BB | lego,rc2,ssx | absent |
| `recv` | FBA04F37 | lego,rc2,ssx | absent |
| `recvfrom` | 1F953B9F | lego,rc2,ssx | absent |
| `send` | DC751B40 | lego,rc2,ssx | absent |
| `sendto` | 9647570B | lego,rc2,ssx | absent |
| `setsockopt` | 88F03575 | lego,rc2,ssx | absent |
| `shutdown` | A50777C6 | lego,rc2,ssx | absent |
| `socket` | 9C056962 | lego,rc2,ssx | absent |
| `socketclose` | 6DB6E8CD | lego,rc2,ssx | absent |
| `socketpoll` | 051EE3EE | rc2,ssx | absent |
| `socketselect` | 3F09E20A | rc2 | absent |
| `sys_net_abort_resolver` | 8CCF05ED | ssx | absent |
| `sys_net_finalize_network` | B68D5625 | rc2,ssx | implemented |
| `sys_net_free_thread_context` | FDB8F926 | rc2,ssx | absent |
| `sys_net_initialize_network_ex` | 139A9E9B | lego,rc2,ssx | implemented |

`gta` n'importe rien de `sys_net` : c'est bien 3 jeux sur 4.
Detail par module : `docs/conformite/00-inventaire.md:549-577` ; vue « 3 jeux »
: `:1043-1057`.

## 2. Comment un import `sys_net::socket` est cense etre servi

Trois etages, pas un :

1. **Cote console, l'import est un export de user-land.** `libnet.prx` porte le
   nom de bibliotheque `sys_net` (`RESULTS.md:483`) et son export `socket`
   (NID `9C056962`, `ref/nid_db.json` : `sys_net/socket`). L'EBOOT d'rc2 le
   declare tel quel dans sa table d'imports :
   `lift/ppu/table.cpp:55866` -> `{"sys_net", 0x9C056962u, "socket", 0}`.
2. **Le corps de `socket` est un wrapper, pas le repertoire.** Chez RPCS3 le
   meme module est HLE avec un nom de fonction different du nom d'export :
   `REG_FNID(sys_net, "socket", sys_net_socket)` --
   `refs/rpcs3/rpcs3/Emu/Cell/Modules/sys_net_.cpp:638` (bloc `:612-641`).
   Quand le PRX est charge LLE, l'export est resolu depuis le PRX et son corps
   appelle le syscall lv2 713 `sys_net_bnet_socket`
   (`refs/rpcs3/rpcs3/Emu/Cell/lv2/sys_net.cpp:1193`).
3. **Chez nous, l'ordre de resolution est fixe** (`runtime/src/ppu_runtime.cpp:181-206`) :
   d'abord un export LLE par `(module, NID)` parmi les images chargees
   (`:188-192`), puis un handler HLE par la chaine `"module::nom"`
   (`:194-198`, `:84-91` ; `HLE_FUNC` fabrique la cle avec `#module` et
   `#name`, `runtime/include/runtime/hle.h:33-35`), sinon rien. Aucune table
   d'alias nom->handler, aucune correspondance HLE par NID.
   Un import non resolu est logue une fois puis rend **0**
   (`ppu_runtime.cpp:941-945`) -- un faux succes, pas une erreur.

Consequence mecanique : `sys_net::socket` ne peut etre servi que par (a) un
`libnet.sprx` charge en LLE, ou (b) un handler enregistre sous exactement
`sys_net::socket`. Nos handlers existent, mais sous les cles
`sys_net::sys_net_socket`, `::sys_net_bind`, `::sys_net_setsockopt`,
`::sys_net_socketclose` (`runtime/src/hle/np.cpp:44,54,59,65`). Ils ne
matchent jamais un import nomme `socket`. Idem pour les syscalls : 700-716 sont
declares non implementes (`runtime/src/lv2/syscall_table.h:375-391`) et seuls
722/725 ont un corps (`runtime/src/lv2/stubs_rdr.cpp:53,61`).

## 3. `libnet.sprx` est-il charge en LLE dans nos ports ? Non.

| port | `files.firmware` | `libnet` ? |
|---|---|---|
| `ps3-port-rc2` | `port.json:24-33` : liblv2, libsysmodule, libsre, libgcm_sys, libfs, libvdec, libsmvd2, libspurs_jq | non |
| `ps3-port-ssx` | `port.json:24-33`, meme liste | non |
| `ps3-port-lego-avengers` | `port.json:24-33`, meme liste | non |

Preuves materielles, pas seulement declaratives :

- `ps3-port-rc2/lift/images.json` : 9 entrees, `["rc2","liblv2",
  "libsysmodule","libsre","libgcm_sys","libfs","libvdec","libsmvd2",
  "libspurs_jq"]` -- pas de `libnet`.
- `ps3-port-rc2/lift/ppu/table.cpp:36` `images[]` = ces 9 images ;
  `:56166` `exports[]` ne contient **aucun** module `sys_net` (seul export
  voisin : `sysPrxForUser::_sys_net_eurus_post_command`, qui vient de liblv2).
- `Game/fw/` des trois ports : les 8 memes `.elf`, aucun `libnet.elf` ;
  ssx et lego n'ont meme pas de `lift/` (il n'est pas genere).
- `RESULTS.md:588,600,622` : dans l'arbre RDR/GoWA, `libnet.prx` est lifté et
  verifie -- `sys_net 100 exports: 100 ok, 0 missing...` et
  `libnet 19 19 0 0` (19 imports, 19 LLE). Le mecanisme existe donc, il n'est
  simplement pas cable dans ces trois ports.
- `recomp/lle_modules.txt` (qui contient `libnet.prx`) est la liste de l'arbre
  RDR, pas celle d'un port : chaque port derive ses images de son propre
  `port.json` (`ps3-port-rc2/port/manifests/README.md:3-8`).
- `docs/conformite/scan/prx-lle.json:436-439` dit « libnet.sprx LLE » : c'est le
  flag LLE de RPCS3, pas la configuration de nos ports. Aucune fiche
  `scan/net.json` ne couvre `sys_net`/libnet (elle s'arrete a cellNetCtl,
  cellHttp, cellSsl, ...).

## 4. Le vrai chemin de correction n'est pas 20 handlers

Deux options coherentes, dans cet ordre :

1. **Lifter `libnet.sprx`** : une ligne dans `files.firmware` de chaque
   `port.json` (plus la copie du PRX de l'utilisateur dans `Game/fw/`). C'est
   le chemin prevu par l'architecture (« libraries are lifted, the kernel is
   rewritten ») et il est deja valide 100/100 exports. Les 20 exports
   user-land (`socket`, `bind`, `_sys_net_errno_loc`, ...) sont alors servis
   par du code lv2 reel ; leurs appels a `sys_net_bnet_*` (700-716) tombent
   sur `ENOSYS` nomme (`ppu_runtime.cpp:1012-1032`), ce qui est une erreur
   honnete et localisee.
2. **Aligner les handlers HLE sur les noms d'export** (cle `sys_net::socket`
   au lieu de `sys_net::sys_net_socket`), si le titre n'a besoin que du chemin
   hors-ligne. Attention : `np.cpp:44-67` rend deja `fd 3` et `0`, donc le
   titre croira avoir une socket ; c'est le faux succes que AGENTS.md interdit,
   acceptable seulement assume comme « offline » et documente.

Tant que ni l'un ni l'autre n'est fait, un EBOOT qui appelle `sys_net::socket`
recoit `r3 = 0` (fd 0) sans qu'aucune socket existe.

## 5. L'artefact du parseur : `REG_FNID` lu a l'envers

`tools/conformite_map.py:148-152` traite `REG_FNID(module, a, b)` comme
`nom = b`, `NID = nid_of(b)`. Or dans
`REG_FNID(sys_net, "socket", sys_net_socket)` :

- `a` = **nom d'export** (`"socket"`), et c'est de lui que le NID se derive ;
- `b` = nom de la fonction C++ d'implementation (`sys_net_socket`).

Resultat mesurable : les 25 imports des EBOOT ont tous
`NID == nid_of(nom d'import)` (verifie, 25/25, zero exception), tandis que les
lignes `modules.sys_net.rows` portent `nid_of("sys_net_" + nom)` -- par exemple
`socket` : console `9C056962`, ligne carte `DFC1D885` ; `getpeername` : console
`F9EC2DB6`, ligne carte `1FAF44FF`. Les 30 exports sans prefixe n'ont donc
aucune ligne a leur vrai NID, et la carte affiche `RPCS3 = -` (`00-inventaire.md:1044-1054`)
alors que RPCS3 les implemente tous (`sys_net_.cpp:8-215`, stubs qui rendent 0).

Ce que l'artefact change : la colonne RPCS3 et la lisibilite du diagnostic.
Ce qu'il ne change pas : `ours`. Les lignes de jeu viennent des EBOOT et de
`ref/nid_db.json`, pas des lignes RPCS3, donc `ours = absent` reste exact --
le runtime n'a effectivement rien sous la cle `sys_net::socket`.

Correction, en une phrase : dans `scan_registrations`, pour `REG_FNID`/`REG_VNID`,
prendre le nom d'export dans `args[1]` (chaine citee) et en deriver le NID, en
ne traitant `args[2]` comme nom que lorsque `args[1]` est un NID litteral `0x...`.

Limite secondaire du meme outil, a noter sans la confondre avec l'artefact :
`--lle-table` prend une seule table (celle d'rc2) et l'applique aux quatre jeux
(`conformite_map.py:355-363`), alors que le contenu LLE depend du port. Ici cela
ne fausse rien pour `sys_net` (rc2 ne lifte pas libnet non plus), mais un import
servi par un module lifté dans un port et pas dans un autre serait classe « LLE »
partout.

## 6. Tableau final

Les 20 exports user-land non prefixes sont servis par `libnet.sprx` sur la
console et par personne chez nous : ce n'est ni un syscall (`sys_net_bnet_*`
n'est jamais importe par les EBOOT, verifie sur les 4 tables) ni un handler
mal nomme au sens de la carte -- c'est une image LLE qui n'est pas liftée.

| import | servi par | preuve | verdict |
|---|---|---|---|
| `_sys_net_errno_loc` | rien | import `lift/ppu/table.cpp:55860` ; `runtime/src/hle/np.cpp` ne definit que 6 handlers `sys_net`, aucun pour ce nom ; aucun export correspondant dans `table.cpp:56166` (`exports[]` rc2) | reellement absent |
| `accept` | rien | import `lift/ppu/table.cpp:55870` ; ni handler ni export LLE | reellement absent |
| `bind` | rien (handler inatteignable sous `sys_net::sys_net_bind`) | import `lift/ppu/table.cpp:55869` ; `runtime/src/hle/np.cpp:54` enregistre la cle `sys_net::sys_net_bind`, l'import s'appelle `bind` | reellement absent |
| `connect` | rien | import `lift/ppu/table.cpp:55861` ; ni handler ni export LLE | reellement absent |
| `gethostbyname` | rien | import `lift/ppu/table.cpp:55863` ; ni handler ni export LLE | reellement absent |
| `getpeername` | rien | import lego/ssx seulement (`docs/conformite/00-inventaire.md:558`) ; ni handler ni export LLE | reellement absent |
| `getsockname` | rien | import `lift/ppu/table.cpp:55855` ; ni handler ni export LLE | reellement absent |
| `getsockopt` | rien | import `lift/ppu/table.cpp:55859` ; ni handler ni export LLE | reellement absent |
| `inet_addr` | rien | import lego seulement (`docs/conformite/00-inventaire.md:561`) ; ni handler ni export LLE | reellement absent |
| `inet_aton` | rien | import `lift/ppu/table.cpp:55868` ; ni handler ni export LLE | reellement absent |
| `listen` | rien | import `lift/ppu/table.cpp:55857` ; ni handler ni export LLE | reellement absent |
| `recv` | rien | import `lift/ppu/table.cpp:55872` ; ni handler ni export LLE | reellement absent |
| `recvfrom` | rien | import `lift/ppu/table.cpp:55856` ; ni handler ni export LLE | reellement absent |
| `send` | rien | import `lift/ppu/table.cpp:55871` ; ni handler ni export LLE | reellement absent |
| `sendto` | rien | import `lift/ppu/table.cpp:55865` ; ni handler ni export LLE | reellement absent |
| `setsockopt` | rien (handler inatteignable sous `sys_net::sys_net_setsockopt`) | import `lift/ppu/table.cpp:55864` ; `runtime/src/hle/np.cpp:59` enregistre la cle `sys_net::sys_net_setsockopt` | reellement absent |
| `shutdown` | rien | import `lift/ppu/table.cpp:55867` ; ni handler ni export LLE | reellement absent |
| `socket` | rien (handler inatteignable sous `sys_net::sys_net_socket`) | import `lift/ppu/table.cpp:55866` (NID 9C056962) ; `runtime/src/hle/np.cpp:44` enregistre `sys_net::sys_net_socket` ; la cle est `#module::#name` (`runtime/include/runtime/hle.h:33-35`) et la resolution se fait par nom (`runtime/src/ppu_runtime.cpp:194-198`) | reellement absent |
| `socketclose` | rien (handler inatteignable sous `sys_net::sys_net_socketclose`) | import `lift/ppu/table.cpp:55862` ; `runtime/src/hle/np.cpp:65` enregistre la cle `sys_net::sys_net_socketclose` | reellement absent |
| `socketpoll` | rien | import `lift/ppu/table.cpp:55853` ; ni handler ni export LLE | reellement absent |
| `socketselect` | rien | import `lift/ppu/table.cpp:55858` ; ni handler ni export LLE | reellement absent |
| `sys_net_abort_resolver` | rien | import ssx seulement (`docs/conformite/00-inventaire.md:574`) ; aucun handler ; RPCS3 : `UNIMPLEMENTED_FUNC` (`refs/rpcs3/.../sys_net_.cpp:318`) | reellement absent |
| `sys_net_finalize_network` | notre HLE | `runtime/src/hle/np.cpp:69` `HLE_FUNC(sys_net, sys_net_finalize_network)` ; import `lift/ppu/table.cpp:55852` -- nom identique, cle exacte | servi par notre HLE |
| `sys_net_free_thread_context` | rien | import `lift/ppu/table.cpp:55873` ; ni handler ni export LLE | reellement absent |
| `sys_net_initialize_network_ex` | notre HLE | `runtime/src/hle/np.cpp:39` ; import `lift/ppu/table.cpp:55854` -- nom identique, cle exacte | servi par notre HLE |
