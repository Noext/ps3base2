# LLE : comment un module firmware est charge, et ce que coute un basculement

Lecture seule, aucun build, aucun lancement, aucune donnee de jeu lue. Chiffres
mesures sur les tables generees deja presentes (`out-gta/ppu/table.cpp`,
`ports/ps3-port-rc2/lift/ppu/table.cpp`) et sur les PRX de firmware
`fw/4.91/` de cette machine, via `tools/inventory.py` et
`tools/check_export_coverage.py`. Les chemins cites sans prefixe sont ceux du
runtime ; ceux du port sont marques `ports/`.

## 1. La chaine exacte

**Au lift (une fois, sur la machine du joueur).**

1. `port.json` → `files.firmware` : la seule liste. Lue par `tools/port.py`
   (`firmware()`, `images()`), elle est derivee en manifeste
   `lift/images.json` par `tools/lift.sh` (`port.py manifest`). Aucun second
   manifeste a tenir a jour : `port/manifests/README.md` le dit et
   `tools/port.py images()` le construit (titre en premier, puis un
   `{name, elf, file}` par module).
2. `tools/lift.sh:41` refuse de demarrer si `Game/fw/<module>.elf` manque et
   nomme le fichier attendu.
3. Les modules encore a la base 0 sont reloges : `tools/layout_for.py` calcule
   leurs bases depuis la fin du texte du titre (bande `0x30000000`, D-009),
   `tools/prx_relocate.py` applique les relocations R_PPC et reecrit les
   `p_vaddr`. Le manifeste pointe ensuite sur ces copies relogees.
4. `recomp/ppu/codegen.py` lifte chaque image et ecrit `table.cpp` :
   `images[]`, `imports[]`, `exports[]`, spans et landmarks, plus `layout.txt`.
   Le drapeau `prx` d'une image vaut `bool(img.exports)` (codegen.py:1299) :
   **une image sans export parse est traitee comme non-PRX**, silencieusement.
5. Le port configure le runtime avec `-DPS3BASE_GENERATED_DIR=$LIFT/ppu`
   (`tools/build.sh:93`). A la configuration, `tools/check_export_coverage.py`
   (CMakeLists.txt:204-243) exige, pour chaque export de fonction de chaque
   PRX : ligne presente, opd non nul et egal a celui du PRX, premier mot du
   descripteur dans le texte et entree de `functions[]`, second mot egal au TOC
   de l'image.

**Au run (a chaque chargement).**

6. `main.cpp:312-314` ne charge que le titre et `liblv2`. Rien d'autre n'est
   charge au demarrage.
7. Les autres modules arrivent par `sys_prx_load_module` (lv2/prx.cpp:53),
   appele par le code firmware : dans le log RDR, `libsysmodule` LLE demarre
   et charge les modules suivants par chemin. `load()` (prx.cpp:35-48) :
   `loader::find_image_by_path` retire le repertoire et l'extension
   (loader.cpp:46-50) ; si `image.prx` et que
   `!hle::module_overridden(p->name)`, `loader::load_image` mappe chaque
   `PT_LOAD` a son `p_vaddr`, copie `filesz`, zero-fill jusqu'a `memsz`
   (loader.cpp:57-101). Les OPD `module_start`/`module_stop` viennent des
   exports sans nom de module, NID `0xBC9A0086` / `0xAB779874` (prx.cpp:27-44).
   Sinon, `load()` rend un PRX factice `image = -1` et logue `(HLE)` : **ce
   n'est pas une erreur**.
8. `sys_prx_start_module` ecrit l'OPD de depart dans le bloc d'options ; c'est
   l'appelant qui appelle `module_start` (prx.cpp:94-104).
9. Un import se resout **paresseusement, au premier appel**
   (`call_import`, ppu_runtime.cpp:653-658). `resolve()` (ppu_runtime.cpp:181-206) :
   (a) balaye `exports[]` pour un couple `(module, NID)` dont l'image est
   chargee (`loader::image_loaded`) → **LLE** ; (b) sinon `hle::find(module,
   name)` → **HLE** ; (c) sinon `kNone` → log `unimplemented ...`, `r3 = 0`,
   retour (ppu_runtime.cpp:942-945).
10. L'appel LLE : `code = ld32(opd)`, `r2 = ld32(opd+4)`, `call_indirect`,
    restauration du TOC de l'appelant (ppu_runtime.cpp:872-900). Si `code`
    n'est pas une fonction liftee : `LOG_FATAL "unknown indirect target"`
    (ppu_runtime.cpp:610-618), arret dur.
11. **Regle d'ordre, non evidente** : `kHle` est mis en cache et n'est jamais
    re-resolu ; `kNone` est retente a chaque appel (ppu_runtime.cpp:656-658).
    Donc un export LLE ne l'emporte que si l'image exportatrice est **deja
    chargee au premier appel** de l'import. Un module charge apres coup ne
    reprend pas les imports deja servis par HLE.
12. La resolution est par `(module, NID)`, pas par fonction : des que le PRX
    est charge, **tous** les NID qu'il exporte passent en firmware, et aucun
    handler HLE de ces NID n'est atteignable. Il n'y a pas d'equivalent
    `MFF_FORCED_HLE` ; le seul commutateur est par fichier PRX
    (`ModuleOverride`, hle/support.cpp:18-24), verifie au chargement.

## 2. Ce qui est deja en LLE dans nos ports

`port.json`, champ `files.firmware` :

| port | liste declaree |
|---|---|
| `ports/ps3-port-rc2` | liblv2, libsysmodule, libsre, libgcm_sys, libfs, libvdec, libsmvd2, libspurs_jq |
| `ports/ps3-port-ssx` | identique |
| `ports/ps3-port-lego-avengers` | identique |
| `ports/ps3-port-template` | identique **sans** libspurs_jq (7) |
| gta | pas de `port.json` dans `gta-sa-port` ; `recomp/images-gta.json` liste les 8 memes modules (+ gta) |
| mc | `recomp/images-mc.json` : les memes 8 (+ mc) |

Ce que chaque image sert reellement (compte des exports, table rc2 = table gta
sur ce point) :

| image | bibliotheques exportees (exports) |
|---|---|
| liblv2 | `sysPrxForUser` 158 |
| libsysmodule | `cellSysmodule` 18 |
| libsre | `cellSpurs` 149, `cellDaisy` 52, `cellSync` 42, `cellSheap` 18, `cellOvis` 4, `cellSpudll` 2 |
| libgcm_sys | `cellGcmSys` 102 |
| libfs | `sys_fs` 93, `sys_fs_ps2disc` 1 |
| libvdec | `libvdec` 23 (le nom de bibliotheque est `libvdec`, pas `cellVdec`) |
| libsmvd2 | `libsmvd2` 21 |
| libspurs_jq | `cellSpursJq` 63 |

Reserves mesurees :

- **libvdec et libsmvd2 sont liftees mais surchargees en HLE par defaut**
  quand un decodeur MPEG-2 natif existe (`hle/cellVdec.cpp:525-526`,
  `GOWA_VDEC_HLE=0` restaure le LLE). Leur presence dans `files.firmware` est
  donc nominale : par defaut le PRX n'est pas charge et les exports ne
  qualifient pas. Forcer le LLE aujourd'hui ne decode pas : **91 des imports
  de libvdec ne se resolvent nulle part** (mesure ci-dessous).
- `libspurs_jq` est charge mais seul mc importe `cellSpursJq` (15 imports) ;
  gta et rc2 en importent 0.
- Sur ce checkout, `ports/ps3-port-rc2/Game/fw/` contient 7 fichiers pour 8
  modules declares : `libvdec.elf` manque, donc un `lift.sh` neuf echouerait a
  la ligne 41. Le lift deja genere (`lift/ppu/table.cpp`) contient bien
  libvdec.
- Le gate d'exports passe sur les 8 modules (0 miss, 0 badopd, 0 badtoc), mais
  avec `--imports` il rapporte `libvdec IMPORTS-UNRESOLVED 91`
  (libavcdec 10, libdivx311dec 9, libdivxdec 9, libmvcdec 9, libsjvtd 18,
  libsmvd4 16, libsvc1d 20).

## 3. Passer `libsysutil` en LLE

**Ce qu'il faut ajouter.** Une ligne dans `port.json` :

```json
"firmware": [ "...", "libsysutil" ]
```

Le joueur fournit **`Game/fw/libsysutil.elf`** : le module dechiffre de son
propre dump (`/dev_flash/sys/external/libsysutil.sprx`, avec ses propres
outils ; cf. `docs/FIRMWARE.md`), en ELF clair — meme exigence que les 8
autres. Rien d'autre a editer : le
manifeste est derive, la base est calculee, le lift et le gate suivent. Au run,
aucune declaration : le titre demande `libsysutil` via `cellSysmodule` (visible
dans `gowa-runA.log:24-25`, meme chaine que pour les 8), et `resolve()` sert
alors la bibliotheque `cellSysutil` depuis le PRX.

**Ce que le PRX contient (mesure sur `fw/4.91/libsysutil.prx`).** 230 lignes
d'export : 5 points d'entree PRX + **225 exports nommes dans une seule
bibliotheque, `cellSysutil`**. Toute la famille arrive par ce nom, qui est aussi
le nom de module sous lequel nos titres importent ces fonctions (la ligne
`cellMsgDialogOpen2` de GTA est bien `module = cellSysutil`) :
cxml/cxmlutil/sysutil_cxmlutil 31, cellMsgDialog 9, cellOskDialog 14,
cellSaveData 28, cellStorage 3, cellSysCache 2, cellVideoOut 11,
cellAudioOut 10. 228 descripteurs ont code et TOC corrects dans le texte du
PRX ; 1 export est une donnee hors texte, et 1 entree de donnee a un premier
mot qui ressemble a une adresse texte (TOC = 1, NID `6D0F6CAE`). Ses
**propres imports : seulement `sysPrxForUser`, 15
fonctions**, toutes exportees par liblv2 deja charge : cote dependances, le
module est auto-suffisant. Il comblerait meme deux imports aujourd'hui `NONE`
dans GTA (`cellSaveDataListSave2`, `cellVideoOutGetNumberOfDevice`, tous deux
presents dans le PRX). En revanche `cellUserInfo` n'est **pas** dans ce PRX
(0 export mesure) : mc l'importe 4 fois, ces imports resteraient HLE.

**Risques, par ordre de gravite.**

1. **Deux ecrivains sur le meme etat (D-007).** 54 handlers HLE sont
   enregistres sous `cellSysutil` (`cellSysutil.cpp` 35, `cellOskDialog.cpp` 8,
   `cellSaveData.cpp` 8, `cellStorage.cpp` 3) ; **53 des 54** ont un export
   correspondant dans ce PRX (seul `cellOskDialogSetDefaultResponse` n'y est
   pas). Ils possedent la file de callbacks, msgdialog, osk, savedata,
   storage, videoOut/audioOut. Le LLE les rend inatteignables par NID, mais
   11 sites HLE continuent de pousser dans
   `hle::sysutil_post` (`cellSysutil.cpp:34-38`), vide **uniquement** par le
   `cellSysutilCheckCallback` HLE (`:106-118`). Avec le CheckCallback firmware,
   ces callbacks (trophy, netctl, commerce2, msgdialog, osk, storage) ne sont
   jamais delivres.
2. **Mesure du blocage** : avec libsysutil LLE, RDR s'arrete en
   `sys_cond_wait` (cond `0x86001400`, `timeout=0`, zero signal), zero flip
   (`docs/decisions.md` D-007/D-008).
3. **La zone partagee n'est allouee que sur le chemin HLE** :
   `prx.cpp:97-101` reserve/mappe la memoire partagee de libsysutil seulement
   si `p->image < 0`. Le log le montre (`libsysutil shared memory at
   0x20000000` uniquement sur la ligne HLE). En LLE, le `module_start` du
   firmware demarre sans cette zone.
4. **Bascule en bloc** : videoOut/audioOut/savedata/msgdialog/osk passent au
   firmware d'un coup ; la surface d'echec devient les syscalls qu'il utilise
   (sys_fs, sys_rsx, audio) et non plus nos handlers PC.
5. **Gate** : les 225 exports nommes doivent chacun avoir une fonction liftee
   (gate de configuration). C'est un vrai controle, pas une formalite.
6. **Contradiction documentaire a trancher avant** : `docs/decisions.md`
   D-007/D-008 disent que libsysutil doit rester HLE ; `hle/support.cpp:45-54`
   dit que l'override est volontairement absent et que « le module reste LLE ».
   Aujourd'hui aucun port ne le liste : il est HLE **par absence du
   manifeste**, pas par override. Les deux textes doivent etre reconcilies.

Conclusion : mecaniquement une ligne + un fichier ; comportementalement le
module le plus cher du lot. Le passer en LLE, c'est retirer la famille HLE
`cellSysutil`, pas l'ajouter.

## 4. Modules qui devraient etre en LLE parce que leurs valeurs ne sont que dans le firmware

1. **cellSysutil / libsysutil.sprx — cxml en tete.** Les 31 symboles
   cxml/cxmlutil/sysutil_cxmlutil, leurs codes `CXML_E_*`, les tailles de
   structures/pools et les valeurs de `cxml::AllocationType` n'existent nulle
   part hors du PRX : aucun header cxml dans les 28 refs, et RPCS3 enregistre
   les 31 en `UNIMPLEMENTED_FUNC → CELL_OK` (`scan/cxml.json`,
   `scan/cxml-sources.md` §6). Un handler ne peut que deviner, ce que la regle
   « jamais un faux succes » interdit. Meme raison pour l'ABI des packets
   `cellSysutilPacketBegin/End` et les valeurs de `cellSysutilGetSystemParam*`.
2. **cellMsgDialog, cellOskDialog, cellSaveData, cellStorage, cellSysCache.**
   Pas des PRX separes : mesures comme exports du meme `libsysutil.prx` sous
   `cellSysutil` (9/14/28/3/2). Leurs machines a etats et structures de
   parametres sont firmware ; RPCS3 les a reimplementees d'observation et a
   encore des stubs (8 cote cellSaveData, 3 cote storage qui rendent un succes
   vide). Ils viennent avec (1), qu'on le veuille ou non.
3. **cellL10n / libl10n.sprx.** 165 exports, **0 import** (mesure) : le
   meilleur candidat suivant. Les tables locale/encodage et les codes
   `L10nResult` sont des donnees du PRX ; RPCS3 a 122 stubs, et l'unique import
   `cellL10n` de nos ports n'est pas servi (0/1) : les 4 handlers HLE ne
   couvrent que les conversions UTF. `AGENTS.md` rappelle que les formes
   d'arguments ont ete devinees puis corrigees deux fois
   (`l10n_convert_str`, `UTF16stoUTF8s`).
4. **cellFont / cellFontFT / cell_FreeType2 (libfont, libfontFT,
   libfreetype).** Rasteriseur et formats de police ; RPCS3 utilise
   stb_truetype et a 69/85 puis 39/43 stubs ; `cell_FreeType2` est
   155 `UNIMPLEMENTED_FUNC → CELL_OK`. Chez nous il n'y a **aucun** handler
   `cellFont` : tout est a gagner. Tailles de cache, metriques et codes
   d'erreur sont firmware. Imports mesures de libfont : `sys_fs` 4,
   `sysPrxForUser` 4, `cellSysutil` 1.
5. **cellHttp / cellSsl (libhttp, libssl).** 120/123 et 96/99 stubs, 0 vrai
   chez nous ; protocole et TLS sont dans le PRX. Chaine mesuree :
   libhttp → `cellSsl` 72, `cellRtc` 5, `sys_net` 20 ; libssl → `cellRtc` 2,
   `sys_net` 4. A deplacer en couple, apres libnet.
6. **cellAdec et les PRX decodeurs (libadec, libac3dec, libat3dec, ...) et le
   backend de cellVdec (libavcdec).** Le decodeur est une table de pointeurs
   de fonctions exportee par le PRX ; RPCS3 n'exporte que le gvar
   `CellAdecCoreOps` et stubbe tous les `CorrectPts`. Les codes et la
   disposition de la table ne sont que dans le firmware (`scan/codecs.json`).
7. **cellSail / libsail.** 137 exports, 82/124 stubs ; la machine a etats du
   framework est firmware. Imports mesures : `cellPamf` 16, `cellDmux` 13,
   `libvdec` 10, `cellAdec` 8, `cellVpost` 4, `cellSpurs` 4,
   `cellSysmodule` 4 — seulement apres ceux-la.
8. **cellUsbd / libusbd.** 36 exports, 29/29 stubs ; descripteurs USB et etat
   d'enumeration firmware.
9. **cellResc / libresc (22 exports) et cellVpost / libvpost.** Tables de
   mise a l'echelle et de post-traitement ; RPCS3 rend des constantes et
   ignore la configuration.
10. **cellKey2char / libkey2char.** Table de correspondance clavier, donnee
    pure — mais aucun PRX sur cette machine, donc non actionnable aujourd'hui.

Deja LLE et a y laisser : libgcm_sys (`cellGcmSys` 102), libfs (`sys_fs` 93),
libsre (`cellSpurs` 149 + cellDaisy/cellSync/cellSheap), libspurs_jq
(`cellSpursJq` 63), libsysmodule, liblv2.

## 5. Ce qui, dans le runtime, empecherait un module LLE de fonctionner

1. **Les imports de variables et de TLS sont jetes.** `analysis.py:90-94` ne
   garde que `m["functions"]` ; `num_var`/`num_tls` sont lus par
   `tools/inventory.py` mais jamais emis dans `imports[]`. Tout module qui
   importe un VNID (les gvars `CellAdecCoreOps` de la famille codec, ex.
   `0xc58bb170`) ne peut pas le resoudre. Non declenche par les 8 modules
   actuels ni par libsysutil (0 var/TLS mesure), mais bloquant pour les
   codecs.
2. **Aucun chargement de dependances.** `prx.cpp load()` ne charge que le
   fichier nomme ; RPCS3 a une liste de dependances par entree
   (`cellSysmodule.cpp:101+`). Consequence mesuree : libvdec a **91 imports
   morts** (libavcdec, libdivx*, libmvcdec, libsjvtd, libsmvd4, libsvc1d...).
   Aujourd'hui, charger libvdec en LLE fait repondre `r3=0` a ces appels :
   le decodeur ne peut pas fonctionner.
3. **Le module doit etre dans le manifeste ET charge par le guest.** Liste
   mais jamais demande par un `sys_prx_load_module` : `image_loaded` reste
   faux, `resolve()` retombe silencieusement sur HLE. Absent du manifeste :
   PRX factice `image=-1`, log `(HLE)`, aucune erreur (prx.cpp:39-48).
4. **Override par PRX entier seulement.** `hle::module_overridden`
   (support.cpp:18-24) est consulte au chargement, pas par fonction ; pas de
   HLE force par NID. libfiber, libvdec, libsmvd2 s'en servent deja.
5. **Le TLS d'un PRX est ignore.** `loader.cpp:85` ne consomme `PT_TLS` que
   si `!im.prx`. Les 8 modules des ports n'en ont pas (en-tetes verifies :
   `PT_LOAD` x2 + `PT_PRX_REL`), mais un module qui en aurait se chargerait
   sans bloc TLS.
6. **La relocation n'existe qu'au lift.** `loader::load_image` mappe des
   segments deja reloges et n'execute aucune relocation.
   `prx_relocate.py` traite 9 types R_PPC et leve sur tout autre type ; il
   **ignore silencieusement** une relocation dont la cible tombe hors des
   segments charges (`if fo is None: continue`). Le premier cas echoue
   franchement, le second est le dangereux.
7. **L'integrite export → code est un arret dur.** Un export dont l'opd pointe
   sur du code non lifte devient `LOG_FATAL "unknown indirect target"` a
   l'appel (ppu_runtime.cpp:610-618) ; le gate de configuration existe pour
   l'attraper avant le build.
8. **`sys_prx_get_module_id_by_name` echoue toujours** (`0x8001112E`,
   prx.cpp:78-84) ; `sys_prx_register_library` / `unregister` sont des
   `CELL_OK` vides (prx.cpp:156-162) ; `unload` ne demappe pas et `stop` ne
   fait que changer l'etat. Un module qui cherche un pair par nom le croit
   absent ; un module qui enregistre une bibliotheque la croit enregistree.
9. **`module_start` n'est pas appele par le chargeur.** `sys_prx_start_module`
   rend l'OPD dans le bloc d'options ; si le PRX n'exporte pas de
   `module_start` sans nom, `start_opd = 0` et le runtime ecrit `~0`
   (prx.cpp:102) : l'appelant saute a `0xFFFFFFFF`.
10. **La zone partagee de libsysutil n'existe que sur le chemin HLE**
    (prx.cpp:97-101) — voir §3.
11. **Placement** : les modules vivent dans une bande calculee. Un module
    ajoute sans refaire `layout_for`/`prx_relocate`, ou un titre dont le texte
    grandit, charge a une base differente du lift.
    `check_layout_fingerprint` (main.cpp:206-234) ne le voit que si
    `PS3BASE_GENERATED_DIR` pointe sur un `layout.txt`.
12. **Doublons `(module, NID)`** : `resolve()` rend le premier de l'ordre du
    manifeste, sans controle de version.

## 6. A passer en LLE (liste finale)

Pour chaque entree : la ligne a ajouter dans `files.firmware` de `port.json`,
le fichier joueur (toujours `Game/fw/<nom>.elf`, module dechiffre de son dump),
et le risque.

1. **libl10n** — `"libl10n"`. Risque **faible** : 165 exports, 0 import
   mesure, donc aucune dependance ; les 4 handlers `cellL10n` HLE deviennent
   morts ; le gate doit lifter les 165 exports. Meilleur premier basculement.
2. **libsysutil** — `"libsysutil"`. Risque **maximal** : 53 des 54 handlers HLE
   `cellSysutil` masques, file de callbacks coupee (11 sites `sysutil_post`),
   blocage D-007 mesure, zone partagee non allouee en LLE, 225 exports a
   lifter, toute la famille (msgdialog/osk/savedata/storage/syscache/videoOut/audioOut)
   change d'un coup.
3. **libfont, libfontFT** — `"libfont"`, `"libfontFT"`. Risque **moyen** :
   imports `sys_fs` 4 + `sysPrxForUser` 4 + `cellSysutil` 1 (ce dernier doit
   rester HLE tant que libsysutil l'est) ; 88 + 43 exports ; aucun handler
   `cellFont` chez nous, donc rien a retirer — mais rien a comparer non plus.
4. **libssl puis libhttp** — `"libssl"`, `"libhttp"`. Risque **moyen** :
   auto-suffisants en theorie mais chaine lourde (libhttp → `cellSsl` 72,
   libssl → `sys_net` 4, `sys_fs` 5, `cellRtc` 2) ; notre `sys_net` est a
   2/25, donc les echecs remonteront en syscalls non implementes. Faire
   libnet d'abord.
5. **libavcdec et la famille codec** (`libsvc1d`, `libsjvtd`, `libsmvd4`,
   `libdivxdec`, `libdivx311dec`, `libmvcdec`, ...) — une ligne par module.
   Risque **eleve** : c'est exactement ce que les 91 imports morts de libvdec
   demandent ; tous sont LLE (flag 0) chez RPCS3, mais c'est une famille, avec
   `GOWA_VDEC_HLE=0` pour que libvdec les utilise.
6. **libsail** — `"libsail"`. Risque **eleve, en dernier** : depend de
   `cellPamf` 16, `cellDmux` 13, `libvdec` 10, `cellAdec` 8, `cellVpost` 4,
   `cellSpurs` 4, `cellSysmodule` 4 — seulement apres ceux-la.

Ne pas ajouter : libvdec/libsmvd2 sont deja declares mais surcharges en HLE par
defaut ; libfiber ne revient en LLE que si la decision `GOWA_FIBER_HLE` change ;
le template n'a pas libspurs_jq (7 modules, pas 8).
