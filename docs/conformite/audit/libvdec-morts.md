# libvdec — les 91 imports morts du port LEGO Avengers

Port : `/root/Dev/ps3/ports/ps3-port-lego-avengers` (NPUB31708, PSN `HG`, `01.00`).
Arbre analysé : `fc08f0f` + `port.json` modifié (ajout non commité de `libdmux`,
`libdmuxpamf`) ; `lift/ppu/table.cpp` daté 20:50:03, **21 images**.
Gate : `tools/check_export_coverage.py` de ps3base2, mode `--imports`.
Rôle : analyste, aucun fichier du dépôt modifié, aucun build, aucun jeu lancé.

---

## 0. Verdict

| question | réponse mesurée |
|---|---|
| combien d'imports morts côté `libvdec` | **91**, répartis sur **7 modules fournisseurs** (aucun hors de ces 7) |
| fermés par un lift simple | **91 / 91** (tous des imports de **fonctions**, aucun de donnée) |
| bloqués par un import de donnée | **0** — les 7 fournisseurs importent 0 variable |
| sans fournisseur | **0** — chaque NID importé est exporté par le module nommé |
| lot minimal qui ferme le plus | les **7 modules = 91** (100 %) ; 3 modules = 54 (59 %) ; 1 = 20 (22 %) |
| `libvdec` est-il chargé par le titre | **non dans les runs mesurés** : aucun `LoadModule` VDEC, aucun `prx: load` de libvdec, `GOWA_VDEC_HLE=1` |
| le titre l'appelle-t-il | **pas directement** (aucun import `cellVdec` dans l'EBOOT) ; le seul chemin est `libsail`, lui-même jamais chargé dans les runs mesurés |

Conséquence : le rouge est un **fait statique de la table**, pas un blocage observé.
Il se ferme entièrement par un lot de 7 lifts ; il ne débloque aujourd'hui aucun
chemin mesuré (la vidéo du titre n'est pas passée par `cellSail`/`cellVdec`).

---

## 1. Les 91 imports morts, par module fournisseur

Compte exact : `libavcdec 10 + libdivx311dec 9 + libdivxdec 9 + libmvcdec 9 +
libsjvtd 18 + libsmvd4 16 + libsvc1d 20 = 91`.

`check_export_coverage.py` n'affiche que les **20 premiers** (`none[:20]`), d'où la
liste tronquée à `libdivxdec/2FA854AE` dans sa sortie ; les 91 ci-dessous sont
re-dérivés par la même fonction `inventory.imports()` (commande en §6).

### libavcdec — 10

| NID | nom |
| --- | --- |
| 00E2D84B | avcDecQueryCharacteristics |
| F1A9AF6F | avcDecAccessUnit |
| 3A92F3DF | avcDecReset |
| 5267175E | avcDecGetVersion |
| 765DE1B4 | avcDecFlush |
| 9D523894 | avcDecOpen |
| C68B81BF | avcDecClose |
| D83259E8 | avcDecGetStatus |
| DF6F03FC | avcDecQueryMemory |
| E1134B5D | avcDecRlsFrame |

### libdivx311dec — 9

| NID | nom |
| --- | --- |
| 3DCEA4DF | divx311DecGetPicture |
| 5209A062 | divx311DecClose |
| 74444EF2 | divx311DecFlushPicture |
| 974DF255 | divx311DecDecodeAu |
| A1521D39 | divx311DecQueryAttr |
| B3C52B97 | divx311DecReleasePicture |
| B4FD7E9B | divx311DecReset |
| BD6092C4 | divx311DecOpen |
| D7764198 | divx311DecGetNumOfPictures |

### libdivxdec — 9

| NID | nom |
| --- | --- |
| 2FA854AE | divxDecReleasePicture |
| 4AC10F4F | divxDecGetNumOfPictures |
| 4D866CF0 | divxDecGetPicture |
| 586EBC8A | divxDecFlushPicture |
| 7CFD1C1F | divxDecOpen |
| 964AB1E7 | divxDecDecodeAu |
| A9022CC5 | divxDecQueryAttr |
| C6533FB2 | divxDecClose |
| F6016B2D | divxDecReset |

### libmvcdec — 9

| NID | nom |
| --- | --- |
| 53F2DED8 | mvcDecReset |
| 6BE252E1 | mvcDecQueryMemory |
| 739B99DF | mvcDecClose |
| 9A0E3C6E | mvcDecGetVersion |
| AC46F509 | mvcDecAccessUnit |
| C5C3B70A | mvcDecOpen |
| CB6494D5 | mvcDecFlush |
| EAB40886 | mvcDecRlsFrame |
| EC29CAB1 | mvcDecQueryCharacteristics |

### libsjvtd — 18

| NID | nom |
| --- | --- |
| 1B559A96 | sjvtdGetSideInfoPic |
| 68C6AA3F | sjvtdGetExistenceFlag |
| 6E949735 | sjvtdDecodePicture |
| 7D4375EB | sjvtdCancelDecode |
| 9069BDBB | sjvtdFlushPicture |
| 98B9408D | sjvtdGetAuxData |
| 9F8CD123 | sjvtdGetMemorySize |
| A1912CAC | sjvtdGetMemorySize2 |
| A3683541 | sjvtdCreateInstance2 |
| A41952A4 | sjvtdReleaseInstance |
| BA49D65A | sjvtdSetAuxData |
| 33CF63E8 | sjvtdSetDecodeMode |
| 3BAB4DB8 | sjvtdGetNumPicture |
| 437E1EB8 | sjvtdReleasePicture |
| 4558A8E5 | sjvtdGetPicture |
| 50F8A377 | sjvtdGetVersionNumber |
| 57EA9D70 | sjvtdInitialize |
| 67555D2A | sjvtdGetSideInfoSeq |

### libsmvd4 — 16

| NID | nom |
| --- | --- |
| A4E5F5E2 | smvd4GetSideInfoPic |
| BEF20E62 | smvd4ReleaseInstance |
| C1D6771B | smvd4GetVersionNumber |
| D85B4BED | smvd4GetMemorySize2 |
| E200B0CE | smvd4ReleasePicture |
| E6F4B68C | smvd4DecodePicture |
| F6ECD42C | smvd4CancelDecode |
| F93027E0 | smvd4GetMemorySize |
| 1560605B | smvd4SetAuxData |
| 17A51600 | smvd4GetAuxData |
| 4066EB75 | smvd4Initialize |
| 53BEF958 | smvd4GetNumPicture |
| 75ECB783 | smvd4CreateInstance2 |
| 87AE5A06 | smvd4GetSideInfoSeq |
| 8A292735 | smvd4GetPicture |
| 9A2EBFB5 | smvd4FlushPicture |

### libsvc1d — 20

| NID | nom |
| --- | --- |
| 5E8AAE6A | svc1dCreateInstance2 |
| 6C366C43 | svc1dGetVersionNumber |
| 7441419B | svc1dGetSideInfoPic |
| 76D867F4 | svc1dGetExistenceFlag |
| 95665052 | svc1dReleasePicture |
| 9867CDC2 | svc1dDecodeSeqHeader |
| A1468D7B | svc1dGetAuxData |
| A8E94A19 | svc1dSetPictureSize |
| D8465650 | svc1dGetPicture |
| D9CD56BA | svc1dReleaseInstance |
| 149555D0 | svc1dGetNumPicture |
| EBBFEAC3 | svc1dGetSideInfoSeq |
| F106AAD3 | svc1dGetMemorySize |
| FE0E34B8 | svc1dSetDecodeMode |
| 19610523 | svc1dFlushPicture |
| 3607BBF8 | svc1dInitialize |
| 3666354F | svc1dCancelDecode |
| 383CBE2F | svc1dSetAuxData |
| 4F4EEE83 | svc1dDecodePicture2 |
| 593E2315 | svc1dGetMemorySize2 |

---

## 2. Les sept fournisseurs : disponibilité et liftabilité

Mesures sur les ELF de `/tmp/fw/` (copie déchiffrée de
`/root/Dev/ps3/donnees/devflash-out/dev_flash`, dump **4.9200** build 68466) et sur
`/root/Dev/ps3/moteur/ps3base2/fw/4.91` pour la colonne « fw/4.91 ».

| fournisseur | exports (nommés, fonc/var) | fw/4.91 (ELF) | dev_flash (SELF) | `files.firmware` du port | imports du module (f / v) | liftable (fonctions seules) |
|---|---|---|---|---|---|---|
| libavcdec | 10 / 0 | **oui** (`fw/4.91/libavcdec.prx`) | oui (`sys/external/libavcdec.sprx`) | non | 27 / **0** (cellSpurs 18, sysPrxForUser 9) | **oui** |
| libdivx311dec | 9 / 0 | non | oui (`sys/internal/libdivx311dec.sprx`) | non | 9 / **0** (cellSpurs 8, sysPrxForUser 1) | **oui** |
| libdivxdec | 9 / 0 | non | oui (`sys/external/libdivxdec.sprx`) | non | 17 / **0** (cellOvis 2, cellSpurs 14, sysPrxForUser 1) | **oui** |
| libmvcdec | 9 / 0 | non | oui (`sys/external/libmvcdec.sprx`) | non | 27 / **0** (cellSpurs 18, sysPrxForUser 9) | **oui** |
| libsjvtd | 19 / 0 | **oui** (`fw/4.91/libsjvtd.prx`) | oui (`sys/external/libsjvtd.sprx`) | non | 31 / **0** (cellSpurs 25, sysPrxForUser 6) | **oui** |
| libsmvd4 | 18 / 0 | non | oui (`sys/external/libsmvd4.sprx`) | non | 18 / **0** (cellSpurs 15, sysPrxForUser 3) | **oui** |
| libsvc1d | 22 / 0 | non | oui (`sys/external/libsvc1d.sprx`) | non | 21 / **0** (cellSpurs 17, sysPrxForUser 4) | **oui** |

Ce que « liftable (fonctions seules) » veut dire, vérifié pour chacun :

1. **la libent nommée ne porte aucune variable** : `num_func = 10/9/9/9/19/18/22`,
   `num_var = 0`. La seule variable de la chaîne de ces sept modules est celle de
   la libent anonyme (`D7F43016`, `6D0F6CAE`, `num_var = 2`), et **aucun module
   ne l'importe** (`grep` sur `imports[]` : zéro ligne) — ce sont des données
   mortes, pas une dépendance.
2. **tous les imports du fournisseur sont des fonctions** : `num_var = 0` sur
   chaque `libstub` (tableau ci-dessus). Aucun `vstub`.
3. **tous les descripteurs d'export pointent dans le texte** et leur adresse de
   code est une graine statique (`static_seeds.py`) :
   `export_codes_missing = none` pour les 7. Le lifter produira donc exactement
   les fonctions que le gate cherche.
4. **aucun import du fournisseur ne resterait mort** une fois la table complétée :
   les `--imports` simulés sur chaque fournisseur donnent `0`
   (cellSpurs et cellOvis sont exportés par `libsre`, sysPrxForUser par
   `liblv2`, tous déjà liftés).

Deux précisions de provenance :

- `fw/4.91/libavcdec.prx` et `fw/4.91/libsjvtd.prx` sont **octet pour octet** les
  mêmes que les ELF déchiffrés du dev_flash 4.92
  (`sha256 3667a85d…d23a` et `708688bb…f7c3`). Pour ces deux, « fw/4.91 » et
  « dev_flash » sont le même binaire ; une seule source suffit.
- les cinq autres ne figurent pas dans le drop `fw/4.91` de cette machine
  (45 modules, 33 `.prx` + 12 `.sprx`) ; ils existent en revanche en SELF dans le dev_flash, et
  leurs ELF déchiffrés sont déjà dans `/tmp/fw/`. Absence du drop ≠ absence du
  firmware.

Taille des textes (pour le placement, slot de 16 Mio) :
`libavcdec 0x195180`, `libdivx311dec 0x27200`, `libdivxdec 0x49b80`,
`libmvcdec 0x1bcd80`, `libsjvtd 0x102200`, `libsmvd4 0x32b80`,
`libsvc1d 0xac200` — le plus gros tient dans un slot.

---

## 3. Ce qui se ferme, et par quoi

Le gate exige, pour chaque module, que **tous** ses imports se résolvent vers un
export de la table ou un handler HLE. `libvdec` importe les 8 modules codec ;
`libsmvd2` est déjà lifté (ses 19 imports sont résolus), les 7 autres non.
Fermer les 91 demande donc **les 7 modules**, pas moins.

| catégorie | compte | détail |
|---|---|---|
| import de **fonction** d'un fournisseur liftable | **91** | les 91 lignes du §1 |
| import de **donnée** | **0** | `num_var = 0` sur les 7 `libstub` ; `libvdec` lui-même n'importe aucune variable |
| **sans fournisseur** | **0** | chaque NID des 91 est dans la libent nommée du module annoncé (`missing = none` pour les 7) |

Le chemin « import de donnée » n'est donc **pas** sur ce lot. Il l'est sur le lot
voisin : `libdmux` importe 2 variables de `cellDmuxPamf`
(`28B2B7B2`, `9728A0E9`), et c'est ce que les commits `501292a5` (runtime) +
`68135a79` (lifter) servent — ils ont fermé les **13** imports `cellDmux` de
`libsail`. Ces deux commits sont sur `hle-conformite`, **pas sur `main` ni sur
`lego-rt`** (le `image.h` de `lego-rt` n'a pas de `ImportVar*`) : la table du port
porte déjà `import_vars[]` (2 lignes, image 19) alors que le runtime de la
branche du port ne le consomme pas encore. Hors sujet pour les 91.

Note de lecture : le gate de **configure** (`CMakeLists.txt`) tourne **sans**
`--imports` ; il ne vérifie que les exports, et `libvdec` est à 24/24. Le build
est donc vert. Le rouge n'apparaît qu'en mode `--imports`, qui est l'analyse
stricte, pas la porte de build.

---

## 4. `libvdec` est-il réellement chargé, et le titre l'appelle-t-il ?

### 4.1 Dans la table et le manifeste : oui, présent

- `lift/images.json` : 21 entrées, `libvdec` à l'index 6, `prx: true`, ELF
  `lift/reloc/libvdec.elf` (relogé à `0x6f000000`, texte
  `0x6f000000-0x6f02a500`, toc `0x6f0331c0`).
- `lift/ppu/table.cpp` : `image_count = 21`, ligne `{"libvdec", …}` ; 24 exports
  liftés (22 `cellVdec*` + 2 entrées anonymes), 1 export de donnée
  (`085A7ECB _cell_vdec_prx_ver`, importé par personne).
- `port.json` `files.firmware` contient `libvdec` (et `libsmvd2`).

### 4.2 Au chargement : seulement si le guest le demande, et HLE d'abord

`runtime/src/lv2/prx.cpp:40` : une image n'est chargée en LLE que si
`_sys_prx_load_module`/`LoadModule` nomme son chemin **et** que
`hle::module_overridden(nom)` est faux. Or `runtime/src/hle/cellVdec.cpp:525`
enregistre `ModuleOverride g_vdec_override("libvdec.sprx", hle_enabled)` :
`GOWA_VDEC_HLE=1` (défaut) et un décodeur MPEG-2 natif disponible ⇒ `libvdec` est
servi en HLE. `hle_enabled()` n'est évalué qu'au chargement, donc un run qui ne
charge jamais le module ne dit rien de plus que la ligne de settings.

La décision HLE ne couvre que MPEG-2 (`codec_ok = codec == CODEC_MPEG2 &&
level <= 3`) ; AVC, MVC, DivX, JPEG, MPEG-4, VC-1 n'ont de réponse que par le LLE —
c'est la valeur du lot.

### 4.3 Le titre ne charge pas VDEC

L'EBOOT n'importe **aucune** fonction `cellVdec` (imports : `cellGcmSys`,
`cellUsbd`, `sys_fs`, `sys_io`, `cellSysutil`, `cellSysmodule`, `cellAudio`,
`cellSpurs`, `sys_net`, `cellPamf`, `cellSail`, `cellGame`, `cellRtc`,
`sceNpTrophy`, `sceNpCommerce2`, `cellNetCtl`, `cellHttp`, `cellHttpUtil`,
`cellSsl`, `cellSaveData`, `sceNp`, `sysPrxForUser`). Il appelle
`cellSysmoduleLoadModule` avec, mesuré sur le code lifté :

| site (`ctx.lr`) | id | module |
|---|---|---|
| `0x1a9448` | 28 = 0x1c | USBD |
| `0x209710` | 22 = 0x16 | SYSUTIL_NP |
| `0x253268`, `0x253394` | 14 = 0x0e | FS |
| `0x143c954` | 29 = 0x1d | SAIL |
| `0x143c960` | 18 = 0x12 | PAMF |
| boucle `0x491714`/`0x49173c` | table EBOOT `0x192d87c` | 0x1c, 0x17, 0x11, 0x0d, 0x09, 0x3e, 0xf035, 0x00, 0x01, 0x04, 0x44, 0x33, 0x31 |
| boucle `0x4917f8`/`0x491820` | même table | idem |

Aucun id 0x05 (`VDEC`), 0x24 (`VDEC_MPEG2`), 0x25 (`VDEC_AVC`),
0x2b (`VDEC_AL`) ni 0x3c (`VDEC_DIVX`). Le seul appel qui pourrait mener à
`libvdec` est `LoadModule(0x1d SAIL)` en `0x143c954`, et il n'est pas atteint dans
les runs mesurés (voir ci-dessous).

### 4.4 Le seul importateur de `libvdec` est `libsail`, jamais chargé dans les runs

Mesure sur la table courante : `libsail` importe `libvdec` (10 fonctions :
`cellVdecOpenEx`, `Close`, `GetPicItem`, `DecodeAu`, `GetPicture`, `EndSeq`,
`GetPictureExt`, `StartSeq`, `QueryAttrEx`, `SetFrameRate`) ; **aucune autre
image** n'importe `libvdec`, et **aucune autre** n'importe les 7 fournisseurs.

Journal (`lego-gpu:/workspace/lego/run38.log`, 622 s, 7 096 flips, 9 images,
67 149 fonctions, `GOWA_VDEC_HLE=1`) :

- **20** lignes `prx: load`, aucune pour `libvdec.sprx`, `libsail.sprx` ni
  `libpamf.sprx` ;
- `grep -ci 'libsail\|cellSail'` = 0 ; `grep -ci pamf` = 0 ; `grep -i vdec`
  ne rend que la ligne `settings: applied: … GOWA_VDEC_HLE=1` ;
- `docs/JOURNAL.md` : « Aucun appel `cellSail`/`cellPamf` dans ce run ».

Attention de lecture : ces runs sont des builds **9 images** (avant l'extension de
`files.firmware`), l'arbre courant en a 21. Dans un build 9 images, `libsail`
n'est même pas dans la table, donc son absence de la liste des `prx: load` ne
prouve rien à elle seule ; la preuve décisive est ailleurs et indépendante du
nombre d'images :

- le code lifté du titre ne passe **aucun id VDEC** à `LoadModule` (§4.3) ;
- le seul site qui charge SAIL (0x143c954) n'est pas atteint dans les runs
  mesurés — un build 21 images le montrerait dans la liste `prx: load`, un build
  9 images produirait un refus nommé si le titre l'appelait ;
- `docs/JOURNAL.md` enregistre « **Aucun appel `cellSail`/`cellPamf`** dans ce
  run » (trace d'imports), ce qui vaut pour les deux générations de table.

Conclusion : `libvdec` est **dans la table, pas dans le run**. Les 91 imports
morts sont un défaut de complétude de la couche LLE, pas la cause d'un symptôme
observé. Le film d'intro du titre (30-200 s) ne passe pas par `cellSail`.

---

## 5. Le lot minimal

Chaque import se ferme indépendamment, et le gate exige les 7 modules pour rendre
`libvdec` vert. Les comptes par module :

| rang | module | imports fermés | cumul | % de 91 | source la moins chère |
|---|---|---|---|---|---|
| 1 | `libsvc1d` | 20 | 20 | 22 % | dev_flash SELF → unself |
| 2 | `libsjvtd` | 18 | 38 | 42 % | **fw/4.91, ELF direct** |
| 3 | `libsmvd4` | 16 | 54 | 59 % | dev_flash SELF |
| 4 | `libavcdec` | 10 | 64 | 70 % | **fw/4.91, ELF direct** |
| 5 | `libdivx311dec` | 9 | 73 | 80 % | dev_flash SELF (`sys/internal`) |
| 6 | `libdivxdec` | 9 | 82 | 90 % | dev_flash SELF |
| 7 | `libmvcdec` | 9 | 91 | 100 % | dev_flash SELF |

Trois lots, selon ce qu'on veut :

- **Lot vert (recommandé) : les 7 modules = 91 imports (100 %).** C'est le seul
  qui ferme la ligne `libvdec` du gate. Coût : 7 images de plus, **110 exports**
  vérifiés par le gate (12+11+11+11+21+20+24), 7 slots de 16 Mio.
- **Lot « sans déchiffrement » : `libsjvtd` + `libavcdec` = 28 (31 %).** Les deux
  ELF sont déjà dans `fw/4.91`, identiques au dev_flash ; aucun unself.
- **Meilleur rapport lifts/imports : `libsvc1d` seul = 20 (22 %)**, puis 3 modules
  = 54 (59 %).

Placement : les bases occupées montent à `0x45000000` (`libdmuxpamf`) ; les 7
slots libres suivants sont `0x46000000` … `0x4c000000`, sous la limite
`COMPACT_VIDEO = 0x50000000` de `tools/layout_for.py`. Aucun chevauchement avec
le titre (`text_hi 0x01901c20`) ni avec les modules existants.

Nuance de mécanique, mesurée sur l'arbre : les bases actuelles sont **hybrides**.
Les 19 premières images gardent leurs bases historiques (`liblv2 0x60000000`,
`libvdec 0x6f000000`, `libnet 0x35000000`, …) ; seuls `libdmux` et `libdmuxpamf`,
ajoutés à 20:50, sont à `0x44000000`/`0x45000000` — et `lift/lle_layout.json`
(22 entrées séquentielles depuis `0x30000000`) **ne décrit pas** ces bases
réelles. Deux conséquences pour le lot :

- un `tools/lift.sh` complet repart de `Game/fw/*.elf` (base 0) pour **tous** les
  modules et re-place donc toute la liste depuis `0x30000000` : avec les 7
  nouveaux, la liste `wanted` fait 29 entrées, soit `0x30000000` …
  `0x4c000000`, encore sous `COMPACT_VIDEO = 0x50000000` ;
- si l'on veut ne bouger que les 7, il faut les pré-reloger
  (`prx_relocate.py`) à `0x46000000` … `0x4c000000` avant de les déclarer, comme
  le lot dmux l'a fait. Les deux voies sont sûres ; la première change toutes les
  adresses guest des modules (donc les traces et les seeds publiés), la seconde
  non.

Deux voies de fermeture qui ne sont **pas** des lifts, à écarter :
`--allow` (le gate sait lire une liste d'exceptions, mais taire 91 lignes n'est
pas une implémentation) et retirer `libvdec` de la table (il n'est jamais chargé
aujourd'hui, mais le LLE serait alors absent pour tous les codecs que le HLE
refuse — c'est remplacer un rouge par un trou).

---

## 6. Preuves et reproduction

Gate complet, mode strict :

```
cd /root/Dev/ps3/ports/ps3-port-lego-avengers
python3 /root/Dev/ps3/moteur/ps3base2/tools/check_export_coverage.py \
        lift/ppu/table.cpp --root /root/Dev/ps3/moteur/ps3base2 --imports
```

Sortie (extraits) :

```
libvdec           24    24     0     0     0     0     91
libsail          139   139     0     0     0     0      8
FAIL: 2 export coverage problem(s)
  libvdec        IMPORTS-UNRESOLVED nid=0000005B   module=  ...
  libsail        IMPORTS-UNRESOLVED nid=00000008   module=  ...
```

`0000005B` = 91, `00000008` = 8. **Le brief annonçait 21 pour `libsail` ; c'est 8
depuis 20:50**, moment où `libdmux` + `libdmuxpamf` sont entrés dans la table
(les 13 `cellDmux` sont fermés ; il reste les 8 `cellAdec`). Le compte de
`libvdec` est inchangé.

Liste complète des 91 (le gate n'en imprime que 20) :

```
python3 - <<'PY'
import sys, json
sys.path.insert(0, "/root/Dev/ps3/moteur/ps3base2/tools")
import check_export_coverage as C
from inventory import Elf, prx_param, imports
table = "lift/ppu/table.cpp"; root = "/root/Dev/ps3/moteur/ps3base2"
imgs, funcs, exps = C.parse_table(table); hle = C.hle_names(root)
nids = json.load(open(root + "/ref/nid_db.json"))
im = next(i for i in imgs if i["name"] == "libvdec")
elf = Elf(C.resolve_image(table, root, im["file"])); prx = prx_param(elf)
for m in imports(elf, prx, nids):
    for f in m["functions"]:
        if any((m["module"], int(f["nid"],16), k) in exps for k in range(len(imgs))): continue
        if f["name"] and (m["module"], f["name"]) in hle: continue
        print(m["module"], f["nid"], f["name"])
PY
```

Liftabilité (descripteurs = graines) :

```
for m in libavcdec libdivx311dec libdivxdec libmvcdec libsjvtd libsmvd4 libsvc1d; do
  python3 tools/static_seeds.py --elf /tmp/fw/sys_*$m.sprx.elf --out /tmp/seeds_$m.txt
done
# puis vérifier que e.u32(opd) de chaque export est dans le fichier de graines
```

Appels du titre (ids passés à `cellSysmoduleLoadModule`) :

```
grep -rn "call_import(ctx, base, 88)" lift/ppu/*.cpp   # 88 = import LoadModule, image lego
# r3 immédiat avant chaque site : 28, 22, 14, table 0x192d87c (0x1c..0x31), 29, 18
python3 -c "from inventory import Elf; e=Elf('Game/EBOOT.elf'); \
print(e.read(0x192d87c,28).hex())"
# 001c00170011000d0009003ef035000000010004004400330031ffff  (13 ids + 0xffff)
```

Note : les ids de cette table incluent 0x00 (NET), 0x01 (HTTP), 0x04 (HTTPS) et
0xf035 (id interne) — aucun n'appartient à la famille VDEC.

Journal :

```
harbor: lego-gpu:/workspace/lego/run38.log
grep -c 'prx: load'        # 20
grep -i vdec               # une seule ligne : settings GOWA_VDEC_HLE=1
grep -ci 'libsail\|pamf'   # 0
```

---

## 7. Corrections au brief et limites

1. **« 21 imports morts de `libsail` » n'est plus vrai** : 8 depuis l'arrivée de
   `libdmux`/`libdmuxpamf` (arbre à 20:50, `port.json` non commité). Le gate
   imprime les deux comptes dans la même ligne `IMPORTS-UNRESOLVED`, d'où la
   confusion possible : `nid=00000008` = 8.
2. **Le compteur « 91 » est juste**, mais la liste affichée ne contient que 20
   lignes à cause de `none[:20]` ; toute lecture du gate qui compte les lignes
   imprimées sous-estime.
3. **Aucun des 91 n'est un import de donnée.** Le nouveau chemin `vstubs`/
   `import_vars` n'entre pas dans ce lot ; il a servi au lot `cellDmux` (13
   imports). Par ailleurs, il n'est **pas** dans `main` ni dans `lego-rt`, la
   branche runtime du port : la table du port porte déjà `import_vars[]` alors
   que son `image.h` ne connaît pas `ImportVarEntry` — état en cours de
   déménagement, à vérifier avant de rebuilder.
4. **Fermer les 91 ne débloque rien d'observé** : `libvdec` n'est chargé par
   aucun run mesuré, `libsail` non plus, et le HLE ne sert que MPEG-2. Le lot est
   de l'hygiène de table (et la condition pour qu'un futur chemin vidéo AVC/
   MPEG-4/DivX/JPEG/VC-1 existe en LLE), pas un correctif de symptôme.
5. Limite de mesure : les runs disponibles sont des builds **9 images** ; la
   table courante en a 21. La conclusion « le titre ne charge pas VDEC » vient du
   code lifté (aucun id VDEC dans les appels `LoadModule`), pas du journal seul.
6. `fw/4.91` de cette machine est un drop de 45 modules (33 `.prx`, 12 `.sprx`),
   pas le firmware 4.91 complet : l'absence d'un module dans ce dossier ne prouve
   pas son absence du firmware 4.91, seulement qu'il faut le prendre dans le
   dev_flash 4.92.
