# `cellAdec` / CELP — faisabilité pour ssx

Analyse en lecture seule. Aucun fichier du dépôt modifié, aucun build, aucun jeu lancé.
Worktree de référence : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`.
Référence lue : `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/cellAdec.cpp` (2 211 l.).
Preuve reproductible : `/tmp/opencode/work/adec/adec_faisabilite.py` (6 groupes + un contrôle de relocalisation, sortie en §6).

---

## 0. Verdict

**1. Les 8 fonctions de ssx ne contiennent aucun décodage.** Dans la référence, elles ont
toutes un corps réel (763 lignes pour les 8 + leurs aides + leurs 4 callbacks) et toutes
finissent par un appel indirect dans une table de 12 pointeurs de fonction,
`CellAdecCoreOps`, qui n'existe pas dans `libadec.prx` : elle est **importée** de 23 modules
codec (26 variables). Il n'y a donc pas de « codec à porter » dans `cellAdec` ; il y a un
répartiteur et des files.

**2. RPCS3 n'utilise pas ffmpeg pour `cellAdec`, et ffmpeg ne sait pas décoder le CELP
PS3.** Dans RPCS3, `utils::audio_decoder` (le pont ffmpeg) a **un seul** consommateur :
`cellMusicDecode.cpp:52` (lecture de musique depuis un fichier). `cellAdec.cpp` ne mentionne
jamais ffmpeg ; pour CELP il attend `libcelpdec.sprx` en LLE (`sys_prx.cpp:63`, drapeau `0`).
Sur cette machine, `ffmpeg -codecs | grep -i celp` rend `qcelp`, `acelp.kelvin`, `sipr` —
trois bitstreams Qualcomm/Sipro/RéalAudio, aucun Sony, aucun PS3.

**3. Un HLE « contrat + ffmpeg » est impossible, pas cher-mais-inutile.** Le contrat coûte
~763 lignes de C++ (mesuré) plus ~674 lignes de structures ; il débouche sur un `decodeAu`
qui n'a **aucun backend à appeler**. Le remplir de silence est exactement ce que la règle
« jamais de faux succès » interdit, et c'est précisément ce que fait l'antécédent voisin
(`ps3recomp`, `cellAdecCelp8.c:70-74` : `memset` de zéros puis `CELL_OK`).

**4. La prémisse « ses core-ops sont un import de donnée, donc impossible à lifter » est
inexacte sur le module qu'elle vise.** Mesuré ici : `libcelpdec.sprx` **se déchiffre**
(`tools/unself.py`, 35 360 → 54 712 o), n'importe **aucune** variable, et **exporte** la
table (`FFE42C22` à `0xc6dc`). C'est `libadec` qui importe les 26 variables — et le lifter
les jette **en silence** (`recomp/lift-rs/src/elf.rs:219`, `let _ = num_var;`). Le vrai
obstacle n'est pas là : la table est publiée au **démarrage du module** (le mot à `0xc6dc`
reste 0 même après `tools/prx_relocate.py`, mesuré), et le décodeur CELP de `libcelpdec` est
un **programme SPU de 41 Ko** lancé comme **tâche SPURS**
(`cellSpursCreateTasksetWithAttribute`, `cellSpursCreateTask…`, `cellSpursQueuePushBody/PopBody`
— 18 imports). Ni le démarrage de module ni ce sous-système n'existent dans le runtime.

**5. Voie la moins chère : le refus définitif, nommé.** Coût 0, et il ne coûte rien au titre :
le port a mesuré `cellAdec` à **0 appel** sur 4 runs (`docs/JOURNAL.md`, manches 363 et 365).
Si la capacité est réellement voulue, la seule voie qui produise de l'audio est la lift LLE
complète — quatre prérequis, dont trois sont des chantiers (détail §5).

---

## 1. Les fonctions réellement nécessaires aux 8 NID de ssx

NIDs, noms et corps lus dans la référence et concédés par la table d'import de `SSX.elf`
(mesure §6, claim 1 et 3) :

| # | export | NID | lignes du corps | ce que le corps appelle |
|---|---|---|---|---|
| 1 | `cellAdecQueryAttr` | `7E4A4A49` | 34 | `get_core_ops` → `getMemSize`, `getPcmHandleNum`, `getBsiInfoSize`, `getVersion` |
| 2 | `cellAdecOpen` | `D00A6988` | 6 (+ `adecOpen` 92) | les 4 ops ci-dessus, puis `open` (ou `openExt` si SPURS) |
| 3 | `cellAdecClose` | `847D2380` | 43 | `core_ops->close`, puis 1 mutex lv2 + 2 files |
| 4 | `cellAdecStartSeq` | `487B613E` | 32 | `core_ops->startSeq` |
| 5 | `cellAdecEndSeq` | `E2EA549B` | 27 | `core_ops->endSeq` |
| 6 | `cellAdecDecodeAu` | `1529E506` | 54 | `get_new_pcm_handle` + `core_ops->decodeAu` |
| 7 | `cellAdecGetPcm` | `97FF2AF1` | 64 | `core_ops->realign` puis `core_ops->releasePcm` |
| 8 | `cellAdecGetPcmItem` | `BD75F78B` | 30 | rien de direct : lit `pcm_item_queue` |

ssx n'importe ni `OpenEx` ni `OpenExt` (6 et 14 l.) ; il n'importe non plus aucune des 18
`_SceAdecCorrectPtsValue_*`, qui sont les **seules** fonctions `UNIMPLEMENTED_FUNC` du
fichier de référence (l. 39-56).

Ce que les 8 partagent et qu'il faut écrire avec elles, toujours mesuré dans la référence :

| bloc | lignes |
|---|---|
| `AdecContext` : `get_new_pcm_handle`, `verify_pcm_handle`, `get_au_info`, `set_state`, `get_pcm_item`, `set_pcm_item`, `link_frame`, `unlink_frame`, `reset_frame`, `correct_pts_value` | 14+11+9+11+11+16+33+51+8+93 = **267** |
| les 4 callbacks invités `adecNotifyAuDone/PcmOut/Error/SeqDone` | 28+58+19+19 = **124** |
| `get_core_ops` (le `switch` de 30 codecs) | 39 |
| **total dispatcheur atteignable par les 8** | **763** |
| + `OpenEx`/`OpenExt` (les deux que ssx n'importe pas) | 785 |

Pour situer : `cellAdec.h` fait 1 445 lignes, dont 674 pour la partie générique (enums,
`CellAdecPcmItem`, `AdecFrame`, `AdecOutputQueue`, `AdecContext`, `CellAdecCoreOps`) — les
structures sont dans la référence, elles ne sont donc **pas** à retranscrire de mémoire.
Et le seul codec que RPCS3 implémente vraiment en HLE, **LPCM (audio non compressé)**, pèse
**850 lignes** (`exec` 471 + `send_command` 56 + entrée 15 + 12 core-ops 308) : c'est le
mètre-étalon d'un « corps de codec » dans ce fichier.

Conclusion du §1 : les 8 fonctions ne demandent pas de codec, elles demandent **une table de
12 pointeurs de fonctions invitées**. Tout le reste du fichier (1 400 lignes) est du
traitement de codecs que ssx n'utilise pas.

---

## 2. Le décodage CELP : ffmpeg ou pas ?

### 2.1 RPCS3 ne passe pas par ffmpeg

- `grep -n audio_decoder rpcs3/Emu/Cell/Modules/cellAdec.cpp` → **aucune ligne**.
- `utils::audio_decoder` (le pont `libavcodec`, `util/media_utils.cpp`) a **un seul**
  consommateur dans tout RPCS3 : `Emu/Cell/Modules/cellMusicDecode.cpp:52`. C'est la
  musique du XMB, pas `cellAdec`.
- Pour CELP, RPCS3 fait `get_core_ops(CELL_ADEC_TYPE_CELP)` →
  `ppu_module_manager::cellCelpDec.variables.find(0xffe42c22)->second.export_addr`
  (`cellAdec.cpp:1296`), c'est-à-dire **le PRX du firmware**, déclaré LLE dans
  `sys_prx.cpp:63` (`{ "libcelpdec.sprx", 0 }`). RPCS3 ne décode donc pas CELP : il exécute
  le code Sony, PPU **et SPU**.

### 2.2 ffmpeg 6.1.1 de cette machine ne connaît pas le CELP PS3

```
$ ffmpeg -hide_banner -codecs | grep -i celp
 D.AIL. acelp.kelvin   Sipro ACELP.KELVIN
 D.AIL. qcelp          QCELP / PureVoice
 D.AIL. sipr           RealAudio SIPR / ACELP.NET
```

Trois décodeurs de la famille CELP, aucun n'est le codec Sony :

| décodeur | ce qu'il décode réellement | pourquoi ce n'est pas le CELP PS3 |
|---|---|---|
| `qcelp` | Qualcomm PureVoice, IS-733 (13k) / IS-96 (8k) | autre normalisation, autre trame, autre quantification |
| `acelp.kelvin` | Sipro ACELP.KELVIN | codec de labo, bitstream propre |
| `sipr` | RealAudio Sipro/ACELP.NET | idem |

Il n'existe **aucun** décodeur « Sony CELP » dans ffmpeg, et aucun parseur/démuxeur
associé : même en supposant le DSP identique, ffmpeg n'a pas la grammaire de trame. Le CELP
PS3 n'a pas de spécification publique ; la seule implémentation disponible sur cette machine
est le binaire SPU du dump (§4).

### 2.3 Ce qui le fait, à la place

`libcelpdec.sprx` : un PPU de ~7,6 Ko (24 cibles de `bl`) qui crée une **tâche SPURS** et
pousse les trames dans une **file SPURS** ; le décodage lui-même est le programme SPU de
**41 168 octets** (10 292 instructions) embarqué à l'offset `0x1e80`, entrée `0x3050`,
LS `0x3000`. C'est la mesure qui manquait : le CELP PS3 est du **code SPU**, pas du code PPU.

---

## 3. Chiffre : un HLE « contrat + ffmpeg », et la réponse honnête

### 3.1 Ce que coûterait le contrat, si ffmpeg savait

| poste | lignes |
|---|---|
| dispatcheur (les 8 exports + `Open`/`OpenEx`/`OpenExt`, aides `AdecContext`, 4 callbacks) | **785** |
| en-tête : structures/énumérations/files (`cellAdec.h` 8-681) | **674** |
| pont vers le décodeur : `decodeAu`, `realign`, `releasePcm`, `open/close`, `startSeq/endSeq`, `getMemSize`, `getPcmHandleNum`, `getBsiInfoSize`, `getVersion` (12 slots) | **~150** |
| **total pour un décodeur alimenté par une bibliothèque hôte** | **~1 600** |

Ordre de grandeur, cohérent avec LPCM qui pèse 850 lignes **sans** décodeur externe.

### 3.2 Ce qu'il faut répondre quand ffmpeg ne sait pas

Il faut répondre **non**, et voici pourquoi ce n'est pas du zèle :

1. **Il n'y a rien à déléguer.** Les 12 slots appellent un codec ; ffmpeg n'en fournit
   aucun pour ce bitstream. Un HLE qui « décode » en zéro est un faux succès : le titre
   reçoit des échantillons muets et un `CELL_OK`, et la panne ressort trente secondes plus
   loin, dans le mixeur audio, sans mention du codec. C'est la faute que le dépôt a déjà
   payée (`cellSpurs` rendant `CELL_OK` sur un event flag non attaché, cf. en-tête de
   `runtime/src/hle/cellSpurs.cpp`).
2. **L'antécédent voisin a déjà fait exactement ça.** `ps3recomp` a un module
   `cellAdecCelp8.c` dont l'en-tête dit `Stub — decode produces silence` et dont
   `Decode` fait `memset(pcmOut, 0, 160*2)` puis `return CELL_OK` (l. 70-74). Ses
   constantes de débit (`5700/6200/7700/14400`) ne viennent d'aucune source : c'est le
   modèle de ce qu'il ne faut pas porter. Le même fichier, `cellAdec.c:6`, annonce
   « an audio codec library (e.g., FFmpeg) » — l'hypothèse de cette fiche, restée sans
   implémentation.
3. **Le contrat seul n'apporte rien.** Les 785 lignes de dispatcheur, sans table, ne
   produisent ni `workMemSize` juste dans `QueryAttr`, ni PCM dans `GetPcm`. Les écrire et
   laisser `decodeAu` répondre `CELL_ENOSYS` serait 785 lignes pour déplacer le refus de
   trois fonctions plus loin.

La réponse honnête est donc : `CELL_ENOSYS` **nommé**, avec le chemin du codec dans le log —
ce que fait déjà `runtime/src/hle/cellAdec.cpp` (« the codec lives in its firmware PRX:
libcelpdec/libatxdec, LLE »).

---

## 4. `files.firmware` de ssx, et la liftabilité réelle

### 4.1 `cellAdec` n'est pas dans le port

`ports/ps3-port-ssx/port.json:24-36`, mesuré :

```
files.firmware = liblv2, libsysmodule, libsre, libgcm_sys, libfs, libvdec, libsmvd2,
                 libspurs_jq, libnet, libssl, librtc, libhttp
```

Ni `libadec`, ni `libcelpdec`. Côté `SSX.elf` (mesuré) : 8 imports `cellAdec`, et **aucun**
import `cellCelpDec` — la variable est tirée par `libadec`, pas par le titre.

### 4.2 `libadec.prx` : liftable, mais le lifter jette ses 26 variables

Mesure sur `fw/4.91/libadec.prx` (65 552 o, déjà déchiffré) :
25 modules importés, **40 fonctions**, **26 variables** réparties sur **23 modules**, une
`CellAdecCoreOps` par codec — dont `cellCelpDec :: FFE42C22`.

Le lifter actuel (`recomp/lift-rs/src/elf.rs:194-227`) lit `num_var` puis l'ignore :

```rust
let num_var = be16(b, 8);
...
let _ = num_var;
```

et `codegen.rs` n'émet qu'une table d'imports **de fonctions**
(`const ImportEntry imports[]`, `import_count`). Conséquence mécanique : une image de
`libadec` liftée aujourd'hui contient 40 imports résolus et **26 emplacements de données
laissés à zéro**, sans un mot dans le log. Le premier `bctrl` du répartiteur part alors à
l'adresse 0. C'est un faux succès silencieux du lifter, pas une propriété du codec.

**Correction de la prémisse** : ce n'est pas `libcelpdec` qui « importe ses core-ops », c'est
`libadec`. Le coût de la correction est faible (elf.rs + codegen.rs + une passe de patch au
chargement : de l'ordre de 80 lignes, plus un test) — mais il ne débloque rien tout seul,
parce que l'image de `libadec` appelle ensuite une table de fonctions invitées et que
`libcelpdec` doit avoir rempli cette table à son **init de bibliothèque** (voir 4.5).

### 4.3 `libcelpdec.sprx` se déchiffre ici — mesure neuve

```
$ python3 tools/unself.py \
    /root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external/libcelpdec.sprx \
    /tmp/opencode/work/adec/libcelpdec.elf
... -> /tmp/.../libcelpdec.elf type 4 rev 0x1c size 54712
$ head -c 4 → 7f454c46
```

Contrôle de confiance sur le même outil et les mêmes clés : la copie `dev_flash` de
`libadec.sprx` se déchiffre en une image **octet pour octet identique** au
`fw/4.91/libadec.prx` déjà utilisé par les lifts (`md5 78f805106d31401178da278380c49486`
des deux côtés). Le chemin de déchiffrement n'est donc pas approximatif.

La fiche `docs/conformite/scan/adec-justification.md` §2.2 concluait « il est chiffré, rien
n'est mesurable » : **cette conclusion est périmée**, le déchiffrement marche. Ce qui reste
vrai, c'est qu'aucun module déchiffré de `fw/4.91` n'exporte `FFE42C22` — mais le module qui
le fait est dans le dump, et il se déchiffre.

### 4.4 Anatomie mesurée du module

| | valeur |
|---|---|
| image déchiffrée | 54 712 o, 2 `PT_LOAD` : texte `0xc680` (50 816 o, avec l'ELF SPU dedans) + données `0x12c` |
| imports | **2 modules, 22 fonctions, 0 variable** — `cellSpurs` 18, `sysPrxForUser` 4 |
| exports | module `cellCelpDec` : `E4B8FC4D` (`_SceAdecCorrectPtsValue_Celp`, `0xc73c`) et `FFE42C22` (`g_cell_adec_core_ops_Celp`, `0xc6dc`) |
| SPU embarqué | offset fichier `0x1e80`, entrée `0x3050`, texte SPU `0xa0d0` (41 168 o) à LS `0x3000` |
| PPU utile | ~7,6 Ko avant l'image SPU, 24 cibles de `bl` uniques |
| syscalls PPU | 48 `sc` (dont 100-109 : mutex, cond, threads) |

`libcelpdec` est donc, contrairement à la prémisse, **le module le plus liftable du lot** :
zéro import de donnée, 22 imports de fonction dont 18 sont un seul module.

### 4.5 Mais la lift ne décode rien : quatre prérequis, pas un

Dans l'ordre où ils bloquent :

1. **Imports de données dans le lifter + le runtime** (~80 lignes) — les 26 gvars de
   `libadec`, écrites au chargement de l'image. Petit, mais c'est aussi ce qui rendrait le
   drop actuel visible au lieu d'être silencieux.
2. **Exécuter le chargement du module.** `libcelpdec` ne publie pas
   `g_cell_adec_core_ops_Celp` dans le fichier : le mot à `0xc6dc` vaut 0, et il vaut
   **toujours 0 après `tools/prx_relocate.py`** — mesuré, alors que les relocalisations du
   même passage ont bien écrit `0x3a001900` à `0xc780`. Ce n'est donc pas une
   relocalisation : la table est publiée quand le module **tourne** (l'entrée de
   bibliothèque `cellCelpDec_Library` a un `start`, que `prx_relocate.py` nomme). Or le
   runtime ne charge pas les modules firmware : ils sont **liés statiquement** à des bases
   fixes (`lift/lle_layout.json`, `libspurs_jq.prx → 0x39000000`) et `loader.cpp` n'appelle
   aucun démarrage de module. Aujourd'hui l'appel de `libadec` au répartiteur partirait sur
   un pointeur nul. Il n'existe **aucun** mécanisme de démarrage de module lifté dans
   l'arbre (grep `lib_ent`/`init_fn`/`module_start` : rien).
3. **Les tâches SPURS.** Les 18 imports de `libcelpdec` sont l'API *taskset*, pas l'API
   *workload* que ssx utilise :
   `_cellSpursAttributeInitialize`, `cellSpursInitializeWithAttribute`,
   `_cellSpursTasksetAttributeInitialize`, `cellSpursCreateTasksetWithAttribute`,
   `_cellSpursTaskAttributeInitialize`, `cellSpursCreateTaskWithAttribute`,
   `cellSpursTaskGetContextSaveAreaSize`, `cellSpursTaskGetReadOnlyAreaPattern`,
   `cellSpursJoinTaskset`, `cellSpursShutdownTaskset`, `cellSpursFinalize`,
   `_cellSpursQueueInitialize`, `cellSpursQueuePushBody`, `cellSpursQueuePopBody`,
   `cellSpursQueueAttachLv2EventQueue`, `cellSpursQueueDetachLv2EventQueue`,
   `cellSpursAttributeSetNamePrefix`, `cellSpursTasksetAttributeSetName`.
   Le runtime n'a que des event flags et des `LFQueue`
   (`runtime/src/hle/cellSpurs.cpp`, 323 lignes ; grep `CreateTaskset`/
   `InitializeWithAttribute` : zéro). RPCS3, pour la même API, a **5 596 lignes**
   (`Emu/Cell/Modules/cellSpurs.cpp`) **et** le support côté SPU. Une tâche SPURS n'est pas
   un job : elle a un contexte sauvegardé, une zone read-only, un descripteur, et son
   ordonnancement.
4. **Exécuter un ELF SPU de firmware.** Le runtime a un interpréteur SPU
   (`runtime/src/spu/interpreter.cpp` + `thread.cpp`, 3 044 l.) et un système de blocs
   natifs, mais ssx tourne avec **0 bloc SPU** (`lift/spu/spu_registry.cpp` :
   `count = 0`). Rien n'a jamais chargé un ELF SPU **contenu dans un PRX** — l'inventaire
   le sait détecter (`spu_images`), pas le runtime.

Les points 3 et 4 sont le vrai prix ; 1 et 2 sont les petites portes qui donnent
l'illusion que c'est fini.

---

## 5. La voie la moins chère pour que ssx ait un décodeur CELP

### 5.1 Les trois options, chiffrées

| option | ce que ça donne | coût mesuré | verdict |
|---|---|---|---|
| **A. HLE + ffmpeg** | rien : ffmpeg n'a pas le bitstream ; le HLE ne peut que rendre du silence avec `CELL_OK` | 785 l. de dispatcheur + 674 l. de structures + ~150 l. de pont, **et zéro backend** | **impossible** — pas cher, mais c'est un faux succès |
| **B. Lift LLE avec imports de donnée** | de l'audio réel, si les 4 prérequis du §4.5 sont faits | ~80 l. (imports de donnée) + lift de 2 PRX (mécanique) + **démarrage de module** + **taskset SPURS** + **exécution d'un ELF SPU de PRX** | **possible, mais c'est un projet** : 3 chantiers, dont un (taskset SPURS) sans équivalent dans l'arbre |
| **C. Refus définitif, nommé** | `CELL_ENOSYS` + une ligne de log qui nomme `libcelpdec` | **0 l.** (déjà en place : 10 refus, testés 10/10) | **recommandé** |

### 5.2 Pourquoi C, et ce que ça coûte au titre : rien de mesuré

Le port a déjà mesuré la question (journal, lecture, non re-mesuré ici — pas de run) :

- manche 363 : `cellAdec` — « 0 occurrence, 0 appel pendant le film » sur 4 runs
  (2 sains, 2 gelés), et `libcelpdec.sprx` « chargé en HLE avec succès » est un
  `LoadModule` de `libsysmodule`, pas un décodage ;
- manche 365 : « aucun appel `cellAdec*` n'a lieu (0 `unimplemented cellAdec`) » ;
  ssx n'importe que `libadec_stub`/`libcelpenc_stub` parmi les modules média.

Et la forme de l'usage confirme que CELP est la **messagerie vocale**, pas le jeu : ssx
importe, mesuré, `cellMic` (9 fonctions : `Init`, `Open`, `Start`, `Read`…) et `cellCelpEnc`
(8 : `Open`, `Start`, `EncodeFrame`, `GetAu`…). Un décodeur CELP ne sert qu'au retour audio
d'un message vocal reçu — un chemin qui exige en plus le réseau, `cellVoice`/`cellMic` et un
compte en ligne. Le refus actuel ne bloque donc rien de mesuré ; il nomme correctement ce
qui manque le jour où ce chemin est pris.

### 5.3 Ce qui ferait changer le verdict

Trois déclencheurs, à traiter séparément, dans cet ordre :

1. **Si le refus silencieux gêne le diagnostic** (pas la lecture) : rendre le drop des
   imports de donnée **visible** dans le lifter (« N variables ignorées ») plutôt que de les
   implémenter. ~10 lignes, et cela supprime la classe de bug « pointeur nul au premier
   appel » pour tous les modules, pas seulement `libadec`.
2. **Si un autre titre a besoin d'un codec dont le PRX est du PPU pur** (AC3, MP3, ATRAC3…) :
   là, les prérequis 1 et 2 du §4.5 suffisent et le coût est réellement ~1 milestone. C'est
   un argument pour faire 1 et 2 **pour eux**, pas pour CELP.
3. **Si l'audio du message vocal devient un objectif** : il faut le taskset SPURS (3) et
   l'exécution d'un ELF SPU de PRX (4), et il n'existe alors qu'un seul oracle de validation
   — le PRX lui-même — donc aucun moyen de distinguer « mon taskset est faux » de « mon
   implémentation CELP est fausse » pendant tout le développement.

### 5.4 La phrase à garder

`cellAdec` n'est pas un codec à porter : c'est un répartiteur de 763 lignes qui attend une
table. Le codec CELP de ssx est un **programme SPU de 41 Ko** dans `libcelpdec.sprx`, lancé
comme **tâche SPURS** ; ffmpeg ne connaît pas son bitstream et RPCS3 ne le décode pas non
plus. Tant qu'il n'y a pas de taskset SPURS dans le runtime, la seule réponse honnête reste
`CELL_ENOSYS` nommé — et c'est aussi la moins chère.

---

## 6. La mesure

```
$ ulimit -v 2000000 && timeout 180 python3 /tmp/opencode/work/adec/adec_faisabilite.py
claim 1 -- the ten exports have real bodies; only the 18 PTS helpers are stubs
  ok   cellAdecQueryAttr body = 34 lines      ok   cellAdecOpen body = 6 lines
  ok   cellAdecClose body = 43 lines          ok   cellAdecStartSeq body = 32 lines
  ok   cellAdecEndSeq body = 27 lines         ok   cellAdecDecodeAu body = 54 lines
  ok   cellAdecGetPcm body = 64 lines         ok   cellAdecGetPcmItem body = 30 lines
  ok   cellAdecOpenEx body = 6 lines          ok   cellAdecOpenExt body = 14 lines
  ok   adecOpen body = 92 lines               ok   get_core_ops body = 39 lines
  ok   18 _SceAdecCorrectPtsValue_* are UNIMPLEMENTED_FUNC (18)
  -- dispatcher for the 8 ssx entries + helpers + callbacks = 763 lines
  -- with OpenEx/OpenExt the ten = 785
  -- LPCM codec body (uncompressed PCM) = 850 lines
  -- cellAdec.h generic part (lines 8-681) = 674 lines

claim 2 -- RPCS3 does not decode CELP and does not route cellAdec through ffmpeg
  ok   cellAdec.cpp never mentions audio_decoder
  ok   utils::audio_decoder has one consumer: cellMusicDecode.cpp:52
  ok   ffmpeg has no Sony/PS3 CELP decoder
  ok   qcelp (Qualcomm PureVoice) exists but is an IS-733/IS-96 bitstream

claim 3 -- ssx imports the eight, its port lifts neither libadec nor libcelpdec
  ok   files.firmware names neither libadec nor libcelpdec
  ok   SSX.elf imports exactly 8 cellAdec entries
  ok   SSX.elf never imports cellCelpDec itself (the gvar is pulled by libadec)

claim 4 -- libadec.prx is liftable but imports 26 codec gvars: the lifter drops them in silence
  -- imports: 25 modules, 40 functions, 26 variables
  ok   libadec.prx imports 26 variables (26)
  ok   cellCelpDec::FFE42C22 (g_cell_adec_core_ops_Celp) is one of them
  ok   lift-rs parses num_var and discards it (elf.rs)
  ok   lift-rs has no variable-import record type
  ok   codegen emits one import table of functions only (no data slots)

claim 5 -- libcelpdec.sprx decrypts here, imports no data, and its decoder is an SPU program
  -- ... -> libcelpdec.elf type 4 rev 0x1c size 54712
  ok   decrypted image is an ELF (7f454c46)
  ok   libcelpdec imports 0 variables (0) -- the gvar is an export, not an import
  ok   libcelpdec exports FFE42C22 (it FILLS the table libadec reads)
  ok   one SPU ELF is embedded at file offset 0x1e80
  ok   the CELP decode is a SPURS task talking over SPURS queues (18 imports)

claim 5.5 -- the gvar is neither in the file nor filled by a file relocation: the module must run to publish it
  -- cellCelpDec_Library  base 0x3a000000 toc 0x3a014790 start 0x3a00c70c relocs {6: 22, 4: 22, 1: 95}
  ok   prx_relocate finds the cellCelpDec library and its base/toc/start
  ok   after relocation the gvar at 0xc6dc is still 0 (0x0) -- no file reloc fills it
  ok   relocations did run: 0xc780 holds 0x3a001900

claim 6 -- the runtime has no cellSpurs taskset, so nothing could run that task
  ok   runtime/src/hle/cellSpurs.cpp has no taskset/initialize handler
  ok   it has event flags and LFQueue only
  -- for scale, RPCS3's HLE cellSpurs.cpp = 5596 lines
  ok   runtime registers 10 cellAdec refusals (10)

PROVEN: every number above is measured, not remembered.
```

Lectures complémentaires, non mesurées par le script (lues) :
`docs/JOURNAL.md` manches 363 et 365 (0 appel `cellAdec`), `PORT/port.json:24-36`,
`ps3recomp/libs/codec/cellAdecCelp8.c` (antécédent du stub silencieux).
Le contrôle 5.5 réutilise `tools/prx_relocate.py` sur l'image déchiffrée, base `0x3a000000`.

---

## 7. Écarts relevés, pour les fiches voisines

| où | constat |
|---|---|
| `docs/conformite/scan/adec-justification.md` §2.2, §0 | « `libcelpdec.sprx` n'est pas déchiffré ici » : **périmé**. Il se déchiffre avec `tools/unself.py` et les clés du dépôt ; le contrôle `libadec.sprx ≡ fw/4.91/libadec.prx` (md5 identique) prouve que la sortie est fiable. |
| même fiche, §0 et §2.1 | « ses core-ops sont un import de donnée » : vrai de `libadec`, **faux de `libcelpdec`** (0 variable importée, 2 exports). La conséquence pratique change : le blocage est le taskset SPURS, pas la lift. |
| même fiche, §2.1 | « 23 modules fournissent une variable » : exact, et le total est **26 variables** — 22 modules à une variable chacun (dont `cell_libac3dec`, `cellAtrac3dec`, `cellMP3dec`, `cellAtrac3multidec`) + `cellAtracXdec` à 4 (une par variante : 2ch, 6ch, 8ch, et la principale). |
| `runtime/src/hle/cellAdec.cpp:9-11` | dit « only LPCM and ATRAC3+ have a body » : la fiche voisine a déjà relevé que c'est faux pour ATRAC3+ ; ici mesuré : LPCM seul, 850 lignes, et CELP est un PRX SPURS. |
| `libcelpdec` / gvar `FFE42C22` | le mot à `0xc6dc` vaut 0 dans le fichier **et** après `tools/prx_relocate.py` (relocs `{6:22, 4:22, 1:95}` appliquées, `0xc780 → 0x3a001900`) : la table est publiée au démarrage du module, pas par le chargeur d'images. Toute fiche qui supposerait « le gvar se remplit tout seul » se trompe. |
| `recomp/lift-rs/src/elf.rs:204,219` | `num_var` lu puis `let _ = num_var;` : une image liftée dont un module n'importe que des variables passe sans un mot. À rendre bruyant même si on n'implémente pas. |
| `runtime/src/hle/cellSpurs.cpp` | 323 lignes, event flags + `LFQueue`. Sert ssx (API workload), ne sert **pas** `libcelpdec` (API taskset). La confusion « cellSpurs existe donc CELP est proche » est le piège de cette fiche. |
