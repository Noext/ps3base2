# `cellMusicDecodeUtility` — fiche d'implémentation des 7 imports de `ssx`

Rôle : lecteur (clean room). Aucun code recopié, aucun dépôt modifié, aucun build,
aucun lancement. Tout ce qui suit est **décrit** depuis la référence et cité par
ligne.

Sources lues (lecture seule) :

| source | ce qu'on y prend |
|---|---|
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMusicDecode.cpp` | les 20 handlers, l'état, le décodeur |
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMusicDecode.h` | codes, constantes, type de callback |
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMusic.h:126-181` | `CellMusicSelectionContext`, `music_selection_context` |
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMusicSelectionContext.cpp` | `set` / `get` / `load_playlist` |
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSearch.cpp:2120-2295` | `music_selection_context::find_content_id` |
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSearch.h:9-35,232-235` | `CELL_SEARCH_ERROR_*`, `CellSearchContentId` |
| `refs/rpcs3/rpcs3/util/media_utils.h:60-96` | ce que `cellMusicDecodeRead` attend d'un décodeur |
| `.agents/worktrees/hle-conformite/docs/conformite/data/console-map.json:12283-12361` | les NID **du binaire du jeu**, pas une dérivation |
| `.agents/worktrees/hle-conformite/runtime/src/hle/cellMusicDecode.cpp` | l'état du port : `Initialize2` seule |
| `.agents/worktrees/hle-conformite/runtime/src/hle/common.h:14-17` | `a32` / `a64` / `s32` / `ret` |

---

## 1. Cartographie des 7 imports

NID lus dans `console-map.json` (table construite depuis la table d'imports du
titre) — pas dérivés du nom :

| NID | nom | RPCS3 | ligne RPCS3 | ce qu'il faut en faire |
|---|---|---|---|---|
| `F80E31E5` | `cellMusicDecodeInitialize2` | implemented | `:464-488` | **déjà porté** |
| `B2D054DF` | `cellMusicDecodeRead2` | implemented | `:582-587` → `:178-279` | **non portable** : refuse nommé |
| `2EF701EC` | `cellMusicDecodeSetDecodeCommand2` | implemented | `:541-565` → `:56-111` | partiel : `STOP` réel, `START`/`NEXT`/`PREV` refusés |
| `4AEF2877` | `cellMusicDecodeFinalize2` | partial | `:514-532` | portable |
| `1576E4F2` | `cellMusicDecodeGetDecodeStatus2` | partial | `:567-580` | portable |
| `491D6BA5` | `cellMusicDecodeSetSelectionContext2` | partial | `:605-630` | portable, **mais le format du blob est inconnu** (§4) |
| `25EA7AC0` | `cellMusicDecodeGetContentsId2` | partial | `:632-643` | portable seulement à vide (§7) |

Hors périmètre `ssx` mais voisins immédiats, à ne pas confondre :
`cellMusicDecodeGetSelectionContext2` (`F91639F9`), `cellMusicDecodeInitialize2SystemWorkload`
(`B641168E`), `cellMusicDecodeSelectContents2` (`C22563C4`). Annexe §9.

`partial` chez RPCS3 ne veut pas dire « comportement incomplet » : ces quatre
fonctions commencent par un `cellMusicDecode.todo(...)`, c'est-à-dire que RPCS3
avoue ne pas savoir si le corps est complet. Leurs **codes de retour et leurs
écritures** sont néanmoins explicites, et c'est cela qui fait foi ici.

### Ordre des arguments (ABI 64 bits : un registre par argument, jamais deux)

| fonction | a0 / r3 | a1 | a2 | a3 | a4 | a5 | a6 |
|---|---|---|---|---|---|---|---|
| `Initialize2` | `s32 mode` | `u32 container` | `s32 spuPriority` | `u32 func` | `u32 userData` | `s32 speed` | `s32 bufSize` |
| `Read2` | `u32 buf` | `u32 startTime` | **`u64 reqSize`** | `u32 readSize` | `u32 position` | — | — |
| `SetDecodeCommand2` | `s32 command` | — | — | — | — | — | — |
| `Finalize2` | — | — | — | — | — | — | — |
| `GetDecodeStatus2` | `u32 status` | — | — | — | — | — | — |
| `SetSelectionContext2` | `u32 context` (2048 o) | — | — | — | — | — | — |
| `GetContentsId2` | `u32 contents_id` (16 o) | — | — | — | — | — | — |

`reqSize` est un `u64` : il occupe **un seul** GPR (a2), pas a2+a3. Dans ce
runtime il se lit avec `a64(ctx, 2)` ; `a32(ctx, 2)` tronque à 32 bits
(`common.h:14-15`).

---

## 2. Le contrat du callback

```c
using CellMusicDecode2Callback = void(u32 event, vm::ptr<void> param, vm::ptr<void> userData);
```
`cellMusicDecode.h:69` (et `:68` pour la variante non-`2`, identique).

Trois arguments, donc **r3 = event, r4 = param, r5 = userData**. `func` est une
adresse d'`.opd` invitée : ce n'est pas du code, c'est une structure de
descripteur (`cellSysutil.cpp` du port le journalise déjà, `opd -> code/toc`).

Livraison : **jamais synchrone**. RPCS3 enregistre le rappel dans la file sysutil
(`sysutil_register_cb`) et le PPU thread le draine dans
`cellSysutilCheckCallback` ; côté port c'est `hle::sysutil_post` +
`cellSysutil.cpp:106`. Conséquence de test : juste après le handler, la file
contient un évènement, `call_guest` n'a pas encore été appelé.

`param` n'est **pas un pointeur vers un objet** : c'est le code de résultat
`u32` passé tel quel dans le registre (`vm::addr_t(code)`). Un invité qui
déréférence `param` fautive ; c'est pourtant le contrat.

### Qui livre quoi

| évènement | valeur | livré par | `param` |
|---|---|---|---|
| `INITIALIZE_RESULT` | 1 | `Initialize2` | `0` (`CELL_OK`) |
| `FINALIZE_RESULT` | 2 | `Finalize2` — **seulement si `func` est non nul** | `0` |
| `SELECT_CONTENTS_RESULT` | 3 | (pas dans les 7) | code du dialogue |
| `SET_DECODE_COMMAND_RESULT` | 4 | `SetDecodeCommand2` | `s32` du résultat de la commande : `0`, ou `0x8002C108` |
| `SET_SELECTION_CONTEXT_RESULT` | 5 | `SetSelectionContext2` | `0` ou `0x8002C106` |
| `UI_NOTIFICATION` | 6 | jamais, dans ce module | — |
| `NEXT_CONTENTS_READY_RESULT` | 7 | jamais (code `0x8002C10C` déclaré, jamais émis) | — |
| `STATUS_NOTIFICATION` | 0 | **jamais** : le `sysutil_register_cb` qui l'émettait est commenté (`:377-381`) | — |

Aucun évènement : `Read2`, `GetDecodeStatus2`, `GetContentsId2`.

Les constantes `CELL_SYSUTIL_MUSIC_DECODE2_*` (1, 4, 5, 7, 9, 11 —
`cellMusicDecode.h:55-60`) ne sont **pas** des évènements de ce callback : ce sont
les évènements de commande système (`cellSysutil`), qu'aucune des 7 fonctions
n'émet. Ne pas les confondre avec les évènements 0-7 ci-dessus, qui partagent
certaines valeurs numériques (1, 4, 5, 7) et **pas** le sens.

---

## 3. Les 7 fiches

### 3.1 `cellMusicDecodeInitialize2` — `F80E31E5` (déjà porté, référence pour les autres)

`(s32 mode, u32 container, s32 spuPriority, ptr<Callback> func, ptr<void> userData, s32 speed, s32 bufSize)`

| point | comportement exact |
|---|---|
| validation, dans l'ordre de l'expression `:468-470` | `mode != 0` **ou** `(u32)(spuPriority - 0x10) > 0xEF` **ou** `bufSize < 448*1024` **ou** `func == 0` **ou** `speed ∉ {0, 2}` |
| arithmétique de priorité | soustraction **non signée** : la plage acceptée est `0x10..0xFF` inclus ; toute valeur négative échoue par wrap |
| `container` | **jamais validé, jamais stocké** : ne pas inventer de refus |
| `bufSize` | validé puis **pas stocké** : RPCS3 le jette |
| `speed` | stocké dans `dec.speed` (`:479`) et **jamais relu** : `grep speed media_utils.cpp` est vide ; le TODO `:84` le dit. Aucun effet observable à imiter |
| échec | `0x8002C102` ; rien n'est stocké, **aucun évènement posté** |
| succès | `func`, `userData`, `speed` stockés ; `EVENT_INITIALIZE_RESULT` (1) posté avec `param = 0` ; rend `CELL_OK` |
| ré-init | aucune détection : un second appel écrase `func` et poste un **second** évènement. `CELL_MUSIC_DECODE_ERROR_BUSY` existe et n'est **jamais** rendu par ce module |

Le port actuel (`runtime/src/hle/cellMusicDecode.cpp:37-63`) est fidèle à ces
règles ; il ne stocke ni `speed` ni le statut. Voir §8.

### 3.2 `cellMusicDecodeRead2` — `B2D054DF`

`(ptr<void> buf, ptr<u32> startTime, u64 reqSize, ptr<u64> readSize, ptr<s32> position)`
→ `cell_music_decode_read<music_decode2>` (`:582-587`, corps `:178-279`).

| étape | comportement exact |
|---|---|
| 1. paramètres | si `buf == 0` **ou** `startTime == 0` **ou** `position == 0` **ou** `reqSize == 0` **ou** `readSize == 0` → `0x8002C102`. `reqSize == 0` compte comme invalide (`!reqSize`). **Les sorties ne sont pas encore écrites** |
| 2. zéro des sorties | `*position = POSITION_NONE (0)`, `*readSize = 0`, `*startTime = 0`, **avant** toute lecture et avant le verrou |
| 3. décodeur en erreur | `decoder.has_error()` → `0x8002C107`. Sorties restées à `NONE / 0 / 0` |
| 4. rien de décodé | `decoder.size() == 0` → `0x8002C10B` (message `"size == 0"`). Même état de sorties |
| 5. choix de `position` | `read_pos == 0` → `START (1)` ; sinon si `!track_fully_decoded()` **ou** `size_left > reqSize` → `MID (2)` ; sinon `set_next_index(true) == umax` → `END_LIST_END (4)`, autrement `END (3)` |
| 6. lecture | `read_size = decoder.read(buf, read_pos, reqSize)` puis `*readSize = read_size` |
| 7. lecture vide | `read_size == 0` → `0x8002C10B` (RPCS3 marque « speculative »). `position` est **déjà** écrite, `startTime` reste 0, le tampon n'est **pas** touché |
| 8. lecture courte | si `read_size < reqSize` : `memset(buf + read_size, 0, reqSize - read_size)` — un tampon invité non nul-rempli produit des pops |
| 9. avance | `read_pos += read_size` |
| 10. temps | `*startTime = (u32)decoder.get_start_time_ms(read_pos)` — millisecondes, **après** la lecture |
| 11. effet de bord | si `position == END_LIST_END` : commande `STOP` forcée → `decoder.stop()`, `decode_status = DORMANT`, `decode_command = STOP`, `read_pos = 0`. Si `position == END` : `read_pos = 0`, `decoder.clear()`, `decoder.wake_up()` — **le statut reste `DECODING`**. Autre : rien |
| 12. retour | `CELL_OK`. **Aucun callback**, jamais, sur tous les chemins |
| format implicite | 48 kHz, float32, 2 canaux, entrelacé gauche/droite (`:73`) — donc 8 octets par échantillon. `readSize` est un nombre d'**octets**, pas d'échantillons |

`ensure(size >= read_pos)` (`:206`) est une garde hôte, pas une erreur invitée :
`read_pos` ne peut pas dépasser `size`.

**Non portable.** Voir §7.1.

### 3.3 `cellMusicDecodeSetDecodeCommand2` — `2EF701EC`

`(s32 command)` (`:541-565`, corps `:56-111`).

| point | comportement exact |
|---|---|
| 1. plage | `command < 0` ou `command > 3` → `0x8002C102`, **avant** tout verrou et avant le test de `func` |
| 2. non initialisé | `func == 0` → `0x8002C1FF` (`ERROR_GENERIC`), **aucun évènement** |
| 3. `STOP` (0) | `decoder.stop()` ; `decode_status = DORMANT` ; `decode_command = STOP` ; résultat `0` |
| 4. `START` (1) | `decode_status = DECODING` ; `read_pos = 0` ; contexte copié, `current_track = first_track`, playlist passée par le VFS, `decoder.set_context(...)`, `set_swap_endianness(true)`, `decoder.decode()` ; résultat `0` |
| 5. `NEXT` (2) / `PREV` (3) | `decoder.stop()` ; `read_pos = 0` ; `set_next_index(next?) == umax` → `decode_status = DORMANT` et résultat `0x8002C108` ; sinon `decoder.decode()` et résultat `0` |
| 6. évènement | `EVENT_SET_DECODE_COMMAND_RESULT` (4) posté avec `param` = `(s32)résultat` — donc `0` ou `0x8002C108` |
| 7. retour de la fonction | **`CELL_OK` dans tous les cas**, y compris quand le résultat est `0x8002C108`. L'échec voyage dans l'évènement, pas dans `r3` |
| non atteignable | le `default: throw_exception("Unknown decode command")` (`:107`) est mort : la plage est déjà bornée |

### 3.4 `cellMusicDecodeFinalize2` — `4AEF2877`

`(void)` (`:514-532`).

| point | comportement exact |
|---|---|
| validation | **aucune** : pas d'argument, pas de test de `func`, pas d'erreur possible |
| remise à zéro | `decoder.stop()` ; `decode_status = DORMANT` ; `decode_command = STOP` ; `read_pos = 0` |
| `func` / `userData` | **conservés** : ils ne sont pas effacés. Un second `Finalize2` repose un second évènement |
| contexte de sélection | **conservé** : la playlist et le hash survivent à la finalisation |
| callback | si `func != 0` : `EVENT_FINALIZE_RESULT` (2), `param = 0` |
| retour | `CELL_OK` toujours — y compris sans `func`, auquel cas **rien n'est posté** |

### 3.5 `cellMusicDecodeGetDecodeStatus2` — `1576E4F2`

`(ptr<s32> status)` (`:567-580`).

| point | comportement exact |
|---|---|
| 1. pointeur | `status == 0` → `0x8002C102`, avant tout le reste |
| 2. `func` | **pas testé** : la fonction répond avant `Initialize2` |
| écriture | `*status = dec.decode_status`, `s32` |
| valeur initiale | `CELL_MUSIC_DECODE_STATUS_DORMANT = 0` (initializeur `:49`) → une réponse `0` ne prouve pas que l'état existe |
| callback | aucun |
| retour | `CELL_OK` |

### 3.6 `cellMusicDecodeSetSelectionContext2` — `491D6BA5`

`(ptr<CellMusicSelectionContext> context)` (`:605-630`).

| point | comportement exact |
|---|---|
| 1. pointeur | `context == 0` → `0x8002C102` (avant le test de `func`) |
| 2. non initialisé | `func == 0` → `0x8002C1FF`, **aucun évènement** |
| 3. analyse du blob | `music_selection_context::set()` (§4) : magie `SUS\0` sur 4 octets, puis hash ASCII `[A-Za-z0-9_-]` non vide, puis chargement d'un YAML `<cache>/cache/playlists/<hash>.yml` |
| 4. évènement | `EVENT_SET_SELECTION_CONTEXT_RESULT` (5), `param = 0` si `set` a réussi, `param = 0x8002C106` (`ERROR_INVALID_CONTEXT`) sinon |
| 5. retour | **`CELL_OK` dans les deux cas.** Le refus de format est dans l'évènement |
| effet partiel en cas d'échec | `set()` écrit `hash` **avant** de charger : un échec de chargement laisse le nouvel hash et l'ancienne playlist, et `valid` à sa valeur précédente (voir piège §8.3) |
| ce qui n'est **pas** lu du blob | `content_type`, `repeat_mode`, `context_option`, `first_track` : uniquement le hash est interprété, le reste du blob est ignoré à la lecture |

### 3.7 `cellMusicDecodeGetContentsId2` — `25EA7AC0`

`(ptr<CellSearchContentId> contents_id)` (`:632-643`).

| point | comportement exact |
|---|---|
| 1. pointeur | `contents_id == 0` → `0x8002C102` |
| 2. `func` | **pas testé** (RPCS3 commente « HACKY ») : répond sans `Initialize2` |
| délégation | `current_selection_context.find_content_id(contents_id)`, code rendu **tel quel** |
| succès | 16 octets écrits dans `contents_id->data` (`CellSearchContentId` = `char data[16]`, `cellSearch.h:232-235`) : les 8 octets bas du `std::hash` du chemin, en little-endian, puis 8 octets à zéro (`u128` ← `u64`, `:2164-2165`) |
| aucun contenu sélectionné | `0x8002C80A` — `CELL_SEARCH_ERROR_CONTENT_NOT_FOUND`, **pas** un code `CELL_MUSIC_DECODE_*`, et **rien n'est écrit** |
| callback | aucun |
| retour | le code de `find_content_id`, jamais remappé |

---

## 4. `CellMusicSelectionContext` et son modèle interne

### 4.1 Layout du type invité (`cellMusic.h:131,137-142`)

```c
#define/const CELL_MUSIC_SELECTION_CONTEXT_SIZE = 2048
struct CellMusicSelectionContext { char data[2048]; };
```

| champ | offset | taille | alignement |
|---|---|---|---|
| `data` | 0 | 2048 | 1 |

Taille totale 2048, alignement 1, aucun padding. C'est un **blob opaque** : RPCS3
ne connaît pas son format firmware et écrit dans l'en-tête du `.cpp` « TODO: find
out what fw does with it / Let's just hijack it with our own data ».

Contenu d'un blob **produit par RPCS3** (`get()`, `cellMusicSelectionContext.cpp:40-56`) :

| offset | taille | contenu |
|---|---|---|
| 0 | 3 | `'S'`, `'U'`, `'S'` — le littéral `char magic[4] = "SUS"` |
| 3 | 1 | `0x00` (le NUL du littéral) |
| 4 | `n` | hash ASCII, `n = hash.size()`, alphabet `[A-Za-z0-9_-]`, `n < 2044` |
| 4+n | `2044-n` | `0x00` — `memset(0)` fait avant le `memcpy` |

`get()` lève (`fmt::throw_exception`) si `hash.size() + 4 > 2048` : garde interne,
jamais atteignable si les hash sont les nôtres (`music_selection_context_<n>`,
`:71-75`).

### 4.2 `set()` (`cellMusicSelectionContext.cpp:12-38`)

Ordre exact, et c'est lui qui décide du code dans l'évènement :

1. `memcmp(in.data, "SUS\0", 4) != 0` → `false`. **4 octets comparés** : un blob
   dont `data[3]` n'est pas 0 est refusé même si les trois premiers octets sont bons.
2. hash = octets `[4 .. premier NUL)` du blob (tout le reste si aucun NUL).
3. hash vide, ou un caractère hors `[A-Za-z0-9_-]` → `false`.
4. `hash = <hash>` puis `load_playlist()` → `false` si le YAML
   `<cache_dir>/cache/playlists/<hash>.yml` est absent, illisible, d'une autre
   `Version` que `"1.0"`, d'un autre `FileType` que `"Music Playlist"`, ou sans
   `Tracks` en séquence. Sinon `valid = true`.

`set()` **ne remet pas `valid` à `false`** en entrant : c'est le piège §8.3.

### 4.3 `get()` (`:40-56`)

Écrit le blob décrit en 4.1 et **rien d'autre** : la playlist, le mode de répétition,
`first_track` et `current_track` ne sont pas sérialisés. Le blob est un *handle*
sur un fichier de cache, pas une copie de l'état.

### 4.4 `find_content_id` (`cellSearch.cpp:2120-2295`)

| entrée | sortie |
|---|---|
| `contents_id == 0` | `CELL_MUSIC_ERROR_PARAM = 0x8002C102` (inatteignable depuis `GetContentsId2`, qui a déjà testé) |
| contenu trouvé dans `content_id_map` | 16 octets écrits + `CELL_OK` |
| contenu reconstruit par balayage de `/dev_hdd0/music` | 16 octets écrits + `CELL_OK` |
| playlist vide (aucun contenu sélectionné) | `CELL_SEARCH_ERROR_CONTENT_NOT_FOUND = 0x8002C80A`, **rien n'est écrit** |
| playlist non vide mais aucun hash ne correspond | idem `0x8002C80A` |

Détails qui comptent pour une réimplémentation :

- le point de départ est `first_track`, pas `current_track` (`:2130`) ;
- pour un `MUSICLIST`, le hash est celui du **dossier parent** de chaque piste ;
  les pistes consécutives de même hash sont sautées (`:2138-2145`) ;
- le balayage manuel appelle `utils::get_media_info(...)` sur chaque fichier
  (`:2255`) : **c'est de l'ffmpeg**, donc non portable (§7.3) ;
- playlist vide → la boucle ne s'exécute pas, `hash` reste `0`, le balayage ne
  peut rien trouver : le retour est `0x8002C80A` par construction.

Le code d'erreur appartient à l'énumération de `cellSearch` (`0x8002C8xx`), pas à
celle de `cellMusicDecode` (`0x8002C1xx`). Le remapper serait changer le contrat.

---

## 5. Table complète des codes et des constantes

### 5.1 Codes de retour (`cellMusicDecode.h:4-20`)

| nom | valeur | rendu par, dans ce module |
|---|---|---|
| `CELL_MUSIC_DECODE_CANCELED` | `1` | `SelectContents2` seulement (pas dans les 7) — positif, ce n'est pas une erreur |
| `CELL_MUSIC_DECODE_DECODE_FINISHED` | `0x8002C101` | **jamais** rendu par aucune des 7 |
| `CELL_MUSIC_DECODE_ERROR_PARAM` | `0x8002C102` | `Initialize2`, `Read2`, `SetDecodeCommand2`, `GetDecodeStatus2`, `SetSelectionContext2`, `GetContentsId2` (nul / hors plage / `reqSize==0`) |
| `CELL_MUSIC_DECODE_ERROR_BUSY` | `0x8002C103` | **jamais rendu** |
| `CELL_MUSIC_DECODE_ERROR_NO_ACTIVE_CONTENT` | `0x8002C104` | jamais rendu |
| `CELL_MUSIC_DECODE_ERROR_NO_MATCH_FOUND` | `0x8002C105` | jamais rendu |
| `CELL_MUSIC_DECODE_ERROR_INVALID_CONTEXT` | `0x8002C106` | `SetSelectionContext2`, **dans `param` de l'évènement 5**, jamais dans `r3` |
| `CELL_MUSIC_DECODE_ERROR_DECODE_FAILURE` | `0x8002C107` | `Read2` quand le décodeur est en erreur |
| `CELL_MUSIC_DECODE_ERROR_NO_MORE_CONTENT` | `0x8002C108` | `SetDecodeCommand2`, **dans `param` de l'évènement 4** ; aussi `r3` de `set_decode_command` en interne |
| `CELL_MUSIC_DECODE_DIALOG_OPEN` | `0x8002C109` | jamais (dialogue) |
| `CELL_MUSIC_DECODE_DIALOG_CLOSE` | `0x8002C10A` | jamais (dialogue) |
| `CELL_MUSIC_DECODE_ERROR_NO_LPCM_DATA` | `0x8002C10B` | `Read2` : `size == 0` ou `read_size == 0` |
| `CELL_MUSIC_DECODE_NEXT_CONTENTS_READY` | `0x8002C10C` | jamais émis (l'évènement 7 n'existe que dans l'énumération) |
| `CELL_MUSIC_DECODE_ERROR_GENERIC` | `0x8002C1FF` | `SetDecodeCommand2`, `SetSelectionContext2` quand `func == 0` ; `SelectContents2` |

Plus, rendus par `GetContentsId2` parce qu'ils viennent de `cellSearch.h:18,27` :
`CELL_SEARCH_ERROR_CONTENT_NOT_FOUND = 0x8002C80A`, et
`CELL_MUSIC_ERROR_PARAM = 0x8002C102` (même valeur que `DECODE_ERROR_PARAM`,
`cellMusic.h:12`).

Les noms `CELL_MUSIC_DECODE2_ERROR_*` n'existent pas dans la référence : l'en-tête
dit « CELL_MUSIC_DECODE2 codes are omitted if they are identical » (`:3`). Les
valeurs de la famille `2` sont donc celles du tableau ci-dessus — il n'y a aucune
preuve d'une valeur différente, et il ne faut pas en inventer.

### 5.2 Constantes (`cellMusicDecode.h:23-66`)

| nom | valeur |
|---|---|
| `CELL_MUSIC_DECODE_EVENT_STATUS_NOTIFICATION` | 0 |
| `..._EVENT_INITIALIZE_RESULT` | 1 |
| `..._EVENT_FINALIZE_RESULT` | 2 |
| `..._EVENT_SELECT_CONTENTS_RESULT` | 3 |
| `..._EVENT_SET_DECODE_COMMAND_RESULT` | 4 |
| `..._EVENT_SET_SELECTION_CONTEXT_RESULT` | 5 |
| `..._EVENT_UI_NOTIFICATION` | 6 |
| `..._EVENT_NEXT_CONTENTS_READY_RESULT` | 7 |
| `CELL_MUSIC_DECODE_MODE_NORMAL` / `CELL_MUSIC_DECODE2_MODE_NORMAL` | 0 / 0 |
| `CELL_MUSIC_DECODE_CMD_STOP` | 0 |
| `..._CMD_START` | 1 |
| `..._CMD_NEXT` | 2 |
| `..._CMD_PREV` | 3 |
| `CELL_MUSIC_DECODE_STATUS_DORMANT` | 0 |
| `..._STATUS_DECODING` | 1 |
| `CELL_MUSIC_DECODE_POSITION_NONE` | 0 |
| `..._POSITION_START` | 1 |
| `..._POSITION_MID` | 2 |
| `..._POSITION_END` | 3 |
| `..._POSITION_END_LIST_END` | 4 |
| `CELL_MUSIC_DECODE2_SPEED_MAX` | 0 |
| `CELL_MUSIC_DECODE2_SPEED_2` | 2 |
| `CELL_MUSIC_DECODE2_MIN_BUFFER_SIZE` | `448 * 1024` = **458 752** |
| `CELL_MUSIC_DECODE2_MANAGEMENT_SIZE` | `64 * 1024` = 65 536 (jamais utilisé par ces 7) |
| `CELL_MUSIC_DECODE2_PAGESIZE_64K` | 65 536 (jamais utilisé) |
| `CELL_MUSIC_DECODE2_PAGESIZE_1M` | 1 048 576 (jamais utilisé) |
| `CELL_MUSIC_SELECTION_CONTEXT_SIZE` | 2048 (`cellMusic.h:131`) |
| `CELL_SEARCH_CONTENT_ID_SIZE` | 16 (`cellSearch.h:28`) |

---

## 6. Les règles de validation d'`Initialize2`, chiffrées

Une seule expression, cinq refus, tous rendant `0x8002C102` (`:468-470`) :

| # | règle | bornes exactes | test proposé |
|---|---|---|---|
| 1 | `mode == CELL_MUSIC_DECODE2_MODE_NORMAL` | `0` | `mode = 1` → refus ; `0` → passe |
| 2 | `spuPriority ∈ [0x10, 0xFF]` | **240 valeurs**, calcul `(u32)(p - 0x10) <= 0xEF` | `0x0F` et `0x100` → refus ; `0x10` et `0xFF` → passent ; `-1` → refus (wrap) |
| 3 | `bufSize >= CELL_MUSIC_DECODE2_MIN_BUFFER_SIZE` | **458 752** octets | `458 751` → refus ; `458 752` → passe ; négatif → refus |
| 4 | `func != 0` | adresse d'`.opd` invitée | `0` → refus |
| 5 | `speed ∈ {SPEED_MAX, SPEED_2}` | **0 ou 2** | `1` et `-1` → refus ; `0` et `2` → passent |

Non validés, et il ne faut pas ajouter de refus : `container` (quelconque, y
compris non aligné), `userData` (nul accepté), l'état déjà initialisé (aucun
`BUSY`), `bufSize` au-delà du minimum (`458 753` passe), l'alignement de `func`.

---

## 7. Ce qui repose sur un décodeur audio réel

Trois dépendances, de natures différentes. Les nommer séparément évite de refuser
trop large.

### 7.1 `Read2` — dépend du **décodeur** (production de LPCM)

Tout le corps est `utils::audio_decoder` : `size()`, `read()`,
`get_start_time_ms()`, `track_fully_decoded()`, `set_next_index()`,
`has_error()`, `clear()`, `wake_up()` (`media_utils.h:60-96`). Sans codec, il n'y
a **aucun octet de LPCM à rendre** ; répondre `CELL_OK` avec `readSize = 0` et
`reqSize` octets de silence est exactement le faux succès que la règle du dépôt
interdit — pire que le stub, parce que le titre mélangera du silence en croyant
avoir de l'audio.

**Refus nommé recommandé**, calqué sur la branche `has_error()` de RPCS3
(`:192-195`), ce qui garde la forme des sorties exacte :

```
r3 = 0x8002C107  (CELL_MUSIC_DECODE_ERROR_DECODE_FAILURE)
*position  = 0   (POSITION_NONE)
*readSize  = 0
*startTime = 0
LOG_WARN("cellMusicDecode",
  "cellMusicDecodeRead2: no audio decoder in this runtime (LPCM 48k/float32/2ch "
  "cannot be produced) -> DECODE_FAILURE 0x8002C107")
```

Les trois écritures sont celles de RPCS3 juste avant son test `has_error()`, donc
rien n'est inventé ; et le code est un code que la console peut rendre. Ne pas
rendre `CELL_OK`.

### 7.2 `SetDecodeCommand2` — dépend du décodeur pour 3 commandes sur 4

`STOP` ne fait qu'arrêter et poser `DORMANT` : **réel, portable**.
`START` / `NEXT` / `PREV` appellent `decode()` et `set_next_index()` : sans
décodeur, il n'y a rien à démarrer.

Recommandation, la seule qui ne mente pas dans les deux sens :

| commande | `r3` | état | évènement 4, `param` | log |
|---|---|---|---|---|
| `STOP` (0) | `0` | `DORMANT`, `CMD_STOP`, `read_pos = 0` | `0` | normal |
| `START` (1) | `0` | **reste `DORMANT`** (ne pas mentir avec `DECODING`) | `0x8002C107` | `SetDecodeCommand2: START needs the audio decoder -> DECODE_FAILURE` |
| `NEXT` (2) / `PREV` (3) | `0` | reste `DORMANT` | `0x8002C107` | idem, avec le numéro de commande |
| hors `0..3` | `0x8002C102` | inchangé | **aucun** | — |
| `func == 0` | `0x8002C1FF` | inchangé | **aucun** | — |

`r3 = 0` est le contrat de la console (l'échec voyage dans l'évènement) ; c'est
donc `param` qui porte le refus, et le log qui le nomme. Le seul écart assumé avec
RPCS3 est `decode_status` : RPCS3 passerait à `DECODING`, nous restons `DORMANT`
parce que rien ne décode — à écrire dans le commentaire du handler.

### 7.3 `GetContentsId2` — dépend de `cellSearch` **et** d'ffmpeg

`find_content_id` a besoin de `content_id_map` (rempli par `cellSearch`) et, pour
un contenu non encore indexé, de `utils::get_media_info` sur chaque fichier de
`/dev_hdd0/music` (`cellSearch.cpp:2255`). C'est de l'ffmpeg pur.

| cas | traitement |
|---|---|
| playlist vide (le seul atteignable aujourd'hui, §8.2) | `0x8002C80A`, rien écrit — c'est la **vérité** : aucun contenu n'est sélectionné, et c'est ce que RPCS3 rend dans ce cas |
| playlist non vide mais pas de `content_id_map` | refus nommé `0x8002C8FF` (`CELL_SEARCH_ERROR_GENERIC`) + `LOG_WARN("cellMusicDecode", "GetContentsId2: no cellSearch content map / no media probe -> SEARCH_ERROR_GENERIC")` |

Ne pas écrire 16 octets de zéros et rendre `CELL_OK` : l'invité s'en servirait
comme identifiant.

### 7.4 Ce qui **ne** dépend de rien

`Initialize2`, `Finalize2`, `GetDecodeStatus2`, `GetSelectionContext2` : purs
champs d'état. `SetSelectionContext2` ne dépend ni du codec ni d'ffmpeg, mais d'un
**format de blob** inconnu (§4) — c'est un autre problème, traité en §8.2.

---

## 8. Cinq pièges (plus trois de second rang)

### 8.1 Le blob de contexte n'est pas du firmware : `SetSelectionContext2` refuse tout vrai contexte

`set()` exige les 4 octets `53 55 53 00` en tête, puis un hash ASCII qui désigne
un YAML de **notre** cache. Un contexte construit par le firmware du jeu ne peut
pas satisfaire ce test : le handler rendra `CELL_OK` et l'évènement 5 portera
`0x8002C106` **à chaque appel**. Et `ssx` n'importe ni `SelectContents2`
(`C22563C4`) ni `GetSelectionContext2` (`F91639F9`) : rien dans les 7 imports ne
peut produire un blob valide. `GetContentsId2` restera donc sur
`0x8002C80A` (playlist vide) tant que le format réel n'est pas connu.

Traitement qui ne devine rien : rendre ce que RPCS3 rend, **et** journaliser les
premiers octets du blob refusé (RPCS3 a `context_to_hex`, `:77-87`, pour ça), afin
que le prochain run montre le format au lieu de le supposer. Ne pas « accepter
tout blob » pour faire passer le jeu : le YAML n'existerait pas et la playlist
serait vide de toute façon, mais l'erreur aurait été déplacée.

### 8.2 `CELL_OK` avec l'échec ailleurs, et `CELL_OK` sans aucun callback

Trois fonctions rendent `CELL_OK` alors que le résultat utile est ailleurs :

- `SetDecodeCommand2` : `CELL_OK`, et `param = 0x8002C108` (`NO_MORE_CONTENT`)
  quand on est au bout de la playlist.
- `SetSelectionContext2` : `CELL_OK`, et `param = 0x8002C106` quand le blob est
  invalide.
- `Finalize2` sans `func` : `CELL_OK` et **rien n'est posté du tout**.

À l'inverse, `Read2`, `GetDecodeStatus2` et `GetContentsId2` rendent un code
significatif dans `r3` et **n'émettent jamais d'évènement**. Un test qui attend un
callback après `Read2` bloque indéfiniment ; un correctif qui ajoute un évènement
là où la console n'en met pas casse le titre autrement.

### 8.3 Le statut initial est `DORMANT`, et les accesseurs ne testent pas `func`

`decode_status` vaut `0` dès la construction (`:49`). `GetDecodeStatus2` et
`GetContentsId2` **ne vérifient pas `func`** : ils répondent avant `Initialize2`,
et `GetDecodeStatus2` répond `0`, qui est indiscernable d'un « dormant » légitime.
Le port actuel n'a même pas ce champ : il répondrait `0` par accident, ce qui est
la bonne valeur pour la mauvaise raison. Il faut un état réel avec
`decode_status = DORMANT` et `decode_command = CMD_STOP` initialisés
explicitement, sinon la valeur correcte dépendra du zéro du `static`.

Second effet du même genre : `music_selection_context::set()` écrit `hash` avant
`load_playlist()` et ne remet pas `valid` à `false` en entrant. Un `set` qui échoue
après un `set` réussi laisse `valid = true` avec une playlist **vidée** — un état
incohérent que seul un `valid = false` en tête de `set` évite.

### 8.4 L'ordre des contrôles change le code rendu (pointeur avant `func`, pointeur avant zéro des sorties)

- `SetSelectionContext2(0)` → `0x8002C102`, même non initialisé.
  `SetSelectionContext2(blob)` non initialisé → `0x8002C1FF`. Inverser les deux
  tests change quelle erreur un titre non initialisé reçoit.
- `SetDecodeCommand2` valide la **plage** avant de tester `func` : `SetDecodeCommand2(9)`
  rend `PARAM` et non `GENERIC` sur un module non initialisé.
- `Read2` teste les pointeurs et `reqSize`, puis écrit `NONE/0/0`, puis seulement
  regarde le décodeur. Donc **sur `PARAM` rien n'est écrit**, et sur *toutes* les
  autres erreurs les sorties sont déjà à zéro. Un handler qui zérote d'abord les
  sorties puis valide rend un `PARAM` qui a modifié la mémoire de l'invité : ce
  n'est pas ce que fait la référence.

### 8.5 `reqSize` est un `u64` dans un registre, et `param` est un `u32` zéro-étendu

`a32(ctx, 2)` sur `Read2` lit les 32 bits bas d'un `u64` : un `reqSize` de
`0x1_0000_0000` deviendrait `0` → `0x8002C102` au lieu d'une lecture. Utiliser
`a64(ctx, 2)` (`common.h:15`).

Symétriquement, `vm::addr_t(code)` est un `u32` : `param = 0x8002C108` doit
arriver dans r4 comme `0x000000008002C108`, **pas** comme
`0xFFFFFFFF8002C108`. Passer
`static_cast<uint64_t>(static_cast<uint32_t>(code))`, jamais un `int64_t` négatif
que `ret`/`call_guest` signeraient.

### Trois pièges de second rang

- **`END` n'est annoncé que si le décodeur a fini *et* que le reste tient dans
  une lecture** (`:214`) : `position = MID` tant que `!track_fully_decoded()`,
  même si `size_left <= reqSize`. Un handler qui ne regarde que `size_left`
  annonce `END` un appel trop tôt.
- **`END_LIST_END` a un effet de bord** : il force la commande `STOP` et le statut
  `DORMANT` (`:258-264`) alors que `END` laisse le statut à `DECODING` (`:265-271`).
  Ce n'est pas une simple valeur de sortie.
- **`GetContentsId2` rend un code de `cellSearch`** (`0x8002C80A`) là où tout le
  reste du module rend des `0x8002C1xx`. Le remapper en
  `CELL_MUSIC_DECODE_ERROR_NO_ACTIVE_CONTENT` (tentant : « pas de contenu actif »)
  est une invention ; la référence ne le fait pas.

---

## 9. Annexe : les voisins, pour ne pas les confondre

| fonction | NID | particularité |
|---|---|---|
| `cellMusicDecodeGetSelectionContext2` | `F91639F9` | `!context` → `PARAM` ; écrit `*context = get()` (blob `SUS`+hash) ; `CELL_OK` ; **pas d'évènement** ; aucun test de `func` |
| `cellMusicDecodeInitialize2SystemWorkload` | `B641168E` | `mode`, `!func`, `(u32)(spuUsageRate - 1) > 99`, `bufSize < MIN`, `!spurs`, `!priority` → `PARAM` ; **ne valide pas `attr`** ; stocke `func`/`userData` **sans** `speed` ; poste `INITIALIZE_RESULT` avec `param = 0` |
| `cellMusicDecodeSelectContents2` | `C22563C4` | sans `func` → `0x8002C1FF` ; ouvre le dialogue média ; poste `SELECT_CONTENTS_RESULT` avec `0` ou `CELL_MUSIC_DECODE_CANCELED = 1` — dépend d'un dialogue et d'ffmpeg, hors périmètre |
| `cellMusicDecodeInitialize` | `…` (famille non-`2`) | mêmes règles que `Initialize2` sans `speed`/`bufSize` |

---

## Ce qui reste à mesurer

Trois choses, dans l'ordre où elles bloquent.

1. **Le blob que `ssx` passe à `SetSelectionContext2`.** C'est le seul point qui
   décide si le module peut faire autre chose que refuser. La mesure est un
   `LOG_WARN` de 64 octets en hexadécimal (ou des 2048, une fois) sur le chemin
   `0x8002C106`, plus le journal du run : si les 4 premiers octets ne sont pas
   `53 55 53 00`, la réponse est « jamais valide » et la décision d'implémenter
   un format firmware se prend sur ces octets, pas sur une hypothèse. Le second
   indice à relever dans le même run : `ssx` appelle-t-il `GetContentsId2` avant
   ou après `SetSelectionContext2` ? Cela dit si l'échec est fatal ou seulement
   bruyant.
2. **Si `ssx` attend un évènement après `Read2`.** `Read2` n'en émet aucun ;
   un titre qui boucle sur `cellSysutilCheckCallback` après un `Read2` en erreur
   le fera quand même. La mesure : compter les appels `Read2` et les évènements 4
   dans le journal, et vérifier que le titre ne se bloque pas sur une file vide.
   C'est ce qui dira si le refus `0x8002C107` de §7.1 laisse le titre tourner ou
   l'arrête net — et donc s'il faut préférer `0x8002C10B` (`NO_LPCM_DATA`), que
   RPCS3 rend aussi, dans le même chemin de code.
3. **La valeur de `speed` réellement demandée par `ssx`** (`0` ou `2`) **et si
   `bufSize` est exactement `448*1024`.** RPCS3 accepte les deux vitesses et
   ignore `speed` ; la mesure ne change pas le handler, mais elle dira si le titre
   a pris le chemin « small-memory decoding » que le TODO `:84` mentionne — et
   donc si le prochain blocage est là.

Et une mesure de non-régression, à faire dans le même run : la ligne
`Initialize2 … INITIALIZE_RESULT queued` doit rester présente et
`unimplemented … cellMusicDecodeUtility::…` doit rester absente pour les six
nouvelles fonctions — c'est-à-dire que chaque refus nommé doit apparaître **sous
son propre nom** dans le journal, jamais sous `unimplemented`, sans quoi le
handler ne résout pas et le port est mort sans le dire.
