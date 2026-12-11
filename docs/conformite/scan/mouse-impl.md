# cellMouse -- contrat des cinq exports importés par ssx

Sources : `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMouse.cpp` et `cellMouse.h`,
plus la table d'imports de ssx (`docs/conformite/data/console-map.json`).
Comportement seulement, aucun code repris.

## 1. Correction de la prémisse

`ssx` importe **cinq** fonctions, pas dix. Les dix sont ce que le module
*implémente* chez la référence ; l'ELF de ssx n'en importe que cinq :
`cellMouseInit` (`C9030138`), `cellMouseEnd` (`E10183CE`), `cellMouseGetInfo`
(`5BAF30FB`), `cellMouseClearBuf` (`3EF66B95`), `cellMouseGetDataList`
(`6BD131F0`). `GetData`, `GetRawData`, `GetTabletDataList`, `InfoTabletMode` et
`SetTabletMode` ne sont importés par aucun des quatre titres.

Le journal mesure les appels dans le run de ssx : `Init`/`GetInfo`/`ClearBuf` à
3,15 s, `GetDataList` à 23,32 s.

## 2. Structures (big-endian, déduites champ par champ)

| structure | taille | champs |
|---|---|---|
| `CellMouseInfo` | **648** | `max_connect` 0x000, `now_connect` 0x004, `info` 0x008, `vendor_id` 0x00C (u16[127]), `product_id` 0x10A (u16[127]), `status` 0x208 (u8[7]), rembourrage jusqu'à 0x288 |
| `CellMouseData` | **6** | `update` u8, `buttons` u32, `xAxis` s8, `yAxis` s8 |
| `CellMouseDataList` | **52** | `list_num` 0x000, `list_num_max` 0x004, `list` 0x008 (6 octets par entrée) |
| `CellMouseInfoTablet` | 8 | `is_supported` u8, `mode` u8, 6 de rembourrage |
| `CellMouseTabletData` | 68 | `len` u32, `data` 64 |
| `CellMouseTabletDataList` | 548 | `list_num`, `list_num_max`, puis des entrées de 68 |
| `CellMouseRawData` | 68 | `len` u32, `data` 64 |

`CellMouseData` fait **6** octets : la liste a un pas de 6, pas de 8. Un
voisin (`ps3recomp`) écrit en pas de 8 et déborde de 8 octets à l'entrée 7.

## 3. Contrat sans souris

Deux comportements existent et divergent :

- **(A) console sans souris** : `Init` → `CELL_OK` ; `GetInfo` → `CELL_OK` avec
  648 octets à zéro (`now_connect` 0, `max_connect` plafonné à 7, chaque
  `status` à `DISCONNECTED`) ; `ClearBuf`, `GetData`, `GetDataList`,
  `GetRawData`, `GetTabletDataList` → `0x80121207` **avant tout memset**, donc
  le tampon de l'appelant garde ses octets.
- **(B) défaut de l'émulateur** (`system_config.h:290`, `mouse_handler::basic`) :
  le port 0 est annoncé connecté et tout rend `CELL_OK` avec `list_num = 0`.

**Choix retenu : (A).** C'est ce qu'une console sans souris rend à un titre
commercial ; et le relevé montre un seul appel à 23,32 s, donc le titre ne
boucle pas sur `CELL_OK`. Basculer vers (B) est un booléen.

## 4. Codes (`cellMouse.h`)

`0x80121201` … `0x80121208`, dont `CELL_MOUSE_ERROR_NO_DEVICE` = `0x80121207`
(7ᵉ). `RESOURCE_ALLOCATION_FAILED`, `DATA_READ_FAILED` et `SYS_SETTING_FAILED`
ne sont rendus par aucun chemin. Deux codes hors série : `CELL_EFAULT`
(`InfoTabletMode`, pointeur nul) et `CELL_EINVAL` (`SetTabletMode`, mode hors
{1,2}).

## 5. Points de vigilance

1. `CellMouseData` = 6 octets, pas de 8.
2. `NO_DEVICE` sort **avant** le memset : le tampon de l'appelant est intact.
3. L'ordre des contrôles (init → port → device → pointeur) rend `FATAL` là où on
   attendrait `EFAULT`.
4. `max_connect` est plafonné à 7 et `GetInfo` écrit exactement 648 octets.
5. Le précédent `cellKb` ne se transpose pas : sa ligne de configuration est
   `null`, la souris est `basic`.

## 6. État dans ce runtime

`runtime/src/hle/cellMouse.cpp` implémente les cinq exports en (A) ;
`tests/mouse_handlers.cpp` vérifie le plafond, la queue des 648 octets et le
tampon laissé intact malgré `NO_DEVICE` (13 checks).
