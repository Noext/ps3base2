# sceNpCommerce2 — détail d'implémentation des 9 fonctions restantes

> **Mis a jour le 2026-12-11** : les 9 fonctions de ce perimetre ont un corps
> reel dans `runtime/src/hle/sceNpCommerce2.cpp` (42/42 imports du module
> servis). Les 10 refus qui restent dans le fichier sont d'autres NIDs
> (`EmptyStoreCheck*`, `GetPrice`, `GetContentRating*`, `DoServiceList*`,
> `GetStoreBrowseUserdata`), aucun n'etant importe par les quatre jeux.
> Source : `runtime/src/hle/sceNpCommerce2.cpp:683-692`, `console-map.json`.

Lecteur : clean room. Aucun code copié, aucune modification du dépôt, aucun build.
Source : `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/sceNpCommerce2.cpp` (1126 l.)
et `.h` (335 l.), `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/NP/np_contexts.{h,cpp}`,
`np_handler.h`, `Emu/Memory/vm_ptr.h`, `util/cctype.hpp`.
Cible : `runtime/src/hle/sceNpCommerce2.cpp` + `runtime/src/hle/commerce2_hle.h`
(worktree `hle-conformite`, `0f120562`).

Périmètre demandé : `GetProductInfoListCreateReq`, `GetProductInfoListStart`,
`GetProductInfoListGetResult`, `InitGetProductInfoListResult`,
`GetGameProductInfoFromGetProductInfoListResult`, et les quatre `*FinishAsync`
(`DoCheckout`, `DoProductBrowse`, `DoDlList`, `DoProductCode`) — **9 fonctions**.

---

## 0. Résultat en une ligne

Les neuf ont un corps de référence qui ne lit **que** le drapeau d'init et
l'existence du contexte, et qui n'écrit **jamais** un octet chez l'appelant.
Aucune des neuf ne touche au réseau, ne pose de callback, ne lit une horloge :
leur comportement est **indépendant de la joignabilité du magasin**. Elles sont
donc toutes implémentables telles quelles, sans champ d'état nouveau, et leur
implémentation est de l'arithmétique de registres — zéro accès mémoire guest.

Trois paires sont **byte-identiques** dans la référence (vérifié par `diff`, §2.0) :
`GetProductInfoCreateReq` ≡ `GetProductInfoListCreateReq`,
`GetProductInfoGetResult` ≡ `GetProductInfoListGetResult`,
`InitGetProductInfoResult` ≡ `InitGetProductInfoListResult`.
Les quatre `*FinishAsync` sont identiques entre eux.

**Limite de la source, à lire avant d'utiliser cette fiche.** Les neuf corps
RPCS3 sont des `todo(...)` : ce qui est spécifié ci-dessous est le **contrat que
la référence applique**, pas un désassemblage de la bibliothèque Sony. C'est la
même source, et la même limite, que pour tous les autres modules de ce dépôt —
mais ici elle porte sur des fonctions dont le corps est court, donc entièrement
lisible : le contrat est complet au sens où il n'y a pas de branche cachée, il
n'est pas « prouvé contre la console ». Ce qui reste hors de portée est
exactement ce que la référence ne fait pas : produire une réponse de magasin.

---

## 1. Signatures exactes et types

Convention PS3 : `error_code` = `s32` rendu dans `r3`, arguments dans `r3…r6`
(4 arguments maximum ici). `vm::ptr<T>` = adresse guest 32 bits. Codes négatifs
en `0x8xxxxxxx`. Notre `a32(ctx, n)` lit `gpr[3+n]` (`runtime/src/hle/common.h:14`).

| # | export | signature exacte | lignes |
|---|--------|------------------|--------|
| 1 | `GetProductInfoListCreateReq` | `(u32 ctx_id, vm::ptr<u32> req_id)` | :597-614 |
| 2 | `GetProductInfoListStart` | `(u32 req_id, vm::cpptr<char> productIds, u32 productNum)` | :616-629 |
| 3 | `GetProductInfoListGetResult` | `(u32 req_id, vm::ptr<void> buf, u32 buf_size, vm::ptr<u32> fill_size)` | :631-644 → `get_result` :389-397 |
| 4 | `InitGetProductInfoListResult` | `(vm::ptr<SceNpCommerce2GetProductInfoListResult> result, vm::ptr<void> data, u32 data_size)` | :646-667 |
| 5 | `GetGameProductInfoFromGetProductInfoListResult` | `(vm::cptr<SceNpCommerce2GetProductInfoListResult> result, u32 index, vm::ptr<SceNpCommerce2GameProductInfo> gameProductInfo)` | :669-682 |
| 6 | `DoCheckoutFinishAsync` | `(u32 ctx_id)` | :797-811 |
| 7 | `DoProductBrowseFinishAsync` | `(u32 ctx_id)` | :841-855 |
| 8 | `DoDlListFinishAsync` | `(u32 ctx_id)` | :896-910 |
| 9 | `DoProductCodeFinishAsync` | `(u32 ctx_id)` | :955-969 |

Registres par fonction :

| # | r3 | r4 | r5 | r6 |
|---|----|----|----|----|
| 1 | `ctx_id` | `req_id` | — | — |
| 2 | `req_id` | `productIds` | `productNum` | — |
| 3 | `req_id` | `buf` | `buf_size` | `fill_size` |
| 4 | `result` | `data` | `data_size` | — |
| 5 | `result` | `index` | `gameProductInfo` | — |
| 6-9 | `ctx_id` | — | — | — |

### Tailles de structure (vérifiées par addition des champs du `.h`, pas de mémoire)

| structure | lignes `.h` | composition | taille |
|---|---|---|---|
| `SceNpCommerce2CommonData` | :185-194 | `version, buf_head, buf_size, data, data_size, data2` = 6 × `be_t<u32>` = 24, + `reserved[4]` = 16 | **40** |
| `SceNpCommerce2GetProductInfoListResult` | :265-269 | `commonData` + `countOfProductInfo` (`be_t<u32>`) | **44** |
| `SceNpCommerce2ProductBrowseParam` | :311-315 | `size` seul | **4** |
| `SceNpCommerce2ProductCodeParam` | :317-327 | `size`(4) + `inputMode`(4) + (`code1[5]`+`pad1[3]`)×3 = 8+8+8 | **32** |
| `SceNpCommerce2GetProductInfoResult` | :242-245 | `commonData` seul (frère non-listé, pour comparaison) | 40 |

Les trois `padN[3]` de `ProductCodeParam` sont **explicites** : il n'y a aucun
remplissage implicite, donc 32 est exact et non « 32 sur cette ABI ».

### `vm::cpptr<char>` (fonction #2)

`vm_ptr.h:310-311` : `pptr<T> = ptr<ptr<T>>`, `cpptr<T> = pptr<const T>`. C'est
un **pointeur guest vers un tableau de pointeurs guest 32 bits**, chaque élément
lu en big-endian. Un `cpptr` nul est légal à tester ; le tableau peut lui-même
être nul. **Mais** `GetProductInfoListStart` ne déréférence aucun élément (voir
#2 §2.2) : la distinction ne se pose pas ici, contrairement à
`DoCheckoutStartAsync`/`DoDlListStartAsync`.

---

## 2. Contrat par fonction

Légende des tableaux : « ordre » = ordre d'évaluation, tel que le code de
référence s'exécute, pas tel qu'on l'écrirait naturellement. « écrit » décrit ce
qui atterrit chez l'appelant quand cette branche est prise.

### 2.0 Ce qui est prouvé identique (preuve, pas lecture)

```
diff des corps après normalisation du nom :
IDENTICAL: GetProductInfoGetResult == GetProductInfoListGetResult     (:538-551 vs :631-644)
IDENTICAL: InitGetProductInfoResult == InitGetProductInfoListResult   (:553-574 vs :646-667)
IDENTICAL: GetProductInfoCreateReq == GetProductInfoListCreateReq     (:504-521 vs :597-614)
IDENTICAL: the four FinishAsync bodies (blank lines removed)  — 11 lignes chacun
```

Conséquence directe : pour ces trois paires, la décision est **déjà prise** dans
notre `Module` (`get_result`, `check_and_get_data`, `get_product_info_create_req`).
Il n'y a pas de nouveau contrat à découvrir, seulement un second point d'entrée à
brancher sur le même.

### 2.1 `GetProductInfoListCreateReq(u32 ctx_id, vm::ptr<u32> req_id)` — :597-614

| ordre | condition évaluée | code rendu | écrit |
|---|---|---|---|
| 1 | module non initialisé | `0x80023001` NOT_INITIALIZED | rien |
| 2 | `req_id` nul | `0x80023003` INVALID_ARGUMENT | rien |
| 3 | contexte `ctx_id` absent | `0x8002300c` CTX_NOT_FOUND | rien |
| 4 | sinon | `0x00000000` | **rien — `*req_id` n'est pas écrit** |

Ce qui n'est **pas** fait : aucun contrôle de `CTX_MAX` (`0x80023005`), aucun
contrôle `REQ_MAX` (`0x80023019`), et surtout `REQID_NOT_AVAILABLE`
(`0x8002300f`) n'est jamais rendu. Il n'existe aucun espace d'identifiants de
requête chez la référence (§4).

Note de voisinage : c'est la seule `CreateReq` du module qui vérifie le
contexte. `GetCategoryContentsCreateReq` (:359-372) ne l'appelle pas du tout, et
`GetProductInfoCreateReq` (:504-521) le vérifie — la paire list/ProductInfo est
identique, la paire list/Category ne l'est pas.

### 2.2 `GetProductInfoListStart(u32 req_id, vm::cpptr<char> productIds, u32 productNum)` — :616-629

| ordre | condition évaluée | code rendu | écrit |
|---|---|---|---|
| 1 | module non initialisé | `0x80023001` | rien |
| 2 | `productIds` nul **ou** `productNum == 0` **ou** `productNum > 60` | `0x80023003` | rien |
| 3 | sinon | `0x00000000` | rien |

Points qui comptent pour l'écriture du code :

- **`req_id` n'est jamais lu.** Aucune recherche de requête, donc
  `REQ_NOT_FOUND` (`0x8002300e`) est inatteignable ici.
- **Aucun élément du tableau n'est lu.** Le contrôle est le pointeur du tableau
  et le compte, rien d'autre : cette fonction ne fait **aucun accès mémoire
  guest**, et ne peut donc pas faulter sur un tableau à moitié mappé.
- `productNum == 0` est **refusé** (`INVALID_ARGUMENT`), là où
  `DoCheckoutStartAsync` accepte `sku_num == 0` (:778-782, boucle vide). Ne pas
  harmoniser.
- 60 = `SCE_NP_COMMERCE2_GETPRODLIST_MAX_COUNT` (`.h:175`), distinct de
  `SCE_NP_COMMERCE2_SKU_CHECKOUT_MAX = 16` (`.h:133`).

### 2.3 `GetProductInfoListGetResult(u32 req_id, ptr<void> buf, u32 buf_size, ptr<u32> fill_size)` — :631-644

Deux étages : la fonction, puis le helper partagé `get_result` (:389-397).

| ordre | étage | condition évaluée | code rendu | écrit |
|---|---|---|---|---|
| 1 | fonction | module non initialisé | `0x80023001` | rien |
| 2 | fonction | `buf_size < 262144` | `0x80023018` INSUFFICIENT_BUF_SIZE | rien |
| 3 | `get_result` | `buf` nul | `0x80023003` | rien |
| 4 | `get_result` | `buf_size == 0` | `0x80023003` | rien — **inatteignable**, 2 l'a déjà exclu |
| 5 | `get_result` | `fill_size` nul | `0x80023003` | rien |
| 6 | — | sinon | `0x00000000` | **rien : ni `buf`, ni `*fill_size`** |

C'est le cas que la fiche précédente signalait : `CELL_OK` sans écrire
`fill_size`. Précisions utiles à l'écriture :

- Le seuil **262144 = `0x40000` = `SCE_NP_COMMERCE2_RECV_BUF_SIZE`** (`.h:170`),
  pas la taille attendue par l'appelant. Il est testé **avant** les pointeurs :
  `buf_size = 1000` avec des pointeurs valides rend `0x80023018`, pas
  `0x80023003` ; `buf = 0` avec `buf_size = 300000` rend `0x80023003`.
- `*fill_size = 0` serait une **fabrication** : elle transformerait « pas de
  réponse » en « réponse vide valide ». La référence laisse la valeur de
  l'appelant intacte.
- `req_id` est ignoré jusque dans la signature du helper, où le paramètre est
  anonymisé (`u32 /* req_id */`).
- Conséquence de comportement à assumer : un appelant qui attend que
  `*fill_size` devienne non nul (boucle « tant que 0 ») attend indéfiniment.
  C'est le comportement de la référence ;
  la seule alternative serait de mentir. À mesurer dans le lift de `ssx` (seul
  titre qui importe la famille, cf. fiche précédente §1) avant de décider d'un
  `SERVER_MAINTENANCE` ici — décision à prendre avec la mesure, pas avant.

### 2.4 `InitGetProductInfoListResult(ptr<...ListResult> result, ptr<void> data, u32 data_size)` — :646-667

| ordre | condition évaluée | code rendu | écrit |
|---|---|---|---|
| 1 | module non initialisé | `0x80023001` | rien |
| 2 | `result` nul **ou** `data` nul **ou** `data_size == 0` | `0x80023003` | rien |
| 3 | `data_size < 60` | `0x80023014` INVALID_RESULT_DATA | rien |
| 4 | `data_size >= 60` | `0x80023014` INVALID_RESULT_DATA | rien |
| 5 | — | `0x00000000` | **jamais atteint** |

`check_and_get_data` (:82-92) refuse deux fois : sous 60 octets par le test
`data_size < 60`, et au-delà par un `if (true)` qui rend le même code — le
commentaire de la référence dit lui-même que l'extraction est un TODO. Le
`not_an_error(60)` qui suit est du code mort.

Donc, en pratique, **deux issues seulement** hors non-init :
`0x80023003` et `0x80023014`. Aucun `CELL_OK`. Et le
`memset(result, 0, 44)` + `initialize_common_data(...)` de :662-663 sont
**inatteignables** : le `commonData` (version 2, `buf_head`, `data`,
`data_size`) n'est jamais rempli.

Notre `Module::check_and_get_data(data_size)` rend déjà exactement cela, et
`init_get_product_info_result` a la même forme. La version « list » est le même
code, à la taille près de la structure nommée dans le `memset` mort (44 vs 40).

### 2.5 `GetGameProductInfoFromGetProductInfoListResult(cptr<...ListResult> result, u32 index, ptr<GameProductInfo> gameProductInfo)` — :669-682

| ordre | condition évaluée | code rendu | écrit |
|---|---|---|---|
| 1 | module non initialisé | `0x80023001` | rien |
| 2 | `result` nul **ou** `gameProductInfo` nul | `0x80023003` | rien |
| 3 | sinon | `0x00000000` | **rien** |

`index` n'est **pas** borné : il n'y a pas de `INVALID_INDEX` (`0x80023006`) ici,
et `countOfProductInfo` n'est pas lu (la structure d'entrée n'est jamais
déréférencée). Un appelant qui lit `gameProductInfo` après un `CELL_OK` lit ce
qu'il y avait avant l'appel — c'est le contrat, pas un oubli.

### 2.6 à 2.9 Les quatre `*FinishAsync(u32 ctx_id)` — :797-811, :841-855, :896-910, :955-969

Corps identiques, 11 lignes chacun, vérifié par `diff`.

| export | lignes | tableau applicable |
|---|---|---|
| `DoCheckoutFinishAsync` | :797-811 | ci-dessous |
| `DoProductBrowseFinishAsync` | :841-855 | ci-dessous (identique) |
| `DoDlListFinishAsync` | :896-910 | ci-dessous (identique) |
| `DoProductCodeFinishAsync` | :955-969 | ci-dessous (identique) |

| ordre | condition évaluée | code rendu | écrit |
|---|---|---|---|
| 1 | module non initialisé | `0x80023001` | rien |
| 2 | contexte `ctx_id` absent | `0x8002300c` CTX_NOT_FOUND | rien |
| 3 | sinon | `0x00000000` | rien |

Aucun événement posté (pas de `sysutil_register_cb`, pas de `REQUEST_ERROR`),
aucun `REQ_NOT_FOUND`, aucun drapeau « en cours » remis à zéro, aucune écriture.
Un `Finish` sans `Start` préalable rend `CELL_OK` : la référence ne tient aucun
compte des flux ouverts.

Différence à garder en tête : `EmptyStoreCheckStart` (:200-232) est le **seul**
flux du module qui arme réellement un callback, et il le fait immédiatement,
sans réseau. Ce n'est pas un modèle pour les `StartAsync` du lot (b).

---

## 3. « Initialisé mais aucun magasin joignable » — ce que font ces 9

C'est notre état permanent. La réponse est nette et c'est elle qui justifie le
classement (a) :

**Aucune des neuf ne consulte la joignabilité, ne tente une connexion, ni ne
diffère une réponse.** L'ensemble de l'état lu par les neuf est : le drapeau
`is_NP_Com2_init` et l'existence du contexte. Il n'y a donc **pas** de branche
« hors ligne » à écrire, et pas de différence entre « magasin joignable » et
« magasin absent » dans leur comportement observable.

Autrement dit : pour ces neuf fonctions, notre runtime hors ligne produit
**exactement** la réponse que la référence attribue à une console en ligne, parce
qu'elle répond avant de savoir si le magasin existe. La seule chose que l'absence de magasin
change dans le module est ailleurs :

| famille | réponse hors ligne | d'où |
|---|---|---|
| les 9 ci-dessus | les codes des tableaux §2 | aucune dépendance réseau |
| `Init*Result` (toutes) | `0x80023014` | `check_and_get_data` refuse tout payload |
| `GetCategoryInfo` | `0x80023016` SERVER_MAINTENANCE | :449-450, « Hack to stop crashes in some games » |
| `GetProductInfoStart` / `GetContentInfo` / `GetGameProductInfo` | `CELL_OK`, rien d'écrit | :523-536, :453-466, :576-589 |
| `*StartAsync` (les 4 du lot (b)) | `CELL_OK` puis rien, jamais | :766-953 |

Le corollaire opérationnel : **implémenter ces neuf n'exige aucun simulacre de
magasin**. Le seul choix qui reste ouvert est celui de #3 (`GetResult` rendant
`CELL_OK` sans `fill_size`) et il appartient au lift, pas à ce module.

---

## 4. État partagé minimal

### 4.1 Où il vit chez la référence — deux objets, pas un

| objet | champ | déclaration | qui l'écrit |
|---|---|---|---|
| `np_handler` (fxo global, `named_thread`) | `atomic_t<bool> is_NP_Com2_init = false;` | `np_handler.h:140` (commentaire `// TODO: savestate`) | `sceNpCommerce2Init` :141, `sceNpCommerce2Term` :152, **et rien d'autre dans tout `Emu/`** |
| `commerce2_ctx` (idm) | `u32 version; SceNpId npid; vm::ptr<SceNpCommerce2Handler> context_callback; vm::ptr<void> context_callback_param;` | `np_contexts.h:256-268` | constructeur `np_contexts.cpp:220-225` |

Le contexte est un objet idm : `id_base = 0x5001`, `id_step = 1`,
`id_count = SCE_NP_COMMERCE2_CTX_MAX = 1`, `SAVESTATE_INIT_POS(30)`. Le premier
contexte d'un titre vaut donc **0x5001**, et l'id invalide du type vaut 0.
`create_commerce2_context` rend l'id alloué sans contrôle (`:227-230`) ;
`DestroyCtx` teste le retour de `idm::remove` et rend `CTX_NOT_FOUND` sinon
(:192-195).

### 4.2 Ce qui n'existe **pas** dans l'état de la référence

- **Aucune table de requêtes.** `SCE_NP_COMMERCE2_REQ_MAX = 1` (`.h:152`) est une
  constante que rien ne consomme : `rg req` sur le `.cpp` ne rend que des noms
  d'énumération, des `req_id` de signature et des appels `AbortReq`/`DestroyReq`
  qui ne font que valider l'init. `get_result` anonymise son `req_id`.
  Il n'y a donc **aucun objet à créer** pour honorer `CreateReq`, et `*req_id`
  n'a pas de source : c'est pourquoi il n'est pas écrit.
- Aucun cache de catalogue, aucun tampon de 262144, aucune devise, aucune
  session de magasin, aucun compteur de produit. `commerce2_ctx` ne porte rien
  de marchand (confirmé aussi par la fiche précédente §4).

### 4.3 Ce qu'un runtime sans réseau doit y mettre

**Rien de plus que ce qui existe déjà.** Le minimum exact est :

1. un booléen d'initialisation du module ;
2. jusqu'à `CTX_MAX = 1` enregistrement de contexte à quatre champs
   (`version`, `np_id`, `handler`, `arg`), adressable par `0x5001 + i` ;
3. le booléen du **manager** NP, distinct, qui ne sert qu'à `Init`
   (`0x8002aa01`, `sceNp.h:57`) — déjà chez nous via
   `commerce2::np_manager_initialised()`.

Notre `Module` (`commerce2_hle.h:136-...`) contient déjà exactement cela :
`com2_init_`, `contexts_[CTX_MAX]`, `ContextRecord{used,version,np_id,handler,arg}`,
`find_ctx()`, `CTX_ID_BASE = 0x5001`. **Les neuf fonctions n'ajoutent aucun
champ, aucun tampon, aucun compteur** et n'écrivent jamais en mémoire guest.

Ce qu'il ne faut **pas** ajouter, sous peine de dépasser la référence :

| tentation | ce que ça casse |
|---|---|
| un compteur `next_req_id` écrit dans `*req_id` | `CreateReq` se met à écrire, la référence non ; l'appelant croit à une requête qui n'existe pas et `Start`/`GetResult` devraient alors la consulter |
| un `fill_size` mémorisé, ou `*fill_size = 0` | transforme « pas de réponse » en « réponse vide valide » (§2.3) |
| un `countOfProductInfo` maintenu à 0 | idem : une liste vide est un résultat, pas une absence |
| un catalogue statique | classe (c) vide chez la référence ; c'est la fabrication que `check_and_get_data` refuse |

### 4.4 Un écart assumé à documenter : la troncature du `ctx_id`

La recherche de contexte de la référence prend un `u16`
(`get_commerce2_context(u16 ctx_id)`, `np_contexts.h:271`) alors que l'appelant
transmet un `u32`. Donc `ctx_id = 0x15001` est tronqué en `0x5001` et **résout**
un contexte vivant. Notre `find_ctx` compare l'`u32` exact et rend
`CTX_NOT_FOUND`. C'est une divergence réelle, dans le sens « plus strict » ;
elle doit être écrite dans le commentaire de `find_ctx` plutôt que corrigée par
surprise. Aucun titre connu n'appelle avec un id hors 16 bits.

---

## 5. Verdict par fonction : implémentable ou refus nommé

| # | export | verdict | raison (courte) |
|---|--------|---------|------------------|
| 1 | `GetProductInfoListCreateReq` | **implémentable** | corps = init + argument + contexte ; identique à `GetProductInfoCreateReq` déjà implémenté |
| 2 | `GetProductInfoListStart` | **implémentable** | corps = init + trois tests d'arguments ; zéro accès guest, zéro dépendance réseau |
| 3 | `GetProductInfoListGetResult` | **implémentable** | corps = init + seuil 262144 + `get_result` déjà implémenté ; identique à `GetProductInfoGetResult` |
| 4 | `InitGetProductInfoListResult` | **implémentable** (et son contrat est un refus *réel* : `0x80023014`) | `check_and_get_data` refuse tout payload ; identique à `InitGetProductInfoResult` |
| 5 | `GetGameProductInfoFromGetProductInfoListResult` | **implémentable** | corps = init + deux pointeurs ; `index` ignoré, aucune écriture |
| 6 | `DoCheckoutFinishAsync` | **implémentable** | corps = init + contexte ; aucun flux à clore |
| 7 | `DoProductBrowseFinishAsync` | **implémentable** | idem |
| 8 | `DoDlListFinishAsync` | **implémentable** | idem |
| 9 | `DoProductCodeFinishAsync` | **implémentable** | idem |

**Aucune des neuf ne garde un refus nommé.** Le refus actuel (`CELL_ENOSYS`,
`0x80010003`) est hors vocabulaire du module : un titre qui aiguille sur
`SCE_NP_COMMERCE2_ERROR_*` ne peut pas le classer, et pour quatre d'entre elles
le code de la référence est littéralement `0`. Attention à la formulation : #4
« implémentable » ne veut pas dire « rend succès » — cela veut dire que son corps
entier est connu, et son corps rend `INVALID_RESULT_DATA`.

Rappel de cohérence : le choix `SERVER_MAINTENANCE` (`0x80023016`) pour les
quatre `*StartAsync` du lot (b) n'affecte **pas** ces neuf. Un `FinishAsync`
après un `Start` refusé rend `CELL_OK` chez la référence, et c'est ce qu'il faut
reproduire : le `Finish` ne consulte pas l'état du flux.

---

## 6. Cinq pièges

### (1) 44 = 40 + 4, et l'écriture de ces 44 octets est du code mort
`SceNpCommerce2GetProductInfoListResult` fait 40 (six `be_t<u32>` + `reserved[4]`)
+ 4 (`countOfProductInfo`) = **44**. Le `memset(result, 0, 44)` de :662 est
**après** un retour d'erreur inconditionnel : il ne s'exécute jamais. Écrire ces
44 octets « pour finir le travail » initialiserait `countOfProductInfo` à 0 chez
l'appelant, c'est-à-dire déclarerait une **liste vide valide** là où la console
n'a rien déclaré. Même raisonnement pour les 40 octets de `commonData` (version 2,
`buf_head`, `data`, `data_size`) : `initialize_common_data` (:73-79) est
inatteignable. Piège chiffré : 44 ≠ 40, et les deux `memset` sont morts — 40 est
la taille nommée dans l'autre fonction (`InitGetProductInfoResult`, :570), pas un
`sizeof` qui s'exécute.

### (2) L'ordre des deux contrôles de `GetResult`, et le seuil 262144
`buf_size < 262144` (`0x40000`) est testé **avant** les pointeurs. Donc
(`buf` valide, `buf_size = 1000`, `fill_size` valide) → `0x80023018`, et
(`buf = 0`, `buf_size = 300000`) → `0x80023003`. Inverser les deux change la
réponse de l'appelant fautif. Et le `buf_size == 0` **à l'intérieur** de
`get_result` est mort : le seuil l'a déjà exclu. Piège chiffré : 262144, pas 44,
pas 60.

### (3) Quatre nombres différents qui se ressemblent : 60, 60, 16, 262144
- `productNum > 60` refuse (`GETPRODLIST_MAX_COUNT`, `.h:175`) **et**
  `productNum == 0` refuse aussi ;
- `data_size < 60` refuse (`check_and_get_data`, :84) — même valeur, sémantique
  opposée (plancher contre plafond) ;
- `sku_num > 16` (`SKU_CHECKOUT_MAX`, `.h:133` ; `SKU_DL_LIST_MAX` vaut 16 aussi, `.h:134`) avec `sku_num == 0` **accepté** —
  c'est l'autre famille, ne pas harmoniser ;
- `buf_size >= 262144` (`RECV_BUF_SIZE`, `.h:170`).

Un `60` recopié au mauvais endroit passe la compilation et se lit comme un refus
légitime.

### (4) `req_id` n'est jamais examiné : `REQ_NOT_FOUND` est inatteignable dans ces 9
`0x8002300e` et `0x8002300f` existent dans l'énumération et **ne sont rendus par
aucune fonction** du lot. `get_result` anonymise son paramètre. `Start` et
`GetResult` ne comparent `req_id` à rien, et `CreateReq` ne le produit pas. Ajouter
une table de requêtes « pour être complet » introduit un état que la référence
n'a pas et fait diverger trois fonctions à la fois (il faudrait alors écrire
`*req_id`, ce que `CreateReq` ne fait pas).

### (5) Aucun contrôle de mapping n'est à faire — et en ajouter un est une divergence
Les neuf ne déréférencent **aucun** pointeur : `Start` ne lit pas `productIds[i]`,
`GetGameProductInfoFrom…` ne lit pas `result`, `InitGetProductInfoListResult` ne
lit pas `data` (`check_and_get_data` prend la taille seule), `GetResult` n'écrit
ni `buf` ni `fill_size`. Le seul test de la référence est « pointeur nul ». Un
`vm::range_mapped(...)` ajouté par habitude (comme le fait déjà
`GetBGDLAvailability` chez nous) rendrait `INVALID_ARGUMENT` sur une adresse
non mappée là où la référence rend `CELL_OK` — exactement la classe d'erreur
inversée que la règle « un syscall implémenté répond ce que la console répond »
interdit. Ici : zéro accès guest, zéro `pgwrite`, zéro `range_mapped`.

---

## 7. Annexe — les quatre `*StartAsync` du lot (b), si on valide avant de refuser

Hors des 9, mais l'énoncé cite `SceNpCommerce2ProductCodeParam` : ces quatre
fonctions sont les seules à lire des `param->size`, et la validation se fait
**avant** le refus. Ordres exacts (tous à reproduire dans cet ordre) :

| fonction | lignes | ordre des contrôles et codes |
|---|---|---|
| `DoCheckoutStartAsync(ctx_id, sku_ids, sku_num, container)` | :766-795 | init `0x80023001` → `sku_num > 16` : `0x80023008` → boucle `i < sku_num` : `sku_ids` nul, `sku_ids[i]` nul, ou premier octet nul : `0x80023007` → contexte : `0x8002300c` |
| `DoProductBrowseStartAsync(ctx_id, product_id, container, param)` | :813-839 | init → `product_id` nul ou chaîne vide : `0x80023003` → **si `param` non nul** et `param->size != 4` : `0x8002301c` → contexte |
| `DoDlListStartAsync(ctx_id, service_id, sku_ids, sku_num, container)` | :857-894 | init → `sku_num > 16` : `0x80023008` → si `sku_num == 0` : `service_id` nul → `0x80023003` ; sinon boucle : `0x80023007` (`service_id` **non** validé dans cette branche) → contexte |
| `DoProductCodeStartAsync(ctx_id, container, param)` | :912-953 | init → `param` nul : `0x80023003` → `param->size != 32` : `0x8002301c` → `inputMode` : si ≠ 1 alors `0x8002301a`, sinon (bloc vide ou non alphanumérique) `0x8002301b` → contexte |

Détails numériques de cette annexe :

- `param->size` est un `be_t<u32>`. `ProductCodeParam` = **32**, `ProductBrowseParam`
  = **4**. Une lecture par `memcpy` sans `bswap` lit `0x20000000` et rend
  `INVALID_SIZE` à chaque appel légitime. `vm::read32` fait le `bswap` ; notre
  `a32`-style accès doit passer par `vm::read32`/`bswap32`, pas par une lecture brute.
- `ProductBrowse` ne teste la taille **que si `param` est non nul** : `param` nul
  est accepté, `param->size` faux ne l'est pas.
- Le contrôle `isalnum` porte sur `codeN[0..3]` (4 octets), pas sur le NUL final :
  un bloc de moins de 4 caractères échoue via l'octet NUL, pas via la boucle.
  `utils::isalnum(s8)` (`util/cctype.hpp:18`) caste en `unsigned char` ; un
  octet ≥ 0x80 échoue en locale C, ce qui est le comportement voulu.
- `sku_num == 0` est **accepté** par `DoCheckoutStartAsync` (boucle vide) et
  **refusé** par `GetProductInfoListStart` (§2.2) : deux fonctions voisines, deux
  contrats.

---

## 8. Ce que la mise en œuvre doit changer dans le worktree (constat)

1. Les neuf sortent de `not_imported[]` de `tests/commerce2_hle.cpp`. Ce tableau
   contient aujourd'hui les **26** entrées non importées par le disque, dont
   trois ont un corps réel (`DestroyGetProductInfoListResult`,
   `GetBGDLAvailability`, `SetBGDLAvailability`) et **23** sont des refus. Après
   les neuf : le tableau passe à **17**, `registered_unimported == 17`, et
   `refused` passe de **23 à 14** (les trois corps réels restent comptés à part).
   Les assertions à réécrire sont `refused == 23` et
   `registered_unimported == 26` (`tests/commerce2_hle.cpp:215-220` et les
   `CHECK(registered_unimported == 26, ...)`). Les neuf nouveaux cas doivent
   asserter leurs codes par fonction, y compris les deux cas d'ordre du piège (2)
   et le `data_size = 60` exact de §2.4 (60 passe la borne basse et rend quand
   même `0x80023014`).
2. Le commentaire d'en-tête de `runtime/src/hle/sceNpCommerce2.cpp` (« les
   autres restent des refus nommés `CELL_ENOSYS` », :8-22 et :400-407) devient
   faux pour neuf entrées.
3. `COM2_REFUSAL(...)` ne doit plus couvrir que les entrées réellement sans
   contrat : les quatre `*StartAsync` du lot (b) et les dix « laissées de côté ».
4. Aucune structure Commerce2 n'est définie dans le dépôt aujourd'hui
   (`rg SceNpCommerce2` ne rend que `commerce2_hle.h`, le module et le test) —
   et il ne faut pas en ajouter pour ces neuf : aucune n'écrit de structure.
   Les tailles 44 / 32 / 4 de §1 sont de la documentation de contrat.
