# cellRtc -- contrat des huit exports importés

Sources : `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellRtc.cpp` et `cellRtc.h`,
`docs/conformite/data/console-map.json`. Comportement seulement.

## 1. Périmètre

| jeu | imports `cellRtc` |
|---|---|
| ssx | **8** |
| lego | 2 |
| rc2 | 1 |
| gta | 0 |

L'union est de huit fonctions : `cellRtcGetCurrentClock`,
`cellRtcGetCurrentClockLocalTime`, `cellRtcGetCurrentTick`, `cellRtcGetTick`,
`cellRtcSetTick`, `cellRtcGetTime_t`, `cellRtcSetTime_t`,
`cellRtcConvertUtcToLocalTime`. `cellRtcGetCurrentDateTime` **n'existe pas** :
l'équivalent est `GetCurrentClock` ou `GetCurrentTick` + `SetTick`.

## 2. Le tick

- 1 tick = **1 microseconde** ;
- `GetTickResolution()` = 1 000 000 ;
- époque **0001-01-01 UTC** ;
- conversions par arithmétique entière (cycles de 400 ans), pas par `time_t`
  pour les dates extrêmes.

Époques, en ticks depuis 0001-01-01 :

| nom | valeur | date |
|---|---|---|
| `MAGIC` | 62135596800000000 | 1970-01-01 |
| `FILETIME` | 50491123200000000 | 1601-01-01 |
| `SYSMIN` | 63082281600000000 | 2000-01-01 |
| `SYSMAX` | 66238041599999999 | ~2100 |

## 3. Structures

`CellRtcDateTime` = **16 octets**, pas 18 : six `u16` (year, month, day, hour,
minute, second) puis un `u32` microsecondes à 0x0C. `CellRtcTick` = un `u64`
big-endian.

## 4. Codes

`0x80010601` … `0x80010607`, puis `0x80010621` … `0x80010627`. Les codes
`0x80010502`/`0x80010508` appartiennent à `sys_ss`, pas à `cellRtc`.

## 5. Fuseaux

Aucun offset d'époque par pays : une seule époque, et le pays n'entre que par le
décalage **en minutes** (`iTimeZone` : 540 = JST, 60/120 = CET/CEST). Chez la
référence ce décalage vient du fuseau de l'**hôte**, et `cellRtcSetConf` ne
l'enregistre pas.

## 6. Ce que ce runtime fait

`runtime/src/hle/cellRtc.cpp` implémente les huit : les quatre premiers
(`GetCurrentClock*`, `GetCurrentTick`, `SetTick`) existaient, les quatre autres
(`GetTick`, `GetTime_t`, `SetTime_t`, `ConvertUtcToLocalTime`) ont été ajoutés
depuis. `GetTick` passe par `timegm` (UTC, jamais le fuseau de l'hôte) et
`ConvertUtcToLocalTime` traite son argument comme des minutes, ce que
`tests/rtc_handlers.cpp` vérifie (18 checks, dont le passage au lendemain sur
23:30 + 60 min).

**Réserve** : `librtc.sprx` est chargé en LLE chez RDR
(`gowa-runF.log` : `loaded librtc … text 0x37000000`), et `resolve()` préfère un
export d'image chargée au HLE. Pour un titre dont l'image set contient `librtc`,
ces handlers ne sont donc pas appelés ; ils sont la voie de repli.
