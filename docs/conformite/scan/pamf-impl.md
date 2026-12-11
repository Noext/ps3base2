# cellPamf -- contrat d'implementation (lecture RPCS3, clean room)

Portee : les 8 fonctions `cellPamf` importees par `lego`, replacees dans le module
complet (25 exports) et dans le duo avec `cellDmux`. Aucun code recopie : les
constantes, tailles et offsets sont des faits d'interface, le corps est decrit.

Lecture seule, aucun build, aucun lancement. Tous les chemins RPCS3 sont relatifs a
`/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/`.

## Antecedents (ce qui est deja etabli, et ou)

| antecedent | ce qu'il etablit | s'applique ici ? |
|---|---|---|
| `cellPamf.h:7-18` | les 8 codes `CELL_PAMF_*` et leurs valeurs | oui -- l'interface d'erreur, pas une recopie de code |
| `cellPamf.h:284-468` | la disposition *packed* de l'en-tete PAMF (align 1, `be_t<T,1>`) | oui -- les offsets de la section 4 en decoulent |
| `cellPamf.h:558-597` | `CellPamfReader` fait exactement **128 octets** (`CHECK_SIZE`) | oui -- c'est l'objet que le jeu alloue |
| `cellPamf.cpp:31-96` | verification magie/version, puis `header_size+data_size == fileSize` | oui -- specification de `GetHeaderSize` |
| `cellPamf.cpp:214-296` | table `(coding_type, stream_id, private_stream_id) -> (type, canal)` | oui -- c'est le coeur de `GetStreamTypeAndChannel` |
| `cellPamf.cpp:331-667` | les controles de `pamfVerify`, avec leurs bugs assumes | oui -- comportement a reproduire, pas a corriger |
| `cellPamf.cpp:730-772` | `ReaderInitialize` : memset 128, pointeurs, `-1` sur les trois index, selection du flux 0 | oui -- l'etat initial exact |
| `cellPamf.cpp:1108-1348` | `GetStreamInfo` : une branche par type, `size` compare a `sizeof` | oui -- les structures de sortie |
| `scan/media.json` | etat `implemented` des 25, resume d'une phrase par fonction | oui -- **non repete ici** |
| `lv2/sys_prx.cpp:102` | `libpamf.sprx` flag **1** : le module est HLE, personne ne le charge | oui -- il faut l'ecrire, il n'existe pas de LLE de secours |
| `lv2/sys_prx.cpp:108` | `libsail.sprx` flag **0** : LLE | oui -- voir la section 2.3 et la vigilance 5 |
| `cellDmuxPamf.h:299-317` | `PACK_SIZE = 0x800` et les start codes PS | oui -- le demux n'est pas dans cellPamf |

Trou dans les antecedents : **aucune trace d'execution de lego dans cette arborescence**
(pas de `gowa.log`, pas d'EBOOT leve). L'ordre d'appel de la section 3 est donc deduit
des preconditions de l'API, pas observe. C'est signale comme tel.

---

## 1. Les 8 imports de lego

Extraits de `docs/conformite/data/console-map.json`, entree `games.lego.rows` filtree sur
`module == "cellPamf"` (8 lignes, toutes `ours: absent`) :

| # | fonction | args (ordre de slot, `r3` = 0) | sorties | erreurs | reel / stub |
|---|---|---|---|---|---|
| 1 | `cellPamfGetHeaderSize` `CA8181C1` | `pAddr`, `fileSize` u64, `pSize` | `*pSize = header_size*0x800` (u64) ; rend s32 | `UNKNOWN_TYPE`, `UNSUPPORTED_VERSION`, `INVALID_PAMF` | **reel** (`cellPamf.cpp:671-676`, delegue a `:68-96`) |
| 2 | `cellPamfReaderInitialize` `B8436EE5` | `pSelf`, `pAddr`, `fileSize` u64, `attribute` | 128 octets de `pSelf` (4.1) ; rend s32 | `UNKNOWN_TYPE`, `UNSUPPORTED_VERSION`, `INVALID_PAMF` | **reel** (`:730-772`) |
| 3 | `cellPamfReaderGetNumberOfStreams` `37F723F7` | `pSelf` | rien ; rend **u8** dans r3 (pas un code) | aucune | **reel** (`:832-838`) |
| 4 | `cellPamfReaderSetStreamWithIndex` `461534B4` | `pSelf`, `streamIndex` u8 | `currentStreamIndex` + `pamf.currentStream` ; rend s32 | `INVALID_ARG` | **reel** (`:878-901`) |
| 5 | `cellPamfReaderGetStreamTypeAndChannel` `9AB20793` | `pSelf`, `pType`, `pCh` | 1 u8 + 1 u8 ; rend s32 | `STREAM_NOT_FOUND` | **reel** (`:1065-1081`) |
| 6 | `cellPamfStreamTypeToEsFilterId` `01067E22` | `type` u8, `ch` u8, `pEsFilterId` | `CellCodecEsFilterId` 16 octets (4.5) ; rend s32 | `INVALID_ARG` | **reel** (`:1031-1054`) |
| 7 | `cellPamfReaderGetStreamInfo` `67FD273B` | `pSelf`, `pInfo`, `size` u32 | `CellPamfAvcInfo` 0x20 / `M2vInfo` 0x18 / 8 octets audio (4.6) ; rend s32 | `INVALID_ARG`, `INVALID_PAMF` | **reel** (`:1108-1348`) |
| 8 | `cellPamfReaderGetPresentationEndTime` `F61609D6` | `pSelf`, `pTimeStamp` | `CellCodecTimeStamp` 8 octets ; rend s32, **toujours `CELL_OK`** | aucune | **reel** (`:796-816`) |

Aucun stub : les 25 exports de `cellPamf.cpp:1638-1662` ont un corps. Le mot `partial`
de `media.json` vise les 25 dans leur ensemble ; les 8 ci-dessus sont complets.

### 1.1 Le piege d'arité

`a32(ctx, n) = gpr[3+n]` : un `u64` occupe **un** GPR de 64 bits, pas deux. Donc :

- `GetHeaderSize` : `pAddr`=r3, `fileSize`=r4, `pSize`=r5 ;
- `ReaderInitialize` : `pSelf`=r3, `pAddr`=r4, `fileSize`=r5, `attribute`=r6 ;
- les 6 autres tiennent en r3-r5.

Lire `attribute` en r7 parce qu'on a « compte deux slots pour un u64 » donnerait 0 (ou la
moitie haute du pointeur) et `attribute & 2` changerait silencieusement le contrat.

### 1.2 Le perimetre reel n'est pas 8 mais 18

Mesure, pas deduction. `libpamf.sprx` n'existe pas dans `/root/Dev/ps3/moteur/ps3base2/fw/4.91/`
(47 PRX dechiffres, aucun pamf) : le module est HLE pur. Mais `libsail.prx`, qui est **LLE**,
importe **16** fonctions `cellPamf` :

```
python3 tools/inventory.py /root/Dev/ps3/moteur/ps3base2/fw/4.91/libsail.prx \
        /root/Dev/ps3/moteur/ps3base2/ref/nid_db.json /tmp/libsail.json
# libsail.prx: 203400 bytes ... imports: 12 modules, 90 functions (83 named)
#   cellPamf  16 f
```

| ensemble | NIDs | fonctions |
|---|---|---|
| lego seulement | 2 | `GetHeaderSize`, `ReaderGetNumberOfStreams` |
| libsail seulement | 10 | `GetStreamOffsetAndSize`, `ReaderGetPresentationStartTime`, `ReaderGetStreamIndex`, `ReaderGetMuxRateBound`, `ReaderGetNumberOfEp`, `ReaderSetStreamWithTypeAndIndex`, `ReaderGetEpIteratorWithIndex`, `ReaderGetEpIteratorWithTimeStamp`, `EpIteratorGetEp`, `EpIteratorMove` |
| les deux | 6 | `ReaderInitialize`, `ReaderSetStreamWithIndex`, `ReaderGetStreamTypeAndChannel`, `ReaderGetStreamInfo`, `StreamTypeToEsFilterId`, `ReaderGetPresentationEndTime` |
| **ni l'un ni l'autre** | 7 | `Verify`, `GetHeaderSize2`, `ReaderGetNumberOfSpecificStreams`, `ReaderSetStreamWithTypeAndChannel`, `ReaderGetEsFilterId`, `ReaderGetEpWithTimeStamp`, `ReaderGetEpWithIndex` |

Consequence : livrer les 8 laisse **10 imports de libsail** repondre par le chemin
« unimplemented » du runtime (`ppu_runtime.cpp:941-947`, qui ecrit `r3 = 0`). Le minimum
defendable est donc l'union, 18 NIDs ; les 7 derniers peuvent rester explicites (erreur
nommee), mais pas silencieux.

---

## 2. Ce que la reference fait vraiment

### 2.1 `cellPamfGetHeaderSize` -- la sonde

`cellPamf.cpp:671` appelle `cellPamfGetStreamOffsetAndSize(pAddr, fileSize, pSize, null)`,
qui appelle `pamfGetHeaderAndDataSize` (`:68-96`) :

1. verifie `magic == "PAMF"` -> sinon `UNKNOWN_TYPE` (`0x80610504`) ;
2. verifie `version == "0040" | "0041"` -> sinon `UNSUPPORTED_VERSION` (`0x80610505`) ;
3. `header_size = header_size * 0x800`, `data_size = data_size * 0x800` ;
4. refuse `header_size == 0`, et refuse `header_size + data_size != fileSize` **si**
   `fileSize != 0` -> `INVALID_PAMF` (`0x80610502`) ;
5. ecrit `*pSize = header_size` si `pSize` non nul.

Ce qu'il **ne** fait pas : aucune lecture du tableau de flux, aucun acces au-dela de
`0x54`. Un tampon de 0x800 octets suffit. `pSize` nul est legal (pas de `INVALID_ARG`).
`fileSize == 0` desactive le controle de somme : c'est la forme utilisee quand le jeu lit
le premier secteur avant de connaitre la taille du fichier.

Le nom de `cellPamfGetStreamOffsetAndSize` (`:714`) est trompeur : elle rend
`(header_size, data_size)`, c'est-a-dire la **plage du bloc de donnees**, pas celle d'un
flux. Utile a libsail pour trouver ou commence la partie PS.

### 2.2 `cellPamfReaderInitialize` -- l'etat

`cellPamf.cpp:730-772` :

1. `memset(pSelf, 0, 128)` ;
2. `attribute` recopie dans `pSelf->attribute` ;
3. si `attribute & 1` (`CELL_PAMF_ATTRIBUTE_VERIFY_ON`), `pamfVerify` complet ;
4. `pSelf->pamf.header = pAddr`, `pSelf->pamf.sequenceInfo = pAddr + 0x50` ;
5. `currentGroupingPeriodIndex = currentGroupIndex = currentStreamIndex = -1` (u32, donc
   `0xFFFFFFFF`) ;
6. si `seq_info.grouping_period_num == 0` -> `INVALID_PAMF` et l'etat reste a moitie pose ;
7. sinon `currentGroupingPeriodIndex = 0`, `currentGroupingPeriod = seq_info + 0x20` ;
8. si `group_num != 0` : `currentGroupIndex = 0`, `currentGroup = period + 0x12`, puis
   **appel interne a `SetStreamWithIndex(pSelf, 0)`** dont le code de retour est ignore.

Point decisif : quand `attribute & 1` est faux, `headerSize` et `dataSize` restent a **0**
(seul `pamfVerify` les ecrit). Un jeu qui saute la verification et lit `headerSize` du
reader obtient 0, exactement comme sur console.

### 2.3 `GetNumberOfStreams`, `SetStreamWithIndex`

`:832` rend `currentGroup->stream_num`, un u8, sans validation : si `Initialize` a echoue
et que le jeu continue, la reference dereference `currentGroup == 0`.

`:878` : `streamIndex >= currentGroup->stream_num` -> `INVALID_ARG` (`0x80610503`) ;
sinon `currentStreamIndex = streamIndex` et
`currentStream = currentGroup->streams + streamIndex`, ou `streams` est a `+0x88` et
chaque entree fait **48 octets** (voir 4.3).

### 2.4 `GetStreamTypeAndChannel`, `StreamTypeToEsFilterId`

`:1065` decode l'entree de flux courante par la table de `:214-296` :

| coding_type | type rendu | canal |
|---|---|---|
| `0x1b` AVC | `0` `CELL_PAMF_STREAM_TYPE_AVC` | `stream_id & 0x0f` |
| `0x02` M2V | `1` M2V | `stream_id & 0x0f` |
| `0xdc` ATRAC3+ | `2` | `private_stream_id & 0x0f` |
| `0x80` PAMF_LPCM | `3` | `private_stream_id & 0x0f` |
| `0x81` AC3 | `4` | `private_stream_id & 0x0f` |
| `0xdd` USER_DATA | `5` | `private_stream_id & 0x0f` |
| `0xff` PSMF | `6/7/8` selon `stream_id`/`private_stream_id` | selon le cas |

Tout le reste -> `STREAM_NOT_FOUND` (`0x80610501`). Les deux pointeurs de sortie sont
optionnels dans la reference (`if (type) *type = ...`).

`:1031` est la reciproque, dans l'autre sens (`type`,`ch` -> ids) : AVC/M2V ->
`stream_id = 0xe0|ch` ; ATRAC3+ -> `0xbd` + `ch` ; LPCM -> `0xbd` + `0x40|ch` ;
AC3 -> `0xbd` + `0x30|ch` ; USER_DATA -> `0xbd` + `0x20|ch`. Elle rend
`INVALID_ARG` si `pEsFilterId` est nul **ou** si le type est inconnu. Sortie
`CellCodecEsFilterId` : section 4.5.

### 2.5 `GetStreamInfo` -- 240 lignes de copie de champs

`:1108`. D'abord `pamfStreamToTypeChannel` sur le flux courant ; echec ->
`INVALID_PAMF`. Puis une branche par type :

| type | garde | structure ecrite |
|---|---|---|
| `0` AVC | `size < 0x20` -> `INVALID_ARG` | `CellPamfAvcInfo` |
| `1` M2V | `size < 0x18` -> `INVALID_ARG` | `CellPamfM2vInfo` |
| `2` ATRAC3+ | `size < 8` | `CellPamfAtrac3plusInfo` |
| `3` LPCM | `size < 8` | `CellPamfLpcmInfo` |
| `4` AC3 | `size < 8` | `CellPamfAc3Info` |
| `5`/`9` USER_DATA | -- | **`INVALID_ARG`** (pas de structure) |
| `6` PSMF_AVC | `size < 4` | 2 x u16 |
| `7`/`8` PSMF audio | `size < 2` | 2 x u8 |

Ecriture **champ par champ** : les octets de remplissage des structures ne sont pas
touches (pas de memset de `pInfo`). Les regles de calcul, qui sont la vraie specification,
sont en 4.6.

### 2.6 `GetPresentationEndTime` -- et le reste

`:796` copie `sequenceInfo->end_pts_high` dans `upper` et `end_pts_low` dans `lower`,
toujours `CELL_OK`, jamais de validation. `GetPresentationStartTime` (`:774`) est son
symetrique avec `start_pts_*` -- non importee par lego, mais importee par libsail.

`cellPamfVerify` (`:721` -> `:331-667`) est un validateur d'une vingtaine d'etapes (tailles, marques
PSMF, coherence des PTS, unicite `(type, canal)`, tables d'EP contigues et triees,
`total_stream_num == stream_num`). Il contient des imprecisions assumees : `end_pts_high`
de la periode de groupement est ignore au profit de `start_pts_high`, et `marks_num` est lu
a `+6` au lieu de `+4`. Reproduire ces imprecisions est le contrat, pas une option.

---

## 3. Ce qu'un jeu attend au boot (deduit, non observe)

`cellPamf` ne fait **aucune entree/sortie** : pas de `sys_fs`, pas de callback, pas de
thread, pas d'allocation. Le jeu lit le fichier lui-meme et passe l'adresse de son tampon.
Chaque appel ci-dessous n'est possible que parce que le precedent a rempli son entree, ce
qui fixe l'ordre :

1. `sys_fs_open` + lecture du premier secteur (`0x800`) du `.pamf`.
2. `cellPamfGetHeaderSize(buf, 0, &hdrSize)` : sert de **test d'identite** du fichier --
   `0x80610504` signifie « ce n'est pas un PAMF ». C'est le seul usage coherent d'un import
   de cette fonction par un EBOOT.
3. lecture des `hdrSize` octets d'en-tete dans un tampon qui **reste vivant** tant que le
   reader sert.
4. `cellPamfReaderInitialize(&reader128, buf, fileSize, attribute)` -- en pratique
   `attribute = 1` pour valider le fichier au chargement.
5. `cellPamfReaderGetNumberOfStreams(&reader)` -> n.
6. pour `i` de 0 a n-1 : `SetStreamWithIndex(i)`, `GetStreamTypeAndChannel(&t,&ch)`,
   `StreamTypeToEsFilterId(t, ch, &fid)`, `GetStreamInfo(&reader, &info, sizeof info)`.
   Le jeu filtre sur `t == 20` (VIDEO) / `21` (AUDIO) s'il interroge par categorie, sinon
   sur les types directs 0-4.
7. `cellPamfReaderGetPresentationEndTime(&reader, &ts)` -> duree en 90 kHz. lego importe
   **cette** fonction et pas `GetPresentationStartTime` : le motif est « duree », pas
   « fenetre ».
8. seek a `hdrSize`, puis la partie donnees (multiple de `0x800`, `PACK_SIZE`) part vers le
   lecteur du jeu -- chez lego, via `cellSail` (37 imports) et non via `cellDmux`, qui
   n'est pas importe.

Le meme scenario sur `cellSail` (LLE) explique les 16 imports : `libsail` parcourt les EP
pour le seek, lit `mux_rate_bound`, `GetStreamIndex`, et utilise
`GetStreamOffsetAndSize` pour localiser le debut des donnees.

---

## 4. Structures : champs, offsets, tailles

Tout est **gros-boutiste** et **non aligne** dans l'en-tete PAMF (`be_t<T,1>`), alors que
`CellPamfReader` et les structures de sortie sont alignes naturellement.

### 4.1 `CellPamfReader` -- 0x80 (128) octets, ecrit par `Initialize`

| offset | taille | champ | valeur posee |
|---|---|---|---|
| `0x00` | 8 | `headerSize` | `header_size*0x800`, **seulement si** `attribute & 1` |
| `0x08` | 8 | `dataSize` | `data_size*0x800`, idem |
| `0x10` | 4 | `attribute` | l'argument, tel quel |
| `0x14` | 2 | `isPsmf` | **toujours 0** (voir 4.4) |
| `0x16` | 2 | `version` | 40 ou 41 (u16), pose par la verification |
| `0x18` | 4 | `currentGroupingPeriodIndex` | `0xFFFFFFFF`, puis 0 |
| `0x1C` | 4 | `currentGroupIndex` | `0xFFFFFFFF`, puis 0 |
| `0x20` | 4 | `currentStreamIndex` | `0xFFFFFFFF`, puis l'index du flux 0 |
| `0x24` | 4 | `pamf.header` | `pAddr` |
| `0x28` | 4 | `pamf.sequenceInfo` | `pAddr + 0x50` |
| `0x2C` | 4 | `pamf.currentGroupingPeriod` | `pAddr + 0x70` |
| `0x30` | 4 | `pamf.currentGroup` | `pAddr + 0x82` |
| `0x34` | 4 | `pamf.currentStream` | `pAddr + 0x88` |
| `0x38` | 72 | `reserved[18]` | zero |

### 4.2 En-tete PAMF en memoire (prefixe fixe, avant tout flux)

| offset | taille | champ | note |
|---|---|---|---|
| `0x00` | 4 | `magic` | `"PAMF"` |
| `0x04` | 4 | `version` | `"0040"` ou `"0041"` |
| `0x08` | 4 | `header_size` | en secteurs de `0x800` |
| `0x0C` | 4 | `data_size` | en secteurs de `0x800` |
| `0x10` | 4 | `psmf_marks_offset` | 0 dans les fichiers valides |
| `0x14` | 4 | `psmf_marks_size` | 0 |
| `0x18` | 4 | `unk_offset` | 0 |
| `0x1C` | 4 | `unk_size` | 0 |
| `0x20` | 0x30 | `reserved` | |
| `0x50` | 4 | `seq_info.size` | n'inclut pas lui-meme ; `0x50+4+size <= header_size` |
| `0x54` | 2 | `seq_info.reserved1` | |
| `0x56` | 2 | `seq_info.start_pts_high` | toujours 0 |
| `0x58` | 4 | `seq_info.start_pts_low` | 90 kHz |
| `0x5C` | 2 | `seq_info.end_pts_high` | toujours 0 |
| `0x5E` | 4 | `seq_info.end_pts_low` | 90 kHz, **doit etre > start** |
| `0x62` | 4 | `seq_info.mux_rate_bound` | 50 octets/s, masque `0x003fffff` |
| `0x66` | 4 | `seq_info.std_delay_bound` | 1/90000 s |
| `0x6A` | 4 | `seq_info.total_stream_num` | doit egaler `stream_num` |
| `0x6E` | 1 | `seq_info.reserved2` | |
| `0x6F` | 1 | `seq_info.grouping_period_num` | **doit valoir 1** |
| `0x70` | 4 | `period.size` | |
| `0x74` | 2 | `period.start_pts_high` | |
| `0x76` | 4 | `period.start_pts_low` | doit egaler `start_pts` |
| `0x7A` | 2 | `period.end_pts_high` | ignore par la verification |
| `0x7C` | 4 | `period.end_pts_low` | |
| `0x80` | 1 | `period.reserved` | |
| `0x81` | 1 | `period.group_num` | **doit valoir 1** |
| `0x82` | 4 | `group.size` | |
| `0x86` | 1 | `group.reserved` | |
| `0x87` | 1 | `group.stream_num` | 1 a 255, non nul |
| `0x88` | 48*n | `streams[]` | voir 4.3 |

Taille minimale d'un en-tete utile : `0x88 + 48*n`. Pour un film une piste video + une
piste audio : `0xE8`.

### 4.3 `PamfStreamHeader` -- 48 octets, non aligne

| offset | taille | champ | note |
|---|---|---|---|
| `+0x00` | 1 | `stream_coding_type` | `0x1b`, `0x02`, `0xdc`, `0x80`, `0x81`, `0xdd` |
| `+0x01` | 3 | `reserved` | |
| `+0x04` | 1 | `stream_id` | `0xe0\|ch` ou `0xbd` |
| `+0x05` | 1 | `private_stream_id` | canal pour les flux `0xbd` |
| `+0x06` | 2 | `p_std_buffer` | 1 bit d'echelle, 13 bits de taille |
| `+0x08` | 4 | `ep_offset` | offset absolu depuis `pAddr`, 0 si `ep_num == 0` |
| `+0x0C` | 4 | `ep_num` | nombre d'entry points |
| `+0x10` | 32 | `data` | union specifique, ci-dessous |

Dans l'union (`+0x10` = absolu `0x98` pour le flux 0) :

| type | offset | taille | champ |
|---|---|---|---|
| AVC | `+0x10` | 1 | `profileIdc` (77 Main, 100 High) |
| | `+0x11` | 1 | `levelIdc` (21, 30, 31, 32, 41, 42) |
| | `+0x12` | 1 | `x2` : bit7 `frameMbsOnly`, bit6 `videoSignalInfo`, bits3-0 `frameRate` |
| | `+0x13` | 1 | `aspectRatioIdc` |
| | `+0x14` | 2 | `sarWidth` |
| | `+0x16` | 2 | `sarHeight` |
| | `+0x19` | 1 | `horizontalSize` en unites de 16 |
| | `+0x1B` | 1 | `verticalSize` en unites de 16 |
| | `+0x1C` | 2 | `frameCropLeftOffset` |
| | `+0x1E` | 2 | `frameCropRightOffset` |
| | `+0x20` | 2 | `frameCropTopOffset` |
| | `+0x22` | 2 | `frameCropBottomOffset` |
| | `+0x24` | 1 | `x14` : bits7-5 `videoFormat`, bit4 `videoFullRange` |
| | `+0x25` | 1 | `colourPrimaries` |
| | `+0x26` | 1 | `transferCharacteristics` |
| | `+0x27` | 1 | `matrixCoefficients` |
| | `+0x28` | 1 | `x18` : bit7 `entropyCoding`, bit6 `deblocking`, bits5-4 `minNumSlice`, bits1-0 `nfwIdc` |
| | `+0x29` | 1 | `maxMeanBitrate` |
| M2V | `+0x10` | 1 | `x0` : `0x44` -> High, `0x48` -> Main, sinon inconnu |
| | `+0x12` | 1 | `x2` : bit7 `progressive`, bit6 `videoSignalInfo`, bits3-0 `frameRate` |
| | `+0x13` | 1 | `aspectRatioIdc` |
| | `+0x14`/`+0x16` | 2 | `sarWidth` / `sarHeight` |
| | `+0x19`/`+0x1B` | 1 | `horizontalSize` / `verticalSize` (x16) |
| | `+0x1C`/`+0x1E` | 2 | `horizontalSizeValue` / `verticalSizeValue` |
| | `+0x24` | 1 | `x14` videoFormat/fullRange |
| | `+0x25..+0x27` | 3 | primaries / transfer / matrix |
| audio | `+0x10` | 2 | `unknown` (0) |
| | `+0x12` | 1 | `channels` (1, 2, 6, 8) |
| | `+0x13` | 1 | `freq` : **code**, 1 = 48 kHz (`CELL_PAMF_FS_48kHz`) |
| | `+0x14` | 1 | `bps` : LPCM seulement, bits7-6 (1 = 16 bits, 3 = 24 bits) |

`streams[i]` = `pAddr + 0x88 + 48*i`.

### 4.4 Entry points (`PamfEpHeader`, 12 octets, non aligne)

`pAddr + ep_offset + 12*k` : `value0` u16 (bits15-14 `indexN-1`, bits12-0
`nThRefPictureOffset` en unites de `0x800`), `pts_high` u16, `pts_low` u32, `rpnOffset`
u32 (unites de `0x800`). Non importe par lego, mais par libsail via les iterateurs
(`CellPamfEpIterator` = `0x10` octets : `isPamf` u8, `index` u32, `num` u32, `pCur` ptr).

**PSMF : code mort dans ce module.** `isPsmf` n'est ecrit qu'une fois, a 0
(`cellPamf.cpp:42`), et seul `"PAMF"` est accepte : un fichier PSMF rend
`UNKNOWN_TYPE`. Les ~15 branches `if (isPsmf)` de la reference sont inatteignables.
Ne pas implementer PSMF, mais ne pas accepter non plus sa magie.

### 4.5 `CellCodecEsFilterId` -- 16 octets

| offset | taille | champ | valeur |
|---|---|---|---|
| `0x00` | 4 | `filterIdMajor` | `stream_id` |
| `0x04` | 4 | `filterIdMinor` | `private_stream_id` |
| `0x08` | 4 | `supplementalInfo1` | `1` si `type == 0` (AVC), sinon 0 |
| `0x0C` | 4 | `supplementalInfo2` | 0 |

### 4.6 Structures de sortie de `GetStreamInfo`

`CellCodecTimeStamp` (`GetPresentationEndTime`) : 8 octets, `upper` u32 a `0x00`,
`lower` u32 a `0x04`.

**`CellPamfAvcInfo` -- 0x20**

| offset | taille | champ | calcul |
|---|---|---|---|
| `0x00` | 1 | `profileIdc` | copie |
| `0x01` | 1 | `levelIdc` | copie |
| `0x02` | 1 | `frameMbsOnlyFlag` | `x2 >> 7` |
| `0x03` | 1 | `videoSignalInfoFlag` | `(x2 >> 6) & 1` |
| `0x04` | 1 | `frameRateInfo` | `(x2 & 0x0f) - 1` **moins un** |
| `0x05` | 1 | `aspectRatioIdc` | copie |
| `0x06` | 2 | `sarWidth` | si `aspectRatioIdc == 0xff`, sinon **0** |
| `0x08` | 2 | `sarHeight` | idem |
| `0x0A` | 2 | `horizontalSize` | octet * 16 |
| `0x0C` | 2 | `verticalSize` | octet * 16 |
| `0x0E` | 2 | `frameCropLeftOffset` | copie |
| `0x10` | 2 | `frameCropRightOffset` | copie |
| `0x12` | 2 | `frameCropTopOffset` | copie |
| `0x14` | 2 | `frameCropBottomOffset` | copie |
| `0x16` | 1 | `videoFormat` | `x14 >> 5` si `videoSignalInfoFlag`, sinon 0 |
| `0x17` | 1 | `videoFullRangeFlag` | `(x14 >> 4) & 1`, sinon 0 |
| `0x18` | 1 | `colourPrimaries` | copie, sinon 0 |
| `0x19` | 1 | `transferCharacteristics` | copie, sinon 0 |
| `0x1A` | 1 | `matrixCoefficients` | copie, sinon 0 |
| `0x1B` | 1 | `entropyCodingModeFlag` | `x18 >> 7` |
| `0x1C` | 1 | `deblockingFilterFlag` | `(x18 >> 6) & 1` |
| `0x1D` | 1 | `minNumSlicePerPictureIdc` | `(x18 >> 4) & 3` |
| `0x1E` | 1 | `nfwIdc` | `x18 & 3` |
| `0x1F` | 1 | `maxMeanBitrate` | copie |

**`CellPamfM2vInfo` -- 0x18**

| offset | taille | champ | calcul |
|---|---|---|---|
| `0x00` | 1 | `profileAndLevelIndication` | `0x44` -> 3, `0x48` -> 1, sinon 255 |
| `0x01` | 1 | `progressiveSequence` | `x2 >> 7` |
| `0x02` | 1 | `videoSignalInfoFlag` | `(x2 >> 6) & 1` |
| `0x03` | 1 | `frameRateInfo` | `x2 & 0x0f` **sans moins un** |
| `0x04` | 1 | `aspectRatioIdc` | copie |
| `0x06` | 2 | `sarWidth` | si `0xff`, sinon 0 |
| `0x08` | 2 | `sarHeight` | idem |
| `0x0A` | 2 | `horizontalSize` | octet * 16 |
| `0x0C` | 2 | `verticalSize` | octet * 16 |
| `0x0E` | 2 | `horizontalSizeValue` | copie |
| `0x10` | 2 | `verticalSizeValue` | copie |
| `0x12` | 1 | `videoFormat` | `x14 >> 5` conditionnel |
| `0x13` | 1 | `videoFullRangeFlag` | `(x14 >> 4) & 1` conditionnel |
| `0x14` | 1 | `colourPrimaries` | conditionnel |
| `0x15` | 1 | `transferCharacteristics` | conditionnel |
| `0x16` | 1 | `matrixCoefficients` | conditionnel |

**Audio -- 8 octets chacun**

| structure | offset | type | champ | calcul |
|---|---|---|---|---|
| `CellPamfAtrac3plusInfo` | `0x00` | u32 | `samplingFrequency` | `freq & 0xf` (code, pas Hz) |
| | `0x04` | u8 | `numberOfChannels` | `channels & 0xf` |
| `CellPamfAc3Info` | `0x00`/`0x04` | | idem ATRAC3+ | |
| `CellPamfLpcmInfo` | `0x00` | u32 | `samplingFrequency` | `freq & 0xf` |
| | `0x04` | u8 | `numberOfChannels` | `channels & 0xf` |
| | `0x06` | u16 | `bitsPerSample` | `bps >> 6` (1 -> 16 bits, 3 -> 24) |

Les octets non ecrits (`0x05` de `Atrac3plusInfo`, `0x05` de `LpcmInfo`, `0x05` de
`M2vInfo`, `0x07` de `Ac3Info`, les 3 derniers octets des structures 8) **conservent la
valeur de l'appelant** dans la reference.

---

## 5. Ce qui est decodable chez nous : demux sans codec, oui

Trois couches, et elles se separent proprement :

| couche | qui la fait sur console | cout | depend d'un codec ? |
|---|---|---|---|
| en-tete PAMF (sections 2-4) | `cellPamf` | ~350 lignes, pur calcul memoire | **non** |
| paquets PES/PS du bloc de donnees | `cellDmuxPamf` (tache SPU) | ~2900 lignes de reference, files SPURS, assemblage d'AU | **non** |
| decodage des AU | `cellVdec` / `cellAdec` | -- | oui |

**Le demuxage est separable du codec.** `cellPamf` ne lit pas un octet de donnees video :
il ne manipule que l'en-tete. `cellDmuxPamf`, lui, parse `PACK_SIZE = 0x800` octets a la
fois (`cellDmuxPamf.h:299`) : pack header `0x1BA`, system header `0x1BB`, private stream 2
`0x1BF`, puis **un** PES par pack (`0x1E0|ch`, `0x1BD`, `0x1B9` pour la fin de programme).
Il en sort des access units avec PTS/DTS et un drapeau RAP, c'est-a-dire exactement ce que
consomme un decodeur.

Et le decodeur existe deja chez nous, sans conteneur :

| fichier | ce qu'il prend | codecs |
|---|---|---|
| `runtime/src/media/ff_decoder.cpp:23` | paquets ES bruts (Annex-B), PTS par paquet | `AV_CODEC_ID_MPEG2VIDEO`, `AV_CODEC_ID_H264` |
| `runtime/src/media/mf_decoder.cpp` | idem via Media Foundation (Windows) | MPEG-2, H.264 |
| `runtime/include/runtime/video_decoder.h` | interface `feed/drain/pop`, sortie I420 -> RGB | -- |

Autrement dit : la partie qui manque pour lire un `.pamf` n'est pas un codec, c'est
**250 a 350 lignes de lecture d'en-tete**. Le bloc de donnees peut ensuite partir tel quel
vers libavcodec pour le video (Annex-B) et vers un decodeur audio pour l'ATRAC3+/AC3.

Deux reserves mesurables :

1. aucun demux PAMF n'est disponible dans l'outillage : `ffmpeg -demuxers` de cette machine
   liste `mpeg` (MPEG-PS) mais **pas** `psmf`/`pamf` ; un `ffprobe` sur le fichier entier
   n'est pas un raccourci fiable.
2. `libsail` est LLE et importe `cellDmux` (13 fonctions) et `cellAdec` (8) ; si le titre
   joue ses films par libsail, la lecture reelle passera par `HLE cellDmux` +
   `HLE cellDmuxPamf` (`sys_prx.cpp:67-68`, flags 1). Implementer `cellPamf` debloque
   l'ouverture et l'inventaire des flux, pas la lecture.

---

## 6. Cinq points de vigilance

1. **Le reader pointe dans la memoire invitee, il ne la copie pas.** Les dix-huit
   accesseurs relisent l'en-tete a chaque appel, a l'adresse stockee a `0x24`. Parser dans
   des structures hote a `Initialize` parait plus propre et casse le contrat : un jeu qui
   modifie son tampon, ou qui n'a mappe que le premier secteur pour `GetHeaderSize`, doit
   voir le meme resultat. Corollaire : `GetHeaderSize` ne doit toucher que `0x00..0x53`
   (plus `seq_info.size` a `0x50`), jamais le tableau de flux.

2. **Un import non resolu rapporte 0 -- c'est-a-dire `CELL_OK`.** `ppu_runtime.cpp:941-947`
   journalise une fois puis ecrit `r3 = 0`. Une `cellPamfReaderInitialize` non implementee
   est donc *indistinguable* d'un succes pour l'appelant, qui lit ensuite un `CellPamfReader`
   de 128 octets jamais initialise : `currentGroup` a 0, puis faute a l'adresse 0 dans
   `GetNumberOfStreams`. Toute branche non traitee doit rendre un `CELL_PAMF_ERROR_*` ou
   un code explicite, jamais 0.

3. **Les unites sont decalees, et pas toutes du meme cote.** `header_size`/`data_size` en
   secteurs de `0x800` ; `horizontalSize`/`verticalSize` en unites de 16 pixels (x16 au
   retour) ; `frameRateInfo` AVC vaut `(x2&0xf)-1` alors que M2V vaut `x2&0xf` sans
   soustraction ; `sarWidth`/`sarHeight` ne sont renseignes que si `aspectRatioIdc == 0xff`
   et valent 0 sinon ; `samplingFrequency` est un **code** (1 = 48 kHz), pas des hertz ;
   `bitsPerSample` est `bps >> 6`. Une implementation « coherente » mais fausse d'un cote
   se voit immediatement dans l'image ou le son, tres loin du handler.

4. **Reproduire l'observable, y compris ce qui semble un bug.** `GetStreamOffsetAndSize`
   rend `(header_size, data_size)`, pas la plage d'un flux : ne pas « reparer » le nom.
   `isPsmf` reste 0 et PSMF est refuse en `UNKNOWN_TYPE`. `SetStreamWithTypeAndChannel`
   (non importee) indexe `streams[i*0x10]` au lieu de `streams[i]` et ecrit un code
   d'erreur dans l'index : c'est le comportement de reference, pas une distraction.
   `pamfVerify` ignore `period.end_pts_high` et lit `marks_num` a `+6` : deux ecarts assumes.
   Enfin l'ecriture de `pInfo` est champ par champ, sans memset : les octets de remplissage
   restent ceux de l'appelant.

5. **Le perimetre est 18 NIDs, et 8 ne suffisent pas.** Les 8 imports de l'EBOOT sont
   auto-suffisants pour l'inventaire des flux, mais `libsail.sprx` (LLE, `sys_prx.cpp:108`)
   en importe 16 dont 10 ne sont pas dans les 8 : tant qu'elles manquent, libsail recoit
   `r3 = 0` -- donc « 0 flux », « 0 entry point », « offset 0 » -- et son etat interne est
   faux sans qu'aucune erreur n'apparaisse. Livrer l'union (section 1.2), et laisser les 7
   restants explicitement refuses et nommes, plutot que silencieusement a zero.

---

## 7. Ce qu'il faudra mesurer avant de declarer vert

| preuve | comment |
|---|---|
| magie/version | tampon de 16 octets, `GetHeaderSize` -> `0x80610504` puis `0x80610505` puis la taille |
| tailles | `header_size=1,data_size=1,fileSize=0x1000` -> `0x800` ; `fileSize=0x1001` -> `0x80610502` |
| reader | `Initialize(attr=1)` puis `memset` d'un motif 0xAA dans les 128 octets avant l'appel : verifier que `0x38..0x7F` est bien zero, que `isPsmf==0` et que les cinq pointeurs valent `pAddr+{0,0x50,0x70,0x82,0x88}` |
| flux | fichier a 2 pistes : `GetNumberOfStreams==2`, `SetStreamWithIndex(2)` -> `0x80610503`, `GetStreamTypeAndChannel` -> (0,0) puis (4,ch) selon le fichier |
| info | `GetStreamInfo` avec `size=0x1F` sur AVC -> `0x80610503` ; `size=0x20` -> `0x0` et les 32 octets attendus |
| duree | `GetPresentationEndTime` -> 8 octets, `upper==0`, `lower==end_pts_low`, retour 0 |
| perimetre | `PS3BASE_RESOLVE_LOG=1` : plus aucune ligne `unresolved cellPamf::*` pour les 18 NIDs |
