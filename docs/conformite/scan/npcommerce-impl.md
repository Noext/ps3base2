# sceNpCommerce2 — les 16 refus, confrontés à la référence

> **Mis a jour le 2026-12-11** : les 16 refus ont ete remplaces. `console-map`
> donne **42/42** imports `sceNpCommerce2` servis par des corps reels ; il reste
> 10 refus nommes, sur des NIDs qu'aucun des quatre jeux n'importe
> (`EmptyStoreCheck*`, `GetPrice`, `GetContentRating*`, `DoServiceList*`,
> `GetStoreBrowseUserdata`). Les tableaux (a)/(b)/(c) restent la justification
> des contrats, mais « 16 refus » n'est plus l'etat.
> Source : `runtime/src/hle/sceNpCommerce2.cpp:683-692`, `console-map.json`.

Lecteur : `runtime/src/hle/sceNpCommerce2.cpp` (worktree `hle-conformite`, commit `0f120562`)
contre `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/sceNpCommerce2.cpp` + `.h`.
Aucun code copié, aucune modification du dépôt.

**Résultat en une ligne : 12 des 16 refus peuvent être remplacés par le contrat de la
référence, 4 sont de vrais flux asynchrones sans corps et gardent un refus — mais nommé
avec un code du module, pas `CELL_ENOSYS`. Aucune des 16 n'est de la classe (c).**

---

## 1. Classement (a) / (b) / (c)

### (a) — répondent un code utile hors ligne, sans réseau : **12**

| # | export | NID | code hors ligne | écrit |
|---|--------|-----|-----------------|-------|
| 1 | `DestroyGetProductInfoListResult` | `F6139B58` | `CELL_OK` inconditionnel | rien |
| 2 | `GetProductInfoListCreateReq` | `E1E7B5AC` | `NOT_INITIALIZED` / `INVALID_ARGUMENT` / `CTX_NOT_FOUND` / `CELL_OK` | **rien** |
| 3 | `GetProductInfoListStart` | `9CDE07CC` | `NOT_INITIALIZED` / `INVALID_ARGUMENT` / `CELL_OK` | rien |
| 4 | `GetProductInfoListGetResult` | `146618DF` | `NOT_INITIALIZED` / `INSUFFICIENT_BUF_SIZE` / `INVALID_ARGUMENT` / `CELL_OK` | **rien** |
| 5 | `InitGetProductInfoListResult` | `E0F90E44` | `NOT_INITIALIZED` / `INVALID_ARGUMENT` / **`INVALID_RESULT_DATA`** | **rien** |
| 6 | `GetGameProductInfoFromGetProductInfoListResult` | `D9956CE7` | `NOT_INITIALIZED` / `INVALID_ARGUMENT` / `CELL_OK` | **rien** |
| 7 | `GetBGDLAvailability` | `3D627D81` | `NOT_INITIALIZED` / `INVALID_ARGUMENT` / `CELL_OK` | **1 octet = 0** |
| 8 | `SetBGDLAvailability` | `A5A863FE` | `NOT_INITIALIZED` / `CELL_OK` | rien (argument ignoré) |
| 9 | `DoCheckoutFinishAsync` | `D43A130E` | `NOT_INITIALIZED` / `CTX_NOT_FOUND` / `CELL_OK` | rien |
| 10 | `DoProductBrowseFinishAsync` | `B23E3BD1` | idem #9 | rien |
| 11 | `DoDlListFinishAsync` | `410D42BE` | idem #9 | rien |
| 12 | `DoProductCodeFinishAsync` | `A9F945B3` | idem #9 | rien |

Les quatre `*FinishAsync` sont en (a) et non en (b) : leur corps de référence ne fait que
valider l'init et le contexte puis rendre `CELL_OK` ; ils ne **créent** aucune attente.
C'est le couple `Start` qui arme l'attente, pas le `Finish` qui la clôt.

### (b) — arment un flux dont la complétion n'arrive que par le handler et le réseau : **4**

| # | export | NID | corps de référence | pourquoi (b) |
|---|--------|-----|--------------------|--------------|
| 13 | `DoCheckoutStartAsync` | `104551A6` | validation puis `CELL_OK` | promet `EVENT_DO_CHECKOUT_STARTED` (0x21) → `SUCCESS`/`BACK`/`FINISHED` (0x22-0x24) |
| 14 | `DoProductBrowseStartAsync` | `9825A0FC` | validation puis `CELL_OK` | promet `0x41-0x45` |
| 15 | `DoDlListStartAsync` | `6CA9EFD4` | validation puis `CELL_OK` | promet `0x31/0x32/0x34` |
| 16 | `DoProductCodeStartAsync` | `DE7AB33D` | validation puis `CELL_OK` | promet `0x51-0x54` |

Le `CELL_OK` de la référence n'est pas un mensonge sur l'état : c'est un « requête
acceptée » dont la réponse n'arrive jamais. Il n'y a **rien** dans la référence qui
remplisse la promesse hors ligne — d'où (b) et non (a).

### (c) — écrivent des données statiques depuis un fichier local : **0**

Il n'existe aucun catalogue local, ni chez la référence, ni ici. Démonstration en §4.
La seule écriture « statique » du lot est `*bgdlAvailability = false` (1 octet, un
drapeau, pas une donnée de catalogue) — classée (a).

### Répartition par titre (mesurée, `docs/conformite/data/console-map.json`)

- `ssx` importe **les 16** (`games.ssx.rows`, module `sceNpCommerce2`, 41 imports).
- `lego` en importe **2** : `DoProductBrowseStartAsync` + `DoProductBrowseFinishAsync`
  (`9825A0FC`, `B23E3BD1`) — et **pas** `Term`. Ses 6 imports Commerce2 sont :
  `Init`, `DestroyCtx`, `DoProductBrowseStartAsync`, `DoProductBrowseFinishAsync`,
  `CreateCtx`, `ExecuteStoreBrowse`.
- `rc2`, `gta` : 0 import.

Conséquence de priorité : la paire **ProductBrowse** est le seul point (b) qui touche
`lego`, donc le seul dont le choix `CELL_OK` / refus change quelque chose pour un titre
déjà mesuré.

---

## 2. Contrats exacts de la classe (a) — ce qui est à implémenter

Toutes les lignes citées sont `refs/rpcs3/.../Modules/sceNpCommerce2.cpp`. Le premier
contrôle de chaque fonction est **toujours** l'init, sauf #1.

### #1 `DestroyGetProductInfoListResult(vm::ptr<SceNpCommerce2GetProductInfoListResult> result)` — :684-688

```
aucun contrôle (ni init, ni argument)
return CELL_OK;
```
C'est le jumeau exact de `DestroyGetCategoryContentsResult` (:498-502), déjà implémenté
chez nous (`Module::destroy_result()`). Rien à écrire, et surtout pas de check d'init :
un `Destroy` après `Term` rend `CELL_OK`.

### #2 `GetProductInfoListCreateReq(u32 ctx_id, vm::ptr<u32> req_id)` — :597-614

Ordre : `!init` → `!req_id` → `!ctx`.
```
if (!com2_init_)                 return 0x80023001;  // NOT_INITIALIZED
if (!req_id)                     return 0x80023003;  // INVALID_ARGUMENT
if (!find_ctx(ctx_id))           return 0x8002300c;  // CTX_NOT_FOUND
return 0;                        // et *req_id N'EST PAS écrit
```
Différence avec son jumeau catégorie (`GetCategoryContentsCreateReq`, :359-372), qui
**ne vérifie pas le contexte** : ici `get_commerce2_context(ctx_id)` est bien appelé et un
id absent rend `CTX_NOT_FOUND`.

### #3 `GetProductInfoListStart(u32 req_id, vm::cpptr<char> productIds, u32 productNum)` — :616-629

```
if (!com2_init_)                                     return 0x80023001;
if (!productIds || !productNum || productNum > 60)    return 0x80023003;  // GETPRODLIST_MAX_COUNT
return 0;
```
`req_id` **n'est jamais examiné** (pas de recherche de requête, pas de `REQ_NOT_FOUND`).
`productNum == 0` est refusé ici (contrairement à `DoCheckoutStartAsync`).

### #4 `GetProductInfoListGetResult(u32 req_id, vm::ptr<void> buf, u32 buf_size, vm::ptr<u32> fill_size)` — :631-644

```
if (!com2_init_)            return 0x80023001;
if (buf_size < 262144)      return 0x80023018;  // INSUFFICIENT_BUF_SIZE = RECV_BUF_SIZE
// get_result (:389-397) :
if (!buf || !buf_size || !fill_size) return 0x80023003;
return 0;                    // *fill_size et buf NE SONT PAS écrits
```
Le seuil est `SCE_NP_COMMERCE2_RECV_BUF_SIZE` (0x40000), pas la taille attendue par
l'appelant. `req_id`, encore une fois, n'est pas regardé.

### #5 `InitGetProductInfoListResult(ptr result, ptr data, u32 data_size)` — :646-667

```
if (!com2_init_)                              return 0x80023001;
if (!result || !data || !data_size)           return 0x80023003;
error = check_and_get_data(data, data_size);  // :82-92
if (error < 0) return error;                  // TOUJOURS 0x80023014
// tout ce qui suit est inatteignable : memset(result, 0, 44) puis initialize_common_data(...)
```
`check_and_get_data` rend `INVALID_RESULT_DATA` (0x80023014) pour `data_size < 60`, puis
`INVALID_RESULT_DATA` pour tout le reste (`// TODO: check and extract data` + `if (true)`).
Contrat : `INVALID_RESULT_DATA`, **zéro octet écrit dans `result`**, y compris le
`commonData` (version 2, `buf_head`, `data`, `data_size`) qui n'est rempli qu'après le
retour d'erreur. C'est la même décision que celle déjà prise pour
`InitGetCategoryContentsResult` chez nous.

### #6 `GetGameProductInfoFromGetProductInfoListResult(ptr result, u32 index, ptr gameProductInfo)` — :669-682

```
if (!com2_init_)                       return 0x80023001;
if (!result || !gameProductInfo)       return 0x80023003;
return 0;                              // index ignoré, gameProductInfo JAMAIS écrit
```
`index` n'est pas borné (pas de `countOfProductInfo`, donc pas de `INVALID_INDEX`). Un
`CELL_OK` avec une sortie intacte est le contrat : si l'appelant lit `gameProductInfo`
sans vérifier autre chose, il lit ce qu'il avait mis.

### #7 `GetBGDLAvailability(vm::ptr<b8> bgdlAvailability)` — :971-986

```
if (!com2_init_)          return 0x80023001;
if (!bgdlAvailability)    return 0x80023003;
*bgdlAvailability = false; // UN octet (b8), puis
return 0;
```
C'est la seule fonction du lot qui écrit une valeur : `false` = BGDL indisponible, ce qui
est vrai hors ligne. La valeur écrite est le `TODO` de la référence (`false`, pas 0).

### #8 `SetBGDLAvailability(b8 bgdlAvailability)` — :988-998

```
if (!com2_init_) return 0x80023001;
return 0;                 // l'argument est ignoré, aucun état stocké
```
Aucun magasin de valeur : `Get` rendra toujours `false` même après un `Set(true)`. Ne pas
« corriger » cela en mémorisant le drapeau — ce serait un état que la référence n'a pas.

### #9-#12 `DoCheckoutFinishAsync` / `DoProductBrowseFinishAsync` / `DoDlListFinishAsync` / `DoProductCodeFinishAsync` (`u32 ctx_id`) — :797-811, :841-855, :896-910, :955-969

Les quatre corps sont identiques, octet pour octet :
```
if (!com2_init_)        return 0x80023001;
if (!find_ctx(ctx_id))  return 0x8002300c;
return 0;
```
Aucun événement, aucune écriture, aucun `REQ_NOT_FOUND`.

---

## 3. Classe (b) — ce qu'il faut faire, nommément

### Ce que fait la référence pour les quatre `*StartAsync`

Les quatre valident, puis rendent `CELL_OK` et **ne font rien d'autre** : pas de requête
créée, pas de callback armé, pas d'écriture. Le seul flux de la référence qui arme
réellement un callback est `EmptyStoreCheckStart` (:200-232, `sysutil_register_cb` →
`EVENT_EMPTY_STORE_CHECK_DONE`) — il n'est pas dans notre lot, et il n'attend pas le
réseau non plus : il répond immédiatement.

Donc : **rien dans la référence ne complète jamais un `*StartAsync`.** Un titre qui teste
le code de retour voit `CELL_OK` et attend ; un titre qui n'attend que l'événement attend
pour toujours. `CELL_ENOSYS` ne vaut pas mieux pour lui, mais il vaut mieux pour le
diagnostic — le log nomme l'appelant, et aucun `r3=0` mensonger ne circule.

### Proposition : garder le refus, changer le code et le nom

Le code actuel `0x80010003` (`CELL_ENOSYS`) est hors vocabulaire de `sceNpCommerce2` : un
titre qui aiguille sur `SCE_NP_COMMERCE2_ERROR_*` ne peut pas l'interpréter. Le code du
module qui dit exactement la vérité est `SCE_NP_COMMERCE2_ERROR_SERVER_MAINTENANCE`
(`0x80023016`) — « le magasin n'est pas joignable », celui que la référence emploie déjà
pour `GetCategoryInfo` (:449-450, « Hack to stop crashes in some games ») et que notre
implémentation rend déjà.

```
DoCheckoutStartAsync      0x80023016  SCE_NP_COMMERCE2_ERROR_SERVER_MAINTENANCE
DoProductBrowseStartAsync 0x80023016  idem
DoDlListStartAsync        0x80023016  idem
DoProductCodeStartAsync   0x80023016  idem
```
Le message de log doit porter le nom de l'export **et** la raison, par exemple :
`sceNpCommerce2DoProductBrowseStartAsync: store flow needs PSN -> SCE_NP_COMMERCE2_ERROR_SERVER_MAINTENANCE (0x80023016)`.

### Variante à ne retenir que sur mesure

`CELL_OK` + `sysutil_post` d'un `SCE_NP_COMMERCE2_EVENT_REQUEST_ERROR` (0x0001) avec
`error_code = 0x80023016`. C'est le comportement qu'aurait une console dont la requête
échoue, et il débloque l'appelant au lieu de le laisser attendre. **Mais** la référence ne
livre jamais `REQUEST_ERROR` (aucune occurrence de cette constante dans le `.cpp`), donc
ce serait une invention documentée par l'énumération seule. À ne faire qu'après avoir
montré, dans le lift de `ssx`/`lego`, que l'appelant teste le code de retour de `Start`
(au lieu d'attendre l'événement) : si `r3` est testé, la variante `SERVER_MAINTENANCE`
suffit et est plus sûre ; s'il n'est pas testé, la variante événement est la seule qui
évite le blocage. Ce test n'a pas été fait ici (lecture seule, pas de build).

### Si l'on implémente quand même la validation avant le refus

Elle est utile en soi : elle rend les vrais `INVALID_*` aux appelants fautifs. Ordres
exacts, tous à reproduire avant de rendre `SERVER_MAINTENANCE` :

- `DoCheckoutStartAsync(ctx, sku_ids, sku_num, container)` :766-795
  `!init` ; `sku_num > 16` → `INVALID_SKU_NUM` (0x80023008) ; **boucle** `i < sku_num` :
  `!sku_ids || !sku_ids[i] || !sku_ids[i][0]` → `INVALID_SKUID` (0x80023007) ; `!ctx` →
  `CTX_NOT_FOUND`. Noter que `sku_num == 0` passe la boucle sans rien tester → la
  référence accepte une liste vide.
- `DoProductBrowseStartAsync(ctx, product_id, container, param)` :813-839
  `!init` ; `!product_id || !product_id[0]` → `INVALID_ARGUMENT` ; **`param &&`
  `param->size != 4`** → `INVALID_SIZE` (0x8002301c) ; `!ctx` → `CTX_NOT_FOUND`.
  Un `param` nul est accepté.
- `DoDlListStartAsync(ctx, service_id, sku_ids, sku_num, container)` :857-894
  `!init` ; `sku_num > 16` → `INVALID_SKU_NUM` ; si `sku_num == 0` → `!service_id` donne
  `INVALID_ARGUMENT` ; sinon boucle `INVALID_SKUID` (et `service_id` n'est **pas**
  validé dans cette branche) ; `!ctx` → `CTX_NOT_FOUND`.
- `DoProductCodeStartAsync(ctx, container, param)` :912-953
  `!init` ; `!param` → `INVALID_ARGUMENT` ; `param->size != 32` → `INVALID_SIZE` ;
  `inputMode != 0` → si `!= 1` alors `INVALID_TARGET_TYPE` (0x8002301a), sinon
  `!code1[0] || !code2[0] || !code3[0]` → `INVALID_TARGET_ID` (0x8002301b) puis
  `isalnum(codeN[i])` pour `i < 4` → `INVALID_TARGET_ID` ; `!ctx` → `CTX_NOT_FOUND`.

---

## 4. Classe (c) — où sont les données : nulle part

- Aucun fichier de catalogue. `rg -li commerce2` sur tout le dépôt RPCS3 ne rend, hors du
  module lui-même, que des fichiers de build et d'enregistrement de module
  (`emucore.vcxproj*`, `Emu/Cell/PPUModule.*`, `Emu/CMakeLists.txt`, `sys_prx.cpp`,
  `cellSysmodule.*`). Pas de `dev_hdd0`, pas de cache, pas de JSON.
- Aucun état partagé. `commerce2_ctx` (`Emu/NP/np_contexts.h:256-268`) porte `version`,
  `npid`, `context_callback`, `context_callback_param` — rien de marchand. `np_handler`
  ne porte que `atomic_t<bool> is_NP_Com2_init` (`np_handler.h:140`).
- La donnée de catalogue n'existe que comme corps de réponse HTTP/RPCN du magasin, que la
  référence (toute en `todo`) ne récupère jamais, et que `check_and_get_data` (:82-92) ne
  sait pas extraire.

Écrire un catalogue statique serait donc une **fabrication** : le contrat de `#5` et `#6`
est précisément « aucun octet écrit ». La classe (c) est vide pour ce module et le rester.

---

## 5. Table des codes, et état d'initialisation

`refs/.../sceNpCommerce2.h:6-51`, valeurs exactes :

| nom | valeur |
|-----|--------|
| `SCE_NP_COMMERCE2_ERROR_NOT_INITIALIZED` | `0x80023001` |
| `SCE_NP_COMMERCE2_ERROR_ALREADY_INITIALIZED` | `0x80023002` |
| `SCE_NP_COMMERCE2_ERROR_INVALID_ARGUMENT` | `0x80023003` |
| `SCE_NP_COMMERCE2_ERROR_UNSUPPORTED_VERSION` | `0x80023004` |
| `SCE_NP_COMMERCE2_ERROR_CTX_MAX` | `0x80023005` |
| `SCE_NP_COMMERCE2_ERROR_INVALID_INDEX` | `0x80023006` |
| `SCE_NP_COMMERCE2_ERROR_INVALID_SKUID` | `0x80023007` |
| `SCE_NP_COMMERCE2_ERROR_INVALID_SKU_NUM` | `0x80023008` |
| `SCE_NP_COMMERCE2_ERROR_INVALID_MEMORY_CONTAINER` | `0x80023009` |
| `SCE_NP_COMMERCE2_ERROR_INSUFFICIENT_MEMORY_CONTAINER` | `0x8002300a` |
| `SCE_NP_COMMERCE2_ERROR_OUT_OF_MEMORY` | `0x8002300b` |
| `SCE_NP_COMMERCE2_ERROR_CTX_NOT_FOUND` | `0x8002300c` |
| `SCE_NP_COMMERCE2_ERROR_CTXID_NOT_AVAILABLE` | `0x8002300d` |
| `SCE_NP_COMMERCE2_ERROR_REQ_NOT_FOUND` | `0x8002300e` |
| `SCE_NP_COMMERCE2_ERROR_REQID_NOT_AVAILABLE` | `0x8002300f` |
| `SCE_NP_COMMERCE2_ERROR_ABORTED` | `0x80023010` |
| `SCE_NP_COMMERCE2_ERROR_RESPONSE_BUF_TOO_SMALL` | `0x80023012` |
| `SCE_NP_COMMERCE2_ERROR_COULD_NOT_RECV_WHOLE_RESPONSE_DATA` | `0x80023013` |
| `SCE_NP_COMMERCE2_ERROR_INVALID_RESULT_DATA` | `0x80023014` |
| `SCE_NP_COMMERCE2_ERROR_UNKNOWN` | `0x80023015` |
| `SCE_NP_COMMERCE2_ERROR_SERVER_MAINTENANCE` | `0x80023016` |
| `SCE_NP_COMMERCE2_ERROR_SERVER_UNKNOWN` | `0x80023017` |
| `SCE_NP_COMMERCE2_ERROR_INSUFFICIENT_BUF_SIZE` | `0x80023018` |
| `SCE_NP_COMMERCE2_ERROR_REQ_MAX` | `0x80023019` |
| `SCE_NP_COMMERCE2_ERROR_INVALID_TARGET_TYPE` | `0x8002301a` |
| `SCE_NP_COMMERCE2_ERROR_INVALID_TARGET_ID` | `0x8002301b` |
| `SCE_NP_COMMERCE2_ERROR_INVALID_SIZE` | `0x8002301c` |
| `SCE_NP_COMMERCE2_ERROR_DATA_NOT_FOUND` | `0x80023087` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_BAD_REQUEST` | `0x80023101` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_UNKNOWN_ERROR` | `0x80023102` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_SESSION_EXPIRED` | `0x80023105` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_ACCESS_PERMISSION_DENIED` | `0x80023107` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_NO_SUCH_CATEGORY` | `0x80023110` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_NO_SUCH_PRODUCT` | `0x80023111` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_NOT_ELIGIBILITY` | `0x80023113` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_INVALID_SKU` | `0x8002311a` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_ACCOUNT_SUSPENDED1` | `0x8002311b` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_ACCOUNT_SUSPENDED2` | `0x8002311c` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_OVER_SPENDING_LIMIT` | `0x80023120` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_INVALID_VOUCHER` | `0x8002312f` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_VOUCHER_ALREADY_CONSUMED` | `0x80023130` |
| `SCE_NP_COMMERCE2_SERVER_ERROR_EXCEEDS_AGE_LIMIT_IN_BROWSING` | `0x80023139` |
| `SCE_NP_COMMERCE2_SYSTEM_UTIL_ERROR_INVALID_VOUCHER` | `0x80024002` |

Les 16 refus ne peuvent rendre que : `0x80023001`, `0x80023003`, `0x80023007`,
`0x80023008`, `0x8002300c`, `0x80023014`, `0x80023018`, `0x8002301a`, `0x8002301b`,
`0x8002301c`, plus `CELL_OK` et (proposition) `0x80023016`.

### Appel avant `Init`

Le test est `is_NP_Com2_init` (`np_handler.h:140`), et **ce drapeau n'est écrit que par
ce module** (`rg is_NP_Com2_init Emu` ne rend que `sceNpCommerce2.cpp`).

- **Toutes** les fonctions du lot, sauf `DestroyGetProductInfoListResult`, rendent
  `0x80023001` (`NOT_INITIALIZED`) avant `Init`. Pas `0x8002aa01`.
- `0x8002aa01` (`SCE_NP_ERROR_NOT_INITIALIZED`, `sceNp.h:57`) n'est rendu que par
  `sceNpCommerce2Init` lui-même quand le **manager** NP est absent
  (`sceNpCommerce2.cpp:138-139`) — c'est déjà ce que fait `Module::init`.
- `DestroyGetProductInfoListResult` rend `CELL_OK` avant `Init`, après `Init`, après
  `Term`, avec ou sans argument. Aucune exception.

---

## 6. Cinq pièges

**(1) `param->size` est big-endian, et sa valeur n'est pas `sizeof` au sens de l'œil.**
`SceNpCommerce2ProductBrowseParam` = 4 octets ; `SceNpCommerce2ProductCodeParam` = **32**
octets (4 + 4 + `code1[5]` + 3 + `code2[5]` + 3 + `code3[5]` + 3, `sceNpCommerce2.h:311-327`).
En guest, `be_t<u32>` : `vm::read32` de notre `runtime/include/runtime/memory.h:106` fait le
`bswap32`, donc comparer à 32 est juste ; lire par `vm::ptr` + `memcpy` sans bswap donne
`0x20000000` et rend `INVALID_SIZE` à chaque appel légitime. Et
`DoProductBrowseStartAsync` ne teste la taille que `si param != NULL` : `param` nul est
accepté, `param->size` faux ne l'est pas.

**(2) `b8` est UN octet, pas un mot.** `GetBGDLAvailability` écrit `false` sur un `b8`
(`sceNpCommerce2.cpp:971`), et `b8` est une classe à un seul `u8 m_value`
(`refs/rpcs3/rpcs3/util/types.hpp:227-233`). `vm::write32(addr, 0)` écrirait
4 octets et écraserait trois octets du voisin de l'appelant — exactement la classe de bug
qui a coûté `CellVideoOutDeviceInfo`. Utiliser `pgw::write8` après
`vm::range_mapped(addr, 1)`.

**(3) Les deux familles `GetProductInfoList` et `GetCategoryContents` n'ont pas les mêmes
contrôles, et le copier-coller se trompe dans les deux sens.**
`GetProductInfoListCreateReq` **vérifie le contexte** (`:609-611`) là où
`GetCategoryContentsCreateReq` ne le fait pas du tout (`:359-372`, aucun appel à
`get_commerce2_context`) ; `GetProductInfoListStart`
**ne vérifie pas `req_id`** (`:616-629`) là où on serait tenté d'ajouter `REQ_NOT_FOUND`.
Aucune des deux ne cherche une requête : `get_result` (`:389-397`) ignore `req_id` par
signature (`u32 /* req_id */`).

**(4) Code de retour contre champ écrit : quatre fonctions rendent `CELL_OK` sans rien
écrire, et il ne faut pas « finir le travail ».**
`GetProductInfoListCreateReq` ne remplit pas `*req_id` ; `GetProductInfoListStart` ne
remplit rien ; `GetProductInfoListGetResult` rend `CELL_OK` sans toucher `buf` ni
`*fill_size` (donc pas de `*fill_size = 0`, qui ferait croire à une réponse vide valide) ;
`GetGameProductInfoFromGetProductInfoListResult` rend `CELL_OK` sans toucher
`gameProductInfo`. Mettre à zéro « pour la propreté » transforme un pointeur non initialisé
en structure valide — c'est la fabrication que AGENTS.md interdit, et elle se lit très loin
de sa cause. Corollaire : `InitGetProductInfoListResult` doit rendre `INVALID_RESULT_DATA`
**sans** écrire le `commonData` (le `memset(result, 0, 44)` de `:663` est après le retour
d'erreur, donc inatteignable ; `sizeof(SceNpCommerce2GetProductInfoListResult)` = 40 octets
de `SceNpCommerce2CommonData` — six `be_t<u32>` + `reserved[4]` — plus 4 pour
`countOfProductInfo`, `sceNpCommerce2.h:185-194` et `:265-269`).

**(5) Bornes de boucles et asymétries `sku_num`.**
`DoCheckoutStartAsync` valide `sku_ids[i]` **dans** la boucle `i < sku_num` (`:778-782`) :
avec `sku_num == 0` l'array n'est jamais déréférencé et l'appel rend `CELL_OK` — ne pas
ajouter de contrôle « liste vide ». `DoDlListStartAsync` est asymétrique (`:869-881`) :
`sku_num == 0` exige `service_id`, `sku_num > 0` ne le valide pas du tout. Et `sku_ids` /
`productIds` sont des `vm::cpptr<char>` : un tableau de pointeurs **guest 32 bits
big-endian**, chaque élément lu par `vm::read32(base + 4*i)` ; le tableau lui-même peut
être nul, et c'est `INVALID_ARGUMENT` ici mais `INVALID_SKUID` là.

---

## 7. Couplages à traiter en même temps que la correction (constat, non modifié)

1. **`tests/commerce2_hle.cpp:183-203` contredit l'état actuel du code.** Il affirme
   `stray == 0` sur une liste `not_imported[]` qui contient **les 16** exports, alors que
   `sceNpCommerce2.cpp:418-433` les enregistre tous les 16 via `COM2_REFUSAL`. Ce test a
   été écrit pour le périmètre RDR (26 imports) et n'a pas suivi `0f120562`. Toute
   correction doit retirer de `not_imported[]` les exports devenus réels, sinon le test
   échoue pour la bonne raison au mauvais endroit.
2. **Le commentaire d'en-tête devient faux** : `sceNpCommerce2.cpp:8-22` (« seulement 26
   implémentés », « les autres restent UNREGISTERED à dessein ») et `:400-407` (« le
   module ne les implémente pas »). À réécrire avec le nouveau partage 12 + 4.
3. **`docs/conformite/scan/np.json:53-56`** décrit déjà le module comme « tout le reste
   valide et rend CELL_OK » — c'est la description de la référence, pas de notre arbre ;
   à réaligner sur ce qui est réellement fait.
4. **`Module` de `commerce2_hle.h` n'a pas de `req` ni de slot de résultat** : les
   contrats (a) n'en ont pas besoin (aucun ne crée de requête), donc aucune structure
   nouvelle n'est nécessaire — mais il ne faut pas en inventer une pour « ranger » un
   `req_id` que la référence ignore.
