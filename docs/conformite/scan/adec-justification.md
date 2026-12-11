# `cellAdec` — la justification « le codec vit dans `libcelpdec` (LLE) » est-elle prouvée ?

Audit en lecture seule. Aucun fichier du dépôt modifié, aucun build, aucun jeu lancé.
Worktree audité : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`.
Mesures faites sur le tronc (`fw/4.91`, `donnees/`) et sur la référence RPCS3.

## 0. Verdict

**Prouvée sur le fond, incomplète sur l'étape suivante.**

- `libadec.prx` (le PRX qui *est* `cellAdec` sur la console) **n'importe pas le décodeur** :
  il importe, comme **variable**, la table `CellAdecCoreOps` de CELP depuis un autre module,
  `cellCelpDec :: 0xFFE42C22 = g_cell_adec_core_ops_Celp`. Un répartiteur sans table ne
  décode rien : les 8 fonctions ne peuvent pas être écrites en HLE sans réimplémenter un
  décodeur CELP complet.
- Cet autre module est `libcelpdec.sprx`. **Il n'est pas déchiffré ici** : la copie de
  `donnees/devflash-out/…/sys/external/libcelpdec.sprx` (35 360 o) commence par
  `5343450000000002` (`SCE\0`) et `tools/inventory.py` n'en tire ni table de PRX ni export.
  Aucun des 33 modules ELF de `fw/4.91` ne fournit `0xFFE42C22`.
- Le commentaire de `runtime/src/hle/cellAdec.cpp:22-23` présente « the LLE line for
  libcelpdec » comme l'étape suivante sans dire que **l'étape commence par un
  déchiffrement** ; `port.json` de ssx ne liste même pas `libcelpdec` dans
  `files.firmware`. Tant que ce n'est pas fait, `CELL_ENOSYS` est la bonne réponse et elle
  est bien testée (10/10).

Preuve reproductible : `/tmp/opencode/work/adec/adec_claims.py` (21 assertions, sortie en
§6).

---

## 1. Les 8 fonctions de ssx

ssx importe **8** des 10 exports de `cellAdec` (il n'importe ni `OpenEx` ni `OpenExt`,
mesuré sur `donnees/psn-elf/SSX.elf`). NIDs et noms sont lus, pas recopiés : ils sortent
des tables d'export de `fw/4.91/libadec.prx` et de la table d'import de l'EBOOT, et
concordent.

| # | fonction | NID | corps de référence (RPCS3 `cellAdec.cpp`) | dépendance | verdict |
|---|---|---|---|---|---|
| 1 | `cellAdecQueryAttr` | `7E4A4A49` | **réel**, 35 l. (`:1449-1483`) | `get_core_ops()` → `getMemSize`, `getPcmHandleNum`, `getBsiInfoSize`, `getVersion` | refus justifié ; **seule exception partielle, voir §4** |
| 2 | `cellAdecOpen` | `D00A6988` | **réel**, 7 l. de façade (`:1577`) + `adecOpen` 93 l. (`:1484-1576`) | les 4 ops ci-dessus + `open`/`openExt` de la table | refus justifié |
| 3 | `cellAdecClose` | `847D2380` | **réel**, 44 l. (`:1606-1649`) | `handle->core_ops->close` | refus justifié |
| 4 | `cellAdecStartSeq` | `487B613E` | **réel**, 33 l. (`:1650-1682`) | `handle->core_ops->startSeq` | refus justifié |
| 5 | `cellAdecEndSeq` | `E2EA549B` | **réel**, 28 l. (`:1683-1710`) | `handle->core_ops->endSeq` | refus justifié |
| 6 | `cellAdecDecodeAu` | `1529E506` | **réel**, 55 l. (`:1882-1936`) | `get_new_pcm_handle` + `handle->core_ops->decodeAu` | refus justifié |
| 7 | `cellAdecGetPcm` | `97FF2AF1` | **réel**, 65 l. (`:1937-2001`) | `core_ops->realign` puis `core_ops->releasePcm` | refus justifié |
| 8 | `cellAdecGetPcmItem` | `BD75F78B` | **réel**, 32 l. (`:2002-2033`) | **pas d'appel direct** à `core_ops` : lit `pcm_item_queue`, dont la géométrie (nombre de frames, taille des bsi) est fixée par `Open` à partir des ops | refus justifié, dépendance transitive |

Aucune des 8 n'est un `UNIMPLEMENTED_FUNC` : dans la référence, ce sont les 18
`_SceAdecCorrectPtsValue_*` qui le sont (`cellAdec.cpp:39-56`), et ssx n'en importe
aucune. La référence a donc bien un corps pour chacune des 8 ; ce corps appelle du code
invité par pointeur de fonction.

La structure appelée fait **12 slots** (`cellAdec.h:410-424` :
`getMemSize, open, close, startSeq, endSeq, decodeAu, getVersion, realign, releasePcm,
getPcmHandleNum, getBsiInfoSize, openExt`) — le commentaire du handler dit « twelve » et
c'est exact.

---

## 2. Preuve que le décodeur est un autre PRX

### 2.1 `libadec.prx` n'a pas de codec CELP : il importe sa table

Table d'imports de `fw/4.91/libadec.prx`, mesurée par `tools/inventory.py` : 25 modules
importés, dont **23 fournissent une variable `CellAdecCoreOps`** (une par codec) et les 2
autres sont `sysPrxForUser` et `cellSpurs` (threads, files SPURS). Le bloc qui compte :

```
== cellCelpDec 1 f 1 v tls 0
   f E4B8FC4D _SceAdecCorrectPtsValue_Celp
   v FFE42C22 g_cell_adec_core_ops_Celp
```

Une **variable** importée est un pointeur résolu au chargement : le code derrière ce
pointeur n'est pas dans `libadec.prx`. Les 22 autres blocs de codec sont du même type (un
gvar `CellAdecCoreOps` par codec : `cell_libac3dec C58BB170`, `cellAtracXdec 4944AF9A`,
`cellDTSdec 15248EC5`, …). `libadec` est donc un **aiguillage** : il choisit un slot de la
table et l'appelle.

Côté référence, c'est la même architecture, en clair :
`get_core_ops(type)` (`cellAdec.cpp:1281-1330`) renvoie, pour CELP,
`ppu_module_manager::cellCelpDec.variables.find(0xffe42c22)->second.export_addr`, et
`cellAdec.cpp:2106-2110` déclare ce module avec un unique `REG_VNID(cellCelpDec,
0xffe42c22, g_cell_adec_core_ops_Celp)` plus la correction de PTS. RPCS3 n'écrit **jamais**
dans ce gvar : `grep -rn g_cell_adec_core_ops_atrac3 rpcs3/` ne rend que sa déclaration et
son `REG_VNID`, et `g_cell_adec_core_ops_lpcm` est le **seul** dont le `init` remplit les
12 slots (`:2051-2070`). Autrement dit, même RPCS3 n'a pas de décodeur CELP : il attend le
PRX.

### 2.2 Ce PRX existe, mais il est chiffré

```
$ ls donnees/devflash-out/dev_flash/sys/external/ | wc -l      → 144
  dont 142 en-têtes SCE\0, 2 ELF (= flashATRAC.pic, flashMP3.pic : des données, pas des modules)
$ head -c 8 …/libcelpdec.sprx | xxd -p                        → 5343450000000002
$ python3 -c 'inventory.prx_param / exports sur libcelpdec.sprx' → prx_param None, exports None
```

Le fichier pèse 35 360 o et `strings -n 6` n'en tire que 52 chaînes, aucune ne contenant
`celp` : l'en-tête SCE est intact mais le corps est chiffré, il n'y a pas de nom de module
en clair pour se rassurer. L'identification `cellCelpDec ↔ libcelpdec.sprx` vient de
`rpcs3/Emu/Cell/lv2/sys_prx.cpp:63` (`{ "libcelpdec.sprx", 0 }`, où `0` = **LLE**) et de
`DECLARE(ppu_module_manager::cellCelpDec)("cellCelpDec", …)` (`cellAdec.cpp:2106`).

### 2.3 Rien de déchiffré ne fournit `0xFFE42C22`

Balayage des modules ELF disponibles — 33 `.prx` de `fw/4.91`, plus les 2 `.pic` du dump
exclus comme données : **0 export** de `0xFFE42C22`. `fw/4.91` ne contient d'ailleurs aucun
fichier dont le nom contient `celp` (`find fw -iname '*celp*'` → vide) : 33 ELF (`.prx`) et
12 `SCE\0` (`.sprx`), 45 fichiers.

Conséquence mécanique, et c'est le point qui rend le refus honnête : dans
`runtime/src/ppu_runtime.cpp:195`, la résolution d'un import est **LLE d'abord** (export du
NID dans une image chargée), **HLE ensuite** (par nom). Le jour où `libadec.prx` est chargé,
les 8 imports de ssx se lient aux fonctions du PRX et **nos 8 refus deviennent du code
mort** ; mais le PRX, lui, déréférencerait un `core_ops` nul si `libcelpdec` n'est pas
chargé. Les deux images vont ensemble.

---

## 3. Ce qu'il faudrait débloquer

Dans cet ordre, et **aucune de ces étapes n'est un handler** :

1. **Déchiffrer** `libcelpdec.sprx` (et `libadec.sprx`/`libadec2.sprx` si l'on veut que
   l'aiguillage soit aussi LLE) — c'est `tools/decrypt_all.py` / `tools/unself.py` avec les
   clés du dump, puis vérification par `head -c 4` = `7f454c46` et
   `inventory.py … exports` non vide. Sans ça, rien d'autre n'est mesurable.
2. **Lifter** le PRX obtenu et l'ajouter, avec `libadec`, à `files.firmware` du port ssx :
   aujourd'hui la liste est `liblv2, libsysmodule, libsre, libgcm_sys, libfs, libvdec,
   libsmvd2, libspurs_jq` (`ports/ps3-port-ssx/port.json:24-33`) — ni `libadec`, ni
   `libcelpdec`. Le refus actuel est donc, en pratique, la **seule** implémentation de
   `cellAdec` dans le port.
3. **Le répartiteur hôte** : exécuter du code invité (`core_ops`) en tenant les deux files
   mutex/cond du contexte (référence `cellAdec.cpp:1540-1543`), avec les syscalls 100-110
   déjà présents (`runtime/src/lv2/sync.cpp:135-380`) mais sans ordonnanceur invité/hôte de
   ce type dans le runtime. C'est le vrai travail de code, et il vient **après** 1 et 2.
4. **Vérifier le chemin atteint** : le commentaire cite un journal `ADEC_CELP → libadec →
   libcelpdec` puis `CELPENC` et `libmic`, non re-mesuré ici (pas de run). Ce que j'ai
   mesuré sur l'EBOOT corrobore la thèse « messagerie vocale » : ssx importe aussi
   `cellCelpEnc` (8 fonctions, dont `cellCelpEncEncodeFrame`) et `cellMic` (9).

---

## 4. Un des 8 est-il implémentable sans codec ? `QueryAttr`, partiellement

### 4.1 Ce qui ne peut pas l'être

Le corps de référence de `QueryAttr` écrit `attr` **entièrement à partir de la table** :

```c
core_ops->getMemSize(ppu, attr);                 // remplit workMemSize (+memSize du codec)
const s32 pcm_handle_num   = core_ops->getPcmHandleNum(ppu);
const u32 bitstream_info_size = core_ops->getBsiInfoSize(ppu);
attr->workMemSize += (bitstream_info_size + sizeof(AdecFrame)) * pcm_handle_num
                     + sizeof(AdecContext) + 0x7f;
core_ops->getVersion(ppu, ver_lower);
attr->adecVerUpper = 0x491000;                   // la seule constante
attr->adecVerLower = *ver_lower;
```

Sans table, `workMemSize` et `adecVerLower` sont des inventions. Et `Open` **consomme**
`workMemSize` (`res->totalMemSize < attr->workMemSize → CELL_ADEC_ERROR_FATAL`) : une valeur
inventée ne produit pas un refus, elle produit un `Open` qui échoue ailleurs ou, pire, un
contexte de taille fausse qui déborde la mémoire du titre. Donc : pas d'implémentation
honnête de la partie utile.

### 4.2 Ce qui pourrait l'être, et son contrat exact

La **garde d'arguments** de `QueryAttr` ne dépend d'aucune table, et c'est du comportement
console mesurable :

| condition (référence `:1462-1465`) | retour |
|---|---|
| `type == NULL` | `CELL_ADEC_ERROR_ARG` = `0x80610003` |
| `type->audioCodecType` (s32, big-endian) `>= 32` | idem |
| `== CELL_ADEC_TYPE_INVALID1` (= **0**) | idem |
| `== CELL_ADEC_TYPE_INVALID2` (= **26**) | idem |
| `== CELL_ADEC_TYPE_INVALID3` (= **27**) | idem |
| `attr == NULL` | idem |
| sinon (ex. CELP = **11**) | la console : `CELL_OK` + `attr` rempli → ici : `CELL_ENOSYS` |

Contraintes pour que ce soit un gain et pas une régression :

- **ne rien écrire dans `attr`** dans le chemin de refus — le test actuel l'exige
  (`tests/refusal_handlers.cpp:64-69`, `untouched()`), et écrire `adecVerUpper = 0x491000`
  puis refuser serait exactement la « half-written structure » que le fichier dénonce ;
- la lecture de `type->audioCodecType` se fait sans validation de pointeur, comme la
  console et comme la référence : un `type` invalide doit faulter, pas être « réparé » ;
- ne pas toucher aux 7 autres : elles commencent toutes par `handle->_this != handle`, donc
  par un déréférencement d'un handle que notre `Open` n'a **jamais produit** (ssx garde la
  variable non initialisée après le refus). Implémenter leur garde reviendrait à déréférencer
  un pointeur invité arbitraire : plus risqué que le refus, pour zéro gain de conformité.

**Gain réel : faible.** ssx appelle `QueryAttr` avec un type valide et un `attr` réel : il
verrait toujours `CELL_ENOSYS`. Le seul cas où le comportement change est un appel malformé,
qui n'est pas ce qui bloque le titre. Je le signale comme *possible*, pas comme *à faire* —
et surtout : l'implémenter ne doit pas être compté comme « `QueryAttr` implémenté ».

---

## 5. Couverture du test

`tests/refusal_handlers.cpp` (câblé dans `CMakeLists.txt:831-835`,
`add_test(NAME refusal_handlers …)`) contient **10 cas `cellAdec`** (`:81-90`), soit les 8 de
ssx **plus** `OpenEx` et `OpenExt` (les 2 que ssx n'importe pas ; `audit/refus-chemin-reel.md`
les classe « jamais importé »). Chaque cas vérifie trois choses :

1. `r3 == 0x80010003` (`CELL_ENOSYS`) — et non `CELL_OK`, et non un code de l'espace
   `CELL_ADEC_ERROR_*` (le test nomme ce piège : « inventing one is the cellSpurs mistake ») ;
2. l'appel est routé par la clé `cellAdec::<nom>` que portent les imports : `call()` rend
   `0xFFFFFFFF` si la clé manque, donc un export non enregistré fait échouer la vérification 1 ;
3. le buffer de l'appelant, rempli de `0xEE`, est **intact** après l'appel.

Les arguments passés sont des pointeurs plausibles vers un buffer invité réel, pas quatre
zéros : le refus ne dépend donc pas de la nullité des arguments.

Ce que le test **ne** vérifie pas, malgré ce que dit son commentaire d'en-tête (« the name in
the log ») : le **texte du log**. Aucun `LOG_WARN` n'est capturé ; seule la clé de registre
est vérifiée. C'est une nuance de formulation, pas un trou de couverture fonctionnelle.

**Non exécuté ici** : le binaire n'existe dans aucun `build*/` de la machine, et je n'ai pas
compilé — charge mesurée `25.30 14.36 10.20` au moment de l'audit, machine partagée, et la
règle est « une compilation à la fois ». La vérification est donc une **lecture** du fichier
(10/10 présents) et l'assertion `claim 6` du script, pas un run.

---

## 6. Mesure reproductible

`/tmp/opencode/work/adec/adec_claims.py` — 6 groupes, 21 assertions, lecture seule,
`ulimit -v 2000000`. Sortie :

```
claim 1 -- libadec.prx exports the cellAdec surface
  ok   libadec.prx is a decrypted ELF -- 7f454c4602020166
  ok   ten exports under module cellAdec -- 10
  ok   7E4A4A49 -> cellAdecQueryAttr … (les 8)
claim 2 -- libadec imports the CELP core-ops table, it does not contain it
  ok   libadec.prx imports cellCelpDec::0xFFE42C22 as a variable
       -- [{"nid": "FFE42C22", "name": "g_cell_adec_core_ops_Celp"}]
  ok   0xFFE42C22 is not an export of libadec.prx
claim 3 -- libcelpdec.sprx exists in the dump but is encrypted
  ok   it starts with the SCE\0 header, not ELF -- 5343450000000002
  ok   inventory.py reads no PRX/export table from it -- size=35360
claim 4 -- nothing decrypted exports 0xFFE42C22
  ok   no decrypted module exports FFE42C22 -- 33 modules scanned
claim 5 -- ssx imports the eight, and its port does not lift the codec
  ok   SSX.elf imports exactly these eight
  ok   port.json files.firmware names neither libadec nor libcelpdec
claim 6 -- ten refusals registered, all ten in the test
  ok   cellAdec.cpp registers ten refusals
  ok   refusal_handlers.cpp exercises all ten -- 10

PROVEN: every claim of the cellAdec justification holds on this machine.
```

Le script sort en 1 et nomme l'assertion qui casse si un PRX déchiffré apparaît avec
`0xFFE42C22` (c.-à-d. le jour où l'étape 1 du §3 est faite, il faut relire le refus).

---

## 7. Défauts relevés en passant (hors périmètre du refus)

| où | constat |
|---|---|
| `runtime/src/hle/cellAdec.cpp:10-11` | « only LPCM and ATRAC3+ have a body » : **faux** pour ATRAC3+. Mesuré : `g_cell_adec_core_ops_atrac3` (`cellAdec.cpp:18`) n'a que sa déclaration et son `REG_VNID` (`:2092`) ; aucun `init` ne le remplit. Seul `g_cell_adec_core_ops_lpcm` a un `init` de 12 slots (`:2051-2070`). La formulation correcte est « seul LPCM a un corps ; tous les autres, ATRAC3+ compris, attendent leur PRX ». Cela **renforce** la justification, mais la phrase est à corriger. |
| `runtime/src/hle/cellAdec.cpp:22-23` | « The next step is the LLE line for libcelpdec » : l'étape commence par **déchiffrer** le PRX (§2.2), et le port ssx ne le liste pas dans `files.firmware` (§3.2). Déjà relevé par `audit/refus-chemin-reel.md:263` ; toujours présent. |
| `runtime/src/hle/cellAdec.cpp:3-4` | cite `scan/adec-impl.md`, qui n'a jamais été commité ; les fiches réelles sont `scan/codecs.json` et `scan/media.json`. Le commentaire le dit déjà (« was never committed »), donc c'est documenté, pas un défaut. |
| `runtime/src/hle/cellAdec.cpp` en-tête | « 8 refus » côté ssx, « 10 » côté fichier : les deux nombres sont justes (8 importés, 10 enregistrés) mais la fiche de synthèse `audit/refus-chemin-reel.md` compte `cellAdec | 10` alors que le commentaire du handler parle du titre ; préciser « 10 exports refusés, 8 atteints par ssx » éviterait la confusion. |
