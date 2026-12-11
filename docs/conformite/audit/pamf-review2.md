# Revue 2 -- les dix `cellPamf` de libsail, confrontes a RPCS3

Objet : `runtime/src/hle/cellPamf.cpp` (679 lignes) et `tests/pamf_handlers.cpp` (345
lignes) au commit **1507fff9** de `.agents/worktrees/hle-conformite`.
Reference : `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/cellPamf.cpp` (1663 l.) et
`cellPamf.h`, lecture seule. Aucun build, aucune ecriture dans le depot.

Methode : `timeout 60 rg -n`, `timeout 30 sed -n`, `awk` pour numeroter les bornes, et une
mesure fraiche des imports de `fw/4.91/libsail.prx` avec `tools/inventory.py`.

**Verdict global : 10 conformes sur 10, deux ecarts mineurs, aucun faux.** Les deux ecarts
sont des cas limites qui ne peuvent pas se produire avec une entree reelle, et les
structures, les offsets et l'arithmetique du depaquetage sont exacts. Le vrai probleme de
ce commit n'est pas le code, c'est la justification ecrite dans son message (§5, points 1-2).

---

## 1. Tableau de confrontation

| # | fonction | notre fichier | reference (`cellPamf.cpp`) | verdict | detail |
|---|---|---|---|---|---|
| 1 | `cellPamfGetStreamOffsetAndSize` | 458-477 | 714-721, delegate a 68-96 | **conforme** | Meme validation (`magic`, `version`, `header_size != 0`, `fileSize != 0 ⇒ somme == fileSize`), memes deux sorties : `*pOffset = header_size`, `*pSize = data_size`, en unites de 0x800. Ecritures dans le meme ordre, et rien n'est ecrit quand la somme ne tombe pas juste. Nos ajouts : refus de `addr`/sorties non mappes (la reference `ensure()` seulement, donc faute cote invite), et un controle `range_mapped(addr, 0x54)` alors que la reference ne lit que 0x10 octets. |
| 2 | `cellPamfReaderGetPresentationStartTime` | 483-492 | 774-794 | **conforme** | `upper = start_pts_high` (u16 a 0x06, elargi en u32), `lower = start_pts_low` (u32 a 0x08). Le `ensure(!!pSelf && !!pTimeStamp)` de la reference n'est pas un refus visible ; notre `INVALID_ARG` sur pointeur non mappe est un ecart de robustesse, pas de contrat. |
| 3 | `cellPamfReaderGetStreamIndex` | 496-500 | 1056-1063 | **conforme** | Rend `currentStreamIndex` tel quel, sans validation, y compris `-1` (`0xFFFFFFFF`) quand `ReaderInitialize` n'a pas selectionne de flux. Notre garde non mappee rend `-1`, ce qui est la meme valeur que l'etat initial. |
| 4 | `cellPamfReaderGetMuxRateBound` | 504-510 | 818-830 | **conforme** | `mux_rate_bound & 0x003fffff`, masque identique, champ lu a 0x12. |
| 5 | `cellPamfReaderGetNumberOfEp` | 514-520 | 1350-1357 | **conforme** | `ep_num` du flux courant, **be32 a 0x0C** de `PamfStreamHeader` (`cellPamf.h:296`). La correction de la fiche (u16 -> u32) est juste et le commentaire du fichier (401-404) la documente. |
| 6 | `cellPamfReaderSetStreamWithTypeAndIndex` | 527-564 | 969-1026 | **conforme** | Ordre identique : `streamIndex >= stream_num` -> `INVALID_ARG` ; parcours du groupe, `VIDEO` = AVC|M2V, `AUDIO` = ATRAC3+|LPCM|AC3, `UNK` = LPCM|PSMF_ATRAC3+ ; `found > streamIndex` equivalent a notre `found == index` ; sur succes ecrit `currentStreamIndex = i` (**index global**) et `currentStream = streams + i` ; rend `not_an_error(i)`, donc une valeur, pas un code ; sinon `STREAM_NOT_FOUND`. Notre branche PSMF de la reference (avec le bug LLE `currentStreamIndex = streamIndex`) est inatteignable et n'est pas recopiee -- c'est correct de ne pas la porter. |
| 7 | `cellPamfReaderGetEpIteratorWithIndex` | 569-585 | 1359-1383 | **conforme** | Ordre des trois gardes identique : `epIndex >= ep_num` -> **`INVALID_ARG`** (et non `EP_NOT_FOUND`), puis `attribute & MINIMUM_HEADER` -> `NOT_AVAILABLE`, puis seulement l'ecriture. `isPamf = 1`, `index`, `num = ep_num`, `pCur = header + ep_offset + epIndex*12`. Notre validation des pointeurs est un ajout sans effet de bord. |
| 8 | `cellPamfReaderGetEpIteratorWithTimeStamp` | 590-615 | 1386-1446 | **conforme** | Meme ordre : `MINIMUM_HEADER` d'abord, puis `ep_num`, puis `num`/`isPamf` ecrits, puis `ep_num == 0` -> **`EP_NOT_FOUND`** (l'iterateur garde `num = 0`), puis boucle descendante `for (i = ep_num-1; i >= 1; i--)` avec sortie **inclusive** (`stamp <= requested`). Voir §2.4 pour la borne et le cas `ep_num == 0`. |
| 9 | `cellPamfEpIteratorGetEp` | 619-627 | 1448-1466 | **conforme** (branche PAMF) | Depaquetage identique. Ecart : nous ne lisons pas `isPamf` et depaquetons toujours en PAMF ; la reference branche sur `pIt->isPamf` vers `psmfEpUnpack` (PsmfEpHeader de 10 octets, arithmetique differente `(value0 & 0xffe) * 0x400`). Atteignable seulement si un appelant fabrique un iterateur `isPamf = 0`, ce que nos deux producteurs ne font jamais. |
| 10 | `cellPamfEpIteratorMove` | 632-653 | 1468-1509 | **conforme, ecart mineur** | Meme clampage : `[0, num-1]`, `steps = -index` en dessous, `steps = (num - index) - 1` au-dessus, `pCur += steps*12`, **rend `steps`** (un compte, pas un code), depaquetage du nouvel EP si `pEp` non nul. Ecart : la reference calcule `u32 new_index = index + steps` puis teste `static_cast<s32>(new_index) < 0`, nous calculons en `int64`. Voir §2.5. |

Support : `pamf_ep_unpack` (436-443) contre `pamfEpUnpack` (`:298-307`) -- champ par champ
identique ; `ep_table` (446-451) contre `pSelf->pamf.header.addr() + currentStream->ep_offset`
(`:1380`) -- identique.

---

## 2. Les six verifications prioritaires

### 2.1 Offsets lus

`PamfSequenceInfo` (`cellPamf.h:394-413`) : `size` 0x00, `reserved1` 0x04, **`start_pts_high`
u16 0x06**, **`start_pts_low` u32 0x08**, `end_pts_high` u16 0x0C, `end_pts_low` u32 0x0E,
**`mux_rate_bound` 0x12**, `std_delay_bound` 0x16, `total_stream_num` 0x1A,
`reserved2` 0x1E, `grouping_period_num` 0x1F, `grouping_periods` 0x20.

Nos constantes : 417-419 (`0x06`, `0x08`, `0x12`), 115 (`0x1F`), 116 (`0x20`). **Exactes.**

`PamfStreamHeader` (`:284-300`) : `stream_coding_type` 0x00, `stream_id` 0x04,
`private_stream_id` 0x05, `ep_offset` **0x08** be32, `ep_num` **0x0C** be32, `data[32]` 0x10,
taille 48. Nos constantes 121-124 et 421-422. **Exactes**, et `STREAM_SIZE = 48` confirme
par `CHECK_SIZE_ALIGN(PamfStreamHeader, 48, 1)` (`cellPamf.h:363`).

La ou la fiche s'etait trompee : `end_pts_high` est bien un u16 a 0x0C, et nos
lectures `read16(seq+0x0C)` / `read32(seq+0x0E)` (279-280) sont coherentes.

### 2.2 Tailles des structures ecrites

- `CellPamfEp` (`cellPamf.h:167-175`) : be32 + be32 + `CellCodecTimeStamp` (8) + be64 = **24**.
  Il n'y a **pas** de `CHECK_SIZE(CellPamfEp)` dans l'en-tete ; la preuve est indirecte et
  solide : `CHECK_SIZE(CellPamfEpUnk, 0x20)` (`:181`) et `CellPamfEpUnk` = `CellPamfEp` +
  `be_t<u64> nextRpnOffset`. Nos ecritures tombent a 0x00, 0x04, 0x08, 0x0C et **0x10 sur 8
  octets** (438-442) : la derniere ne deborde pas.
- `CellPamfEpIterator` (`:184-190`) : `b8` 0x00, pad, be32 0x04, be32 0x08, `vm::bcptr` 0x0C
  = **16**. Nos constantes 425-429 et 572/593/621 (`range_mapped(it, 16)`) : exact.
- `PamfEpHeader` = **12** (`CHECK_SIZE_ALIGN(..., 12, 1)`, `:445`), `PAMF_EP_HEADER_SIZE = 12`
  (424), et le `ep_index * 12` de 582/607/612/648 correspond a `eps + i` en arithmetique de
  pointeur chez la reference.

### 2.3 Arithmetique du depaquetage

Reference (`:302-306`) :

```
indexN              = (value0 >> 14) + 1
nThRefPictureOffset = ((value0 & 0x1fff) * 0x800) + 0x800
pts.upper = pts_high (u16 @+2) ; pts.lower = pts_low (u32 @+4)
rpnOffset = rpnOffset (u32 @+8) * 0x800
```

Notre 437-442 : identique, y compris la precedence (`& 0x1fff` **avant** `* 0x800`) et le
`+ 0x800`. `indexN` est bien ecrit en **base 1**. Le maximum `0x1fff * 0x800 + 0x800 =
0x0FFFF000` tient en u32 : pas de debordement.

Verifie independamment par les tests : `value0 = 0x0010` donne `indexN = 1` et
`nThRef = 0x8800` (283-284), `rpnOffset = 4` donne `0x2000` (286).

### 2.4 Recherche descendante

- **Borne inclusive** : reference `if (time_stamp <= requested_time_stamp) break;` (1418 et 1434).
  Nous : `if (stamp <= requested) break;` (609). Inclusif des deux cotes, et le test le
  prouve : horodatages 100/500/900, demande 500 -> index **1** (306), ce qui ne passerait
  pas avec `<`.
- **`ep_num == 0`** : la reference ecrit `pIt->num = 0` et `pIt->isPamf` **avant** de rendre
  `EP_NOT_FOUND`, et ne touche pas `pCur` (1399-1404). Nous faisons exactement pareil
  (600-602). Teste (315-318).
- **Repli sur 0** : la boucle `for (i = ep_num-1; i >= 1; i--)` sur un `u32` s'arrete avec
  `i == 0` si aucun EP ne convient, ce qui donne « toujours l'EP 0 » comme le commentaire de
  la reference l'annonce. Notre boucle (606-610) est de la meme forme et se termine de la
  meme facon ; teste avec une demande a 1 (309-313).
- **Comparaison 64 bits** : la reference fait `std::bit_cast<be_t<u64>>(*pTimeStamp)`, soit
  `(upper << 32) | lower`. Nous : `(read32(ts) << 32) | read32(ts+4)` (604). Identique.
- Une difference de forme, sans effet : nous ne validons pas `table` (603) ; si `R_HEADER`
  etait nul, `ep_table` rend 0 et la boucle lit des adresses basses. La reference aussi
  (`header.addr() == 0`), donc pas de divergence -- mais c'est le seul endroit de nos dix
  fonctions sans garde `range_mapped` sur une lecture.

### 2.5 Clamp de `EpIteratorMove` et valeur rendue

Reference (1474-1490) :

```
u32 new_index = pIt->index + steps;            // arithmetique u32
if ((s32)new_index < 0)      { steps = -(s32)pIt->index;      new_index = 0; }
else if (new_index >= pIt->num) { steps = (pIt->num - pIt->index) - 1; new_index = index + steps; }
...
return steps;                                   // s32
```

Le notre (637-652) : meme clampage, meme valeur de retour, et le cas degenere
`index = 0, num = 0` donne `steps = -1` et `index = 0xFFFFFFFF` de part et d'autre. Teste :
`+1` rend 1 (288), `+10` sur l'index 1 rend **1** et non 10 (292-293), `-5` sur l'index 2
rend **-2** (295).

**Ecart mineur** : nous calculons la somme en `int64`, la reference en `u32` reinterprete en
`s32`. Divergence seulement quand `index + steps` atteint ou depasse `2^31` (donc vu negatif
en `s32`) : avec `index = 5` et `steps = 0x7FFFFFFF`, la reference obtient `0x80000004` ->
negatif -> index ramene a 0 et retour `-5` ; nous obtenons 2147483652 en `int64` -> au-dessus
de `num` -> `steps = num-1-5` et index ramene a `num-1`. Entree absurde, aucun titre ne
l'envoie ; a laisser tel quel ou a aligner d'une ligne
(`uint32_t sum = index + steps; if (static_cast<int32_t>(sum) < 0)`).

### 2.6 Sens des codes

| code | notre usage | reference | verdict |
|---|---|---|---|
| `INVALID_ARG` 0x80610503 | pointeur nul/non mappe ; `streamIndex >= stream_num` ; `epIndex >= ep_num` ; taille de structure insuffisante | `ensure()` (faute) pour les pointeurs ; `INVALID_ARG` pour les index hors bornes | **conforme** sur les index ; nos refus sur pointeurs remplacent une faute, ce qui est le bon choix dans ce runtime |
| `STREAM_NOT_FOUND` 0x80610501 | aucun flux du type demande (563) | idem (`:1028`) | conforme |
| `EP_NOT_FOUND` 0x80610507 | `ep_num == 0` dans `WithTimeStamp` (602) | idem (`:1404`) | conforme |
| `NOT_AVAILABLE` 0x80610508 | `attribute & 2` dans les deux iterateurs (578, 596) | idem (`:1372`, `:1392`) | conforme |
| `INVALID_PAMF` 0x80610502 | flux non mappe, `pcur` non mappe | `ensure()` / aucune verification | ajout de robustesse, jamais rendu a la place d'un succes |
| `UNKNOWN_STREAM` 0x80610506 | constante declaree (412) et **jamais utilisee** | rendue uniquement par `pamfVerify` (`:516`) | mort tant que `Verify` est un refus : a commenter, ou a supprimer |

Point important : `GetEpIteratorWithIndex` rend `INVALID_ARG` (pas `EP_NOT_FOUND`) pour un
index hors bornes, et `GetEpIteratorWithTimeStamp` rend `EP_NOT_FOUND` (pas `INVALID_ARG`)
pour un tableau vide. Les deux sont conformes et le test verifie les deux (274-276, 316-318).

---

## 3. PSMF : `isPsmf` toujours faux

**Cote reference, la branche PSMF est du code mort.** `pSelf->isPsmf` n'est ecrit qu'a
`cellPamf.cpp:42`, et la valeur ecrite est `false`. `ReaderInitialize` fait un `memset` du
`CellPamfReader` (donc 0) puis, si `attribute & 1`, appelle `pamfVerify` ->
`pamfVerifyMagicAndVersion` -> `isPsmf = false`. Aucun chemin ne le met a `true`. Toutes les
occurrences `if (pSelf->isPsmf)` (782, 804, 824, 850, 891, 923, 985, 1071, 1091, 1119, 1356,
1380, 1400, 1410, 1535, 1605) sont donc inatteignables chez RPCS3 aussi.

**Ce qui se passe aujourd'hui dans notre runtime, avec un conteneur PSMF :**

1. `cellPamfGetHeaderSize` : `be32(addr) != "PAMF"` -> `UNKNOWN_TYPE` `0x80610504`
   (`cellPamf.cpp:56-59`). Un fichier PSMF commence par `"PSMF"` = `0x50534D46` : **refuse
   la**, avec une ligne de log qui nomme le magic.
2. `cellPamfGetStreamOffsetAndSize` : meme controle (464), meme code -- mais **sans
   `LOG_WARN`** (contrairement a 53 et 57). C'est le seul refus muet du fichier.
3. `cellPamfReaderInitialize` (133-168) **ne verifie pas le magic du tout**. C'est conforme :
   la reference ne l'appelle que depuis `pamfVerify`, donc avec `attribute & 1`. Un titre
   qui passe un tampon PSMF a `ReaderInitialize(attribute 0)` obtient un lecteur construit
   sur des octets PSMF interpretes comme `PamfSequenceInfo` : `grouping_period_num` lu a
   `+0x6F`, puis `group_num` et `stream_num` a des offsets arbitraires. Si le premier octet
   est nul -> `INVALID_PAMF` (154-157) ; sinon on rend `CELL_OK` avec un `currentGroup`
   faux, et `GetStreamTypeAndChannel` tombera presque surement sur
   `STREAM_NOT_FOUND` (235) puisque le `coding_type` lu sera arbitraire.

**Est-ce un risque ?** Pas un risque *ajoute* : le comportement est identique a RPCS3, y
compris le point 3, et le refus du magic tombe exactement la ou RPCS3 le met. Le vrai
enonce est que **PSMF n'est pas supporte par `cellPamf`, ni ici ni chez RPCS3**, parce que
`isPsmf` y est une constante. Un titre qui joue un `.mpg` PS doit passer par `cellPsmf`
(0 import sur nos quatre titres) ou par `cellDmuxPamf`. Le seul scenario qui tournerait mal
est un titre qui remet un PSMF a `libsail` : `cellSail` appelle `ReaderInitialize` sur le
fichier entier (`libsail` LLE ; RPCS3 `cellSail.cpp:849`, `attribute = 0`) et **ignore le
code de retour** -- il continuerait avec un lecteur faux, sans erreur visible. Ce scenario
n'existe pas aujourd'hui (voir §5 point 2 : libsail n'est charge par aucun port).

Reste une incoherence a nommer, heritee du commit precedent et hors perimetre des dix :
`stream_type_and_channel` (214-220) ne reproduit pas la table PSMF de la reference
(`:251-274`). Elle accepte `stream_id == 0xe0` seulement au lieu de `(id & 0xf0) == 0xe0`,
n'exige pas `private_stream_id == 0` pour la voie AVC, et rend toujours le type 7 pour
`0xbd` alors que la reference distingue `0x00 -> 7` (ATRAC3+) de `0x10`/`0x20 -> 3` (LPCM).
Inatteignable tant que `isPsmf` est faux, mais faux le jour ou PSMF arrive.

---

## 4. Les sept refus restants

Mesure fraiche (aucun build) :

```
$ python3 tools/inventory.py fw/4.91/libsail.prx ref/nid_db.json /tmp/opencode/libsail.json
libsail.prx: 203400 bytes, entry 0x0
imports: 12 modules, 90 functions (83 named)
  cellPamf                   16 f 0 v
```

Les 16 NIDs de `cellPamf` importes par libsail sont exactement ceux de
`scan/pamf-impl.md` §1.2 : les 6 communs avec lego plus les 10 du commit. Les sept refus :

| NID | fonction | dans libsail ? | dans lego ? | dans `nid_db.json` ? |
|---|---|---|---|---|
| `D1A40EF4` | `cellPamfVerify` | non | non | oui |
| `90FC9A59` | `cellPamfGetHeaderSize2` | non | non | oui |
| `D0230671` | `cellPamfReaderGetNumberOfSpecificStreams` | non | non | oui |
| `03FD2CAA` | `cellPamfReaderSetStreamWithTypeAndChannel` | non | non | oui |
| `71DF326A` | `cellPamfReaderGetEsFilterId` | non | non | oui |
| `7AF9E578` | `cellPamfReaderGetEpWithTimeStamp` | non | non | oui |
| `FBE551D3` | `cellPamfReaderGetEpWithIndex` | non | non | oui |

Croisement `docs/conformite/data/console-map.json` : module `cellPamf`, `fns: 25`,
`ours: 8` (valeur perimee, le commit en livre 18), `imported: 8`, `games: ["lego"]` ; les
seuls imports des quatre titres sont les 8 de lego (`rc2`, `ssx`, `gta` : 0 ligne
`cellPamf`). Les 7 sont bien dans la ligne « ni l'un ni l'autre » de la fiche.

**Les sept refus sont donc justifies, et le compte du commit est exact : 18 reels + 7
refus = les 25 exports** de `REG_FUNC` (`cellPamf.cpp:1638-1662`), avec des noms qui
correspondent octet pour octet aux cles de `ref/nid_db.json`, donc atteignables par
`hle::find(module, name)`. Reserves a ecrire : (a) `console-map.json` ne couvre que quatre
titres, un cinquieme port pourrait importer l'un des sept ; (b) `ReaderGetEsFilterId` et
`ReaderGetNumberOfSpecificStreams` sont des fonctions de dix lignes chez RPCS3
(`:1083-1106`, `:840-876`) -- leur refus est un choix, pas une contrainte.

---

## 5. A corriger maintenant

1. **Le message du commit annonce 48 nouveaux checks ; il y en a 41.** Preuve :
   `git show 1507fff9^:tests/pamf_handlers.cpp | grep -c 'CHECK('` -> 35 invocations
   (36 lignes moins le `#define`), et `grep -c 'CHECK(' tests/pamf_handlers.cpp` -> 76. Le
   total « 76 checks » du message est juste, le delta ne l'est pas. Corriger le message (ou
   ajouter les 7 checks manquants s'ils etaient prevus) : ce depot exige que la preuve soit
   un nombre, et ici le nombre est faux de 17 %.
2. **Le message affirme « libsail.sprx est charge en LLE dans nos quatre ports » : c'est
   faux aujourd'hui.** `grep -rn libsail /root/Dev/ps3/ports/*/port.json` ne rend rien, et
   `scan/sail-decision.md` §5.2 ecarte explicitement cette ligne « maintenant, pas en
   principe » ; §5.3 fait de `cellPamf` (union de 18) le **prealable** a cette ligne.
   L'implementation est donc juste et utile, mais elle n'est sur le chemin d'aucun titre :
   le dire evite de croire que dix NIDs viennent d'etre exerces en jeu. Reformuler en
   « prerequis de la ligne LLE », ce qui est exact et suffisant.
3. **`cellPamfGetStreamOffsetAndSize` rend `UNKNOWN_TYPE` et `INVALID_PAMF` sans aucune
   ligne de log** (464-470), alors que `GetHeaderSize` les logue (57, 62, 68). La regle du
   depot est qu'un refus soit nomme dans le journal : ajouter les deux `LOG_WARN`.
4. **Le commentaire d'en-tete du fichier est perime** : lignes 1-7, il decrit encore « This
   first commit is the probe only: GetHeaderSize » et annonce que la table des flux
   « follows in the next commit », trois commits plus tard. C'est exactement le genre de
   commentaire qui a produit l'erreur de perimetre relevee dans `pamf-coverage.md`.
5. **`PAMF_UNKNOWN_STREAM` (412) n'est utilise nulle part.** Chez RPCS3 il n'est rendu que
   par `pamfVerify` (`:516`). Soit le commenter comme tel, soit le supprimer.

## 6. Acceptable tel quel

- **Les dix handlers : conformes.** Aucun faux, aucun offset errone, aucune taille de
  structure fausse, aucun code d'erreur inverse. Les trois corrections que la fiche avait
  fausses (`ep_num` be32 a 0x0C, `CellPamfEp` 24 / `CellPamfEpIterator` 16, ordinaux
  `pts_high`/`pts_low` du `PamfEpHeader`) sont bien appliquees.
- `GetEpIteratorGetEp` qui ignore `isPamf` : sans effet tant que `isPsmf` est une constante
  fausse, et nos deux producteurs ecrivent toujours `1`.
- Le `int64` de `EpIteratorMove` (§2.5) et le `range_mapped` de `pcur` (650) : ecarts de
  forme, jamais de valeur sur une entree reelle. A aligner seulement si l'on veut un diff
  nul avec la reference.
- Nos `INVALID_ARG` la ou la reference `ensure()` : c'est le bon compromis dans un runtime
  qui ne doit pas faulter sur une entree d'invite, et cela ne remplace jamais un succes.
- Le refus de `ReaderInitialize` avec `VERIFY_ON` (142-147, `INVALID_PAMF`) : **c'est un
  ecart reel avec la reference**, mais anterieur a ce commit et hors de ses dix NIDs. Il
  merite sa propre fiche : RPCS3 execute `pamfVerify` et rend `CELL_OK`, et `libsail` LLE
  ignore le code de retour, donc un titre qui demanderait `VERIFY_ON` continuerait avec un
  lecteur zeroe au lieu d'un lecteur verifie. RPCS3 `cellSail` passe `attribute = 0`
  (`cellSail.cpp:849`), ce qui suggere que l'usage reel ne l'exerce pas.
- Les tests : 41 nouveaux checks, tous coherents avec la reference a la lecture (bornes,
  clamp, depaquetage, NOT_AVAILABLE, EP_NOT_FOUND), et le fichier couvre les deux pieges
  (borne inclusive, `ep_num == 0`). Il manque deux cas seulement : `GetStreamIndex` avant
  toute selection (doit rendre `-1`), et un `WithTimeStamp` sur un `stamp` superieur a tous
  les EP (doit rendre `ep_num - 1`). Rien de bloquant.
