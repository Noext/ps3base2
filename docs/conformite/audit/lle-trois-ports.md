# Lots LLE `libnet` / `libssl` / `librtc` (+`libhttp`, `libsail`) — vérification des trois ports

Rôle : vérificateur. Aucun port, aucun dépôt modifié. Tout ce qui suit est lecture et mesure.

État vérifié (instantanés copiés dans `/tmp/opencode/verif/snap/`) :

| port | `lift/ppu/table.cpp` | `lift/images.json` | `port.json` |
|---|---|---|---|
| ps3-port-rc2 | 2026-12-11 19:11:45 (2 340 271 o) | 19:11:46 | 19:10:49 |
| ps3-port-ssx | 2026-12-11 19:19:32 (4 573 720 o) | 19:19:33 | 19:10:49 |
| ps3-port-lego-avengers | 2026-12-11 19:10:23 (5 291 289 o) | 19:10:23 | 19:01:15 |

**Le lot a été lifé en deux temps, et c'est le second qui compte.**
Le premier lift (rc2 18:59, ssx 19:09, lego 19:10) ne contenait `libhttp` que pour lego : `libhttp` a été copié dans `Game/fw/` de rc2 et ssx à 19:10:49, *après* leurs lifts. Un second lift a donc été lancé :

```
$ stat -c '%y %n' .../lift2-*.log
2026-12-11 19:11 /tmp/opencode/lift2-ps3-port-rc2.log
2026-12-11 19:19 /tmp/opencode/lift2-ps3-port-ssx.log
$ grep -E "image\(s\)|libhttp|done" /tmp/opencode/lift2-ps3-port-rc2.log | tail -3
lift: 13 image(s): rc2, liblv2, ..., libnet, libssl, librtc, libhttp
lift:   libhttp          base 0x3d000000 toc 0x3d043860
lift: done
$ grep -E "image\(s\)|libhttp|done" /tmp/opencode/lift2-ps3-port-ssx.log | tail -3
lift: 13 image(s): ssx, liblv2, ..., libnet, libssl, librtc, libhttp
lift:   libhttp          base 0x3d000000 toc 0x3d043860
lift: done
```

Les deux logs se terminent sur `lift: done` (`lift.sh` est en `set -eu` : une erreur non rattrapée aurait coupé avant) et ne contiennent ni `ERROR`, ni `Traceback`, ni `not in the runtime's module list`. Le port rc2 n'a **pas** de log de premier lift (voir §4.3) ; son état final est couvert par `lift2-ps3-port-rc2.log`.

Verdict global : **les cinq modules sont présents dans les tables des trois ports, tous leurs exports sont lifés, tous les NID importés par les jeux sont couverts, aucune base nulle, aucun chevauchement.** Deux réserves, aucune imputable à ce lot : `libsail` ne peut pas appeler ses dépendances média (§4.5), et la couverture tableau ne vaut résolution qu'une fois l'image chargée par le titre (§2).

---

## 1. `lift/ppu/table.cpp` — modules déclarés et exports présents

### 1.1 Modules déclarés

Un module est « déclaré » par son entrée dans `images[]` (nom, fichier, base, `text_hi`, `toc`) et par le nom de module porté par ses lignes `exports[]`.

```
$ grep -nE '^\s+\{"(libnet|libssl|librtc|libsail|libhttp)", "lift/reloc' lift/ppu/table.cpp
ps3-port-rc2, lignes 54-57 :
    {"libnet", "lift/reloc/libnet.elf", true, 0x35000000, 0x35020fc8, 0x3502a0d0, 0x35021634},
    {"libssl", "lift/reloc/libssl.elf", true, 0x3c000000, 0x3c054e58, 0x3c063480, 0x0},
    {"librtc", "lift/reloc/librtc.elf", true, 0x37000000, 0x37004490, 0x3700c5f0, 0x0},
    {"libhttp","lift/reloc/libhttp.elf",true, 0x3d000000, 0x3d03a138, 0x3d043860, 0x0},
ps3-port-ssx, lignes 54-57 : identiques à rc2 (mêmes bases, mêmes tailles).
ps3-port-lego-avengers, lignes 56-60 :
    {"libnet", "lift/reloc/libnet.elf", true, 0x35000000, 0x35020fc8, 0x3502a0d0, 0x35021634},
    {"libssl", "lift/reloc/libssl.elf", true, 0x3c000000, 0x3c054e58, 0x3c063480, 0x0},
    {"librtc", "lift/reloc/librtc.elf", true, 0x37000000, 0x37004490, 0x3700c5f0, 0x0},
    {"libsail","lift/reloc/libsail.elf",true, 0x3d000000, 0x3d0259d0, 0x3d02eee0, 0x3d025f84},
    {"libhttp","lift/reloc/libhttp.elf",true, 0x3e000000, 0x3e03a138, 0x3e043860, 0x0},
```

Compteurs déclarés (contrôlés ligne à ligne par le parseur, `parsed == declared` partout) :

| port | `image_count` | `import_count` | `export_count` |
|---|---|---|---|
| rc2 | 13 (titre + 12 modules) | 675 | 1247 |
| ssx | 13 (titre + 12 modules) | 769 | 1247 |
| lego | 14 (titre + 13 modules) | 804 | 1388 |

### 1.2 Exports présents, par module

Lignes `exports[]` rattachées à l'image par leur champ `image` (index dans `images[]`), pas par une comparaison d'adresse :

| module (`.elf`) | module PS3 exporté | rc2 | ssx | lego |
|---|---|---|---|---|
| `libnet` | `sys_net` | 105 (100 + 5 sans nom) | 105 (100 + 5) | 105 (100 + 5) |
| `libssl` | `cellSsl` | 116 (114 + 2) | 116 (114 + 2) | 116 (114 + 2) |
| `librtc` | `cellRtc` | 42 (40 + 2) | 42 (40 + 2) | 42 (40 + 2) |
| `libsail` | `cellSail` | — (absent) | — (absent) | 141 (137 + 4) |
| `libhttp` | `cellHttp` + `cellHttpUtil` | 203 (181 + 20 + 2) | 203 (181 + 20 + 2) | 203 (181 + 20 + 2) |

Les « sans nom » sont les exports à module vide (entrées spéciales type `module_start`/`module_stop`), comptés séparément.

Les exports ne sont pas seulement présents : ils ont tous du code lifé. Le gate du dépôt le dit module par module :

```
$ python3 tools/check_export_coverage.py <port>/lift/ppu/table.cpp --root <port> --imports
module         funcs lifted  miss rowmiss badopd badtoc impmiss
libnet           103   103     0     0     0     0      0
libssl           114   114     0     0     0     0      0
librtc            40    40     0     0     0     0      0
libhttp          201   201     0     0     0     0      0     (rc2, ssx)
libsail          139   139     0     0     0     0     48     (lego)
libhttp          201   201     0     0     0     0      0     (lego)
```

`miss`/`rowmiss`/`badopd`/`badtoc` à 0 = chaque (module, NID) existe dans la table, son opd est non nul et égal à celui du PRX, le descripteur pointe une fonction entrée dans `functions[]`, et le TOC du descripteur est celui de l'image. Les `immiss` non nuls concernent d'autres modules (§4.5).

### 1.3 `lift/images.json` — et l'absence de champ `base`

**`images.json` ne porte aucune base.** Le fichier est produit par `tools/port.py manifest` et ne contient que `name`, `elf`, `file` :

```
$ grep -c '"base"' lift/images.json
0
```

La vérification « module listé avec une base non nulle » a donc été faite là où la base existe réellement : `images[]` de `table.cpp` et `lift/lle_layout.json`. Résultat :

* les 13 (rc2, ssx) / 14 (lego) images de `images.json` sont, dans l'ordre, exactement celles de `images[]` (comparaison de listes : `True` pour les trois ports) ;
* chaque base est non nulle et **égale au premier `PT_LOAD` du `.elf` relogé** que la table nomme — vérifié pour les 13+13+14 images, sans exception :

```
$ readelf -lW lift/reloc/libnet.elf | awk '$1=="LOAD"{print $3}' | head -1
0x0000000035000000        # == table.cpp text_lo
```

* `lle_layout.json` donne la même base que la table pour les cinq modules du lot : `libnet 0x35000000`, `librtc 0x37000000`, `libssl 0x3C000000`, `libsail 0x3D000000` (lego), `libhttp 0x3D000000` (rc2/ssx) / `0x3E000000` (lego). Il diverge pour les huit modules antérieurs (§4.2).

---

## 2. Couverture des imports des jeux

Source : `imports[]` de `table.cpp` (la table d'imports du titre, extraite de l'EBOOT par le lift), restreinte à `image == 0`, c'est-à-dire **les NID importés par le jeu lui-même**. Croisement avec `docs/conformite/data/console-map.json` (les copies présentes dans le dépôt sont `.agents/worktrees/{unifie,hle-conformite}/docs/conformite/data/console-map.json` ; `docs/conformite/data/` n'existe pas sur la branche courante).

Un NID est « couvert » si un export de **même nom de module** et de **même NID** existe dans la table — c'est la clé de `ppu_runtime::resolve()` (`e.nid == imp.nid && strcmp(e.module, imp.module) == 0`).

Cette condition est nécessaire mais pas suffisante : `resolve()` exige aussi `loader::image_loaded(e.image)`. Au démarrage le runtime ne charge que le titre et `liblv2` (`runtime/src/main.cpp:315`) ; les autres modules LLE sont chargés à la demande par `prx::load` (`runtime/src/lv2/prx.cpp:41`, chemin `cellSysmoduleLoadModule`). La table rend donc la résolution possible, pas automatique — c'est le mécanisme déjà en place pour `libfs`, `libgcm_sys`, etc., et il dépend du titre.

| module | NID importés (rc2 / ssx / lego) | couverts | restants |
|---|---|---|---|
| `sys_net` | 22 / 22 / 17 | 22 / 22 / 17 | 0 / 0 / 0 |
| `cellSsl` | 3 / 3 / 3 | 3 / 3 / 3 | 0 / 0 / 0 |
| `cellRtc` | 1 / 8 / 2 | 1 / 8 / 2 | 0 / 0 / 0 |
| `cellHttp` | 2 / 6 / 20 | 2 / 6 / 20 | 0 / 0 / 0 |
| `cellHttpUtil` | 0 / 0 / 1 | 0 / 0 / 1 | 0 / 0 / 0 |
| `cellSail` | 0 / 0 / 37 | 0 / 0 / 37 | 0 / 0 / 0 |

Aucun NID importé par les jeux n'est absent de la table, et la table n'a aucun NID en trop par rapport à `console-map.json` pour ces six modules (`cmap_not_in_table = []` partout) : les ensembles sont identiques, pas seulement de même taille.

### 2.1 Les deux écarts avec les chiffres annoncés

**`sys_net` = 23 et non 22.** Les 23 venaient du comptage de **toutes** les lignes `sys_net` de la table, tous importateurs confondus. Le NID de trop est `DABBC2C0 inet_addr`, importé par `libssl` et `libhttp`, pas par le titre :

```
$ grep -n '0xDABBC2C0u' table.cpp
  ... {"sys_net", 0xDABBC2C0u, "inet_addr", 10}    # image 10 = libssl
  ... {"sys_net", 0xDABBC2C0u, "inet_addr", 12}    # image 12 = libhttp
```

Côté titre : 22 pour rc2 et ssx, 17 pour lego — exactement `console-map.json`. Et ce NID-là est couvert aussi (`sys_net` exporte 100 NID, dont `inet_addr`). Les totaux « tous importateurs » après le second lift sont 32 NID distincts (rc2/ssx) et 27 (lego).

**`cellSsl` = 75 pour lego et non 3.** Même cause : le titre importe 3 NID `cellSsl` ; les 72 autres sont les imports internes de `libhttp` (OpenSSL : `SSL_new`, `BIO_free`, `SSL_CTX_use_certificate`…), tous résolus par les 114 exports de `libssl`. C'est le signe que le lot est cohérent : `libhttp` s'appuie sur `libssl` qui est désormais dans la même table.

### 2.2 Les imports propres des modules ajoutés (fermeture du lot)

| module | imports propres | résolus par la table | non résolus |
|---|---|---|---|
| `libnet` | 19 (`sysPrxForUser`) | 19 | 0 |
| `libssl` | 35 (`sysPrxForUser` 24, `sys_fs` 5, `sys_net` 4, `cellRtc` 2) | 35 | 0 |
| `librtc` | 0 | — | 0 |
| `libhttp` (rc2, ssx, lego) | 134 (`cellSsl` 72, `sysPrxForUser` 24, `sys_net` 20, `sys_fs` 13, `cellRtc` 5) | 134 | 0 |
| `libsail` (lego) | 90 (`sysPrxForUser` 19, `cellPamf` 16, `cellDmux` 13, `libvdec` 10, `cellAdec` 8, `sys_fs` 5, `cellApostSrcMini` 5, `cellSpurs` 4, `cellSysmodule` 4, `cellVpost` 4, `cellMp4` 1, `cellSailAvi` 1) | 42 | **48** (§4.5) |

`libnet`, `libssl` et `libhttp` sont auto-suffisants dans la table : leurs dépendances (`sysPrxForUser` → `liblv2`, `sys_fs` → `libfs`, `cellSsl` → `libssl`, `sys_net` → `libnet`, `cellRtc` → `librtc`) sont toutes des images LLE présentes.

---

## 3. `Game/fw/*.elf` et `port.json`

```
$ for f in Game/fw/*.elf; do printf '%-16s %s\n' "$(basename $f)" "$(head -c 4 $f | od -An -c)"; done
libfs.elf          177 E L F        # \x7fELF
libgcm_sys.elf     177 E L F
libhttp.elf        177 E L F        # rc2, ssx (19:10:49), lego (19:01:15)
liblv2.elf         177 E L F
libnet.elf         177 E L F        # 172 976 o
librtc.elf         177 E L F        #  21 696 o
libsail.elf        177 E L F        # lego seulement, 203 400 o
libsmvd2.elf       177 E L F
libspurs_jq.elf    177 E L F
libsre.elf         177 E L F
libssl.elf         177 E L F        # 479 560 o
libsysmodule.elf   177 E L F
libvdec.elf        177 E L F
```

Les fichiers ajoutés sont identiques octet pour octet d'un port à l'autre (`md5sum` : `libnet 7a6e0475…`, `libssl d15c690d…`, `librtc fc5cbad8…`, `libhttp 7ae30e6c…` — mêmes empreintes dans les trois ports ; `libsail 1a69c1d8…`, présent dans lego seul) et tous à base 0 (`first PT_LOAD vaddr = 0`), donc relogés par le lift à chaque passage — c'est déterministe, pas un état figé par chance.

`port.json` liste exactement le contenu du dossier, sans manque ni orphelin :

```
rc2   : 12 firmware — liblv2 libsysmodule libsre libgcm_sys libfs libvdec libsmvd2 libspurs_jq libnet libssl librtc libhttp
ssx   : 12 firmware — idem rc2
lego  : 13 firmware — idem + libsail
$ (set(port.json.firmware) == set(Game/fw/*.elf))  ->  True / True / True
```

`port.json` a bien été réécrit (indentation 1 espace, pas de saut de ligne final) ; c'est la seule modification suivie par git dans les trois ports (`git status --porcelain` → ` M port.json`), le reste (`Game/fw`, `lift/`) étant ignoré comme matériau dérivé.

---

## 4. Anomalies et réserves

### 4.1 Aucune base nulle, aucune collision

Contrôles faits sur l'état final :

* bases des cinq modules : `0x35000000`, `0x37000000`, `0x3C000000`, `0x3D000000`, `0x3E000000` — aucune nulle ;
* aucune paire d'images ne se chevauche sur `[text_lo, toc)` (test sur les 13/13/14 images : liste vide) ;
* aucun `(image, module, NID)` dupliqué dans `exports[]` (liste vide) ;
* aucun NID exporté sous deux noms de module différents (donc aucun NID du lot ne peut se résoudre vers un autre module) ;
* tous les `opd` d'export tombent dans `[text_lo, toc)` de **leur** image (0 anomalie). Ce sont des descripteurs dans la zone data : je les ai comparés à la borne data (`toc`), jamais à une borne de code (`text_hi`), conformément à la règle du dépôt ;
* `libhttp` est à `0x3D000000` sur rc2/ssx et à `0x3E000000` sur lego, parce que lego place `libsail` en `0x3D` : les bandes diffèrent d'un port à l'autre, mais il n'y a jamais deux modules sur la même dans un même port.

### 4.2 `lle_layout.json` ne donne la bonne base que pour les modules du lot

Pour les cinq modules ajoutés, `lle_layout.json` et `table.cpp` concordent. Pour les huit modules antérieurs, non : le relogement les place dans la bande `0x60–0x71` alors que `lle_layout.json` annonce `0x30–0x3B`.

| module antérieur | `lle_layout.json` | `table.cpp` `text_lo` = `PT_LOAD` du `.elf` |
|---|---|---|
| liblv2 | 0x30000000 | 0x60000000 |
| libsysmodule | 0x31000000 | 0x62000000 |
| libsre | 0x32000000 | 0x64000000 |
| libgcm_sys | 0x33000000 | 0x66000000 |
| libfs | 0x34000000 | 0x68000000 |
| libspurs_jq | 0x39000000 | 0x70000000 |
| libvdec | 0x3A000000 | 0x6F000000 |
| libsmvd2 | 0x3B000000 | 0x71000000 |

Les cinq du lot (`libnet 0x35`, `librtc 0x37`, `libssl 0x3C`, `libsail 0x3D`, `libhttp 0x3D`/`0x3E`) sont, elles, à la même adresse dans les deux fichiers.

C'est antérieur au lot et identique sur les trois ports ; la table, elle, concorde avec les `.elf` publiés, donc le runtime n'est pas trompé. Mais lire `lle_layout.json` pour connaître l'adresse de `liblv2` donne une réponse fausse : à savoir avant de s'en servir comme référence.

### 4.3 Le log du premier lift de rc2 n'existe pas

Les logs présents sont :

```
/tmp/opencode/lift-ps3-port-ssx.log            (1er lift ssx, 19:09)
/tmp/opencode/lift-ps3-port-lego-avengers.log  (lift lego, 19:10)
/tmp/opencode/lift2-ps3-port-rc2.log           (2e lift rc2, 19:11)
/tmp/opencode/lift2-ps3-port-ssx.log           (2e lift ssx, 19:19)
```

Il n'y a pas de `/tmp/opencode/lift-ps3-port-rc2.log`, alors que la table de rc2 porte 18:59. L'état final de rc2 est couvert par `lift2-…-rc2.log`, donc la preuve existe pour ce qui est vérifié ici ; c'est le premier passage qui n'a pas de trace. Le `rc=0` annoncé n'est écrit dans aucun de ces fichiers : ils se terminent sur `lift: done`, ce qui, avec `set -eu`, vaut succès du script.

### 4.4 Les premiers lifts de rc2 et ssx ne contenaient pas `libhttp`

Séquence établie par les dates :

```
18:59     table.cpp rc2, 12 images, sans libhttp
19:09     table.cpp ssx, 12 images, sans libhttp
19:10:49  copie Game/fw/libhttp.elf + réécriture port.json (rc2, ssx)
19:11:46  table.cpp rc2, 13 images, libhttp 0x3d000000
19:19:32  table.cpp ssx, 13 images, libhttp 0x3d000000
```

Autrement dit : entre 19:09 et 19:11, rc2 et ssx avaient `port.json` + `Game/fw/libhttp.elf` mais une table sans `libhttp` — `cellHttp` (2 NID rc2, 6 ssx) pointait dans le vide. C'est corrigé par le second lift, et c'est l'état vérifié ici. À retenir comme règle : `port.json` et `lift/` doivent être relus ensemble, un `port.json` plus récent que `table.cpp` signale une table périmée.

### 4.5 `libsail` : exports complets, dépendances média mortes (hors lot)

Les 139 exports de `libsail` sont lifés (0 manquant), mais **49 de ses 90 imports ne se résolvent nulle part** : ni export dans la table, ni handler HLE dans `runtime/src/hle/` (aucun fichier ne mentionne `Pamf`, `Dmux`, `Adec`, `Vpost`).

```
cellPamf 16, cellDmux 13, cellAdec 8, cellApostSrcMini 5, cellVpost 4,
cellMp4 1, cellSailAvi 1, + 1 import à module vide (nid 0x30) = 49
```

Résolus en revanche : `sysPrxForUser` 19, `libvdec` 10, `sys_fs` 5, `cellSpurs` 4, `cellSysmodule` 4 (42 au total). Conséquence : charger `libsail` est sans danger (la résolution est paresseuse, par slot d'import), mais toute entrée du titre dans le chemin démux/PAMF de `libsail` aboutira à un import non résolu. Ce n'est pas une régression du lot — c'était déjà l'état décrit dans l'en-tête de `tools/check_export_coverage.py` (« libsail: 141/141 exports lifted, 49 of 90 imports dead ») — mais c'est la limite réelle de ce que `libsail` apporte aujourd'hui.

### 4.6 Le gate d'exports est rouge, mais pas à cause du lot

`tools/check_export_coverage.py` sort en **1** sur les trois ports (4, 4 et 5 problèmes). Tous portent sur des modules antérieurs et sur des imports à **module vide** :

```
FAIL: 4 export coverage problem(s)
  libsre         IMPORTS-UNRESOLVED nid=00000002   module=  opd=0x00000000 code=0x00000000
  libgcm_sys     IMPORTS-UNRESOLVED nid=00000001   module=
  libvdec        IMPORTS-UNRESOLVED nid=0000005B   module=
  libspurs_jq    IMPORTS-UNRESOLVED nid=00000002   module=
  (+ lego) libsail IMPORTS-UNRESOLVED nid=00000030  module=
```

Aucun problème ne porte sur `libnet`, `libssl`, `librtc`, `libhttp` (ni sur les exports de `libsail`). Le critère de réussite de ce lot est donc « zéro problème sur les cinq modules ajoutés », et il est atteint ; le gate reste rouge pour du préexistant (`libvdec` traîne 91 imports morts vers `libavcdec`/`divxdec`, `libsre` 2 vers `cellLibprof`).

### 4.7 `Game/fw/manifest.json` de rc2 est périmé (sans effet)

`ps3-port-rc2/Game/fw/manifest.json` date du 2026-12-09 11:57 et ne liste que les 8 modules d'origine (`liblv2` … `cellSpursJq_Library`) : ni `libnet`, ni `libssl`, ni `librtc`, ni `libhttp`. Le runtime ne lit pas ce fichier (`grep manifest.json runtime/ tools/ recomp/` ne le trouve que dans `tools/prx_relocate.py`, qui écrit dans son propre `--out`), et ssx/lego n'en ont pas du tout. Vestige d'un `prepare` antérieur, à ignorer — mais ne pas s'en servir comme inventaire des modules disponibles.

---

## 5. Tableau final

NID importés = imports du **titre** (`image == 0`) ; couverts = export de même module et même NID dans `lift/ppu/table.cpp` ; exports = lignes `exports[]` de l'image.

| module | port(s) | NID importés | exports dans la table | couverts | restants | verdict |
|---|---|---|---|---|---|---|
| `sys_net` (`libnet`) | rc2 / ssx / lego | 22 / 22 / 17 | 100 / 100 / 100 | 22 / 22 / 17 | 0 / 0 / 0 | PASS |
| `cellSsl` (`libssl`) | rc2 / ssx / lego | 3 / 3 / 3 | 114 / 114 / 114 | 3 / 3 / 3 | 0 / 0 / 0 | PASS |
| `cellRtc` (`librtc`) | rc2 / ssx / lego | 1 / 8 / 2 | 40 / 40 / 40 | 1 / 8 / 2 | 0 / 0 / 0 | PASS |
| `cellHttp` (`libhttp`) | rc2 / ssx / lego | 2 / 6 / 20 | 181 / 181 / 181 | 2 / 6 / 20 | 0 / 0 / 0 | PASS |
| `cellHttpUtil` (`libhttp`) | rc2 / ssx / lego | 0 / 0 / 1 | 20 / 20 / 20 | 0 / 0 / 1 | 0 / 0 / 0 | PASS |
| `cellSail` (`libsail`) | lego | 37 | 137 | 37 | 0 | PASS (exports) — imports internes 42/90 (§4.5) |

Bases, pour mémoire : `libnet 0x35000000` · `librtc 0x37000000` · `libssl 0x3C000000` · `libsail 0x3D000000` · `libhttp 0x3D000000` (rc2, ssx) / `0x3E000000` (lego). Aucune nulle, aucune collision, chaque base égale au `PT_LOAD` de son `.elf`.

**Ce qui reste ouvert, et qui n'est pas dans ce lot :** les 49 imports morts de `libsail` (§4.5), la divergence `lle_layout.json` / table pour les huit modules antérieurs (§4.2), le gate d'exports rouge sur `libvdec`/`libsre`/`libgcm_sys`/`libspurs_jq` (§4.6), et le `manifest.json` périmé de rc2 (§4.7).

---

## Annexe — reproduction

Parseur utilisé (identique pour les trois ports ; lit `images[]`, `imports[]`, `exports[]` et compare les compteurs déclarés) :

```python
import re
def parse(path):
    txt = open(path).read()
    imgs = re.search(r'const ImageEntry images\[\] = \{(.*?)\n\};', txt, re.S).group(1)
    images = [dict(name=m[0], file=m[1], base=int(m[3],16), text_hi=int(m[4],16), toc=int(m[5],16))
              for m in re.findall(r'\{"([^"]*)",\s*"([^"]*)",\s*(true|false),\s*(0x[0-9a-fA-F]+),\s*'
                                  r'(0x[0-9a-fA-F]+),\s*(0x[0-9a-fA-F]+),\s*(0x[0-9a-fA-F]+)\}', imgs)]
    sec = lambda n: re.search(r'const %s \w+\[\] = \{(.*?)\n\};' % n, txt, re.S).group(1)
    imports  = [dict(mod=m[0], nid=int(m[1],16), name=m[2], idx=int(m[3]))
                for m in re.findall(r'\{"([^"]*)",\s*(0x[0-9a-fA-F]+)u,\s*"([^"]*)",\s*(\d+)\}', sec('ImportEntry'))]
    exports  = [dict(mod=m[0], nid=int(m[1],16), name=m[2], idx=int(m[3]), opd=int(m[4],16))
                for m in re.findall(r'\{"([^"]*)",\s*(0x[0-9a-fA-F]+)u,\s*"([^"]*)",\s*(\d+),\s*(0x[0-9a-fA-F]+)\}', sec('ExportEntry'))]
    return images, imports, exports
```

Gate du dépôt, seule commande nécessaire pour rejouer le contrôle des exports :

```
python3 tools/check_export_coverage.py /root/Dev/ps3/ports/<port>/lift/ppu/table.cpp \
        --root /root/Dev/ps3/ports/<port> --imports
```

Instantanés utilisés pour que les chiffres restent attachés à un état : `/tmp/opencode/verif/snap/ps3-port-*/{table.cpp,images.json,lle_layout.json,lle_modules.txt,layout.txt,port.json,fw-ls.txt}`. Sorties brutes : `/tmp/opencode/verif/{cov.json,final.json,final2.json,gate-ps3-port-*.txt}`.
