# cellSearchUtility -- fiche de comportement

Sources : `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSearch.cpp` et `cellSearch.h`.
Comportement seulement, aucun code repris. Relevé fait après la perte de la
fiche précédente (agent) : les lignes citées sont celles de la copie locale.

## 1. Nom du module

`DECLARE(ppu_module_manager::cellSearch)("cellSearchUtility", ...)`
(`cellSearch.cpp:2094`) : les handlers doivent être enregistrés sous
**`cellSearchUtility`**, pas `cellSearch`. Un handler enregistré sous
`cellSearch` ne serait jamais atteint : le dispatcher construit la clé depuis le
nom d'import.

## 2. Les dix imports de ssx

| fonction | NID | arguments |
| --- | --- | --- |
| `cellSearchInitialize` | C81CCF8A | `(mode, container, func, userData)` |
| `cellSearchFinalize` | BFAB7616 | `()` |
| `cellSearchStartContentSearch` | 0591826F | `(type, sortKey, sortOrder, outSearchId)` |
| `cellSearchStartListSearch` | 0A4C8295 | `(type, sortOrder, outSearchId)` |
| `cellSearchStartContentSearchInList` | 64FB0B76 | `(listId, sortKey, sortOrder, outSearchId)` |
| `cellSearchGetContentInfoByOffset` | 3B210319 | `(searchId, offset, infoBuffer, outContentType, outContentId)` |
| `cellSearchGetContentInfoByContentId` | 9663A44B | `(contentId, infoBuffer, outContentType)` |
| `cellSearchGetOffsetByContentId` | 540D9068 | `(searchId, contentId, outOffset)` |
| `cellSearchGetMusicSelectionContext` | 025CE169 | `(searchId, contentId, repeatMode, option, outContext)` |
| `cellSearchEnd` | 774033D6 | `(searchId)` |

Tous ont un corps réel chez la référence (`cellSearch.cpp:426, 460, 485, 723,
950, 1354, 1440, 1507, 1654, 2068`) ; aucun `UNIMPLEMENTED_FUNC`.

## 3. Codes d'erreur (`cellSearch.h:5-27`)

`CELL_SEARCH_CANCELED` = 1 ; puis `CELL_SEARCH_ERROR_*` de `0x8002C801` à
`0x8002C812`, et `CELL_SEARCH_ERROR_GENERIC` = `0x8002C8FF`. Les quatre qui
comptent pour un runtime sans contenu : `PARAM` (`C801`), `ALREADY_INITIALIZED`
(`C805`), `NOT_INITIALIZED` (`C806`), `INVALID_SEARCHID` (`C80D`), et
`OUT_OF_RANGE` (`C80C`) pour un offset hors de la liste.

## 4. Contrat observable

- `Initialize` une seconde fois rend `ALREADY_INITIALIZED` ; `Finalize` sans
  `Initialize` rend `NOT_INITIALIZED`.
- Les trois `Start*` écrivent un `CellSearchId` dans `outSearchId` et rendent
  `CELL_OK`. Sans contenu, la recherche est vide : les `Get*` répondent
  `OUT_OF_RANGE` (offset) ou `CONTENT_NOT_FOUND` (id), **jamais** `CELL_OK` avec
  un buffer non rempli — c'est ce qui ferait lire au titre un
  `contentType = NONE` dans un tampon qu'il croit rempli.
- `End(searchId)` rend `INVALID_SEARCHID` si l'id n'est pas celui d'une recherche
  en cours.

## 5. Ce qui reste à relever avant d'écrire le code

Les structures de sortie ne sont **pas** dans cette fiche : `CellSearchContentType`,
`CellSearchContentId` (16 octets), `CellSearchContentInfo*` (plusieurs variantes
par type de contenu), `CellSearchSystemCallback` (4 arguments : event, result,
param, userData) et `CellMusicSelectionContext`. Leur layout doit être lu dans
`cellSearch.h` avant d'écrire `GetContentInfoByOffset`, qui en copie une par
type. **Ne pas les deviner** : c'est la faute qui a coûté `pclass_type` à 132 et
`end_pts_high` en u32.

## 6. Verdict provisoire

HLE sans service : aucun `REG_VNID`, aucun `LoadModule` ; la base de médias
(`dev_hdd0/mms/db/metadata_db_hdd`) n'est pas dans le module. Un runtime sans
contenu peut donc répondre honnêtement : initialisé, recherches vides, `Get*` en
`OUT_OF_RANGE`/`CONTENT_NOT_FOUND`.
