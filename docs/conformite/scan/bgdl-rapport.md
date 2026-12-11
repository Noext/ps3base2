# cellBGDLGetInfo2 -- refus nomme (cellBGDLUtility)

Lot : `cellBGDLUtility`, 1 import ssx. Le handler est un **refus nomme**, pas une
implementation, et ce document dit exactement pourquoi, avec la preuve de chaque
affirmation.

**Etat : le lot est DEJA atterri.** La session parente a repris mes deux fichiers
tels quels et les a commites en `f653ed4d` ("cellBGDLUtility: cellBGDLGetInfo2
refuse par son nom, faute de layout prouve"), cible de test incluse. Ce qui reste
dans `/tmp/opencode/work/bgdl/` est donc un **delta** : deux corrections de prose
dans l'en-tete du handler, plus les fichiers de reference qui ont servi au lot.

Fichiers rendus :

| fichier | role |
|---|---|
| `cellBGDL.cpp` | version finale du handler (183 lignes), = arbre + `bgdl.patch` |
| `bgdl_handlers.cpp` | le test (256 lignes), **identique a l'octet** a `tests/bgdl_handlers.cpp` en arbre |
| `bgdl.patch` | **le diff a appliquer** : 2 hunks de commentaire dans `runtime/src/hle/cellBGDL.cpp` |
| `bgdl-full-lot.patch` | le diff du lot complet (CMake + les deux fichiers), deja atterri, garde pour trace |
| `bgdl_test.log`, `intree.log`, `applied.log` | journaux des runs |

Aucun fichier du worktree n'a ete modifie par moi : lecture seule, et les diffs ont
ete verifies en `--check` puis appliques a des copies dans `/tmp`.

---

## 0. Resultat en cinq lignes

`cellBGDLGetInfo2` rend **`CELL_ENOSYS` (0x80010003)**, ecrit **zero octet** chez
l'appelant et journalise module + export + arguments + raison.

La raison est double : la reference est un `todo` qui rend `CELL_OK` sans rien
ecrire (faux succes dans la reference elle-meme), et la structure qu'il faudrait
ecrire n'a **aucune preuve de layout** -- `cellBgdl.h` ne porte pas de
`CHECK_SIZE` et aucun code RPCS3 ne l'ecrit jamais.

Test, sur les fichiers **de l'arbre**, HEAD `a49c50e9` : **63 checks, 0 failures,
13 appels**. Handler enregistre sous exactement une cle :
`cellBGDLUtility::cellBGDLGetInfo2`.

---

## 1. Signature, et sa seule source

```
error_code cellBGDLGetInfo2(vm::cptr<char> service_id,
                            vm::ptr<CellBGDLInfo> info, s32 num)
```
`refs/rpcs3/rpcs3/Emu/Cell/Modules/cellBgdl.cpp:14`

Enregistrement : `REG_FUNC(cellBGDLUtility, cellBGDLGetInfo2)` a
`cellBgdl.cpp:35`, dans `DECLARE(ppu_module_manager::cellBGDL)("cellBGDLUtility", ...)`
a `cellBgdl.cpp:32`.

**Le nom de registre est `cellBGDLUtility`**, la chaine de la DECLARE, pas le nom
C++ (`cellBGDL`) ni le nom de fichier (`cellBgdl`). Le dispatcher cle sur le nom
de module de l'import : `runtime/src/ppu_runtime.cpp:255`,
`hle::find(imp.module, imp.name)`. Un handler enregistre sous `cellBGDL` ne
serait jamais atteint -- c'est le piege que `runtime/src/hle/cellSearchUtility.cpp:6-9`
consigne pour `cellSearch`, et le test le verrouille par trois cles negatives.

Noms/NID du module, lus dans `docs/conformite/data/console-map.json`
(`modules.cellBGDLUtility`, version committee -- elle precede l'atterrissage et
porte encore `ours: 0`) :

| export | NID | etat RPCS3 |
|---|---|---|
| cellBGDLGetInfo | 4E9BB95B | stub |
| **cellBGDLGetInfo2** | **2AB0D183** | **stub** |
| cellBGDLSetMode | 7E134A90 | stub |
| cellBGDLGetMode | 74E57BDF | stub |

4 fonctions, 4 stubs, `imported: 1`, `games: ["ssx"]`.

## 2. Ce que la reference fait

`cellBgdl.cpp:14-18`

```c
error_code cellBGDLGetInfo2(vm::cptr<char> service_id, vm::ptr<CellBGDLInfo> info, s32 num)
{
    cellBGDL.todo("cellBGDLGetInfo2(service_id=%s, info=*0x%x, num=%d)", service_id, info, num);
    return CELL_OK;
}
```

`todo` + `CELL_OK`, **aucune ecriture a travers `info`**. C'est exactement le faux
succes que l'`AGENTS.md` interdit, cette fois dans la reference : l'appelant est
informe que ses `num` entrees `CellBGDLInfo` sont pretes alors qu'elles
contiennent encore ce que sa pile contenait. `docs/conformite/audit/prochains-lots.md:212-219`
le dit deja et conclut : « Ce qui n'est pas possible : appeler la reference
"implementee" ».

**Controles de la reference : aucun.** Elle ne teste ni `service_id`, ni `info`,
ni `num`, et n'ecrit rien : il n'existe donc aucune observation du contrat
d'arguments de la console a copier. Le handler n'invente donc **aucun** controle
(pas de `BGDL_UTIL_ERROR_PARAM` sur `info` nul) : il rend le refus, quel que soit
l'argument.

## 3. La structure : taille et offsets calcules, et non prouves

`cellBgdl.h:30-36`

```c
struct CellBGDLInfo
{
    be_t<u64> received_size;   // +0x00
    be_t<u64> content_size;    // +0x08
    be_t<s32> state;           // +0x10  (CellBGDLState, cellBgdl.h:15-22)
    vm::bptr<void> reserved;   // +0x14
};                             // 0x18 octets, alignement 8
```

`0x18` = 8 + 8 + 4 + 4, et l'alignement 8 tombe juste sur 0x18. C'est de
**l'arithmetique sur une declaration**, et c'est tout :

1. `cellBgdl.h` **ne contient aucun `CHECK_SIZE` / `static_assert`**, alors que
   les layouts que RPCS3 a reellement valides en portent un. Rien n'atteste que
   cette declaration correspond a l'en-tete vendeur ; l'`AGENTS.md` (« Never
   transcribe a structure, enum or table from memory ») existe parce qu'un
   layout devine echoue en silence -- `CellVideoOutDeviceInfo` reproduit en
   0x3A0 au lieu de 0x1C8 a ecrit 472 octets au-dela de la structure de
   l'appelant.
2. **Aucun chemin RPCS3 n'ecrit jamais cette structure** : ses deux seuls
   consommateurs, `GetInfo` (`cellBgdl.cpp:8-12`) et `GetInfo2` (`:14-18`), sont
   tous deux des `todo`. Aucun run RPCS3 n'a donc exerce le layout : il n'y a
   pas de temoin.
3. **Impossible de le mesurer chez l'appelant** : ssx n'est pas lifte dans cet
   arbre (`rg -l 2AB0D183` sur `moteur/` et `refs/` ne rend rien), et le nom
   n'apparait dans aucun journal de run
   (`docs/conformite/audit/import-priority.md:173`). Il n'y a pas de site
   d'appel ou lire une taille de tampon.

Les valeurs des enums sont, elles, dans l'en-tete et ne sont pas ecrites :
`CellBGDLState` 0..4 (`ERROR, PAUSE, READY, RUN, COMPLETE`, `:15-22`),
`CellBGDLMode` 0..1 (`AUTO, ALWAYS_ALLOW`, `:24-28`), et l'espace d'erreur du
module `CELL_BGDL_UTIL_ERROR_*` = `0x8002ce01..05` (`:6-13`) -- non utilise ici,
voir § 5.

**Le raccourci rejete** : ecrire `num` entrees de 0x18 octets a zero et rendre
`CELL_OK`. Il invente la taille *et* l'etat. Si la vraie structure est plus
petite que 0x18, le remplissage deborde le tampon de l'appelant de
`num * (0x18 - vraie_taille)` octets ; si elle est plus grande, l'appelant lit
une entree tronquee comme valide. Et `CELL_BGDL_STATE_ERROR` vaut **0** : un
remplissage a zero n'exprime donc pas « aucune entree », il affirme « etat
erreur », qui est un vrai etat. « Aucune entree » n'existe pas dans l'en-tete :
l'ecrire serait un second faux succes, mieux deguise.

## 4. Pas d'echappatoire LLE (mesure)

```
$ cd fw/4.91 && grep -rls BGDL --include='*.prx' --include='*.sprx' .
   (aucune sortie, 45 fichiers : 33 .prx + 12 .sprx)
$ grep -rls cellFiber --include='*.prx' .        # temoin de la methode
./libfiber.prx
./libspurs_jq.prx
```

Aucun PRX du firmware n'exporte le module et `libsysutil_bgdl.sprx` n'est pas
dans le corpus (flag 1, jamais charge) : il n'y a pas de PRX a qui passer
l'appel. Le HLE est la seule voie, et ce HLE ne connait pas la reponse.

## 4b. Ce que l'arbre rendait avant, ce qui change

Sans handler, `resolve()` rend `kNone` et la derniere branche de
`call_import_inner` (`runtime/src/ppu_runtime.cpp:1014-1028`) journalise
`unimplemented <module>::<name>` une fois puis ecrit `r3 = 0x8001003F`.

Ce code **n'est pas `CELL_ENOSYS`** : l'enumeration s'arrete a
`CELL_ENOLICENT = 0x8001003E` (`refs/rpcs3/rpcs3/Emu/Cell/ErrorCodes.h:165`),
donc `0x8001003F` est un cran au-dela du dernier membre et ne nomme rien.
`docs/conformite/audit/resolve-fallback.md:301-308` le dit et pose la regle
suivie ici : un refus d'import cite un code de la table du module **ou**
`CELL_ENOSYS`, « jamais ce litteral ». `docs/unification/04-bascule.md:128-131`
tranche pour l'arbre fusionne : garder `CELL_ENOSYS` et aligner le chemin import
dessus.

Le changement est donc le code, pas le nom : `0x8001003F` -> `0x80010003`, plus
la raison et les arguments dans la ligne. Un titre qui distinguerait les deux
constantes serait la ligne a rouvrir (`04-bascule.md:130`) ; ssx ne l'est pas --
le nom n'apparait dans aucun journal de run, donc rien de notre set ne l'appelle.

## 5. La reponse, et le code choisi

`CELL_ENOSYS` = `0x80010003` (`runtime/include/runtime/kernel.h:14`), ecrit
signe-etendu dans r3, plus une ligne de journal qui nomme module, export,
`service_id`, `info`, `num` et la raison.

Pourquoi pas un code de l'espace du module (`0x8002ce0x`) : cela affirmerait
« le service BGDL a repondu ceci » alors qu'aucun service n'existe. Inventer un
code par module est l'erreur `cellSpurs` que `tests/refusal_handlers.cpp:11-14`
consigne.

Les trois freres (`GetInfo`, `SetMode`, `GetMode`) ne sont **pas** enregistres :
aucun de nos titres ne les importe (`imported: 1`), donc aucun `resolve()` ne les
atteint. S'ils apparaissent un jour, la branche `unresolved`
(`ppu_runtime.cpp:263`) les nomme, et le correctif est un `HLE_FUNC` de plus.

## 6. Test -- ce qui est verrouille, et le compte

`tests/bgdl_handlers.cpp` (identique a l'octet dans l'arbre et dans `/tmp`) :

| clause | verification |
|---|---|
| code exact | `r3 == 0xFFFFFFFF80010003` (64 bits) **et** bas 32 bits `0x80010003` |
| ecritures | tampon de 0x200 octets rempli de `0xEE` : les 0x100 de l'appelant **et** les 0x100 de garde restent intacts |
| non-ecriture sur echec | idem pour 10 formes d'arguments : `num` 0, 1, 4, 2^31-1, -1 ; `service_id` nul / non mappe ; `info` nul / non mappe ; les deux nuls |
| nom de registre | cle `cellBGDLUtility::cellBGDLGetInfo2` presente, et absente sous `cellBGDL::`, `cellBgdl::`, `cellBGDLUtility::GetInfo2` ; exactement 1 handler pour ce module |
| registres PPU | r6..r31 gardent leur sentinelle, r4/r5 rendent les arguments recus |
| journal | une ligne par appel (13 appels, 13 lignes), nommant module, export, `CELL_ENOSYS`, `0x80010003`, le `service_id` passe, `num`, et **jamais** `CELL_OK` |

```
$ ./bgdl_handlers bgdl_test.log
bgdl_handlers: 63 checks, 0 failures, 13 calls
```

Extrait du journal (l'identifiant de service est borne a 64 octets et tout octet
hors `0x20..0x7e` remplace par `.`, pour qu'un tampon invente par le titre ne
puisse pas forger la ligne suivante) :

```
W cellBGDLUtility: cellBGDLGetInfo2(service_id="EP0001-BLES00000_00-0000000000000000",
  info=0xd0000000, num=3): not implemented -> CELL_ENOSYS 0x80010003,
  no CellBGDLInfo written (cellBgdl.h:30-36 has no CHECK_SIZE and
  cellBgdl.cpp:14-18 is a todo, so the layout of 3 entries is unproven)
```

### 6.1 Le run qui compte : les fichiers de l'arbre

```
$ W=/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite     # HEAD a49c50e9
$ g++ -std=c++20 -O1 -march=x86-64-v3 -ffp-contract=off -fno-strict-aliasing \
    -I$W/runtime/include -I$W/runtime/src -I$W/runtime/src/hle \
    $W/tests/bgdl_handlers.cpp \
    $W/runtime/src/{memory,regions,mem,reservation,codewatch,symbols,backtrace_port,host,log}.cpp \
    -ldl -lpthread -o /tmp/opencode/work/bgdl/bgdl_intree
$ /tmp/opencode/work/bgdl/bgdl_intree intree.log
bgdl_handlers: 63 checks, 0 failures, 13 calls
```

Meme resultat sur ma version autonome (`./bgdl_handlers bgdl_test.log`,
include `"cellBGDL.cpp"` resolu par `-I/tmp/opencode/work/bgdl`), et sur la
disposition du depot reconstituee dans `/tmp/opencode/work/bgdl/applytest/`
(`-Iapplytest/runtime/src/hle`, comme `tests/mic_handlers.cpp` atteint
`cellMic.cpp`) : 63 / 0 / 13 dans les trois cas.

### 6.2 Le delta s'applique

```
$ mkdir -p deltatest/runtime/src/hle && cp $W/runtime/src/hle/cellBGDL.cpp deltatest/runtime/src/hle/
$ cd deltatest && git apply --check -p1 ../bgdl.patch && echo ok
ok
$ patch -p1 -s < ../bgdl.patch && diff -q runtime/src/hle/cellBGDL.cpp ../cellBGDL.cpp && echo identical
identical
```

Le delta ne touche que deux paragraphes de commentaire du handler : (a) la
formule du debordement, qui etait ecrite a l'envers, est remise dans le bon sens
(`num * (0x18 - vraie_taille)` quand la vraie structure est plus petite) ;
(b) la citation de `0x8001003F` nomme desormais `ErrorCodes.h:165` au lieu d'un
chemin tronque.

### 6.3 L'import est-il « servi » ? (mesure par l'outil du projet)

`tools/conformite_map.py` lit `runtime/src/hle` et compte `ours` par module. La
carte committee est **anteriorieure** a l'atterrissage et porte encore
`ours: 0`. Le meme outil, deux fois, sur la meme copie de l'arbre courant
(`/tmp/opencode/work/bgdl/maptree2`, `--game ssx=/tmp/opencode/inv/ssx.json`),
sans puis avec `cellBGDL.cpp` :

```
BEFORE(without handler) ours=0 stubs=0 imported=1 games=['ssx']
       modules 153 functions 3823 stubs 1002 ours_hle 500
AFTER (with handler)    ours=1 stubs=0 imported=1 games=['ssx']
       modules 153 functions 3823 stubs 1002 ours_hle 501
```

Une fonction servie de plus, un module de plus couvert, et rien d'autre ne bouge
(memes 153 modules, 3823 fonctions, 1002 stubs) : le handler ne fait pas
basculer d'autre ligne. Reserve : `stubs=0` dans cette copie parce qu'elle ne
contient pas les fiches `docs/conformite/scan/*.json` que l'outil fusionne pour
les etats ; `ours` vient d'un scan direct de `runtime/src/hle` et ne depend pas
d'elles.

## 7. Antecedents -- ce que les voisins savaient deja

| projet | fichier:ligne | ce que ca apprend | utilise ? |
|---|---|---|---|
| rpcs3 | `Emu/Cell/Modules/cellBgdl.cpp:14-18` | signature exacte ; corps = `todo` + `CELL_OK` sans ecriture | oui, source de la signature |
| rpcs3 | `Emu/Cell/Modules/cellBgdl.h:30-36` | `CellBGDLInfo` 4 champs, **sans CHECK_SIZE** | oui, et c'est la raison du refus |
| rpcs3 | `Emu/Cell/Modules/cellBgdl.h:6-28` | espace d'erreur module `0x8002ce0x`, enums state/mode | lu, non ecrit |
| rpcs3 | `Emu/Cell/Modules/cellBgdl.cpp:32` | nom de registre `cellBGDLUtility` | oui |
| rpcs3 | `Emu/Cell/ErrorCodes.h:165` | `CELL_ENOLICENT = 0x8001003E` : `0x8001003F` n'existe pas | oui |
| jdc-ps3recomp | `libs/misc/cellBGDL.h:35-42`, `.c:34-39` | **API inventee** : `CellBgdlInfo {id, status, totalSize, downloadedSize, contentId[48], reserved[4]}`, codes `0x80410901..05`, noms `cellBgdlInit/GetList/StartDownload` | **non** : aucun de ces noms ni codes n'existe chez RPCS3 ni dans le firmware mesure ; l'utiliser serait transcrire une invention |
| soyjxck-ps3recomp | `libs/misc/cellBGDL.h` | copie du precedent, a l'octet | non |
| ps3base | `runtime/src/hle/sceNpCommerce2.cpp:592-604` | precedent BGDL *voisin* (`sceNpCommerce2GetBGDLAvailability` -> `false`, CellOK) : « pas de service » est une reponse, pas un refus -- mais c'est une `b8`, pas cette structure | lu pour le style, non transpose |
| ps3base | `tests/refusal_handlers.cpp:11-14` | contrat d'un refus : `CELL_ENOSYS`, nom, rien d'ecrit, pas de code invente | oui, gabarit du test |
| ps3base | `docs/conformite/audit/resolve-fallback.md:301-308` | `0x8001003F` n'est pas `CELL_ENOSYS` ; ne pas le citer dans un handler | oui |
| ps3base | `docs/unification/04-bascule.md:128-131` | arbre fusionne : garder `0x80010003` | oui |
| ps3base | `docs/conformite/audit/prochains-lots.md:212-228` | verdict pour ce lot : refus nomme | oui |
| ps3base | `docs/conformite/audit/import-priority.md:173` | le nom n'apparait dans aucun journal de run | oui, risque nul |

## 8. Ce qu'il faudrait pour implementer vraiment

Trois choses, aucune disponible ici :

1. **L'en-tete SDK `cellBgdl.h`** (ou une source qui reproduit `CellBGDLInfo`
   avec une preuve de taille : un `CHECK_SIZE`, une doc vendeur, ou un test chez
   RPCS3). Sans lui, `0x18` reste une arithmetique.
2. **Un site d'appel mesure** : un lift de ssx (absent de l'arbre) ou un run ou
   `cellBGDLGetInfo2` apparaisse avec son `num` et la taille du tampon passe. Le
   lift donnerait la taille demandee par le titre, donc le `sizeof` reel.
3. **La reponse « aucune entree »** : inconnue. Meme un remplissage a zero
   n'exprime pas « rien », puisque `CELL_BGDL_STATE_ERROR == 0`.

Tant que ces trois-la manquent, le refus est la seule reponse qui ne mente pas.
Si un jour le titre appelle vraiment ce NID, le journal portera la ligne du § 6
et le diagnostic sera immediat -- c'est precisement ce que le refus achete.

---

## 9. Limites de ce rapport

- Aucun run de jeu : ssx n'est pas dans l'arbre et le nom n'apparait dans aucun
  journal. La preuve est le test unitaire, pas un run.
- Les numeros de ligne cites sont ceux du worktree a `a49c50e9` ; l'arbre bouge
  (il a avance de trois commits pendant ce lot, dont celui qui a atterri mes
  fichiers). Les symboles cites (`hle::find`, `unimplemented %s::%s`,
  `call_import_inner`, `call_import`) sont, eux, stables.
- Le lot n'a pas ete construit par CMake : il a ete applique et compile a la
  main avec les options de la cible `mic_handlers`
  (`-march=x86-64-v3 -ffp-contract=off -fno-strict-aliasing`, `-std=c++20`). Le
  `add_test` de l'arbre n'a donc pas ete execute par ctest.
- `runtime/src/hle/*.cpp` est dans le GLOB `GOWA_RUNTIME_SOURCES`
  (`CMakeLists.txt:48`) : le handler entre dans le binaire sans autre changement
  de build. Le lot n'ajoute qu'une cible de test (`CMakeLists.txt:1435-1443`).
