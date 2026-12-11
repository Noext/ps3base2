# Audit net — cellNetCtl / cellHttp / cellSsl

> **Mis a jour le 2026-12-11** : deux ecarts de la table ont ete fermes.
> E4 ne tient plus : `cellNetCtlAddHandler` ecrit `*hid` et enregistre le
> handler (`runtime/src/hle/cellNetCtl.cpp:143-178`, `HANDLER_ID`), et
> `cellNetCtl` a **8/8** imports servis. E10 ne decrit plus l'arbre :
> `cellHttp` (20/20) et `cellSsl` (3/3) sont servis par `libhttp.elf` et
> `libssl.elf` en LLE — plus de `r3 = 0`. E5 (les `*GameInt` et
> `cellGameUpdate*`) reste ouvert.
> Source : `runtime/src/hle/cellNetCtl.cpp`, `console-map.json` (`games`),
> `ports/ps3-port-*/Game/fw/`.

Rôle : auditeur. Aucune lecture de RPCS3 hors de la fiche
`docs/conformite/scan/net.json`, aucun code modifié, aucun build, aucun test lancé.
Toutes les références « fiche » ci-dessous sont les clés `extra.cellNetCtl`,
`extra.cellHttp`, `extra.cellSsl` (net.json:1724-1760).

Fichiers comparés :

| rôle | chemin | lignes |
|---|---|---|
| fiche | `docs/conformite/scan/net.json` | 1783 |
| nous | `runtime/src/hle/cellNetCtl.cpp` | 301 |
| nous | `runtime/src/hle/netctl_hle.h` | 378 |
| nous | `tests/cellNetCtl.cpp` | 549 |

Constat de périmètre : `cellHttp`, `cellSsl` et `cellHttps` n'existent **nulle part**
dans ce tree (`rg -l` sur `runtime/`, `tests/` → 0 fichier). La section 4 de cet
audit porte donc sur une absence, pas sur un stub.

---

## 1. L'état hors ligne exact, `cellNetCtlGetInfo`

État : `is_connected == false` → `get_net_status()` = `CELL_NET_CTL_STATE_Disconnected`
(0). Chez nous `netctl_connected()` rend false par défaut
(`cellNetCtl.cpp:47-50`, l'env `PS3BASE_NET_CONNECTED` est absent).
Fiche net.json:1725 et nous : **identiques**.

L'ordre de la fiche (`net.json:1726`, `:1728`) est : init → pointeur →
ETHER_ADDR **avant** le test de connexion → NOT_CONNECTED → `switch` →
`default:` CELL_OK sans écrire. Nous reproduisons cet ordre
(`netctl_hle.h:283-327`).

Colonne « octets » = ce qui est écrit dans `CellNetCtlInfo` quand l'appel réussit.
Hors ligne, un appel qui rend 0x80130108 n'écrit **rien** (`out.size == 0`, donc
`pgw::write` n'est pas atteint, `cellNetCtl.cpp:194-196`).

| id | nom | fiche hors ligne | nous hors ligne | octets fiche | octets nous | verdict |
|---|---|---|---|---|---|---|
| 1 | DEVICE | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 2 | ETHER_ADDR | **0x0** | **0x0** | 6 (FF×6, np_handler.h:438) | 6 (FF×6) | conforme |
| 3 | MTU | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 4 | LINK | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 5 | LINK_TYPE | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 6 | BSSID | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 7 | SSID | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 8 | WLAN_SECURITY | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 9 | 8021X_TYPE | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 10 | 8021X_AUTH_NAME | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 11 | RSSI | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 12 | CHANNEL | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 13 | IP_CONFIG | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 14 | DHCP_HOSTNAME | 0x80130108 | 0x80130108* | 0 | 0 | conforme* |
| 15 | PPPOE_AUTH_NAME | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 16 | IP_ADDRESS | 0x80130108 | 0x80130108* | 0 | 0 | conforme* |
| 17 | NETMASK | 0x80130108 | 0x80130108* | 0 | 0 | conforme* |
| 18 | DEFAULT_ROUTE | 0x80130108 | 0x80130108* | 0 | 0 | conforme* |
| 19 | PRIMARY_DNS | 0x80130108 | 0x80130108* | 0 | 0 | conforme* |
| 20 | SECONDARY_DNS | 0x80130108 | 0x80130108* | 0 | 0 | conforme* |
| 21 | HTTP_PROXY_CONFIG | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 22 | HTTP_PROXY_SERVER | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 23 | HTTP_PROXY_PORT | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 24 | UPNP_CONFIG | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 25 | RESERVED1 | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| 26 | RESERVED2 | 0x80130108 | 0x80130108 | 0 | 0 | conforme |
| hors 1..26 | — | 0x80130108 (le test de connexion précède le `switch`) | 0x80130108 | 0 | 0 | conforme |

\* `conforme*` : l'étoile marque les 6 ids dont le membre de l'union est une chaîne
de 256 octets. Notre pré-contrôle `vm::range_mapped(info, info_write_size(code))`
(`cellNetCtl.cpp:189`) exige alors 256 octets **lisibles dans des pages commitées**.
Si le buffer de l'appelant se termine à moins de 256 octets de la fin d'un bloc
mappé, nous rendons `INVALID_ADDR` (0x80130107) **avant** le test de connexion, là
où la fiche impose `NOT_CONNECTED`. Voir écart E1.

Résumé : hors ligne, **seul ETHER_ADDR répond** (0x0, 6 octets, rien d'autre touché),
tout le reste rend 0x80130108 et n'écrit aucun octet — c'est exactement la fiche.
Le test vérifie les deux (`tests/cellNetCtl.cpp:194-219`), y compris que l'octet 6
de l'union reste à 0x5A (`:386-387`).

---

## 2. `GetState`, `GetNatInfo`, `Dialog`, handlers

| point | fiche | nous | verdict |
|---|---|---|---|
| `cellNetCtlGetState` hors ligne | écrit 0, rend CELL_OK ; ne rend jamais 1 ni 2 (net.json:1736) | écrit `STATE_DISCONNECTED`, rend 0 (`cellNetCtl.cpp:126-127`, `netctl_hle.h:233-235`) | conforme |
| `GetState` ordre | init avant pointeur (codes produits : INVALID_ADDR) | idem (`netctl_hle.h:226-230`) | conforme |
| second `cellNetCtlInit` | NOT_TERMINATED 0x80130102 | idem (`netctl_hle.h:219-221`) | conforme |
| `GetNatInfo` hors ligne | **réussit** : pas de test de connexion (net.json:1733) ; `{nat_type=2, stun_status=2, upnp_status=get_upnp_status()}` = 1 sans mapping | réussit, 2/2/1 (`netctl_hle.h:333-346`) | conforme |
| `GetNatInfo` taille | 16 ou 20, sinon INVALID_SIZE | idem (`:338-339`) | conforme |
| `GetNatInfo` champs écrits | fiche : `nat_type`, `stun_status`, `upnp_status` seulement (:398-400) | écrit aussi `mapped_addr = 0` à +16 (`cellNetCtl.cpp:232`) | **écart E2** |
| `NetStartDialogLoadAsync` validations | init, pointeur, type<2 → INVALID_TYPE, size==12 → INVALID_SIZE | idem (`netctl_hle.h:349-356`) | conforme |
| `NetStartDialogLoadAsync` événements | LOADED puis FINISHED **~500 ms plus tard**, précisément pour qu'un titre puisse enregistrer son callback avant (net.json:1731) | deux `sysutil_post` immédiats, callback **latched au post** | **écart E3 (bug)** |
| `NetStartDialogUnloadAsync` | size!=8 → INVALID_SIZE ; result = 0 si IPObtained sinon DIALOG_CANCELED ; puis UNLOADED ; rend CELL_OK | idem (`netctl_hle.h:368-376`, `cellNetCtl.cpp:291-296`) | conforme |
| `NetStartDialogAbortAsync` | init puis CELL_OK | idem (`netctl_hle.h:360-363`) | conforme |
| `AddHandler` écrit `*hid` ? | **jamais** (net.json:1729) | **écrit 0** (`cellNetCtl.cpp:152`, `HANDLER_ID` `netctl_hle.h:146`) | **écart E4 (assumé)** |
| un handler est-il appelé ? | **jamais**, aucun événement n'est généré (net.json:1729) | seulement si `PS3BASE_NET_CONNECTED` est posé, une seule fois, à `AddHandler` (`cellNetCtl.cpp:155`, `:91-100`) | écart E4, hors ligne inerte |
| `DelHandler` | `hid > 3` → INVALID_ID ; ID_NOT_FOUND inatteignable ; négatif accepté | idem (`netctl_hle.h:249-253`) | conforme |
| `*GameInt` (8) + `cellGameUpdate` (9) | 17 des 27 exports de la fiche | **absents** (aucune définition, aucun REG) | écart E5 |
| source de l'état | configuration réseau de np_handler | variable d'environnement (`cellNetCtl.cpp:47-50`), `netctl_env()` ne lit rien (`:52-55`) | écart E6 (assumé) |

Détail E4 : la fiche dit que RPCS3 ne stocke rien et n'écrit jamais `*hid`, ce qui
laisse l'appelant repasser une valeur non initialisée à `DelHandler`. Nous
choisissons l'inverse — écrire l'id 0, la première valeur que le `hid > 3` de la
fiche accepte — et nous le documentons dans le code (`cellNetCtl.cpp:140-144`) et
dans le test (`tests/cellNetCtl.cpp:431-440`). C'est une divergence **volontaire
contre RPCS3 mais pour la console**, donc du bon côté de la règle AGENTS
« an implemented syscall answers what the console answers ». Elle reste un écart
mesurable : un test A/B contre RPCS3 verra `*hid` écrit chez nous et pas chez lui.

Détail E3, qui est le seul vrai bug de la section : `netctl_send_sysutil` lit
`callback_function(slot)` **au moment du post** (`cellNetCtl.cpp:76`). La raison
d'être du délai de 500 ms de `netstart_hack` (citée par la fiche, net.json:1731)
est justement qu'un titre appelle `LoadAsync` **puis** enregistre son callback.
Dans ce cas `callback_function(0)` rend encore 0, aucune lambda n'est postée, et le
titre n'apprend jamais que le dialogue a été chargé : il attend LOADED
indéfiniment. Le commentaire de `cellNetCtl.cpp:243-248` affirme que « a title that
registers its callback after this call still receives both » — c'est faux avec ce
code, parce que la résolution du callback est faite trop tôt.

---

## 3. Handlers : enregistrement

- 10 `HLE_FUNC(cellNetCtl, ...)` dans `cellNetCtl.cpp` (Init, Term, GetState,
  AddHandler, DelHandler, GetInfo, GetNatInfo, Load, Unload, Abort), tous sous la
  clé `cellNetCtl::<nom>` ; le test le mesure (`tests/cellNetCtl.cpp:519-545`).
- Les 9 imports du titre résolvent (`:534`) ; AbortAsync est le 10e.
- Sur les 27 exports de la fiche, **17 ne sont pas enregistrés** : les 8
  `*GameInt` et les 9 `cellGameUpdate*`. Un titre qui les importe tombe dans la
  branche « unimplemented » de `runtime/src/ppu_runtime.cpp:942-945`, qui journalise
  le nom **et pose `r3 = 0`**. C'est un faux succès, exactement ce que AGENTS.md
  interdit : `cellGameUpdateCheckStartAsync` rend CELL_OK sans callback, et
  `cellNetCtlGetStateGameInt` rend CELL_OK sans écrire.

Statut des erreurs : sur les 8 codes que la fiche dit réellement produits
(net.json:1735), nous en produisons 7. `CELL_NET_CTL_ERROR_INVALID_CODE`
(0x80130106) n'est jamais rendu — conforme, la fiche dit la même chose de RPCS3.
`HANDLER_MAX` et `ID_NOT_FOUND` : jamais rendus, conforme.

---

## 4. `cellHttp` / `cellSsl` — l'absence

`rg -l --no-heading -e 'cellHttp|cellSsl|cellHttps'` sur `runtime/` et `tests/` de
ce tree : **0 fichier**. Il n'y a ni `cellHttp.cpp`, ni `cellSsl.cpp`, ni
`https_initialized`, ni `ssl_manager`, ni `CertificateLoader`. La fiche décrit un
stub (`net.json:22-24`, `:34-36`) : nous sommes en dessous, à l'absence.

Conséquence mécanique, sur le chemin d'import (`ppu_runtime.cpp:184-205` puis
`:942-945`) : tout appel `cellHttp*` / `cellSsl*` / `cellHttps*` journalise
`unimplemented <module>::<nom>` **une fois** et **pose `r3 = 0`**.

| point demandé | fiche | nous |
|---|---|---|
| `cellHttpInit(pool, poolSize)` hors ligne | `!pool || !poolSize` → NO_BUFFER 0x80710004 ; sinon CELL_OK et `initialized=true` (net.json:1740) | r3 = 0 (CELL_OK) **quel que soit le pool**, et aucun état n'est créé |
| second `cellHttpInit` | ALREADY_INITIALIZED | r3 = 0 : l'état n'existe pas, donc le doublon est invisible |
| `cellHttpEnd` sans Init | NOT_INITIALIZED 0x80710002 (net.json:1742) | r3 = 0 |
| `cellSslInit` / `cellSslEnd` | ALREADY_INITIALIZED 0x80740002 / NOT_INITIALIZED 0x80740001 (net.json:1757) | r3 = 0 dans les deux cas |
| `cellHttpsEnd` | **toujours** 0x80740001, car `_cellSslIsInitd()` rend false en dur (net.json:1741) | r3 = 0 — l'erreur permanente de la fiche n'est jamais produite |
| `cellSslCertificateLoader` | réel : lit `/dev_flash/data/cert/CAxx.cer`, concatène, ou rend CELL_OK avec 0 octet sans firmware (net.json:1758) | rien n'est lu ; r3 = 0 |
| sorties « jamais écrites » | 12 `cellSslCertGet*` et presque tous les getters http : CELL_OK sans écrire (net.json:1759, `:1744`) | identique par accident : aucune sortie n'est écrite… et **aucune validation non plus** (ni NOT_INITIALIZED, ni INVALID_CERTIFICATE, ni NO_BUFFER) |
| `cellHttpInitExternalCache` / `cellHttpFlushExternalCache` | définis mais non enregistrés (net.json:1749) | absents aussi |
| `cellHttps` (module) | déclaré, 0 export (net.json:26-28) | absent ; comme la résolution est par couple (module, nom), une inscription sous `cellHttp` n'aurait de toute façon pas aidé |

Le point qui compte : la fiche insiste sur les codes que la console **produit**
(`cellSslEnd` sans init → 0x80740001, `cellHttpEnd` sans init → 0x80710002,
`cellHttpInit(NULL,0)` → 0x80710004, `cellHttpsEnd` → toujours 0x80740001).
Un titre s'en sert pour décider s'il doit initialiser ; chez nous tous ces appels
réussissent et le titre continue sur une couche qui n'existe pas.

---

## 5. Tableau des écarts

| # | fonction | ligne | fiche | nous | classe | correctif |
|---|---|---|---|---|---|---|
| E1 | `cellNetCtlGetInfo` | `cellNetCtl.cpp:189-193`, `netctl_hle.h:283-295` | pointeur non nul = seul contrôle avant le test de connexion ; hors ligne tout sauf 2 → 0x80130108 | un pointeur non nul mais dont les pages ne couvrent pas le membre rend 0x80130107, **avant** le test de connexion | code d'erreur (bord de bloc mappé) | ne passer `INVALID_ADDR` que pour `!info` et laisser le contrôle de place s'appliquer après un `rc == 0` |
| E2 | `cellNetCtlGetNatInfo` | `cellNetCtl.cpp:232`, `netctl_hle.h:344` | écrit `nat_type`, `stun_status`, `upnp_status` ; `mapped_addr` n'est pas rempli (net.json:1733) | écrit `mapped_addr = 0` à +16 sur la forme 20 octets | écriture en trop | supprimer l'écriture de `nat + 16` |
| E3 | `NetStartDialogLoadAsync` | `cellNetCtl.cpp:262-263`, `:75-85` | LOADED et FINISHED ~500 ms après, pour laisser le titre enregistrer son callback (net.json:1731) | post immédiat, et `callback_function()` figé au post : callback enregistré après l'appel ⇒ **aucun événement** | bug de timing | résoudre `callback_function` au drain (ou différer les deux posts) au lieu de la figer dans `netctl_send_sysutil` |
| E4 | `cellNetCtlAddHandler` | `cellNetCtl.cpp:149-155`, `netctl_hle.h:146`, `:239-243` | `*hid` jamais écrit, handler perdu, aucun événement (net.json:1729) | `*hid = 0`, handler stocké, ESTABLISH posté si connecté | divergence assumée (côté console) | garder, mais l'inscrire comme écart connu et couvrir le cas « deux AddHandler » (le second écrase le premier) |
| E5 | `*GameInt`, `cellGameUpdate*` | absents | 17 exports décrits comme squelettes | non enregistrés ⇒ `unimplemented` + `r3 = 0` (`ppu_runtime.cpp:942-945`) | faux succès | enregistrer des handlers explicites qui rendent le code d'erreur du module et journalisent |
| E6 | source de l'état | `cellNetCtl.cpp:47-55` | `np_handler::is_connected` | `getenv("PS3BASE_NET_CONNECTED")`, `netctl_env()` constant | mécanisme (résultat hors ligne identique) | à terme, dériver l'état et `Env` de np_hle plutôt que d'une variable |
| E7 | `NetStartDialogUnloadAsync` | `cellNetCtl.cpp:287,291-296` | écrit `result` (8 octets) | lit seulement +0 puis écrit +4 sans vérifier que (+0,8) est mappé | robustesse (fault hôte possible) | valider `range_mapped(result, 8)` avant d'écrire |
| E8 | `NetStartDialogLoadAsync` lisibilité | `cellNetCtl.cpp:252-253` | lit `size` (+0) et `type` (+4) | exige 12 octets mappés, sinon INVALID_ADDR | robustesse / code d'erreur | exiger 8 octets seulement |
| E9 | `info_write_size` | `netctl_hle.h:206-214` | 8021X_AUTH_NAME (10) et PPPOE_AUTH_NAME (15) sont des chaînes de 256 | rend 4 (branche `default`) | latent (ces ids ne sont pas servis) | ajouter 10 et 15 aux cas 256 |
| E10 | `cellHttp` / `cellSsl` / `cellHttps` | absents | stubs avec état et codes produits (net.json:1740-1760) | aucun fichier ; tout appel rend `r3 = 0` | absence + faux succès | enregistrer au minimum `Init`/`End` avec les codes de la fiche (NOT_INITIALIZED, ALREADY_INITIALIZED, NO_BUFFER, et `cellHttpsEnd` → 0x80740001) |
| E11 | résolution d'import non résolue | `ppu_runtime.cpp:942-945` | — (règle AGENTS : jamais de faux succès) | journalise puis `ctx.gpr[3] = 0` = CELL_OK | faux succès systémique | rendre un code d'erreur explicite (ou un piège nommé) au lieu de 0 |
| E12 | tests | `tests/cellNetCtl.cpp:74` | — | `callback_function()` rend une constante non nulle | trou de test | rendre 0 tant que le test n'a pas « enregistré » de callback, pour mesurer E3 |

---

## 6. À corriger d'abord (5)

1. **E3** — `cellNetCtl.cpp:262` : les deux commandes du dialogue sont postées avec
   un callback figé au post ; un titre qui enregistre son callback après
   `LoadAsync` — le cas pour lequel le délai de 500 ms existe — ne reçoit rien et
   attend. Le commentaire de `:243-248` affirme le contraire de ce que fait le code.
2. **E1** — `cellNetCtl.cpp:189` : hors ligne, un `CellNetCtlInfo` dont les pages ne
   couvrent pas le membre rend 0x80130107 au lieu de 0x80130108. C'est le seul
   endroit où notre état hors ligne s'écarte de la fiche sur les 26 ids.
3. **E11 puis E10** — `ppu_runtime.cpp:945` pose `r3 = 0` pour tout import non
   résolu : `cellHttpInit`, `cellSslInit`, `cellGameUpdateInit` et
   `cellNetCtlGetStateGameInt` répondent CELL_OK. C'est la violation directe de
   « never a fake success », et cela rend les 17 exports absents de cellNetCtl
   silencieux au lieu d'erreur visible.
4. **E2** — `cellNetCtl.cpp:232` : `mapped_addr` est remis à zéro alors que la fiche
   ne le remplit pas ; une structure appelante pré-remplie est écrasée par nous.
5. **E12 puis E4** — le test ne peut pas voir E3 (callback constant, `:74`) ; et
   l'écart volontaire sur `*hid` n'est couvert que par un commentaire, pas par une
   comparaison A/B avec la fiche, alors que c'est la première chose qu'un lecteur
   de la fiche remarquera.

## 7. Résumé (3 lignes)

Hors ligne, `cellNetCtlGetInfo` est fidèle à la fiche pour les 26 ids : seul
ETHER_ADDR réussit (6 octets FF:FF:FF:FF:FF:FF, rien d'autre touché), tout le reste
rend 0x80130108 sans écrire — la seule réserve est le pré-contrôle de mappage qui
peut produire 0x80130107 au bord d'un bloc.

`GetState` (0), `GetNatInfo` (réussit, 2/2/1) et le couple
`UnloadAsync`/`AbortAsync` (CELL_OK + DIALOG_CANCELED + UNLOADED) sont conformes ;
le défaut réel est le dialogue de chargement, dont les deux événements sont figés
au post, et l'écriture de `mapped_addr` que la fiche ne fait pas.

`AddHandler` écrit `*hid` et peut appeler un handler là où la fiche n'écrit rien et
n'appelle jamais — écart assumé et documenté, du côté de la console ; `cellHttp` et
`cellSsl` n'existent pas du tout dans ce tree, et tout appel y rend CELL_OK par la
branche « unimplemented » de `ppu_runtime.cpp:945`, y compris les
NOT_INITIALIZED/NO_BUFFER que la console produit.
