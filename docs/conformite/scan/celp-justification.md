# cellCelpEnc — 8 imports ssx, aucun handler : justification du refus, et ce qui le lève

> **Mis a jour le 2026-12-11** : le refus nomme decrit ici est en place.
> `runtime/src/hle/cellCelpEnc.cpp` enregistre les **10 exports** du module en
> `CELL_ENOSYS` (macro `CELP_REFUSAL`), dont les 8 imports de ssx ; il n'y a donc
> plus « aucun handler ». Le PRX se dechiffre bien (`tools/unself.py`, ELF de
> 93 632 o) : la ligne de `reasons-rapport.md` qui le dit encore chiffre est
> l'erreur a corriger, pas celle-ci.
> Source : `runtime/src/hle/cellCelpEnc.cpp:77-150`, commit `24c0015a`.

Mesuré sur `.agents/worktrees/hle-conformite`, rien écrit dans le dépôt. Sources lues :
`refs/rpcs3/rpcs3/Emu/Cell/Modules/cellCelpEnc.{cpp,h}`, le PRX déchiffré de
`/root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external/libcelpenc.sprx`,
`docs/conformite/data/console-map.json`, `runtime/src/ppu_runtime.cpp`,
`runtime/src/hle/cellAdec.cpp`, `tools/unself.py`, `tools/inventory.py`.

## Verdict

**Le codec n'est pas absent : il est là, chiffré, et il se déchiffre avec l'outil du
dépôt.** `libcelpenc.sprx` (66 545 o, SELF `key_revision` 0x1c) donne un ELF de
93 632 o qui exporte **les 10 NIDs de `cellCelpEnc`**, dont les 8 que ssx importe,
avec un corps réel par fonction (15 à 26 instructions chacune, plus un ELF SPU
embarqué). La documentation du dépôt dit le contraire (`refus-chemin-reel.md:184-187`,
`prochains-lots.md:389-392`) : elle a mesuré l'état **chiffré** et en a conclu que le
PRX n'était pas déchiffrable. C'est faux, et c'est la ligne à corriger.

**Un refus nommé reste néanmoins la bonne réponse aujourd'hui**, pour une autre
raison que « codec absent » : le runtime n'exécute pas ce PRX, et un handler HLE
devrait inventer le codec. Le refus correct est donc `CELL_ENOSYS` **nommé**, pas
`0x8001003F` (ce que la branche non résolue rend aujourd'hui) et pas `CELL_OK`.
Le vrai correctif est la ligne LLE de `libcelpenc`, pas ce fichier ; §5.

## 1. Les 8 fonctions

NIDs et noms depuis `docs/conformite/data/console-map.json` (`modules.cellCelpEnc`),
corps console depuis le PRX déchiffré (OPD → adresse de code), corps RPCS3 depuis
`cellCelpEnc.cpp`.

| # | nom | NID | corps console (libcelpenc) | contrôles console, dans l'ordre | RPCS3 | notre réponse |
|---|---|---|---|---|---|---|
| 1 | `cellCelpEncQueryAttr` | `6B148570` | `0x30c`, 23 mots | `attr == NULL` → `0x80614003` ; sinon cœur `0x5f8` ; si le cœur rend ≠ 0, ce code ; sinon `workMemSize += 0x7E00` (total `0xA600`) et version `0x0400.0100` → `CELL_OK` | `todo` + `0` | `CELL_ENOSYS` |
| 2 | `cellCelpEncOpen` | `77B3B29A` | `0x494`, 20 mots (+ `0x4e8`) | `res == NULL` → ARG ; puis `handle == NULL` → ARG ; `res->startAddr == 0` → ARG ; `ppuThreadPriority > 0xBFF` → ARG ; `spuThreadPriority > 0xFF` → ARG ; `startAddr` non aligné 128 → ARG ; `totalMemSize < 0x7D80` → ARG ; puis tâches SPURS | `todo` + `0` | `CELL_ENOSYS` |
| 3 | `cellCelpEncClose` | `15EC0CCA` | `0x288`, 23 mots | `handle == 0` → ARG ; sinon cœur `0xe80` | `todo` + `0` | `CELL_ENOSYS` |
| 4 | `cellCelpEncStart` | `55DC23DE` | `0x244`, 16 mots | `handle == 0` → ARG ; sinon cœur `0xfa4(handle, param)` | `todo` + `0` | `CELL_ENOSYS` |
| 5 | `cellCelpEncEnd` | `F2B85DFF` | `0x204`, 15 mots | `handle == 0` → ARG ; sinon cœur `0xc88` | `todo` + `0` | `CELL_ENOSYS` |
| 6 | `cellCelpEncEncodeFrame` | `81FE030C` | `0x1c0`, 16 mots | `handle == 0` → ARG ; sinon cœur `0x120c(handle, frameInfo)` | `todo` + `0` | `CELL_ENOSYS` |
| 7 | `cellCelpEncWaitForOutput` | `9B244272` | `0x138`, 15 mots | `handle == 0` → ARG ; sinon cœur `0xb18` | `todo` + `0` | `CELL_ENOSYS` |
| 8 | `cellCelpEncGetAu` | `3773692F` | `0x178`, 17 mots | `handle == 0` → ARG ; sinon cœur `0x6e4(handle, outBuffer, auItem)` | `todo` + `0` | `CELL_ENOSYS` |
| — | `cellCelpEncOpenEx` | `9EB084DB` | `0x36c`, 24 mots | `res == NULL` → ARG ; même famille que Open via `res->spurs` | `todo` + `0` | `CELL_ENOSYS` |
| — | `cellCelpEncOpenExt` | `BA50BC23` | `0x10`, 26 mots | `r3 == 0` → ARG ; aucun en-tête ne définit ses arguments | `todo` + `0` | `CELL_ENOSYS` |

`cellCelpEncOpenExt` est `error_code cellCelpEncOpenExt()` **sans argument** chez
RPCS3 (`cellCelpEnc.cpp:45`) ; le PRX lit pourtant `r3`/`r4` : c'est une fonction
d'export de module, pas l'entrée que le header décrit. Aucun des deux n'est importé
par ssx (8 imports = les 8 lignes du haut) ; ils sont refusés quand même, sinon ils
gardent le faux succès pour le titre suivant.

Code ARG = `0x80614003` = `CELL_CELPENC_ERROR_ARG` (`cellCelpEnc.h:13`), mesuré
comme `lis -0x7f9f; ori 0x4003` dans chaque prologue.

## 2. La référence a-t-elle un corps ?

**Non. Dix fonctions, dix `todo()` + `return CELL_OK;`, zéro contrôle.**
Texte exact (`cellCelpEnc.cpp:27-31` ; les neuf autres sont identiques à
l'argument près) :

```cpp
error_code cellCelpEncQueryAttr(vm::ptr<CellCelpEncAttr> attr)
{
	cellCelpEnc.todo("cellCelpEncQueryAttr(attr=*0x%x)", attr);
	return CELL_OK;
}
```

Et la fin du fichier recense bien les dix (`:89-98`). Il n'y a **pas un seul
`if`** dans le fichier : ni `attr`, ni `handle`, ni `res` ne sont testés nuls.
Recopier RPCS3, c'est rendre `CELL_OK` avec un log « TODO » — le faux succès
d'AGENTS.md, une couche plus haut.

## 3. Le codec : mesuré, présent, et déchiffrable

**Dans `fw/4.91`, non.** 47 fichiers, aucun `celp*` :

```
$ ls fw/4.91 | grep celp | wc -l
0
```

**Dans le dump dev_flash, oui, mais chiffré** (`SCE\0`, pas `7f 45 4c 46`) :

```
$ for f in libcelpdec libcelpenc libcelp8dec libcelp8enc; do \
    printf '%s: ' $f; head -c 4 .../sys/external/$f.sprx | xxd -p; done
libcelpdec: 53434500
libcelpenc: 53434500
libcelp8dec: 53434500
libcelp8enc: 53434500

$ python3 tools/inventory.py .../libcelpenc.sprx /tmp/opencode/nid_db.json /tmp/inv.json
libcelpenc.sprx: 66545 bytes, entry 0x16dc0
imports: 0 modules, 0 functions (0 named)
exports: []
code: {'bl_unique_targets': 0}
```

C'est exactement ce que citent `refus-chemin-reel.md:184-187` et
`prochains-lots.md:389-392`. **Le pas suivant n'avait pas été fait.**

**Déchiffrement : 4 modules sur 4, avec `tools/unself.py` du dépôt** (clés
`keys/self_keys.json`, présentes dans le checkout principal, absentes du worktree
— je les ai lues depuis `/root/Dev/ps3/moteur/ps3base2/keys/`, sortie dans
`/tmp`, rien dans le dépôt) :

```
$ python3 -c 'from unself import Self; ...'
libcelpenc OK type 4 rev 0x1c 93632 b'\x7fELF'
libcelpdec OK type 4 rev 0x1c 54712 b'\x7fELF'
libcelp8enc OK type 4 rev 0x1c 88424 b'\x7fELF'
libcelp8dec OK type 4 rev 0x1c 54584 b'\x7fELF'
```

C'est le chemin documenté dans `docs/FIRMWARE.md:98-120` (« `32 modules
déchiffrés, 0 échec` »), appliqué aux quatre modules CELP.

**Ce que `libcelpenc.prx` déchiffré contient** (`tools/inventory.py` +
désassemblage capstone) :

```
libcelpenc.prx: 93632 bytes, entry 0x0
imports: 2 modules, 19 functions (19 named)
  cellSpurs                  16 f 0 v
  sysPrxForUser               3 f 0 v      (_sys_snprintf, _sys_memset, _sys_memcpy)
exports: [('', 4), ('cellCelpEnc', 10)]
code: {'bctr': 19, 'bl': 103, 'bl_unique_targets': 79, 'blr': 29, 'dcbt': 1,
       'eieio': 1, 'fmadd_family': 10, 'lvlx/lvrx/stvlx/stvrx': 2, 'stdcx.': 2,
       'vrefp': 1}
spu images: Counter({'elf': 1})
```

Les 10 NIDs exportés sont **exactement** ceux de la table du console-map,
`cellCelpEnc` en module : `15EC0CCA`, `3773692F`, `55DC23DE`, `6B148570`,
`77B3B29A`, `81FE030C`, `9B244272`, `9EB084DB`, `BA50BC23`, `F2B85DFF`. Les
OPD `0x15e60..0x15ea8` pointent toutes vers `.text` (TOC `0x1df30`), avec un
corps de 15 à 26 instructions avant le `blr` : ce n'est pas un stub.

`libcelpdec.prx` expose, lui, `cellCelpDec` : `E4B8FC4D`
`_SceAdecCorrectPtsValue_Celp` et **`FFE42C22` `g_cell_adec_core_ops_Celp`** —
la variable que `cellAdec` lit pour trouver le codec (`prochains-lots.md:241`).
Même conclusion : le prérequis « PRX non déchiffré » du chemin ADEC_CELP tombe
aussi.

## 4. Pourquoi un refus nommé, et pourquoi `CELL_ENOSYS`

Le refus n'est pas là pour remplacer le codec : il est là pour que l'échec soit
lu à l'endroit de l'échec.

1. **La prémisse « r3 = 0 sans un mot » n'est plus vraie dans cet arbre.** La
   branche non résolue (`ppu_runtime.cpp:1013-1028`) logge une fois par slot
   `unimplemented cellCelpEnc::<nom>` puis écrit **`0x8001003F`**. Or
   `0x8001003F` **n'est pas** `CELL_ENOSYS` (`kernel.h:14` : `0x80010003`) ; le
   dépôt l'a écrit lui-même (`docs/conformite/audit/resolve-fallback.md:305-306`,
   `docs/unification/analyses/duplicates.md:120-130`). Aucun module ne définit
   `0x8001003F` : un titre qui teste `== CELL_ENOSYS` ne le reconnaît pas, et un
   titre qui teste `< 0` le prend pour une erreur quelconque. Le refus nommé rend
   le code que la table définit.
2. **Un handler HLE devrait inventer.** Le corps console valide des priorités,
   aligne un `startAddr`, construit un taskset SPURS et encode dans un cœur SPU :
   aucune de ces valeurs ne se devine. Écrire `workMemSize = 0xA600` sans le cœur
   (`Open` refuserait quand même) serait un code juste suivi d'un échec ailleurs.
3. **Le refus ne touche pas à la mémoire de l'appelant**, contrairement à un
   « succès » qui remplirait `attr` de zéros. Le test le prouve.

Le fichier livré : `cellCelpEnc.cpp`, dix refus (les huit de ssx **et** les deux
que ssx n'importe pas, pour ne pas laisser de faux succès au titre suivant), un
`LOG_WARN("cellCelpEnc", "<nom>: <pourquoi en une ligne> -> CELL_ENOSYS")` par
export, dans la forme de `runtime/src/hle/cellAdec.cpp`.

## 5. Ce qu'il faudrait pour débloquer — c'est du lift, pas du handler

Dans cet ordre, et **le premier pas est déjà mesuré faisable** :

1. **Déchiffrer** (fait, hors dépôt, `/tmp/opencode/work/celp/libcelpenc.prx`) :
   `unself.Self(...).elf()` → 93 632 o. Le matériel dérivé ne se commite pas
   (AGENTS.md, `.gitignore`) : il se régénère par la même commande.
2. **Entrer le module dans le lift** : `fw/4.91/libcelpenc.prx` +
   `recomp/lle_modules.txt` + `tools/prx_relocate.py` + `tools/setup.py --steps ppu`,
   comme les 23 modules de `docs/FIRMWARE.md:129-137`. Le layout doit être calculé
   avec les autres modules (bases après le texte du titre).
3. **Ses 19 imports** : 16 `cellSpurs*` + 3 `sysPrxForUser`. `libspurs_jq.prx` est
   déjà dans `recomp/lle_modules.txt` et `fw/4.91`, donc `cellSpursInitializeWithAttribute`,
   `cellSpursCreateTasksetWithAttribute`, `cellSpursCreateTaskWithAttribute`,
   `_cellSpursQueueInitialize`, etc. iraient en LLE — **pas** en HLE : le
   `cellSpurs.cpp` du dépôt n'implémente que les event flags (15 `HLE_FUNC`), pas
   les queues ni les tasksets.
4. **L'image SPU embarquée** (une, `kind: elf`) doit être mappée et passée à
   `cellSpursCreateTaskWithAttribute`. Le loader PPU mappe le PRX entier, donc le
   blob est adressable ; ce qui n'est **pas** mesuré ici, c'est que la chaîne
   SPURS/SPU exécute effectivement la tâche. À vérifier au premier run, pas à
   supposer.
5. **Pour le décodage** (chemin ADEC de ssx), même chose avec `libcelpdec.prx`
   (`g_cell_adec_core_ops_Celp` = `FFE42C22`), plus le worker de `cellAdec` qui
   alterne invité/hôte sur ses deux files — `prochains-lots.md:393-397` : c'est
   un vrai chantier, et il reste vrai.

Tant que 2 n'est pas fait, le refus nommé est la réponse juste. Ce qui change avec
la mesure ci-dessus, c'est que **le blocage n'est plus « le PRX est chiffré »** :
c'est une ligne à ajouter à `files.firmware`.

## 6. Preuve du refus

`tests/celp_handlers.cpp` (même forme que `tests/refusal_handlers.cpp`) inclut
`runtime/src/hle/cellCelpEnc.cpp` et vérifie, par export : le code
(`0x80010003`), le tampon de l'appelant intact (`0xEE` sur 0x100 octets, y compris
via les pointeurs de sortie de `GetAu` et de `QueryAttr`), et le même code avec
tous les arguments nuls. Une vérification de plus : exactement dix handlers
enregistrés sous `cellCelpEnc::`, pas un de plus.

Compilé avec la liste de sources du target `refusal_handlers`
(`memory regions mem reservation codewatch symbols backtrace_port host log`,
`-lpthread -ldl`, `-std=c++20`) et lancé :

```
$ ./celp_handlers
... dix LOG_WARN nommés ...
celp_handlers: 30 checks, 0 failures
```

Correspondance avec les 8 codes : 10 exports × (code + tampon) = 20, plus 8 refus
à arguments nuls, plus l'allocation invitée et le compte de registrations = 30.

## 7. Les phrases du dépôt que cette mesure corrige

| où | ce qui est écrit | ce qui est mesuré |
|---|---|---|
| `refus-chemin-reel.md:184-187` | « ce PRX n'est pas déchiffré ici » → bloque | il se déchiffre avec `tools/unself.py`, 4/4 modules, `rev 0x1c` |
| `prochains-lots.md:389-392` | « `libcelpdec.sprx` n'existe pas en clair » | il existe **chiffré**, et devient clair en une commande |
| `prochains-lots.md:245-249` | idem pour `libcelpdec` | idem, 54 712 o, exporte `g_cell_adec_core_ops_Celp` |
| ce lot (consigne) | « r3 = 0 sans un mot » | `0x8001003F` + une ligne générique par slot : ni 0, ni `CELL_ENOSYS`, ni le pourquoi |
| `celp-justification` (ce lot) | « codec absent » | codec **présent** ; absent = la ligne LLE |
