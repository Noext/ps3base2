# cellPamf / cellPsmf — couverture reelle

> **Mis a jour le 2026-12-11** : le perimetre est couvert **18/18**. `cellPamf.cpp`
> porte 18 corps `HLE_FUNC` — les 8 NIDs de lego et les 10 NIDs de libsail — et
> **0 refus** parmi ces 18 ; les 7 `PAMF_REFUSAL` restants sont les 7 NIDs hors
> perimetre (25 NIDs du module au total). Les comptes de ce document (« 8 reels /
> 10 refus », « 17 refus ») et ses numeros de ligne (411-427) datent d'avant
> `1507fff9` : le fichier fait 682 lignes et les 7 refus sont a 674-680. Le port
> lego charge en plus `libpamf.elf` en LLE (16 exports `cellPamf`,
> `lift/ppu/table.cpp`), donc ces 18 corps sont un repli, pas le chemin nominal.
> Source : `runtime/src/hle/cellPamf.cpp:49-680` (`grep -c 'HLE_FUNC'` = 18,
> `PAMF_REFUSAL(` = 7), `console-map.json` (`ours_by_module.cellPamf` = 25).

Verifie sur `.agents/worktrees/hle-conformite`, `runtime/src/hle/cellPamf.cpp` (429 lignes,
lu en entier) et `docs/conformite/data/console-map.json`. Aucun build, aucune ecriture
dans le depot.

## Verdict

**La phrase du superviseur est a moitie exacte, et son second membre est faux.**

- « 8/18 NIDs » : **exact**, a condition de savoir de quel 18 on parle. C'est l'union
  mesuree dans `docs/conformite/scan/pamf-impl.md` §1.2 : 8 imports `cellPamf` de
  l'EBOOT de lego + 16 imports `cellPamf` de `libsail.sprx` (LLE, firmware 4.91), dont
  6 communs => **18 NIDs**. Les 8 corps reels du fichier couvrent exactement 8 de ces 18.
- « avec GetStreamInfo et 7 refus nommes » : **faux sur les deux chiffres**.
  `cellPamfReaderGetStreamInfo` est un **corps reel** (ligne 291, 103 lignes utiles), pas
  un refus. Et dans les 18 du perimetre il y a **10 refus nommes**, pas 7. Le « 7 » est le
  nombre de NIDs **hors perimetre** que le fichier refuse en plus : 10 + 7 = **17 refus**
  au total dans le fichier, pour 25 NIDs du module.
- « 18 » n'est **ni** le nombre de NIDs du module (**25** dans la table d'exports de
  RPCS3, `cellPamf.cpp:1636-1662`), **ni** les imports des 4 jeux (**8**, lego seulement).
  C'est le perimetre jeux + `libsail`.

Source probable de l'erreur : le commentaire obsolete de `runtime/src/hle/cellPamf.cpp:396-399`
(« GetStreamInfo copies a different structure per stream type ... and the seven remaining
NIDs ») qui a survecu au commit qui a implemente GetStreamInfo.

| compte | valeur | ou |
|---|---|---|
| NIDs du module `cellPamf` (RPCS3 `REG_FUNC`) | **25** | `refs/rpcs3/.../cellPamf.cpp:1636-1662` |
| enregistrements dans notre fichier | **25** (8 `HLE_FUNC` + 17 `PAMF_REFUSAL`) | `cellPamf.cpp`, verifie par `rg -c` |
| imports `cellPamf` des 4 jeux (console-map) | **8** | tous lego, table §2 |
| imports `cellPsmf` des 4 jeux | **0** | module inexistant (voir §2) |
| imports `cellPamf` de `libsail.sprx` (mesure) | **16** | `tools/inventory.py` sur `fw/4.91/libsail.prx` |
| perimetre union | **18** | 8 + 16 − 6 communs |
| reels parmi les 18 | **8** | §3 |
| refus nommes parmi les 18 | **10** | §3 |
| refus en plus, hors perimetre | **7** | §3 |

---

## 1. Les 8 `HLE_FUNC` : tous des corps reels

Aucun des 8 n'est un refus : chacun ecrit dans la memoire invitee et rend un code
significatif. Les refus sont des fonctions **separees**, generees par la macro
`PAMF_REFUSAL` (lignes 404-427), qui rend `0x80010003` (`CELL_ENOSYS`) et journalise.

| ligne | fonction | corps | rend |
|---|---|---|---|
| 47 | `cellPamfGetHeaderSize` | **reel** | `0` ; `0x80610503` INVALID_ARG (en-tete illisible), `0x80610504` UNKNOWN_TYPE (magie ≠ PAMF), `0x80610505` UNSUPPORTED_VERSION, `0x80610502` INVALID_PAMF (header_size 0 ou somme ≠ fileSize avec fileSize ≠ 0). Ecrit `header_size` en u64 dans `pSize` (ligne 74), si `pSize` non nul et mappe. |
| 133 | `cellPamfReaderInitialize` | **reel** | `0` ; `0x80610503` INVALID_ARG ; `0x80610502` INVALID_PAMF si `grouping_period_num == 0` ou si `attribute & 1` (VERIFY_ON, non implemente -- refus explicite nomme, ligne 145). Zero le `CellPamfReader` (0x80), ecrit `attribute`, les 5 pointeurs (`pAddr+{0,0x50,0x70,0x82,0x88}`), les 3 index a `0xFFFFFFFF` puis 0, et appelle `set_stream_with_index(0)`. |
| 182 | `cellPamfReaderSetStreamWithIndex` | **reel** | `0` ; `0x80610503` si `index >= stream_num`, `0x80610502` si `currentGroup` nul. Ecrit `currentStreamIndex` et `currentStream`. |
| 194 | `cellPamfReaderGetNumberOfStreams` | **reel** | rend le `stream_num` u8 dans r3 (pas un code), `0` si non mappe. Lit `currentGroup->stream_num`. |
| 227 | `cellPamfReaderGetStreamTypeAndChannel` | **reel** | `0` ; `0x80610501` STREAM_NOT_FOUND (coding type inconnu), `0x80610503`, `0x80610502`. Ecrit 1 octet dans `pType` et 1 dans `pCh` (table `stream_type_and_channel`, lignes 204-223). |
| 243 | `cellPamfStreamTypeToEsFilterId` | **reel** | `0` ; `0x80610503` (sortie nulle/illisible ou type inconnu). Remplit 16 octets de `CellCodecEsFilterId`, `filterIdMajor` en be32 a `0x00`, `filterIdMinor` en be32 a `0x04` (ligne 265-266). |
| 273 | `cellPamfReaderGetPresentationEndTime` | **reel** | `0` ; `0x80610503`, `0x80610502`. Ecrit `upper = read16(seq+0x0C)` (end_pts_high, u16) et `lower = read32(seq+0x0E)` (end_pts_low) dans les 8 octets de `CellCodecTimeStamp`. |
| 291 | `cellPamfReaderGetStreamInfo` | **reel** (103 lignes) | `0` ; `0x80610503` INVALID_ARG (taille < taille de la structure, ou type USER_DATA/9), `0x80610502`, `0x80610503`. Ecrit champ par champ la structure du type courant : AVC 0x20, M2V 0x18, audio 8 octets (ATRAC3+/LPCM/AC3), PSMF_AVC 4 (2 x u16), PSMF audio 2 (2 x u8) — sans memset, comme la reference. |

Conclusion section 1 : **8/8 des `HLE_FUNC` sont des corps reels** ; les refus sont des
enregistrements distincts (macro `PAMF_REFUSAL`, 17 instances, lignes 411-427) qui ne
touchent ni `vm::write*` ni les structures de sortie.

---

## 2. Imports `cellPamf` / `cellPsmf` dans `console-map.json` (4 jeux)

Le fichier ne contient que **8 lignes** pour ces deux modules, toutes `cellPamf`, toutes
pour **lego** (`games`: rc2, ssx, lego, gta). Aucune ligne `cellPsmf`.

| module | nom | NID | jeux |
|---|---|---|---|
| cellPamf | `cellPamfGetHeaderSize` | `CA8181C1` | lego |
| cellPamf | `cellPamfReaderGetNumberOfStreams` | `37F723F7` | lego |
| cellPamf | `cellPamfReaderGetPresentationEndTime` | `F61609D6` | lego |
| cellPamf | `cellPamfReaderGetStreamInfo` | `67FD273B` | lego |
| cellPamf | `cellPamfReaderGetStreamTypeAndChannel` | `9AB20793` | lego |
| cellPamf | `cellPamfReaderInitialize` | `B8436EE5` | lego |
| cellPamf | `cellPamfReaderSetStreamWithIndex` | `461534B4` | lego |
| cellPamf | `cellPamfStreamTypeToEsFilterId` | `01067E22` | lego |

`cellPsmf` n'existe **pas** comme module : absent de `console-map.json` (`modules`,
`games`, `rpcs3_functions`) et absent de RPCS3 (`rg -c cellPsmf rpcs3/` => 0). PSMF n'est
pas une bibliotheque mais un **variant de conteneur** traite par les memes NIDs
`cellPamf` : `CellPamfReader::isPsmf` et l'union `PsmfHeader` dans
`cellPamf.h`, et les branches `if (pSelf->isPsmf)` dans chaque handler. Il n'y a donc rien
a couvrir sous le nom `cellPsmf`, et `GetStreamInfo` traite deja les cas PSMF_AVC et
PSMF audio (notre version : lignes 381-391).

Le `18` du perimetre, lui, n'est pas dans `console-map.json` : il vient d'un import LLE
que la carte ne compte pas (elle ne liste que les imports des EBOOT). Mesure refaite pour
cette fiche : `python3 tools/inventory.py fw/4.91/libsail.prx ref/nid_db.json` =>
`cellPamf` **16 fonctions**, 0 `cellPsmf`. Union avec les 2 NIDs propres a lego
(`GetHeaderSize`, `ReaderGetNumberOfStreams`) = **18**, conforme a `scan/pamf-impl.md` §1.2.

---

## 3. Confrontation : les 18 NIDs du perimetre

« Importe par » : `lego` = EBOOT, `sail` = `libsail.sprx`. « Handler » renvoie au fichier
`runtime/src/hle/cellPamf.cpp`.

| NID | nom | importe par | handler | reel / refus | ligne |
|---|---|---|---|---|---|
| `CA8181C1` | `GetHeaderSize` | lego, sail | `HLE_FUNC` | **reel** | 47 |
| `B8436EE5` | `ReaderInitialize` | lego, sail | `HLE_FUNC` | **reel** (VERIFY_ON refuse) | 133 |
| `461534B4` | `ReaderSetStreamWithIndex` | lego, sail | `HLE_FUNC` | **reel** | 182 |
| `37F723F7` | `ReaderGetNumberOfStreams` | lego, sail | `HLE_FUNC` | **reel** | 194 |
| `9AB20793` | `ReaderGetStreamTypeAndChannel` | lego, sail | `HLE_FUNC` | **reel** | 227 |
| `01067E22` | `StreamTypeToEsFilterId` | lego, sail | `HLE_FUNC` | **reel** | 243 |
| `F61609D6` | `ReaderGetPresentationEndTime` | lego, sail | `HLE_FUNC` | **reel** | 273 |
| `67FD273B` | `ReaderGetStreamInfo` | lego, sail | `HLE_FUNC` | **reel** | 291 |
| `44F5C9E3` | `GetStreamOffsetAndSize` | sail | `PAMF_REFUSAL` | refus ENOSYS | 418 |
| `4DE501B1` | `ReaderGetPresentationStartTime` | sail | `PAMF_REFUSAL` | refus ENOSYS | 419 |
| `041CC708` | `ReaderGetStreamIndex` | sail | `PAMF_REFUSAL` | refus ENOSYS | 420 |
| `DB70296C` | `ReaderGetMuxRateBound` | sail | `PAMF_REFUSAL` | refus ENOSYS | 421 |
| `D9EA3457` | `ReaderGetNumberOfEp` | sail | `PAMF_REFUSAL` | refus ENOSYS | 422 |
| `28B4E2C1` | `ReaderSetStreamWithTypeAndIndex` | sail | `PAMF_REFUSAL` | refus ENOSYS | 423 |
| `E8586EC6` | `ReaderGetEpIteratorWithIndex` | sail | `PAMF_REFUSAL` | refus ENOSYS | 424 |
| `439FBA17` | `ReaderGetEpIteratorWithTimeStamp` | sail | `PAMF_REFUSAL` | refus ENOSYS | 425 |
| `1ABEB9D6` | `EpIteratorGetEp` | sail | `PAMF_REFUSAL` | refus ENOSYS | 426 |
| `50B83205` | `EpIteratorMove` | sail | `PAMF_REFUSAL` | refus ENOSYS | 427 |

Total perimetre : **8 reels / 10 refus = 18**. Les 8 reels sont exactement les 8 imports
de l'EBOOT de lego ; **aucun des 10 NIDs propres a libsail n'est reellement couvert**.

Hors perimetre, 7 NIDs refuses en plus (aucun importeur dans nos 4 jeux) :
`Verify` `D1A40EF4` (l. 411), `GetHeaderSize2` `90FC9A59` (412),
`ReaderGetNumberOfSpecificStreams` `D0230671` (413),
`ReaderSetStreamWithTypeAndChannel` `03FD2CAA` (414), `ReaderGetEsFilterId` `71DF326A`
(415), `ReaderGetEpWithTimeStamp` `7AF9E578` (416), `ReaderGetEpWithIndex` `FBE551D3`
(417). 8 + 10 + 7 = **25** = tous les NIDs du module : aucun NID n'est laisse au chemin
« non resolu » qui ecrit `r3 = 0`.

---

## 4. Reference RPCS3 : ce que chaque import sait faire

Fichier `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/cellPamf.cpp` (1663 lignes, lu
en lecture seule). Les 25 fonctions y ont un **corps reel** ; aucune n'est un stub.
Table de registration : lignes 1636-1662.

### 4.1 Les 10 refus qui importent (perimetre libsail)

| NID | nom | ligne ref. | ce qu'elle ecrit |
|---|---|---|---|
| `44F5C9E3` | `GetStreamOffsetAndSize` | 714 | Delegue a `pamfGetHeaderAndDataSize` (:68-96) et ecrit **les deux** tailles : `*pOffset = header_size*0x800` et `*pSize = data_size*0x800`, chacun seulement si le pointeur est non nul. C'est la porte d'entree de `GetHeaderSize`, qui n'en ecrit qu'une. |
| `4DE501B1` | `ReaderGetPresentationStartTime` | 774 | Ecrit `pTimeStamp->upper = sequenceInfo->start_pts_high` et `->lower = start_pts_low` (u16 + u32 selon le variant PSMF/PAMF) et rend toujours `CELL_OK`. Le pendant exact de `GetPresentationEndTime`, qu'on a deja : il ne manque que les deux champs `0x06/0x08` de `PamfSequenceInfo`. |
| `041CC708` | `ReaderGetStreamIndex` | 1056 | Rend `pSelf->currentStreamIndex` en s32, sans validation. Un `return self->currentStreamIndex` : c'est un accesseur d'un champ que `ReaderSetStreamWithIndex` ecrit deja chez nous (offset `0x20`). |
| `DB70296C` | `ReaderGetMuxRateBound` | 818 | Rend `sequenceInfo->mux_rate_bound & 0x003fffff` en u32 (masque compris), lu a `PamfSequenceInfo+0x12`. Un accesseur d'un champ que `ReaderInitialize` a deja en main. |
| `D9EA3457` | `ReaderGetNumberOfEp` | 1350 | Rend `currentStream->ep_num` en u32 (u16 dans `PamfStreamHeader`), sans validation. Accesseur d'un champ du flux courant. |
| `28B4E2C1` | `ReaderSetStreamWithTypeAndIndex` | 969 | Parcourt `currentGroup->streams`, compte ceux du type demande via `pamfStreamToTypeChannel`, et positionne `currentStreamIndex`/`currentStream` sur le n-ieme. Rend `not_an_error(i)` (l'index global) ou `0x80610501` STREAM_NOT_FOUND ; en variante PSMF il reproduit le bug LLE (index du compteur de type, pointeur sur le premier flux). |
| `E8586EC6` | `ReaderGetEpIteratorWithIndex` | 1359 | Remplit un `CellPamfEpIterator` de 16 octets (`b8` + u32 + u32 + pointeur) : `isPamf`, `index`, `num = ep_num`, `pCur = header + currentStream->ep_offset + epIndex*sizeof(EpHeader)`. Refuse `0x80610503` si `epIndex >= ep_num` et `NOT_AVAILABLE` si `attribute & MINIMUM_HEADER`. |
| `439FBA17` | `ReaderGetEpIteratorWithTimeStamp` | 1386 | Initialise l'iterateur (`num`, `isPamf`), puis cherche **en descendant** depuis `ep_num-1` le dernier entry point dont le PTS (u32 high + u32 low selon le variant) est `<=` l'horodatage demande, et ecrit `pCur`/`index`. Rend `0x80610507` EP_NOT_FOUND si `ep_num == 0`. |
| `1ABEB9D6` | `EpIteratorGetEp` | 1448 | Depaquette `pIt->pCur` vers `pEp` via `pamfEpUnpack` ou `psmfEpUnpack` (selon `pIt->isPamf`) et rend toujours `CELL_OK`. Sans le depaquetage, un jeu lit un `CellPamfEp` de taille/ordre faux -- c'est le cas « reussite silencieuse » que le refus evite. |
| `50B83205` | `EpIteratorMove` | 1468 | Borne `steps` a `[0, num-1]`, met a jour `pIt->index` et deplace `pCur` de `steps`, puis depaquette vers `pEp` si non nul. **Rend `steps` effectivement applique**, pas un code d'erreur. |

### 4.2 Les 8 reels : la reference confirme le contrat

`GetHeaderSize` :671 (delegue, ecrit `header_size`) ; `ReaderInitialize` :730 (zero la
structure, ecrit les 5 pointeurs et l'index) ; `ReaderSetStreamWithIndex` :878 ;
`ReaderGetNumberOfStreams` :832 (`return currentGroup->stream_num`) ;
`ReaderGetStreamTypeAndChannel` :1065 (2 octets via `pamfStreamToTypeChannel`) ;
`StreamTypeToEsFilterId` :1031 (16 octets, `filterIdMajor/Minor` + `supplementalInfo1/2`) ;
`ReaderGetPresentationEndTime` :796 ; `ReaderGetStreamInfo` :1108-1348 (un `case` par
type, ecriture champ par champ sans memset).

### 4.3 Hors perimetre : 7 corps reels dans la reference

`GetHeaderSize2` :678 (taille minimale avec `MINIMUM_HEADER`), `Verify` :721 (delegue a
`pamfVerify`), `ReaderGetNumberOfSpecificStreams` :841 (compte les flux d'un type),
`ReaderSetStreamWithTypeAndChannel` :903 (reproduit trois bugs LLE : `streams[i*0x10]`,
`currentStream` sur le premier, code d'erreur ecrit dans l'index),
`ReaderGetEsFilterId` :1083 (recopie `stream_id`/`private_stream_id` du flux courant),
`ReaderGetEpWithTimeStamp` :1511 et `ReaderGetEpWithIndex` :1586 (variantes `CellPamfEpUnk`
avec `nextRpnOffset`, egalement « broken on LLE » selon le commentaire de la reference).

---

## 5. Reponse directe

1. **Combien d'imports PAMF/PSMF reels au total ?** 18 NIDs distincts pour le perimetre
   qui compte (8 EBOOT lego + 16 `libsail.sprx`, 6 communs), et 8 seulement si on se
   limite aux 4 jeux de `console-map.json`. Zero import `cellPsmf` : ce module n'existe
   ni sur la console ni dans RPCS3.
2. **Combien couverts reellement ?** 8 sur 18 (44 %), et 8 sur 8 (100 %) des imports des
   4 jeux. Les 8 sont des corps reels : aucun `CELL_OK` de complaisance, et les 10 autres
   du perimetre rendent `CELL_ENOSYS` en journalisant leur nom, pas `r3 = 0`.
3. **Combien en refus ?** 10 dans le perimetre, 17 dans le fichier (les 7 autres sont des
   NIDs du module que personne n'importe chez nous). Un seul refus est *partiel* a
   l'interieur d'un corps reel : `ReaderInitialize` avec `attribute & 1` (VERIFY_ON,
   ligne 145).
4. **« 8/18 » designe-t-il les NIDs du module ou les imports des jeux ?** Ni l'un ni
   l'autre. Les NIDs du module sont **25**. Les imports des jeux sont **8**. Le 18 est
   l'**union perimetre** EBOOT + `libsail.sprx` definie dans
   `docs/conformite/scan/pamf-impl.md` §1.2, et c'est le bon denominateur pour un titre
   qui passe par libsail. En revanche « 7 refus nommes » est faux : c'est 10 dans ce
   perimetre, et le commentaire `cellPamf.cpp:396-399` qui parle encore de GetStreamInfo
   comme non implemente est obsolete et devrait etre corrige.

### Ce qui manque concretement pour libsail

Un seul bloc : la **table des entry points**. `GetNumberOfEp` + les 4 fonctions d'iterateur
(`GetEpIteratorWithIndex`, `GetEpIteratorWithTimeStamp`, `EpIteratorGetEp`,
`EpIteratorMove`) demandent `ep_offset`/`ep_num` du `PamfStreamHeader` et les deux
`*EpUnpack` ; `SetStreamWithTypeAndIndex` demande le parcours par type deja present dans
`stream_type_and_channel` (lignes 204-223). Les 5 autres (`GetStreamOffsetAndSize`,
`GetPresentationStartTime`, `GetStreamIndex`, `GetMuxRateBound`, `GetNumberOfEp` hors
iterateur) sont des accesseurs d'une a cinq lignes sur des champs que le reader stocke
deja.
