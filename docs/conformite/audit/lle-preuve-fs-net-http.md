# Preuve LLE — `sys_fs`, `sys_net`, `cellHttp`, `cellSysmodule`, `cellSsl`, `cellHttpUtil`

> **Mis a jour le 2026-12-11** : la conclusion « cellHttp (20), cellSsl (3) et
> cellHttpUtil (1) ne sont en LLE nulle part » est perimee : les trois ports
> chargent `libhttp.elf` et `libssl.elf` (`Game/fw/`), et les 20/20, 3/3, 1/1
> imports des quatre jeux repondent par l'image liftee (`console-map.json`,
> `ours = LLE`). `sys_fs` (25/25) et `sys_net` (25/25) sont dans le meme cas.
> Source : `ports/ps3-port-*/Game/fw/`, `lift/ppu/table.cpp`, `console-map.json`.

Rôle : vérificateur. **Aucun build, aucun lancement, aucune modification du dépôt.**
Tout ce qui suit est mesuré sur les fichiers présents : tables de lift générées,
`port.json`, EBOOT des trois ports, journaux de run déjà écrits, et les PRX de
`fw/4.91/` (lus par `tools/inventory.py`, mêmes primitives que le gate d'export).

- arbre audité : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`
  (HEAD `8432e918`, branche `hle-conformite`)
- runtime de référence pour les lignes de code : ce même worktree
- tables : `ports/ps3-port-rc2/lift/ppu/table.cpp` (seule table de port générée
  sur cette machine), `out-rdr`, `out-gta`, `out-mc` (arbres GoWA/RDR/GTA/MC)

## Réponse en une phrase

**Deux modules sur six sont en LLE** : `sys_fs` (via `libfs`) et `cellSysmodule`
(via `libsysmodule`). **`sys_net` ne l'est que dans l'arbre `out-rdr`** (via
`libnet`) ; dans les trois ports il n'a que 6 handlers HLE sur 25 imports.
**`cellHttp` (20), `cellSsl` (3) et `cellHttpUtil` (1) ne sont en LLE nulle part** :
aucun manifeste ne les liste, aucune table ne contient leurs exports, et le journal
de run les montre en `(HLE, start 0x00000000)`. Le rapport final ne peut pas les
présenter comme « censés être en LLE » sans dire que le lift n'existe pas encore.

En revanche, **les cinq PRX de ces six modules sont tous dans `fw/4.91`,
déchiffrés, et exportent 100 % des NID importés** (mesure §3), `librtc.prx`
fermant en plus la chaîne `cellRtc` de `libhttp`. Le trou est dans les manifestes,
pas dans le firmware.

---

## 1. Tableau de synthèse

Colonne « résolution » : ce que le runtime fait **aujourd'hui**, prouvé par la
table + le journal, pas par l'intention. « Imports non couverts » = imports du
titre qui n'ont ni export dans une image chargée ni handler HLE (§4).

| module | résolution constatée | preuve (fichier:ligne) | imports non couverts (ports rc2/ssx/lego/gta) |
|---|---|---|---|
| `sys_fs` | **LLE** — export du PRX `libfs`, corps exécuté puis `sc` vers la famille 801-840 | `port.json:29` (`libfs`) ; `lift/images.json:28-30` ; `lift/ppu/table.cpp:42` (`{"libfs", …, true, 0x34000000…}`) ; `table.cpp:56166+` `exports[]` `sys_fs` 93 ; `table.cpp:56774` = `cellFsOpen` exporté à `0x34010af0` ; run `ps3-port-rc2/work/discovery.log:37` → `(LLE, start 0x340103c0)` | **0 / 25** |
| `sys_net` | **HLE (6 noms)** dans les ports ; **LLE** dans `out-rdr` seulement | HLE : `runtime/src/hle/np.cpp:42-72` + alias `:80-83` ; absents des manifestes : `port.json:24-33` (aucun `libnet`) ; `lift/ppu/table.cpp:36-45` (9 images, pas de `libnet`) ; run `discovery.log:98` → `libnet.sprx (HLE, start 0)`. LLE : `out-rdr/ppu/table.cpp:43` (`{"libnet", …, true, 0x35000000…}`), `exports[]` `sys_net` 100 à `:154027+`, `gowa-runA.log:40-41` → `libnet (LLE, start 0x35021634)` | **19 / 25** (les 6 autres sont HLE) |
| `cellHttp` | **rien** — ni LLE ni HLE | absent de tous les manifestes et de toutes les `images[]` ; `runtime/src` : `grep -rn 'cellHttp\|cellSsl\|cellHttps'` → **0** ; run `discovery.log:104` → `libhttp.sprx (HLE, start 0)` ; `web-perf-2/…/run1.log:1309,1310,1313,1314` → `unimplemented cellHttp::*` | **20 / 20** |
| `cellSysmodule` | **LLE** — export du PRX `libsysmodule` | `port.json:26` ; `lift/images.json:13-15` ; `lift/ppu/table.cpp:39` ; `exports[]` `cellSysmodule` 18 (`table.cpp:56342` = `cellSysmoduleLoadModule` à `0x31009890`) ; run `discovery.log:28` → `(LLE, start 0x31009900)` ; `runtime/src` : **0** `HLE_FUNC(cellSysmodule…)` | **0 / 6** |
| `cellSsl` | **rien** | idem `cellHttp` ; run `discovery.log:102` → `libssl.sprx (HLE, start 0)` ; `run1.log:1311,1312` → `unimplemented cellSsl::*` | **3 / 3** |
| `cellHttpUtil` | **rien** | module **exporté par `libhttp.prx`**, pas un PRX séparé (voir §3) ; aucun lift | **1 / 1** |

Total actionnable pour les ports (union des imports de rc2, ssx et lego) : **43
imports** sans résolution (19 + 20 + 3 + 1). Aucun de ces 43 n'est un trou du
firmware : tous sont exportés par un PRX présent et déchiffré (§3) ; il manque la
ligne au manifeste et le `.elf` dans `Game/fw/`.

---

## 2. `sys_fs` et `sys_net` : pourquoi « module de bibliothèque invité » ≠ « PRX du firmware »

Les deux sont des bibliothèques **user-land** exportées par un PRX de `/dev_flash/sys/external`,
et non des services du noyau. Le nom d'import est le nom de la **bibliothèque
exportée**, pas le nom du fichier :

| import du titre | exporté par | nom de bibliothèque dans le PRX | corps |
|---|---|---|---|
| `sys_fs::cellFsOpen` (NID `718BF5F8`) | `libfs.prx` | `sys_fs` (93 exportations) | `sc` vers `sys_fs_*` (famille 801-840) |
| `sys_net::socket` (NID `9C056962`) | `libnet.prx` | `sys_net` (100 exportations) | `sc` vers `sys_net_bnet_*` ; 713 = `bnet_socket` dans notre table, 707/710 mesurés dans `recv`/`send` |

Mesuré sur les PRX eux-mêmes (`tools/inventory.py`, `prx_param().module`) :
`libfs.prx` → `sys_fs_Library`, `libnet.prx` → `sys_net_Library`.
C'est la même chaîne que `librtc.prx` → `cellRtc_Library`.

**Conséquence sur la façon de le dire.** Chez nous il n'y a **aucun** handler HLE
`sys_fs::*` (`grep -rn 'HLE_FUNC(sys_fs' runtime/src` → 0) et **aucun**
handler `cellSysmodule::*`. Ces deux-là ne peuvent donc être servis que par
`resolve()` qui trouve un export `(module, NID)` dans une image **chargée**
(`runtime/src/ppu_runtime.cpp:248-254`) — c'est-à-dire par le PRX. Ce n'est pas
« du lv2 » au sens du dispatcher d'import : c'est du code invité lifté qui, à
l'exécution, franchit `sc`.

Le lv2 n'intervient qu'**après**, comme pour la console :

| PRX | `sc` dans le corps de l'export (mesuré) | syscall | chez nous |
|---|---|---|---|
| `libfs` | `cellFsRead` → **802**, **803** ; `cellFsClose` → **804** ; `cellFsStat` → **834**, **817** | `sys_fs_*` | **implémentés** : `runtime/src/lv2/fs.cpp:176` (801), `:268` (802), `:321` (803), `:336` (804), … `:659` (817) |
| `libnet` | `recv` → **707** (`bnet_recvfrom`) ; `send` → **710** (`bnet_sendto`) ; 54 sites `sc` | `sys_net_bnet_*` 700-716 | **non implémentés** : `runtime/src/lv2/syscall_table.h:377-393` (flag `0`) ; seuls 722/725 ont un corps (`lv2/stubs_rdr.cpp:53,61`) |

Donc : `sys_fs` en LLE **fonctionne** (ses syscalls existent). `sys_net` en LLE
résoudrait bien ses 25 imports mais chaque `socket`/`connect`/`send` rendrait
`CELL_ENOSYS` **nommé** au syscall (`ppu_runtime.cpp:1095-1112`) — une erreur
honnête et localisée, pas le réseau. C'est un progrès sur `r3 = 0`, pas une
connexion.

Réserve de méthode sur `libfs` : le balayage part de l'OPD de l'export et couvre
0x600 octets, donc un `sc` vu peut appartenir à la fonction voisine ; le numéro de
`cellFsOpen` lui-même n'est pas extractible par l'heuristique `li r11` (le PRX le
charge autrement). Ce qui est établi, c'est la **famille** : les `sc` observés dans
les corps de `libfs` sont 801-840 (`sys_fs_*`) et ceux de `libnet` sont 707-721
(`sys_net_bnet_*`), et `libfs.prx` contient 244 sites `sc` — le PRX appelle bien
le noyau.

---

## 3. Le PRX est-il dans `fw/4.91`, déchiffré, et exporte-t-il les NID importés ?

`fw/4.91/` de cette machine. `file` : les `.prx` sont `ELF 64-bit MSB … PowerPC`.
Les `.sprx` voisins (`libfs`, `libnet`, `libhttp`, `libssl` ; il n'y a pas de
`libsysmodule.sprx` dans ce dossier) répondent `data`, donc encore chiffrés. C'est
bien le module **déchiffré** que `tools/lift.sh` attend dans `Game/fw/<module>.elf`.

| PRX | taille / texte | `file` | bibliothèques exportées | OPD → code dans le texte | imports du titre couverts |
|---|---|---|---|---|---|
| `libfs.prx` | 108 600 / 65 264 B | ELF64 PPC | `sys_fs` **93**, `sys_fs_ps2disc` 1, `""` 4 | 96/98 valides, 0 OPD nul | **25 / 25** |
| `libnet.prx` | 172 976 / 135 112 B | ELF64 PPC | `sys_net` **100**, `""` 5 | 103/105 | **25 / 25** |
| `libhttp.prx` | 295 824 / 237 880 B | ELF64 PPC | `cellHttp` **181**, `cellHttpUtil` **20**, `""` 2 | 201/203 | **20 / 20** et **1 / 1** |
| `libssl.prx` | 479 560 / 347 736 B | ELF64 PPC | `cellSsl` **114**, `""` 2 | 114/116 | **3 / 3** |
| `libsysmodule.prx` | 59 816 / 35 432 B | ELF64 PPC | `cellSysmodule` **18**, `""` 4 | 20/22 | **6 / 6** |

« OPD → code dans le texte » = le contrôle du gate (`CMakeLists.txt:430-445` dans
ce worktree ; `lle-path.md` cite l'ancienne plage 204-243) :
pour chaque export, le descripteur est lu, son premier mot doit tomber dans le
segment exécutable de sa propre image. Les **deux** entrées non conformes sont les
mêmes dans les cinq PRX : NID `D7F43016` (descripteur dont le « code » est hors
texte) et NID `6D0F6CAE` (TOC différent), tous deux dans la bibliothèque sans nom
`""` — les points d'entrée PRX, pas des fonctions importées par un titre.

Échantillon de 5 NID par module, chacun retrouvé dans les exports du PRX
(`NID → bibliothèque:nom@OPD`) :

| module | NID importé | trouvé dans le PRX |
|---|---|---|
| `sys_fs` | `2CB51F0D` `cellFsClose` | `sys_fs:cellFsClose@0x10608` |
| | `4D5FF8E2` `cellFsRead` | `sys_fs:cellFsRead@0x105f8` |
| | `718BF5F8` `cellFsOpen` | `sys_fs:cellFsOpen@0x10af0` |
| | `7DE6DCED` `cellFsStat` | `sys_fs:cellFsStat@0x10a28` |
| | `ECDCF2AB` `cellFsWrite` | `sys_fs:cellFsWrite@0x10600` |
| `sys_net` | `051EE3EE` `socketpoll` | `sys_net:socketpoll@0x21bfc` |
| | `13EFE7F5` `getsockname` | `sys_net:getsockname@0x21c54` |
| | `1F953B9F` `recvfrom` | `sys_net:recvfrom@0x21c3c` |
| | `28E208BB` `listen` | `sys_net:listen@0x21c44` |
| | `9C056962` `socket` | `sys_net:socket@0x21c0c` |
| `cellHttp` | `250C386C` `cellHttpInit` | `cellHttp:cellHttpInit@0x3aed0` |
| | `4E4EE53A` `cellHttpCreateClient` | `cellHttp:cellHttpCreateClient@0x3ac50` |
| | `522180BC` `cellHttpsInit` | `cellHttp:cellHttpsInit@0x3b288` |
| | `10D0D7FC` `cellHttpResponseGetStatusCode` | `cellHttp:cellHttpResponseGetStatusCode@0x3ad78` |
| | `052A80D9` `cellHttpCreateTransaction` | `cellHttp:cellHttpCreateTransaction@0x3ad10` |
| `cellSsl` | `571AFACA` `cellSslCertificateLoader` | `cellSsl:cellSslCertificateLoader@0x595c8` |
| | `FB02C9D2` `cellSslInit` | `cellSsl:cellSslInit@0x59558` |
| | `1650AEA4` `cellSslEnd` | `cellSsl:cellSslEnd@0x59550` |
| `cellSysmodule` | `63FF6FF9` `cellSysmoduleInitialize` | `cellSysmodule:cellSysmoduleInitialize@0x9910` |
| | `32267A31` `cellSysmoduleLoadModule` | `cellSysmodule:cellSysmoduleLoadModule@0x9890` |
| | `5A59E258` `cellSysmoduleIsLoaded` | `cellSysmodule:cellSysmoduleIsLoaded@0x98a0` |
| | `96C07ADF` `cellSysmoduleFinalize` | `cellSysmodule:cellSysmoduleFinalize@0x9918` |
| | `112A5EE9` `cellSysmoduleUnloadModule` | `cellSysmodule:cellSysmoduleUnloadModule@0x9898` |
| `cellHttpUtil` | `32FAAF58` `cellHttpUtilParseUri` | `cellHttpUtil:cellHttpUtilParseUri@0x3b7a8` |

\* Toutes les adresses de ce tableau sont relevées par la passe automatisée
(`tools/inventory.py` : `exports()` sur le PRX, valeur du champ `addr` de
l'entrée, c'est-à-dire l'OPD).

**Clôture des dépendances, mesurée sur les PRX, pas sur la prose** : `libhttp`
importe `cellSsl` 72, `sys_net` 20, `cellRtc` 5, `sysPrxForUser` 24, `sys_fs` 13
→ **134/134 servis** par `libssl` + `libnet` + `librtc` + `liblv2` + `libfs`.
`libssl` : 35/35 servis. `libnet` : 19/19 (`sysPrxForUser` seul). La chaîne est
fermée, à condition de lifter **les quatre** (`libnet`, `librtc`, `libssl`,
`libhttp`) et pas `libhttp` seul.

---

## 4. Imports non couverts — la liste actionnable

### 4.1 Ce que chaque arbre charge réellement

| arbre / port | images liftées (`images[]`) | source |
|---|---|---|
| `ps3-port-rc2` (et manifeste identique de `-ssx`, `-lego-avengers`) | `title`, liblv2, libsysmodule, libsre, libgcm_sys, libfs, libvdec, libsmvd2, libspurs_jq | `ps3-port-rc2/port.json:24-33`, `lift/ppu/table.cpp:36-45` ; `-ssx`/`-lego` : `port.json` seulement, **pas de `lift/`** |
| `ps3-port-template` | idem **sans** libspurs_jq (7 modules) | `ps3-port-template/port.json` |
| `out-rdr` | title, liblv2, libsysmodule, libsre, libgcm_sys, libfs, **libnet**, libfiber, **librtc** | `out-rdr/ppu/table.cpp:36-46` |
| `out-gta`, `out-mc` | title + les 8 modules firmware, **sans** libnet/librtc | `out-gta/ppu/table.cpp:36-46`, `out-mc/ppu/table.cpp:36-46` |

Aucune table de lift de cette machine ne contient d'export `cellHttp` ni `cellSsl` :
`awk '/const ExportEntry exports\[\]/,0' … | grep -c '{"cellHttp"'` → **0** dans les
14 `table.cpp` trouvés sous `/root/Dev`.

### 4.2 Non couverts aujourd'hui, par module

Mesure = imports de l'EBOOT (`tools/inventory.py`) croisés avec `images[]` et
`exports[]` de la table de l'arbre, plus les handlers HLE de `np.cpp`.

**`sys_net` — 19 imports sans résolution** (sur 25 ; les 6 autres sont HLE) :
`_sys_net_errno_loc`, `accept`, `connect`, `gethostbyname`, `getpeername`,
`getsockname`, `getsockopt`, `inet_addr`, `inet_aton`, `listen`, `recv`,
`recvfrom`, `send`, `sendto`, `shutdown`, `socketpoll`, `socketselect`,
`sys_net_abort_resolver`, `sys_net_free_thread_context`.
Servis par HLE (donc **pas** actionnables) : `socket`, `bind`, `setsockopt`,
`socketclose` (alias `np.cpp:80-83`), `sys_net_initialize_network_ex`,
`sys_net_finalize_network` (`np.cpp:42,72`).
Par port : rc2 16, ssx 16, lego 12, gta 0, mc **0** (les 5 imports de mc tombent
tous dans les 6 servis). `out-rdr` : **0** (libnet lifté, 28/28).

**`cellHttp` — 20 imports, aucun servi** :
`cellHttpClientSetAutoRedirect`, `cellHttpClientSetSslCallback`,
`cellHttpClientSetVersion`, `cellHttpCreateClient`, `cellHttpCreateTransaction`,
`cellHttpDestroyClient`, `cellHttpDestroyTransaction`, `cellHttpEnd`,
`cellHttpEndCookie`, `cellHttpInit`, `cellHttpInitCookie`, `cellHttpRecvResponse`,
`cellHttpRequestAddHeader`, `cellHttpRequestSetContentLength`,
`cellHttpResponseGetContentLength`, `cellHttpResponseGetHeader`,
`cellHttpResponseGetStatusCode`, `cellHttpSendRequest`, `cellHttpsEnd`,
`cellHttpsInit`.
Par port : rc2 2, ssx 6, lego 20, gta 0 ; `out-rdr` 6, `out-mc` 12.

**`cellSsl` — 3 imports, aucun servi** :
`cellSslCertificateLoader`, `cellSslEnd`, `cellSslInit`.
Par port : rc2 3, ssx 3, lego 3, gta 0 ; `out-rdr` 3, `out-mc` 2.

**`cellHttpUtil` — 1 import, aucun servi** : `cellHttpUtilParseUri`
(lego 1, `out-mc` 1).

**`sys_fs` (25) et `cellSysmodule` (6) : aucun import non couvert, dans aucun
arbre.** C'est la partie du constat qui tient.

### 4.3 Ce que « non couvert » fait aujourd'hui — et pourquoi `r3 = 0` est périmé

Sur **cette branche** (HEAD `8432e918`), un import non résolu ne rend plus `0` :
`runtime/src/ppu_runtime.cpp:1028` pose `0x8001003F`, et le commentaire `:1017-1027`
explique le choix (D-002, « never a fake success »). Un **syscall** non implémenté
rend `CELL_ENOSYS` (`0x80010003`), `ppu_runtime.cpp:1109-1112`.

Les journaux qui montrent `r3 = 0` sont **antérieurs** à ce changement
(`web-perf-2/…/run1.log:1309-1314`, 2026-11-15) : ils prouvent le trou, pas l'état
courant. Une fiche qui écrit « donc `r3 = 0` aujourd'hui » se trompe de commit ;
la formulation exacte est « `0x8001003F` sur cette branche, `0` sur `origin/main` ».

Vérifié aussi : quand le PRX **est** chargé, l'export gagne toujours, car `resolve()`
balaye les exports **avant** `hle::find` (`ppu_runtime.cpp:249-260`) et met `kHle`
en cache définitivement. Un module lifté mais jamais demandé par le titre retombe
donc silencieusement en HLE : c'est ce que montre `discovery.log:98/102/104`
(`libnet`, `libssl`, `libhttp` demandés par chemin, image absente → `(HLE, start 0)`).

---

## 5. Réserves à porter dans le rapport final

1. **`ssx` et `lego` n'ont pas de table de lift** sur cette machine
   (`ps3-port-ssx/` et `-lego-avengers/` n'ont pas de `lift/`). La preuve LLE de
   `sys_fs`/`cellSysmodule` pour ces deux ports repose sur leur `port.json`, sur les
   EBOOT (imports mesurés) et sur la table d'`rc2` (même PRX, mêmes NID). Le lift
   lui-même n'est pas prouvé port par port.
2. **`cellHttpUtil` n'est pas un PRX** : c'est une bibliothèque exportée par
   `libhttp.prx` (20 exports), comme `cellHttp` (181). Le traiter comme un module
   séparé dans un tableau est correct côté import, trompeur côté « fichier à fournir ».
3. **`libnet` lifté ne donne pas le réseau** : ses exports appellent `sc 700-716`,
   non implémentés (`syscall_table.h:377-393`). LLE = erreur nommée, pas connexion.
4. **Ordre de résolution** : `kHle` est mis en cache sans re-résolution
   (`ppu_runtime.cpp:255-259`). Un PRX chargé après le premier appel ne reprend pas
   les imports déjà servis par HLE. `libsysmodule` est chargé à 0,325 s, avant tout
   thread de jeu (`discovery.log:28`), donc `cellSysmodule` est bien LLE en pratique.
5. **`libhttp` seul serait une faute** : 72 de ses imports sont `cellSsl` et 20
   `sys_net` ; sans `libssl`/`libnet` ses appels tombent en `0x8001003F`. La chaîne
   mesurée est fermée (§3) mais elle exige les quatre modules.

## 6. Conclusion pour le rapport

- `sys_fs` : **LLE prouvé** (libfs, 25/25, journal `discovery.log:37`).
- `cellSysmodule` : **LLE prouvé** (libsysmodule, 6/6, journal `discovery.log:28`).
- `sys_net` : **HLE 6/25 dans les ports ; LLE dans `out-rdr` seulement (28/28
  imports)** ; 19 imports sans résolution dans rc2/ssx/lego. Ne pas l'écrire « en
  LLE » sans nommer l'arbre.
- `cellHttp` (20), `cellSsl` (3), `cellHttpUtil` (1) : **ni LLE ni HLE** ; les PRX
  sont présents, déchiffrés et complets (201 et 114 exports valides), mais aucun
  manifeste ne les liste. C'est le seul travail actionnable du lot : quatre lignes
  dans `files.firmware` (`libnet`, `librtc`, `libssl`, `libhttp`) et quatre `.elf`
  dans `Game/fw/`. Aucun handler à écrire.
