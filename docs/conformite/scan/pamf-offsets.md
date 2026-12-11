# PamfSequenceInfo / PamfStreamHeader / PamfEpHeader -- offsets mesurés

Relevé refait depuis `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellPamf.h` (lecture
seule), après que la première fiche (`scan/pamf-offsets.md`, écrite par un agent
et jamais committée) a servi à corriger `runtime/src/hle/cellPamf.cpp`.

**Méthode** : les structures sont `packed` (`be_t<T,1>`), donc l'offset est la
somme des tailles précédentes, sans rembourrage. Les `CHECK_SIZE_ALIGN` du
header le confirment et sont cités.

## PamfSequenceInfo (`cellPamf.h:387-411`, `CHECK_SIZE_ALIGN(..., 0x20 + 0x48, 1)`)

| offset | champ | type |
|---|---|---|
| 0x00 | size | u32 |
| 0x04 | reserved1 | u16 |
| **0x06** | start_pts_high | **u16** |
| **0x08** | start_pts_low | u32 |
| **0x0C** | end_pts_high | **u16** |
| **0x0E** | end_pts_low | u32 |
| **0x12** | mux_rate_bound | u32 (22 bits valides) |
| 0x16 | std_delay_bound | u32 |
| 0x1A | total_stream_num | u32 |
| 0x1E | reserved2 | u8 |
| **0x1F** | grouping_period_num | u8 |
| **0x20** | grouping_periods | PamfGroupingPeriod |

## PamfGroupingPeriod (`:374-386`, taille 0x12 + 0x36)

| offset | champ |
|---|---|
| 0x00 | size (u32) |
| 0x04 | start_pts_high (u16) |
| 0x06 | start_pts_low (u32) |
| 0x0A | end_pts_high (u16) |
| 0x0C | end_pts_low (u32) |
| 0x11 | group_num (u8) |
| 0x12 | groups |

## PamfGroup (`:365-372`)

| offset | champ |
|---|---|
| 0x00 | size (u32) |
| 0x04 | reserved (u8) |
| 0x05 | stream_num (u8) |
| 0x06 | streams (PamfStreamHeader[stream_num]) |

## PamfStreamHeader (`:285-347`, taille 0x30)

| offset | champ | note |
|---|---|---|
| 0x00 | stream_coding_type | u8 |
| 0x04 | stream_id | u8 |
| 0x05 | private_stream_id | u8 |
| 0x06 | p_std_buffer | u16 |
| **0x08** | ep_offset | **u32** |
| **0x0C** | ep_num | **u32** |
| 0x10 | data[32] | union AVC / M2V / audio |

Le champ `data` : `horizontalSize` à `+0x09`, `verticalSize` à `+0x0B`
(deux octets de réservation à `+0x08` et `+0x0A` les précèdent), les quatre
crops à `+0x0C..+0x12`, `numOfSequenceParameterSets` à `+0x14`,
`bitrate` à `+0x19`. Pour l'audio, `numberOfChannels` est `data[2]` et
`bitsPerSample` est `data[4] >> 6`.

## PamfEpHeader (`:437-445`, 12 octets) et PsmfEpHeader (`:549-556`, 10)

| offset | PamfEpHeader | PsmfEpHeader |
|---|---|---|
| 0x00 | value0 (u16) | value0 (u16) |
| 0x02 | pts_high (u16) | — |
| 0x04 | pts_low (u32) | pts_low (u32) |
| 0x08 | rpnOffset (u32) | rpnOffset (u32) |

Dépaquetage PAMF : `indexN = (value0 >> 14) + 1`,
`nThRefPictureOffset = ((value0 & 0x1fff) * 0x800) + 0x800`,
`rpnOffset * 0x800`. PSMF : `value0 & 1` porte le bit haut du PTS et
`(value0 & 0xffe) * 0x400`.

## CellPamfReader (`:558-...`, 0x80) et les deux structures de sortie

| offset | champ |
|---|---|
| 0x00 | headerSize (u64) |
| 0x08 | dataSize (u64) |
| 0x10 | attribute (u32) |
| 0x14 | isPsmf (b8) |
| 0x16 | version (u16) |
| 0x18 | currentGroupingPeriodIndex (s32) |
| 0x1C | currentGroupIndex (s32) |
| 0x20 | currentStreamIndex (s32) |
| 0x24 | header (pointeur) |
| 0x28 | sequenceInfo |
| 0x2C | currentGroupingPeriod |
| 0x30 | currentGroup |
| 0x34 | currentStream |

`CellPamfEpIterator` = 16 octets : `isPamf` (b8) 0x00, `index` 0x04,
`num` 0x08, `pCur` 0x0C. `CellPamfEp` = 24 : `indexN` 0x00,
`nThRefPictureOffset` 0x04, `pts` 0x08, `rpnOffset` 0x10.

## Pièges

1. `end_pts_high` est un **u16** : le transcrire en u32 décale tout ce qui suit
   de deux octets, et `grouping_period_num` se lit alors à 0x21 au lieu de 0x1F.
   C'est le défaut que `audit/pamf-review.md` a trouvé et que le test a masqué
   jusqu'à ce que sa fixture soit alignée sur le header.
2. Les deux octets de réservation de l'union AVC décalent tailles et crops.
3. `ep_num` est un **u32** dans `PamfStreamHeader`, pas un u16.
4. PSMF et PAMF n'ont pas le même layout : un handler factorisé se trompe
   forcément d'un côté.
5. `isPsmf` n'est écrit qu'à un endroit et toujours à `false` : la branche PSMF
   est du code mort, et le magic `"PSMF"` est refusé avec `UNKNOWN_TYPE`.
