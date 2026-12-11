# Vérification — port ps3-port-lego-avengers, 5 modules médias + re-lift (b5455d1)

Date : 2026-12-11 · Vérificateur documentaire · Aucune modification apportée au dépôt.

## 1. `port.json`

`python3 -c "json.load(open('port.json'))['files']['firmware']"` → **18 entrées**, dans cet ordre :

```
liblv2 libsysmodule libsre libgcm_sys libfs libvdec libsmvd2 libspurs_jq
libnet libssl librtc libsail libhttp libpamf libapostsrc_mini libvpost
libmp4 libsail_avi
```

Les 5 nouvelles sont bien **en fin de liste** (`f[-5:] == ['libpamf','libapostsrc_mini','libvpost','libmp4','libsail_avi']`).

## 2. `Game/fw/*.elf`

| module | taille (o) | magic | e_type | e_machine | md5 identique à `lift/reloc/` | identique à `work/lift-stage/reloc/` |
|---|---|---|---|---|---|---|
| libpamf | 21 336 | `7f454c46` | 0xFFA4 (PRX) | 21 (PowerPC64) | non (208 octets) | oui |
| libapostsrc_mini | 111 008 | `7f454c46` | 0xFFA4 | 21 | non | oui |
| libvpost | 347 552 | `7f454c46` | 0xFFA4 | 21 | non | oui |
| libmp4 | 403 136 | `7f454c46` | 0xFFA4 | 21 | non | oui |
| libsail_avi | 46 648 | `7f454c46` | 0xFFA4 | 21 | non | oui |

Les 5 fichiers existent, sont ELF64 big-endian de type 0xFFA4 (PRX PS3), machine PowerPC64.
Les `.elf` de `Game/fw/` sont les PRX déchiffrés ; les copies `lift/reloc/` ont **exactement la même taille** et l'écart est localisé, pour chaque module, dans l'en-tête (offset 0x1c, `e_flags`) et dans la **chaîne `libent` / les tables d'adresses de module** (fin du premier segment, motif tous les 0x20 octets ; p. ex. libpamf en 0x3f0039f6–0x3f003c0c, libmp4 en 0x4204c452–0x4204c7e8) plus le second segment RW. Aucun octet du corps de texte hors zone `libent` ne change : c'est le patch du stage de lift, pas deux builds différents.

| module | octets différents (fw vs lift/reloc) | plage |
|---|---|---|
| libpamf | 208 | 0x54 – 0x3fbc |
| libapostsrc_mini | 130 | 0x1c – 0x1a41c |
| libvpost | 297 | 0x1c – 0x53084 |
| libmp4 | 3 095 | 0x1c – 0x50358 |
| libsail_avi | 327 | 0x1c – 0x96c0 |

Tailles cohérentes avec le span table : chaque `text_hi - base` est **inférieur** à la taille du fichier.

## 3. `lift/ppu/table.cpp`

- `image_count = 19` (ligne 77 et 51 pour `hook_flag_image_count`) = 1 image titre (`lego`) + **18 modules** → cohérent avec `port.json`.
- `ImageEntry images[]` : 19 lignes parsées.
- `export_count = 1457` et **1457 lignes** effectivement présentes dans `exports[]` → constant et table d'accord.
- Répartition des lignes par image : lego 0, liblv2 165, libsysmodule 22, libsre 269, libgcm_sys 107, libfs 98, libvdec 27, libsmvd2 25, libspurs_jq 68, libnet 105, libssl 116, librtc 42, libsail 141, libhttp 203, **libpamf 27, libapostsrc_mini 20, libvpost 9, libmp4 8, libsail_avi 5**. Somme 1457.

Les 5 modules, déclarés en fin de `images[]` avec une **base non nulle** :

| module | base | text_hi | span | toc | entry | lignes `exports[]` (dont opd=0) |
|---|---|---|---|---|---|---|
| libpamf | 0x3f000000 | 0x3f003c40 | 0x003c40 | 0x3f00beb0 | 0x0 | 27 (0) |
| libapostsrc_mini | 0x40000000 | 0x4001a200 | 0x01a200 | 0x4001a254 | 0x0 | 20 (0) |
| libvpost | 0x41000000 | 0x41052b80 | 0x052b80 | 0x41052c20 | 0x0 | 9 (0) |
| libmp4 | 0x42000000 | 0x4204d2a8 | 0x04d2a8 | 0x4204d398 | 0x0 | 8 (0) |
| libsail_avi | 0x43000000 | 0x43009128 | 0x009128 | 0x43009168 | 0x0 | 5 (0) |

Aucune ligne d'export des 5 modules n'a un `opd` nul.

Contrôle indépendant base/vaddr : `readelf -l lift/reloc/<m>.elf` donne pour chaque module un `LOAD` nº1 dont le `VirtAddr` est **exactement** la base de la table (0x3f000000, 0x40000000, 0x41000000, 0x42000000, 0x43000000). La fin du premier `LOAD` coïncide avec `text_hi` au mot d'alignement près : 0x3f003c40, 0x4001a200, 0x41052b80 exactement ; 0x4204d2b0 vs 0x4204d2a8 et 0x43009130 vs 0x43009128, soit +8 octets de remplissage d'alignement que la table exclut. Aucune fonction exportée ne tombe dans ces 8 octets (le gate l'aurait signalé en `CODE-NOT-IN-TEXT`).

## 4. `check_export_coverage.py`

L'outil n'est **pas** dans `ports/ps3-port-lego-avengers/tools/` (qui n'a que build/play/lift/…), il est dans le runtime : `/root/Dev/ps3/moteur/ps3base2/tools/check_export_coverage.py`. Usage :

```
check_export_coverage.py <table.cpp> [--root DIR] [--allow FILE] [--imports]
```

Commande exécutée (depuis ps3base2, `--root` fournit `ref/nid_db.json` et `runtime/src/hle`) :

```
python3 tools/check_export_coverage.py \
  /root/Dev/ps3/ports/ps3-port-lego-avengers/lift/ppu/table.cpp \
  --root /root/Dev/ps3/moteur/ps3base2 --imports
```

Sortie, colonnes `funcs lifted miss rowmiss badopd badtoc impmiss` :

```
module             funcs lifted  miss rowmiss badopd badtoc impmiss
libsail              139   139     0     0     0     0     21
libpamf               25    25     0     0     0     0      0
libapostsrc_mini      18    18     0     0     0     0      0
libvpost               7     7     0     0     0     0      0
libmp4                 6     6     0     0     0     0      0
libsail_avi            3     3     0     0     0     0      0
...
FAIL: 2 export coverage problem(s)
  libvdec   IMPORTS-UNRESOLVED
  libsail   IMPORTS-UNRESOLVED
```

**Code de sortie : 1.** Les deux seuls échecs sont des imports non résolus, préexistants, et **aucun ne concerne les 5 nouveaux modules** : `libvdec` 91 imports morts (libavcdec / libdivx311dec / libdivxdec, le décodeur vidéo n'est pas lifté) et `libsail` 21. Pour les cinq nouveaux : `miss = rowmiss = badopd = badtoc = impmiss = 0`, c'est-à-dire chaque fonction exportée a un lift, chaque opd est non nul et égal à la vue du PRX, chaque descripteur pointe dans le texte de l'image avec le bon TOC, et tous leurs propres imports résolvent.

Tous les **autres** modules sont à `miss = rowmiss = badopd = badtoc = 0` (fonctions liftées : liblv2 163, libsysmodule 20, libsre 267, libgcm_sys 105, libfs 96, libvdec 24, libsmvd2 23, libspurs_jq 66, libnet 103, libssl 114, librtc 40, libhttp 201) ; seuls libvdec (91) et libsail (21) portent des imports morts, absents de la table car ces modules ne sont pas liftés.

## 5. Imports morts de libsail

**21**, exactement la répartition annoncée :

| module importé | nombre | fonctions |
|---|---|---|
| cellDmux | **13** | QueryEsAttr, SetStream, DisableEs, ResetEs, ReleaseAu, PeekAu, GetAu, ResetStream, EnableEs, Close, QueryAttr, OpenExt, FlushEs |
| cellAdec | **8** | DecodeAu, StartSeq, QueryAttr, Close, GetPcm, GetPcmItem, OpenExt, EndSeq |
| **total** | **21** | |

C'est bien 21 et non 48 : le message de commit annonce « tombés de 48 à 21 — exactement cellDmux 13 + cellAdec 8 ». Vérifié par la sortie de l'outil ci-dessus. Note : l'outil tronque son détail à `none[:20]` et n'affiche donc que 7 des 8 lignes cellAdec ; la liste complète a été re-dérivée avec `inventory.imports` du runtime, qui donne 13 + 8 = 21 et nomme la 8e : `cellAdec E2EA549B cellAdecEndSeq`. Les deux modules restants (cellDmux, cellAdec) ne sont pas liftés et leurs core-ops passent par un import de donnée, ce qui est hors du périmètre du lifter.

## 6. Chevauchement des bases

19 images, test d'intervalle `[base, text_hi)` deux à deux : **0 chevauchement**. Deux bandes discontinues :

| bande | plage | modules |
|---|---|---|
| layout (basse) | 0x35000000 – 0x43009128 | libnet 0x35000000, librtc 0x37000000, libssl 0x3c000000, libsail 0x3d000000, libhttp 0x3e000000, **libpamf 0x3f000000**, **libapostsrc_mini 0x40000000**, **libvpost 0x41000000**, **libmp4 0x42000000**, **libsail_avi 0x43000000** |
| historique (haute) | 0x60000000 – 0x71043100 | liblv2 0x60000000, libsysmodule 0x62000000, libsre 0x64000000, libgcm_sys 0x66000000, libfs 0x68000000, libvdec 0x6f000000, libspurs_jq 0x70000000, libsmvd2 0x71000000 |

- Les deux bandes sont disjointes ; l'image titre `lego` occupe 0x10200 – 0x1b82918, très en dessous de la bande layout : **aucune collision avec le texte du titre**.
- Le span maximal est libmp4 0x4d2a8, très inférieur au pas de 0x1000000 : chaque module tient dans son créneau.
- `lift/lle_layout.json` déclare exactement les mêmes bases que la table **pour les 10 modules de la bande layout** (0x35000000…0x43000000), y compris les 5 nouveaux : accord parfait.
- Les 8 modules historiques sont placés à 0x60000000+ alors que `lle_layout.json` les déclare à 0x30000000+ (ex. liblv2 : layout 0x30000000, table 0x60000000). C'est l'écart **bande historique vs bande layout** attendu et documenté par le message de commit (« le lifter ne vérifie pas l'overlap d'un module déjà placé — ne pas supprimer lift/reloc sans relifter tous les modules »). Ce n'est pas une collision, mais les deux sources ne décrivent pas le même placement : `lle_layout.json` n'est donc pas l'autorité pour les 8 modules historiques.

## Verdict

| point | résultat |
|---|---|
| 1. port.json : 18 entrées, 5 nouvelles en fin | **PASS** |
| 2. Game/fw/*.elf : 5 présents, ELF PRX, tailles cohérentes | **PASS** (md5 ≠ lift/reloc : patch libent/header du lift, même taille) |
| 3. table.cpp : image_count 19, exports 1457, 5 bases non nulles | **PASS** (0x3f…, 0x40…, 0x41…, 0x42…, 0x43… ; `VirtAddr` du premier `LOAD` de chaque ELF = la base de la table) |
| 4. check_export_coverage sur les 5 | **PASS pour les 5** (miss/rowmiss/badopd/badtoc/impmiss = 0) ; sortie globale **exit 1** à cause de libvdec 91 et libsail 21 imports morts, préexistants |
| 5. libsail 21 imports morts = cellDmux 13 + cellAdec 8 | **PASS** (exactement 21, répartition exacte) |
| 6. aucune base chevauchée, deux bandes disjointes | **PASS** (0 chevauchement, écart 0x43… → 0x60…) |

**Verdict global : PASS.** Le re-lift est cohérent de bout en bout : `port.json` ↔ `images[]` ↔ `exports[]` ↔ ELF. Trois observations sans impact sur le verdict :

1. `check_export_coverage.py` sort en code 1 sur ce port ; c'est l'état antérieur (libvdec et libsail), pas une régression des 5 modules. Le port ne peut pas être « vert » sur ce gate tant que libavcdec/libdivx/libdmux/libadec ne sont pas liftés ou autorisés via `--allow`.
2. `lift/lle_layout.json` ne décrit pas le placement réel des 8 modules de la bande historique (0x3X vs 0x6X). À lire comme un vestige de layout, pas comme la vérité du binaire.
3. Dans `images[]`, les bases ne sont pas monotones avec l'ordre (`libsmvd2` 0x71000000 avant `libspurs_jq` 0x70000000). Sans effet — la résolution se fait par nom — mais l'ordre de la table ne doit pas servir d'hypothèse de tri.
