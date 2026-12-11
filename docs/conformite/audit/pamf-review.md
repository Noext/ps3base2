# Revue : cellPamf -- GetStreamInfo, la table de flux et EsFilterId

Role auditeur : **aucun fichier de l'arbre modifie**. Le sujet est la branche
`hle-conformite`, worktree `.agents/worktrees/hle-conformite`, `HEAD` =
`0e6b970e` :

| commit | sujet |
|---|---|
| `30878bc4` | GetHeaderSize, la sonde du conteneur |
| `6cb60332` | ReaderInitialize, le tableau de flux, les 18 NIDs |
| `1e4bd0b1` | GetStreamInfo ecrit (pas encore de test) |
| `0e6b970e` | tests GetStreamInfo, 28 checks |

> Note de perimetre : `runtime/src/hle/cellPamf.cpp` et
> `tests/pamf_handlers.cpp` n'existent **que** sur cette branche ; le checkout
> principal ne les a pas. Les numeros de ligne sont ceux du worktree.

Reference : `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/cellPamf.cpp` et
`cellPamf.h`. Fiche : `docs/conformite/scan/pamf-impl.md` 2.1-2.6 et 4.6.

Methode : les offsets ont ete **recalcules champ par champ** depuis
`cellPamf.h:158-595` (toutes les structures PAMF sont `align 1`, donc aucune
bourre), puis confrontes a la fiche et au code. Le header est l'autorite
(AGENTS.md : "ne jamais retranscrire une structure de memoire"). Aucun build ni
lancement n'a ete fait : les verdicts sont statiques, et la consequence de la
ligne 10 se deduit de la valeur de l'octet lu, pas d'une execution.

## Tableau

| # | Point | Verdict | Ligne | Correctif minimal |
|---|-------|---------|-------|-------------------|
| 1 | `CellPamfReader` : headerSize 0x00, dataSize 0x08, attribute 0x10, isPsmf 0x14, version 0x16, GPI 0x18, GI 0x1C, SI 0x20, pointeurs 0x24-0x37 | VERIFIE | `cellPamf.cpp:99-111` | Aucun : conforme a `cellPamf.h:558-595` (128 octets, `CHECK_SIZE`). |
| 2 | `memset` des 128 octets, `reserved[18]` a 0x38 zero | VERIFIE | `138`, `98` | Aucun : `sizeof(CellPamfReader)` = 128, `pgw::fill(self,0,0x80)` = reference `:736`. |
| 3 | `PamfSequenceInfo::grouping_period_num` = seq+0x1F | **FAUX** | `113`, `152` | La constante vaut **0x21**. Recalcul : 4+2+2+4+2+4+4+4+4+1 = 0x1F (`cellPamf.h:394-416`). Mettre 0x1F. |
| 4 | `PamfSequenceInfo::grouping_periods` = seq+0x20 | **FAUX** | `114`, `157` | La constante vaut **0x22**. Mettre 0x20 (fiche 4.2 l.279-280). |
| 5 | `end_pts_low` lu par GetPresentationEndTime = seq+0x0E | **FAUX** | `90`, `267` | Le code lit seq+**0x10** (0x60 absolu) : il prend les 2 derniers octets de `end_pts_low` + les 2 premiers de `mux_rate_bound`. `end_pts_high` est un `u16` a 0x0C, pas un `u32` : d'ou le decalage de +2 de tout ce qui suit dans le commentaire 88-91. Mettre 0x0E. |
| 6 | `PamfGroupingPeriod` : group_num 0x11, groups 0x12 | VERIFIE | `115-116` | Aucun : `cellPamf.h:377-392`, `CHECK_SIZE_ALIGN(0x12 + sizeof(PamfGroup))`. |
| 7 | `PamfGroup` : stream_num 0x05, streams 0x06 | VERIFIE | `117-118` | Aucun : `cellPamf.h:365-375`. |
| 8 | `PamfStreamHeader` 48 octets, coding 0x00, stream_id 0x04, private 0x05, data 0x10 | VERIFIE | `119-122`, `175`, `289` | Aucun : `cellPamf.h:284-363`, `data` est l'union a +0x10. |
| 9 | Pointeurs du reader : period = pAddr+0x70, group = pAddr+0x82, stream = pAddr+0x88 | **FAUX** | `157`, `160`, `175` | Le code pose +0x72, +0x84, +0x8A (fiche 4.1 l.251-253). Correction en cascade des lignes 3-4 ; le +0x88 vient ensuite tout seul. |
| 10 | `ReaderInitialize` reussit sur un fichier PAMF valide | **FAUX** | `152-155` | `ptr(addr+0x50)[0x21]` lit l'octet absolu **0x71**, c'est-a-dire le 2e octet de `period.size` (0x70-0x73, gros-boutiste). Pour tout en-tete reel (`period.size` < 0x10000) cet octet vaut 0 -> `INVALID_PAMF` systematique. Meme corrige, un fichier a `period.size >= 0x10000` ferait lire `group_num` a 0x83 et `stream_num` a 0x89 (= `streams[0].reserved[1]`), donc "0 flux". |
| 11 | GetStreamInfo : echec de la table type/canal -> INVALID_PAMF | VERIFIE | `286-287` | Aucun : reference `:1120-1131`. |
| 12 | Garde AVC `size < 0x20` -> INVALID_ARG | VERIFIE | `293` | Aucun (`:1139-1143`). |
| 13 | Offsets de sortie de `CellPamfAvcInfo` 0x00..0x1F | VERIFIE | `296-323` | Aucun : profile 0, level 1, frameMbs 2, vsi 3, frameRate 4, aspect 5, sarW 6, sarH 8, hSize 0x0A, vSize 0x0C, 4 crops 0x0E..0x14, x14 0x16, couleurs 0x18-0x1A, x18 0x1B-0x1E, bitrate 0x1F (`cellPamf.h:201-229`). |
| 14 | AVC : `frameMbsOnly = x2>>7`, `vsi = (x2>>6)&1`, `frameRateInfo = (x2&0xf)-1` | VERIFIE | `298-301` | Aucun : x2 est bien `data[2]` ; le -1 est celui de la reference, y compris le 0xFF quand `x2&0xf == 0`. |
| 15 | AVC : SAR ecrit seulement si `aspectRatioIdc == 0xff`, sinon 0 | VERIFIE | `303-305` | Aucun (`:1163-1172`). |
| 16 | AVC : `horizontalSize`/`verticalSize` = octet x16, lus a `data[9]` et `data[11]` | **FAUX** (source) | `306-307` | Le code lit `data[8]` et `data[9]` : `data[8]` est `reserved1`, `data[9]` est horizontalSize. Lire `d[9]` et `d[11]` (`cellPamf.h:308-313`, fiche 4.3 l.318-319). Le calcul x16 est juste, la source ne l'est pas. |
| 17 | AVC : les 4 `frameCrop*Offset` a `data[0x0C]`, `[0x0E]`, `[0x10]`, `[0x12]` | **FAUX** (source) | `308-311` | Le code lit +10, +12, +14, +16 = `data[0x0A]` (reserved2) puis les trois premiers crops : tout est decale de 2. Lire `data[0x0C..0x12]`. |
| 18 | AVC : `x14`, primaires, transfert, matrice a `data[0x14..0x17]` | **FAUX** (source) | `312-317` | Le code lit `data[0x0E..0x11]` (les deux derniers crops). Lire `d[20..23]`. |
| 19 | AVC : `x18`, `maxMeanBitrate` a `data[0x18]`/`data[0x19]` | **FAUX** (source) | `318-323` | Le code lit `data[0x12]`/`data[0x13]` (cropBottom/...). Lire `d[24]`/`d[25]`. |
| 20 | Garde M2V `size < 0x18` | VERIFIE | `327` | Aucun (`:1179-1183`). |
| 21 | M2V : profil `0x44 -> 3`, `0x48 -> 1`, sinon `CELL_PAMF_M2V_UNKNOWN` | VERIFIE | `330` | Aucun : la constante vaut bien 255 (`cellPamf.h:94-97`), le litteral 0xFF est exact. |
| 22 | M2V : progressive `x2>>7`, vsi `(x2>>6)&1`, `frameRate = x2&0xf` **sans** -1 | VERIFIE | `331-334` | Aucun (`:1191-1195`) : le contraste avec l'AVC est reproduit. |
| 23 | M2V : offsets de sortie 0x00..0x16, trou 0x05 non ecrit | VERIFIE | `330-348` | Aucun : la structure fait 0x18, `aspectRatioIdc` u8 en 0x04 puis `sarWidth` aligne en 0x06 ; 0x05 est une bourre, non ecrite par la reference. |
| 24 | M2V : hSize/vSize/hSizeValue/vSizeValue/x14/couleurs lus a `data[9]/[11]/[12]/[14]/[20..23]` | **FAUX** (source) | `339-348` | Le code lit `data[8]/[9]/[0x0A]/[0x0C]/[0x0E..0x11]` : meme schema de reservation oubliee que l'AVC (`cellPamf.h:330-355`). Decale de 1 puis 2. |
| 25 | Audio : garde 8, `samplingFrequency = freq & 0xf` (code, pas Hz) | VERIFIE | `354-355` | Aucun pour la valeur : `read32(stream+0x10) & 0xf` ne depend que de `data[3]`, qui est `freq` (`cellPamf.h:355-361`). |
| 26 | Audio : `numberOfChannels = channels & 0xf` | **FAUX** | `356` | Le code lit `data[4]`, c'est-a-dire `bps` (LPCM) ou 0. `channels` est `data[2]`. Lire `d[2] & 0x0f`. Consequence : 0 canal en ATRAC3+/AC3, 1 ou 3 en LPCM. |
| 27 | LPCM : `bitsPerSample = bps >> 6` | **FAUX** | `357` | Le code lit `read16(stream+0x10+6) >> 6`, hors de la structure audio (les 5 octets utiles sont 0-4) : il lit deux octets de bourre et rend 0. Lire `data[4] >> 6` et ecrire un seul u16 a 0x06 (`:1283`). |
| 28 | USER_DATA (5) et PSMF_USER_DATA (9) -> INVALID_ARG, sans structure | VERIFIE | `360-362` | Aucun pour le code de retour (`:1305-1310`) ; la reference logue, ici c'est silencieux (cosmetique). |
| 29 | PSMF_AVC (6) : deux u16 = `horizontalSize * 0x10`, `verticalSize * 0x10` | **FAUX** | `365-366` | Le code copie `read16(data)` et `read16(data+2)` : il ne multiplie pas par 16 et lit deux octets par champ. Ecrire `d[0]*16` et `d[1]*16` (`:1319-1324`, `PsmfStreamHeader::video`). |
| 30 | PSMF audio (7/8) : `channelConfiguration` puis `samplingFrequency & 0xf` | **FAUX** | `371-372` | Le code ecrit `data[0]` et `data[1]` ; la reference ecrit `data[2]` et `data[3]&0xf` (`:1331-1336`, `PsmfStreamHeader::audio`). |
| 31 | `default` -> INVALID_PAMF | **FAUX** | `369-373` | Le `default` couvre le type 7 mais accepte **tout** type non traite : il ecrit 2 octets et rend CELL_OK. La reference rend INVALID_PAMF (`:1351-1356`). Ecrire `case 7: case 8:` puis `default: return INVALID_ARG/PAMF`. |
| 32 | Ecriture champ par champ, sans memset de `pInfo` ; bourres preservees (M2V 0x05/0x17, audio 0x05-0x07, LPCM 0x05) | VERIFIE | `296-357` | Aucun : aucun octet hors structure n'est touche et aucun champ de la reference ne manque **dans GetStreamInfo**. |
| 33 | Les ecritures passent par `vm::ptr(...)[i] =` | RISQUE | `234-235`, `246-251`, `296-323`, `330-348`, `355-357`, `371-372` | Contourne `rsv::store_range` : write-watch, codewatch et guards ne voient pas l'ecriture. C'est le seul fichier HLE dans ce cas (les autres utilisent `pgw::write8`/`vm::write8`, 10 occurrences). Passer par `vm::write8`/`pgw::write8`. |
| 34 | EsFilterId : ids construits `0xe0\|ch` (AVC/M2V), `0xbd`+`ch`, `0xbd`+`0x40\|ch`, `0x30\|ch`, `0x20\|ch` | VERIFIE (valeurs) | `246-251` | Aucun sur les valeurs (`:104-190`). |
| 35 | EsFilterId : `filterIdMajor`/`filterIdMinor` ecrits en be32 a 0x00/0x04 | **FAUX** | `246-251` | Le code ecrit des **octets** a 0x08/0x09, c'est-a-dire dans `supplementalInfo1` ; major et minor restent a 0. Ecrire `vm::write32(out+0x00, stream_id)` et `vm::write32(out+0x04, private_id)` (`cellPamf.h:192-199`, fiche 4.5). |
| 36 | EsFilterId : `supplementalInfo1 = (type == AVC)`, `supplementalInfo2 = 0` | **FAUX** | `244-251` | Le `fill(out,0,16)` laisse supp1 a 0 pour l'AVC, alors que la reference l'ecrit a 1 (`:1046`). Ecrire `write32(out+0x08, type==0)` et `write32(out+0x0C, 0)`. |
| 37 | EsFilterId : types 6-9 (PSMF) mappes comme la reference | **FAUX** | `252` | La reference mappe 6 -> `0xe0\|ch`, 7 -> `0xbd`/`ch`, 8 -> `0xbd`/`0x10\|ch`, 9 -> `0xbd`/`0x20\|ch` (`:140-175`) ; ici `INVALID_ARG`. A ajouter, ou alors assumer le refus et le documenter. |
| 38 | EsFilterId : `pEsFilterId` nul -> INVALID_ARG | VERIFIE | `243` | Aucun (`:1035-1038`). |
| 39 | GetHeaderSize : magie, version, tailles x0x800, header_size==0, somme, `fileSize==0`, `pSize` nul | VERIFIE | `52-77` | Aucun (`:68-96`, `:671-676`) ; `pSize` nul valide, comme la reference. |
| 40 | GetHeaderSize : `pSize` non nul mais non mappe -> CELL_OK sans ecriture ni log | RISQUE | `74` | Le titre croit sa taille ecrite. Rendre `INVALID_ARG` ou loguer le refus. |
| 41 | `ReaderInitialize` : `attribute & 1` execute `pamfVerify` et reussit sur un fichier valide | DIVERGENCE (refus nomme) | `140-145` | La reference verifie puis continue (`:740-746`) ; ici `INVALID_PAMF` systematique. Ce n'est pas un faux succes (c'est logue), mais c'est le chemin que la fiche 3.4 declare le plus probable (`attribute = 1`), donc le module reste inutilisable en pratique tant que `pamfVerify` manque. |
| 42 | GetNumberOfStreams avec `currentGroup == 0` | DIVERGENCE | `194-197` | La reference dereference (`:832-838`) et fauterait ; ici 0. C'est le seul u8 possible, mais cela ressemble a "0 flux" : a documenter comme tel. |
| 43 | SetStreamWithIndex avec `currentGroup == 0` | DIVERGENCE | `183-184` | La reference dereference ; ici `INVALID_PAMF` (plus sur, mais different du contrat). |
| 44 | Table `0xff` (PSMF) : `(stream_id & 0xf0) == 0xe0`, private != 0, `0x10`/`0x20` -> LPCM(8) | **FAUX** | `212-218` | Le code teste `stream_id == 0xe0` exactement (0xe1..0xef refuses), ignore la condition `private_stream_id != 0`, et mappe `0x10` et `0x20` sur 7 au lieu de 8 (`:262-284`). Inatteignable dans un PAMF valide (`isPsmf` toujours faux) mais la table est une fonction publique. |
| 45 | Tests : 28 checks (1 alloc, 9 GetHeaderSize, 11 reader, 7 GetStreamInfo) | VERIFIE (compte) | `tests/pamf_handlers.cpp:34-193` | Aucun : 28 `CHECK` au comptage, coherent avec le message de `0e6b970e`. |
| 46 | Le fixture construit l'en-tete selon la **fiche** : period 0x70, group 0x82, stream 0x88, end_pts_low +0x0E, grouping_period_num +0x1F | **FAUX** | `tests:123-133` | Le test ecrit period a 0x72, group a 0x84, stream a 0x8A, `end_pts_low` a +0x10 et `grouping_period_num` a +0x21 : il fige les offsets du code. Reconstruire l'en-tete d'apres `cellPamf.h:394-435` ; les lignes 3, 4, 5, 9 et 10 tomberont alors. |
| 47 | Test AVC : `d[8] = 80`, `d[9] = 45` -> 1280 x 720 | **FAUX** | `tests:171-181` | `d[8]` est `reserved1`, `d[9]` est `horizontalSize`, `d[11]` est `verticalSize`. Ecrire `d[9]=80`, `d[11]=45` ; le handler actuel rendrait 640 x 720 et le test echouerait, ce qui est le but. |
| 48 | Tests de StreamTypeToEsFilterId | MANQUE | aucune ligne | Aucun des 28 checks n'appelle cette fonction : le layout faux (points 35-36) et les types 6-9 (37) ne sont pas couverts. |
| 49 | Tests de M2V, des trois structures audio, de USER_DATA, des gardes 0x18/8/4/2, de SetStreamWithIndex hors bornes | MANQUE | aucune ligne | 7 checks GetStreamInfo : AVC seulement, plus la garde 0x10. Les branches 1-4, 5-9 et toutes les gardes sauf 0x20 sont non exercees. |
| 50 | Les 28 checks prouvent-ils la regle ? | **FAUX** | `tests:66-189` | Ils prouvent que le code fait ce que le code fait : les trois fixtures decisives (offsets seq, base des flux, `d[8]/d[9]`) encodent les erreurs. Un vert ici ne dit rien sur la conformite au header. |

## Ce qui casse, par ordre

1. **Le decalage de +2 sur `PamfSequenceInfo`.** `end_pts_high` a ete lu comme
   un `u32` au lieu d'un `u16` (`cellPamf.cpp:88-91`), et tout ce qui suit est
   decale de 2 : `grouping_period_num` (0x21 au lieu de 0x1F), `periods`
   (0x22 au lieu de 0x20), `currentGroupingPeriod` (0x72 au lieu de 0x70),
   `currentGroup` (0x84 au lieu de 0x82), `currentStream` (0x8A au lieu de
   0x88), `end_pts_low` (0x10 au lieu de 0x0E). Consequence mesurable sans
   executer : `ReaderInitialize` lit l'octet 0x71 (2e octet de `period.size`)
   comme `grouping_period_num`, trouve 0 pour tout en-tete reel et rend
   `INVALID_PAMF`. La fiche 4.1 et 4.2 est juste ; c'est le commentaire du code
   qui ne l'est pas.
2. **Les sources AVC/M2V ignorent les deux octets de reservation.**
   `data[8]` et `data[0x0A]` sont `reserved1`/`reserved2`
   (`cellPamf.h:312-313`, `:338-339`). Les tailles, les crops et les champs de
   couleur sont donc lus dans les octets precedents, en cascade. La sortie est
   aux bons offsets, les valeurs sont fausses : c'est exactement le mode
   d'echec que AGENTS.md decrit (un resultat silencieusement faux).
3. **`CellCodecEsFilterId` ecrit a 0x08/0x09.** Un titre lit `filterIdMajor`
   a 0x00 et trouve 0, et `supplementalInfo1` vaut 0 au lieu de 1 pour l'AVC.
   Les valeurs d'id (0xE0|ch, 0xBD, 0x40|ch...) sont justes, placees au mauvais
   endroit.
4. **Audio : canal et profondeur lus dans `bps`.** `numberOfChannels` lit
   `data[4]` et `bitsPerSample` lit `data[6..7]` : le premier rend 0 ou 1/3, le
   second rend 0. Un decodeur audio configure sur ces valeurs ne peut pas
   fonctionner.
5. **`GetPresentationEndTime` rend une duree fausse** : `lower` melange
   `end_pts_low` et `mux_rate_bound`. Meme cause que le point 1.

## Ce qui est deja juste

- `CellPamfReader` : les 13 offsets, la taille 0x80, le memset et les cinq
  pointeurs (une fois les bases corrigees) sont conformes au header.
- `PamfGroupingPeriod`, `PamfGroup`, `PamfStreamHeader` : offsets et taille 48
  exacts.
- `GetHeaderSize` : les quatre refus et les deux cas limites (`fileSize == 0`,
  `pSize` nul) sont la reference.
- `GetStreamInfo` : les offsets de **sortie** des trois structures et les
  calculs (`x2>>7`, `(x2&0xf)-1` cote AVC et `x2&0xf` cote M2V, x16, SAR
  conditionnel, `freq&0xf` en code) sont exacts ; l'ecriture est bien champ par
  champ, sans memset, et les bourres sont preservees.
- Les gardes de taille AVC 0x20, M2V 0x18, audio 8, PSMF 4/2 et le refus
  USER_DATA sont ceux de la reference.

## Ordre de correction

1. `0x21 -> 0x1F`, `0x22 -> 0x20`, puis `end_pts_low 0x10 -> 0x0E` : quatre
   constantes, et les points 9, 10, 5 tombent ensemble.
2. AVC/M2V : `data[9]/[11]`, crops `[0x0C..0x12]`, `x14..matrix [0x14..0x17]`,
   `x18/bitrate [0x18]/[0x19]`.
3. Audio : `channels = data[2]`, `bps = data[4] >> 6`.
4. EsFilterId : deux `write32` a 0x00/0x04, `supp1 = (type==0)`, `supp2 = 0`,
   et les types 6-9.
5. PSMF : `*0x10`, et les champs audio `data[2]/data[3]` ; `default` ->
   INVALID_PAMF.
6. `vm::ptr()[i] =` -> `vm::write8`.
7. Enfin les tests : reconstruire l'en-tete et le flux AVC d'apres le header,
   puis ajouter EsFilterId, M2V, audio et les gardes. Tant que le fixture est
   ecrit aux offsets du code, `28 checks 0 echec` ne prouve rien.
