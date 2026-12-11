# Hors périmètre : 3.1 cxml et 10.4 cellFont — justification mesurée

Deux écarts de `docs/conformite/01-ecarts.md` (§3 « cellSysutil et ses callbacks »,
§10 « Décodeurs, UI, NP, PRX ») sont les deux derniers ouverts sans décision. Ce
document les mesure sur les quatre jeux du périmètre et écrit ce qu'ils
coûteraient. Rien n'a été modifié : lecture seule sur les inventaires, les
EBOOT, les PRX et `refs/rpcs3`.

Sources lues : `/tmp/opencode/inv/{rc2,ssx,lego,gta}.json`,
`docs/conformite/data/console-map.json` (worktree `.agents/worktrees/hle-conformite`),
`01-ecarts.md` :76 et :176-177 (3.1), :164 et la ligne 10.4 de
`audit/correspondance-finale.md`, `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSysutil.cpp`
:1026-1210 et :1266-1269, `cellFont.cpp`, `cellFontFT.cpp`, `cell_FreeType2.cpp`,
`fw/4.91/lib{font,fontFT,freetype,sysutil}.prx`, `tools/inventory.py`,
`docs/FIRMWARE.md` :105-135, `scan/lle-path.md` :4.1/4.4 et §6.

---

## 1. Méthode

Les 4 inventaires sont des dumps de la table d'imports statique de l'EBOOT
(`tools/inventory.py`) : `imports[].module` et `imports[].functions[].{nid,name}`.
`console-map.json` (`games[jeu].rows`) est la seconde source, produite par le même
outil à un autre moment.

La comparaison se fait **par NID**, pas par module, parce qu'aucun des deux
groupes n'est un module à part entière :

- cxml = 31 symboles C++ `REG_FUNC` **dans le PRX `cellSysutil`**
  (`cellSysutil.cpp` :1282-1316), plus les 4 `cellSysutilPacket*` (:1266-1269) ;
- `cellFont` / `cellFontFT` / `cell_FreeType2` sont trois modules distincts, mais
  un titre qui importe seulement `cellFontRenderCharGlyphImage` importe
  `cellFont` sans importer les deux autres.

Les NID sont recalculés depuis les noms par la fonction de RPCS3
(`sha1(nom + 6759659904250490566427499489741A)[:4]`, little-endian ;
`tools/nid_db.py`), et la recherche se fait aussi **par nom** en plus du NID —
les deux méthodes donnent le même résultat, et la colonne « non nommés » vaut 0
partout, donc aucun import anonyme ne peut masquer un symbole.

---

## 2. 3.1 — cxml : 35 symboles, 0 import

### 2.1 Les 35 symboles

| groupe | nombre | noms (mangling RPCS3) |
| --- | ---: | --- |
| `cxml::Element` | 4 | `AppendChild`, `GetAttribute`, `GetFirstChild`, `GetNextSibling` |
| `cxml::Document` | 9 | `C1`, `D1`, `Clear`, `Write(cb,arg)`, `RegisterFile`, `CreateElement`, `SetHeaderMagic`, `CreateFromBuffer`, `GetDocumentElement` |
| `cxml::File` | 1 | `GetAddr` |
| `cxml::Attribute` | 2 | `GetInt`, `GetFile` |
| `cxmlutil` | 10 | `SetInt/GetInt`, `SetFile/GetFile`, `GetFloat/SetFloat`, `GetString/SetString`, `CheckElementName`, `FindChildElement` |
| `sysutil_cxmlutil::FixedMemory` | 3 | `End`, `Begin`, `Allocate(AllocationType,…)` |
| `sysutil_cxmlutil::PacketWriter` | 2 | `Write`, `C1(int,int,Document&)` |
| **total** | **31** | |
| `cellSysutilPacket*` | 4 | `Read`, `Write`, `Begin`, `End` |
| **total** | **35** | |

Les 31 noms sont ceux que `cellSysutil.cpp` enregistre un par un sous `cellSysutil`
(la liste ci-dessus est la sortie de `grep REG_FUNC` filtrée sur `cxml`/
`sysutil_cxmlutil`). Les 4 Packet sont les corps `:948-968`.

### 2.2 Compte d'imports par jeu

| jeu | imports EBOOT | modules | dont `cellSysutil` | cxml /31 (NID) | Packet /4 (NID) | **total /35** | dont par nom | non nommés |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| rc2 | 242 | 21 | 18 | 0 | 0 | **0** | 0 | 0 |
| ssx | 336 | 25 | 29 | 0 | 0 | **0** | 0 | 0 |
| lego | 281 | 22 | 29 | 0 | 0 | **0** | 0 | 0 |
| gta | 116 | 12 | 19 | 0 | 0 | **0** | 0 | 0 |

Union des quatre : **0 / 35**. Les quatre jeux importent bien `cellSysutil`
(18 à 29 fonctions chacune), donc le test au niveau module aurait été aveugle :
c'est le NID qui tranche, et il vaut zéro.

Contre-vérification sur la seconde source (`console-map.json`, `games[*].rows`) :
mêmes totaux (242 / 336 / 281 / 116 lignes = même compte d'imports), mêmes
comptes `cellSysutil`, **0 ligne** dont le NID appartient aux 35. Une recherche
par sous-chaîne dans les noms (`cxml`, `Packet`) rend également 0 ligne sur les
quatre jeux.

### 2.3 Ce que coûterait l'implémentation

Le coût n'est pas « 31 handlers » mais **31 handlers sans référence** :

1. **Aucun corps dans RPCS3.** Les 31 fonctions de
   `cellSysutil.cpp` :1026-1206 ont exactement la même forme :
   `UNIMPLEMENTED_FUNC(cellSysutil); return CELL_OK;` — vérifié : 31 occurrences
   de `return CELL_OK` et 31 `UNIMPLEMENTED_FUNC` dans cette plage. Les 4 Packet
   sont `todo()` + `CELL_OK` (:948-968). RPCS3 ne documente donc **que la
   surface** (noms, arité, types par démangling), jamais le comportement.
   `scan/cxml.json` le dit dans ses notes : « le contrat ci-dessous est déduit du
   mangling, jamais d'un corps ».
2. **Aucun en-tête.** `find refs -iname '*cxml*'` → 0 fichier ; aucun `namespace
   cxml` dans les 28 refs. Or les objets `Document`, `Element`, `Attribute`,
   `File` sont alloués **par le titre** (le SDK lui donne leur taille) : un
   handler HLE doit donc respecter une disposition mémoire qu'aucune source de
   la machine ne donne. C'est exactement ce que `AGENTS.md` interdit
   (« never transcribe a structure… from memory », trois sessions perdues à ce
   jeu-là).
3. **Le parseur n'est pas un parseur XML.** La surface contient
   `SetHeaderMagic`, `RegisterFile(ptr,len,File*)`, `PacketWriter::Write` et une
   arène `FixedMemory` : c'est un **conteneur binaire** à en-tête, avec des blobs
   de fichiers enregistrés, pas du texte XML. Un « parseur XML minimal » (la
   formulation de `01-ecarts.md` :176) ne suffit donc pas à `CreateFromBuffer`,
   et il ne dit rien de `Write` (sérialisation par callback) ni de
   `AllocationType` (valeurs d'énumération firmware).
4. **L'arène est fournie par l'appelant.** `FixedMemory::Begin(size)` /
   `Allocate(type, ptr, size, …)` : la politique d'allocation et l'alignement
   sont des données du PRX. Se tromper ici ne produit pas une erreur, produit un
   document tronqué lu comme valide.

Ordre de grandeur honnête : 35 points d'entrée, 4 sous-systèmes (cycle de vie,
conteneur binaire, arbre/attributs, arène+paquets), **0 ligne de référence**, et
**0 import** côté jeux. C'est un lot neuf, pas une correction.

### 2.4 La bonne réponse n'est pas le parseur, c'est le lift — et il est prêt

`fw/4.91/libsysutil.prx` est un ELF PPC64 déchiffré (`file` : « ELF 64-bit MSB …
PowerPC64 »), 203 328 octets, et **exporte les 35** :

```
libsysutil.prx  exports: cellSysutil 225   (dont les 31 manglings cxml et les 4 Packet)
                imports: 1 module, 15 fonctions — sysPrxForUser uniquement
```

Les 35 NID cxml/Packet mesurés dans les exports du PRX : **35/35 présents**
(par exemple `6EEE1B61` `CreateFromBuffer`, `CFAD36DE` `Document::C1`,
`E186F9AC` `cellSysutilPacketBegin`). Autrement dit : le contrat existe, il est sur le disque,
il est complet, et il ne demande aucune devinette. Ce que le lift coûte est d'une
autre nature — `scan/lle-path.md` §6.2 le classe **risque maximal** : 225 exports
à lifter, 53 des 54 handlers `cellSysutil` HLE deviennent morts, la file de
callbacks (11 sites `sysutil_post`) est coupée, et toute la famille
msgdialog/osk/savedata/storage/syscache/videoOut/audioOut change d'un coup. Ce
n'est pas un lot de conformité, c'est un changement de moteur.

C'est pourquoi la conclusion du lot n'est pas « écrire cxml » mais « rendre le
refus lisible », ce qui est déjà fait sur la branche `hle-conformite` :
`runtime/src/hle_unresolved.cpp` :102-129 porte une entrée
`{"cxml", "cxml is C++ in cellSysutil; no header in refs, names and sizes unverifiable"}`
et sert `0x80010003` (`CELL_ENOSYS`) avec le nom, une fois par slot. Sur `main`
(`05ccd77c`), le chemin non résolu est encore `ppu_runtime.cpp` :941-945 :
`LOG_WARN("unimplemented %s::%s …")` puis **`r3 = 0`** — un faux `CELL_OK` pour
un constructeur, ce que « never a fake success » interdit. Le défaut est
**générique** (tout import non résolu), pas cxml : le corriger ferme 3.1 sans
écrire une ligne de cxml.

### 2.5 Ce qu'il faudrait si un titre importait cxml un jour

1. Le premier run le dit : `unimplemented cellSysutil::_ZN4cxml…` (main) ou
   `-> CELL_ENOSYS` + raison (branche `hle-conformite`).
2. Ne **pas** écrire les 31 handlers : lifter `libsysutil` (§2.4), ou accepter
   que cxml reste absent et documenter le refus nommé.
3. Si lift : `libsysutil` en premier (le PRX ne dépend que de `sysPrxForUser`),
   puis vérifier que les 35 NID de l'EBOOT sont dans les 225 exports — c'est déjà
   vrai aujourd'hui.
4. Si parseur (décision inverse, à assumer) : `FixedMemory::Begin/Allocate/End`
   d'abord, puis `Document::CreateFromBuffer/GetDocumentElement`, et un code
   **non nul** logué sur buffer invalide. Ne pas commencer par `Write`.
5. Dans tous les cas, un test qui parse un document minimal et lit un attribut
   entier, avant toute surface d'écriture (`Set*`, `PacketWriter`), qui n'a de
   sens qu'avec `cellSaveData`.

---

## 3. 10.4 — cellFont / cellFontFT / cell_FreeType2 : 283 fonctions, 0 import

### 3.1 Surface et état de la référence

| module | fonctions (RPCS3 `REG_FUNC`) | stubs (console-map) | mesure locale |
| --- | ---: | ---: | --- |
| `cellFont` (`cellFont.cpp`) | 85 | 69 | `todo(` × 75 ; 0 `UNIMPLEMENTED_FUNC` (forme `todo` + `if(false)` + `CELL_OK`) |
| `cellFontFT` (`cellFontFT.cpp`) | 43 | 39 | `UNIMPLEMENTED_FUNC` × 39, `todo(` × 2 |
| `cell_FreeType2` (`cell_FreeType2.cpp`) | 155 | 155 | `UNIMPLEMENTED_FUNC` × 155 |
| **total** | **283** | **263** | |

Le peu qui fonctionne chez RPCS3 est du `stb_truetype` (`#include
<stb_truetype.h>` :5 ; `stbtt_InitFont` :140 ; `stbtt_ScaleForPixelHeight` :559) :
la rasterisation réelle n'est pas firmware mais une bibliothèque tierce.
`GenerateCharGlyph`, qui est le cœur de l'API (`cellFontGenerateCharGlyph`,
`…Vertical`), est un `todo` qui ne crée rien.

### 3.2 Compte d'imports par jeu

| jeu | `cellFont` /85 | `cellFontFT` /43 | `cell_FreeType2` /155 | total /283 | module importé |
| --- | ---: | ---: | ---: | ---: | --- |
| rc2 | 0 | 0 | 0 | **0** | aucun des trois |
| ssx | 0 | 0 | 0 | **0** | aucun des trois |
| lego | 0 | 0 | 0 | **0** | aucun des trois |
| gta | 0 | 0 | 0 | **0** | aucun des trois |

Recherche par nom (`Font`, `FreeType`) sur les 975 imports des quatre EBOOT :
0 ligne. `console-map.json` confirme : `modules.cellFont/cellFontFT/cell_FreeType2`
ont `"games": []` et `"imported": 0` — les trois modules ne figurent dans aucune
des quatre listes d'imports.

### 3.3 Le lift est possible, et la couverture est totale

Contrairement à cxml, la question ne se pose pas en coût d'écriture : le
firmware est là, déchiffré, et il couvre **tout** ce que la référence connaît.

| module Sony | sprx chiffré (dev_flash) | ELF déchiffré | taille | exports | dont ceux de RPCS3 |
| --- | --- | --- | ---: | ---: | ---: |
| `cellFont` | `donnees/devflash-out/dev_flash/sys/external/libfont.sprx` | `fw/4.91/libfont.prx` | 89 128 B | 88 | 85/85 |
| `cellFontFT` | `…/libfontFT.sprx` | `fw/4.91/libfontFT.prx` | 55 680 B | 102 | 43/43 |
| `cell_FreeType2` | `…/libfreetype.sprx` | `fw/4.91/libfreetype.prx` | 533 608 B | 249 | 155/155 |

`libfont.prx` exporte **3 fonctions de plus** que RPCS3 n'en connaît,
`libfontFT.prx` 59 de plus, `libfreetype.prx` 94 de plus ; l'inverse est vide
(0 NID de RPCS3 absent du PRX). Le PRX est donc strictement supérieur à la
référence.

Graphe de dépendances mesuré directement sur les trois ELF (`tools/inventory.py`) :

```
libfont.prx      imports 3 modules / 9 f   : sys_fs 4, sysPrxForUser 4,
                                             cellSysutil 1 (cellSysutil_E1EC7B6A)
libfontFT.prx    imports 2 modules / 30 f  : cell_FreeType2 26, cellFont 4
libfreetype.prx  imports 2 modules / 17 f  : sysPrxForUser 13, sys_fs 4
libsysutil.prx   imports 1 module / 15 f   : sysPrxForUser
```

Le graphe est **fermé** : `libfreetype` est la seule feuille (`sys_fs` et
`sysPrxForUser` sont dans le moteur), `libfontFT` ne dépend que des deux autres,
`libfont` n'ajoute qu'**un** symbole `cellSysutil` — qui reste HLE tant que
`libsysutil` l'est.

### 3.4 Ce qui manque pour le faire : trois lignes, pas trois mois

État mesuré aujourd'hui :

- aucun des quatre `port.json` ne liste `libfont`/`libfontFT`/`libfreetype` dans
  `files.firmware` (rc2 : 12 entrées, ssx : 12, lego : 13, template : 7) ;
- `fw/4.91/reloc/` contient 13 ELF relogés et **aucun** `libfont*` ;
- `recomp/lle_modules.txt` liste 10 modules, sans les polices ;
- `runtime/src` ne contient **aucun** handler `cellFont` (`grep -rn cellFont
  runtime/src` → 0) : il n'y a rien à retirer, donc rien à casser.

Le lift tient donc en : 3 fichiers déjà sur le disque, 3 lignes dans
`files.firmware`, `tools/layout_for.py` + `tools/prx_relocate.py`, et le
manifeste d'images. `scan/lle-path.md` §6.3 le classe **risque moyen**, avec la
seule réserve du symbole `cellSysutil_E1EC7B6A`. `docs/FIRMWARE.md` :105-135
documente la procédure complète (`tools/unself.py`, 32 modules déchiffrés, 0
échec) : les trois PRX sont déjà sortis de cette étape.

À comparer au coût de l'implémentation HLE : 283 fonctions, 263 stubs chez la
référence, un rasteriseur TrueType à écrire ou à emprunter, et aucune valeur de
retour prouvée. Le lift n'est pas seulement moins cher, il est le seul chemin
qui ne devine pas.

### 3.5 Ce qu'il faudrait si un titre importait cellFont un jour

1. Le premier run le dit (message `unimplemented cellFont::…`, ou refus nommé sur
   la branche `hle-conformite`) ; sur `main` il rend aujourd'hui `r3 = 0`.
2. Lifter dans l'ordre des feuilles : `libfreetype` → `libfontFT` → `libfont`.
   Un seul module importé (`cellFont` seul, cas le plus probable) ne demande que
   `libfont` + son symbole `cellSysutil`.
3. Vérifier les NID importés contre les exports mesurés (88 / 102 / 249) ; le
   PRX couvre déjà tout ce que RPCS3 connaît.
4. Ne pas écrire `cell_FreeType2` en HLE : c'est FreeType 2 complet (249
   exports), le firmware l'a, et 155/155 sont des stubs chez la référence.

---

## 4. Pourquoi les laisser ouverts, en une phrase chacun

- **3.1 cxml** : 0 import mesuré sur les 4 jeux, 0 ligne de référence chez RPCS3
  (31 `UNIMPLEMENTED_FUNC` + `CELL_OK`), 0 en-tête dans les 28 refs ; le seul
  contrat complet est `fw/4.91/libsysutil.prx` (35/35 exports), dont le lift est
  un changement de moteur classé risque maximal. L'écart est **hors périmètre**,
  et le refus est déjà nommé côté `hle-conformite` ; sur `main` il reste un
  `r3 = 0` générique, à corriger par le lot « import non résolu → CELL_ENOSYS
  nommé », qui vaut pour tous les modules.
- **10.4 cellFont** : 0 import sur les 4 jeux pour 283 fonctions testées ; le
  lift est **possible et total** (3 PRX déchiffrés sur le disque, 88/102/249
  exports couvrant 85/43/155), il coûte 3 lignes de `files.firmware` et zéro
  handler à retirer — mais aucun titre ne le demande. Le faire maintenant
  reviendrait à charger 678 416 octets de firmware (les trois PRX) et une arène
  FreeType pour un code mort.

Les deux sont donc **conditionnels** : la condition est « un titre importe »,
et la mesure dit qu'aucun des quatre ne l'importe.

---

## 5. Preuves

```
$ # 1. les 35 symboles, depuis la référence
cxml symbols: 31  packet: 4 ['cellSysutilPacketRead','cellSysutilPacketWrite',
                              'cellSysutilPacketBegin','cellSysutilPacketEnd']
cellFont: 85 cellFontFT: 43 cell_FreeType2: 155

$ # 2. les 4 inventaires, recherche par NID (31+4 / 85 / 43 / 155)
--- rc2: file=EBOOT.elf size=21069920 modules=21 imports=242
   cxml: 0/31   Packet: 0/4   cellFont: 0/85   cellFontFT: 0/43   cell_FreeType2: 0/155
   module cellSysutil: 18 PRESENT   cellFont/cellFontFT/cell_FreeType2/libfont: absents
--- ssx: file=EBOOT.elf size=28347488 modules=25 imports=336
   cxml: 0/31   Packet: 0/4   cellFont: 0/85   cellFontFT: 0/43   cell_FreeType2: 0/155
   module cellSysutil: 29 PRESENT   ...
--- lego: file=EBOOT.elf size=29648408 modules=22 imports=281
   cxml: 0/31   Packet: 0/4   cellFont: 0/85   cellFontFT: 0/43   cell_FreeType2: 0/155
   module cellSysutil: 29 PRESENT   ...
--- gta: file=EBOOT.elf size=8111224 modules=12 imports=116
   cxml: 0/31   Packet: 0/4   cellFont: 0/85   cellFontFT: 0/43   cell_FreeType2: 0/155
   module cellSysutil: 19 PRESENT   ...

$ # 3. console-map.json, seconde source
=== rc2 rows 242   cxml 0 Packet 0 cellFont 0 cellFontFT 0 cell_FreeType2 0
=== ssx rows 336   cxml 0 Packet 0 cellFont 0 cellFontFT 0 cell_FreeType2 0
=== lego rows 281  cxml 0 Packet 0 cellFont 0 cellFontFT 0 cell_FreeType2 0
=== gta rows 116   cxml 0 Packet 0 cellFont 0 cellFontFT 0 cell_FreeType2 0
cellFont {'fns': 85,  'stubs': 69,  'games': [], 'imported': 0}
cellFontFT {'fns': 43, 'stubs': 39, 'games': [], 'imported': 0}
cell_FreeType2 {'fns': 155, 'stubs': 155, 'games': [], 'imported': 0}

$ # 4. aucune référence d'implémentation
$ sed -n '1026,1210p' cellSysutil.cpp | grep -c "UNIMPLEMENTED_FUNC"
31
$ sed -n '1026,1210p' cellSysutil.cpp | grep -c "return CELL_OK"
31

$ # 5. le firmware couvre tout
$ python3 tools/inventory.py fw/4.91/libfont.prx .../nid_db.json /tmp/.../inv-libfont.json
libfont.prx: 89128 bytes
imports: 3 modules, 9 functions (9 named)   sys_fs 4  sysPrxForUser 4  cellSysutil 1
exports: [('', 5), ('cellFont', 88)]
$ ... libfontFT.prx : imports 2/30   exports cellFontFT 102
$ ... libfreetype.prx : imports 2/17 exports cell_FreeType2 249
$ ... libsysutil.prx  : imports 1/15 exports cellSysutil 225

$ # 6. rien n'est branché
$ ls fw/4.91/reloc | wc -l
13        # aucun libfont*
$ grep -rn cellFont runtime/src | wc -l
0
```

Aucun fichier du dépôt n'a été modifié ; les JSON intermédiaires sont dans
`/tmp/opencode/work/`.

---

**Phrase de rapport** : cxml : 0 import sur les 4 jeux (242 / 336 / 281 / 116
imports nommés, 35 symboles testés par NID et par nom, 0 non nommé), donc l'écart
3.1 reste hors périmètre ; idem pour cellFont, cellFontFT et cell_FreeType2 :
0 import sur les 4 jeux pour 283 fonctions testées, alors que le lift est
possible et total (3 PRX déchiffrés déjà sur le disque, 88 / 102 / 249 exports
couvrant 85 / 43 / 155).
