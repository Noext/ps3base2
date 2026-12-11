# raisons des modules absents — table lue par hle_unresolved.cpp

> **Mis a jour le 2026-12-11** : deux raisons de la table ont ete corrigees
> depuis. `cellSail` n'est plus dit « pas charge » (`2bca3e0a` : le PRX n'est
> pas dans `files.firmware` de *ce* port, et libsail est lifte dans lego) ;
> `cellHttp`/`cellHttpUtil` non plus. Reste une erreur : `cellCelpEnc` est dit
> « libcelpenc.sprx not decrypted; nothing to lift yet »
> (`hle_unresolved.cpp:124`) alors que `scan/celp-justification.md` le dechiffre
> avec `tools/unself.py` (ELF 93 632 o, 10 exports). C'est la ligne a corriger.
> Source : `runtime/src/hle_unresolved.cpp:103-124`, `scan/celp-justification.md`.

Portée : `runtime/src/hle_unresolved.cpp` (branche finale du répartiteur d'imports,
`d4a62e5d`) et le recensement qu'elle produit. Lecture du worktree
`.agents/worktrees/hle-conformite` (HEAD `3d13dd2a`), écriture dans
`/tmp/opencode/work/reasons/` uniquement. Aucun fichier du worktree modifié, aucun
jeu lancé.

## 1. Livrable

`/tmp/opencode/work/reasons/reasons.patch` — 4 fichiers, **+349 / -3** :

| fichier | delta | contenu |
|---|---|---|
| `runtime/src/hle_unresolved.cpp` | +133/-3 | table statique de 8 modules, accès `unresolved_reason()`, raison sur la ligne, compteur par module, résumé groupé |
| `runtime/include/runtime/hle.h` | +7 | déclaration de `unresolved_reason(const char*)` |
| `tests/reasons_test.cpp` | +196 | nouveau test, 94 vérifications |
| `CMakeLists.txt` | +13 | `add_executable(reasons_test …)` + `add_test`, même liste de sources que `unresolved_import` |

Le code rendu n'est pas touché : `unresolved_import()` commence toujours par
`const int32_t code = static_cast<int32_t>(lv2::CELL_ENOSYS);` et le rend tel quel.
La raison est une chaîne de diagnostic sur la ligne ; elle ne conditionne aucune
branche et ne remplace aucun code.

## 2. Pourquoi une table et pas 24 handlers de refus

Un handler qui refuse doit répondre ce que la console répond (AGENTS.md
§« An implemented syscall answers what the console answers »). Or l'absence n'a pas
une cause, elle en a huit différentes, et un handler uniforme les efface :

- `cellHttp`, `cellHttpUtil`, `cellSsl` : les PRX sont **déjà déchiffrés** et la
  bonne réponse est LLE, pas HLE ; le transport est dans `libhttp.prx`
  (`docs/conformite/scan/http-decision.md:8-21`), et `cellHttp` HLE chez RPCS3 est
  du code mort sur le chemin nominal (`:19-21`).
- `sys_net` : `socket`, `bind`, `connect` ne sont **pas des syscalls**, ce sont des
  exports de `libnet.sprx` que le titre n'a pas chargé
  (`docs/conformite/scan/sysnet-resolution.md:6-9`). Un handler `sys_net` au niveau
  LV2 répondrait à côté du problème.
- `cellAdec` : `libadec.prx` est un répartiteur qui importe la table
  `CellAdecCoreOps` du codec ; sans le module du codec il ne décode rien
  (`docs/conformite/scan/adec-justification.md:14-22`). Un refus nommé ici
  n'apprendrait rien : c'est `libcelpdec` (ou un autre `lib*dec`) qu'il faut
  déchiffrer.
- `cellCelpEnc` : `libcelpenc.sprx` est encore chiffré (`SCE\0`), donc pas de table
  d'exports à lifter (`docs/conformite/scan/adec-impl.md:230`).
- `cxml` : interface C++ sous `cellSysutil`, **aucun header dans les 28 refs**
  (`docs/conformite/scan/cxml-sources.md:19-27`), donc noms, tailles et codes non
  citables — un handler écrit maintenant serait deviné.
- `cellSail` : `libsail.prx` a 137 exports mais dépend de `cellPamf` et `cellDmux`
  avant de pouvoir tourner (`docs/conformite/scan/sail-decision.md:1-10,20-30`).

La table dit donc **quoi lifter**, dans la ligne et dans le résumé de sortie, et
laisse le refus explicite à ce qui est réellement unimplemented. Elle ne remplace
aucun de ces huit modules par un faux succès : elle ne change pas le code rendu.

## 3. Les huit entrées, telles qu'elles sortent

```
cellHttp     libhttp.prx not loaded (LLE); 181 exports, the transport is in the PRX
cellSsl      libssl.prx not loaded (LLE); 114 exports, the firmware's OpenSSL
cellHttpUtil libhttp.prx not loaded (LLE); 20 exports in the same PRX as cellHttp
cellSail     libsail.prx not loaded; 137 exports, needs cellPamf and cellDmux first
sys_net      libnet.prx not loaded: these are libnet exports, not lv2 syscalls
cellAdec     libadec.prx is a dispatcher without a core; the core is in lib<codec>dec, not decrypted
cellCelpEnc  libcelpenc.sprx (dev_flash/external) not decrypted; nothing to lift yet
cxml         cxml is C++ in cellSysutil; no header in refs, names and sizes unverifiable
```

Chaque entrée du tableau porte au-dessus d'elle son commentaire de citation (fichier
de scan et lignes). Les textes sont en anglais parce que le fichier l'est ; les
fiches de scan citées sont en français et restent la source.

Un module **hors table** n'a pas de raison inventée : la ligne s'arrête à
`unresolved #n` et le résumé écrit `-- no reason recorded (not a module in the
reasons table)`. C'est la propriété qui empêche la table de devenir une affirmation
sur un module qu'elle ne connaît pas.

## 4. Ce que la sortie donne

Ligne, module connu :

```
W 0.000197 import: unimplemented cellHttp::cellHttpInit (0x0d27d32b) -> CELL_ENOSYS 0x80010003,
  lr=0x8008dead, r3_in=0x11 r4_in=0x22, unresolved #1, reason: libhttp.prx not loaded (LLE);
  181 exports, the transport is in the PRX
```

Ligne, module hors table (rien d'ajouté) :

```
W 0.000336 import: unimplemented cellPad::cellPadInit (0xdeadbeef) -> CELL_ENOSYS 0x80010003,
  lr=0x0badf00d, r3_in=0x77 r4_in=0x88, unresolved #4
```

Résumé de sortie (une ligne par module, avec son compte et sa raison) :

```
W import: at reasons_test: 4 import(s) answered CELL_ENOSYS -- no lifted export and no handler
W import:   cellHttp: 2 import(s) -- libhttp.prx not loaded (LLE); 181 exports, the transport is in the PRX
W import:   cxml: 1 import(s) -- cxml is C++ in cellSysutil; no header in refs, names and sizes unverifiable
W import:   cellPad: 1 import(s) -- no reason recorded (not a module in the reasons table)
```

Le total de la première ligne est inchangé et reste égal à `unresolved_import_count()`
et au nombre de lignes `-> CELL_ENOSYS`, comme le pinçait déjà
`tests/unresolved_import.cpp:130-132`. Le regroupement est borné à 32 modules
(`kMaxTally`) ; au-delà, le résumé écrit `plus N import(s) in modules beyond the
32-module tally` au lieu de perdre le total en silence.

## 5. Preuves

### 5.1 `git apply --check` sur une archive neuve de HEAD

HEAD mesuré : `3d13dd2a` (worktree `hle-conformite`). Archive extraite par
`git archive HEAD`, aucun fichier de travail :

```
$ cd /tmp/opencode/work/reasons/fresh2
$ git apply --check -v /tmp/opencode/work/reasons/reasons.patch
Checking patch CMakeLists.txt...
Checking patch runtime/include/runtime/hle.h...
Checking patch runtime/src/hle_unresolved.cpp...
Checking patch tests/reasons_test.cpp...
$ echo $?
0
```

Puis application réelle (`git apply`, exit 0) et comparaison : les deux fichiers
produits sont identiques au bit près à ceux du worktree de travail
(`md5sum` : `5dec3dc7651440e864cf0722d1f150c8` pour `hle_unresolved.cpp`,
`672f4dae95d9a10a3226017cd57a2663` pour `tests/reasons_test.cpp`). `git diff --check`
du patch : exit 0, aucune ligne blanche en fin de ligne.

### 5.2 Compilation et exécution du nouveau test

Compilé depuis l'arbre **après application du patch**, avec les drapeaux du projet
(`-std=c++20`, `PS3BASE_ARCH_FLAGS` = `-march=x86-64-v3 -ffp-contract=off
-fno-strict-aliasing`), et par CMake (`cmk`, configure avec les entrées générées
stubées, `PS3BASE_EXPORT_GATE=OFF` — les deux stubs ne concernent pas cette cible) :

```
$ cmake --build cmk --target reasons_test unresolved_import -j 8
Built target unresolved_import
Built target reasons_test
$ cd cmk && ctest -R '^(reasons_test|unresolved_import)$' --output-on-failure
1/2 Test #81: unresolved_import ... Passed
2/2 Test #82: reasons_test ...... Passed
100% tests passed, 0 tests failed out of 2
```

Sortie directe du binaire (compile `g++`, même code) :

```
$ ./build/reasons_test_fresh2 reasons_test.log | tail -1
reasons_test: 94 checks, 0 failed
```

### 5.3 Le test existant ne bouge pas

`tests/unresolved_import.cpp` n'est pas modifié et passe toujours contre la nouvelle
implémentation — c'est la preuve que la raison est ajoutée **après** ce que le test
pinçait (nom, NID, `lr`, `r3_in`/`r4_in`, ordinal, code, résumé) :

```
$ ./build/unresolved_import unresolved_import.log | tail -1
unresolved_import: 24 checks, 0 failed
```

### 5.4 Les 94 vérifications du nouveau test

| clause | ce qu'elle mesure |
|---|---|
| table | les 8 modules requis ont une raison non vide, ≤ 100 caractères, sur une seule ligne |
| unicité | deux modules ne partagent pas la même chaîne (une raison copiée est une ligne de recensement fausse) |
| hors table | `unresolved_reason("cellPad")`, `""`, `nullptr` rendent `nullptr` — aucune raison inventée |
| code | `CELL_ENOSYS` vaut `0x80010003`, n'est pas `0`, n'est pas `0x8001003F`, avec ou sans raison |
| ligne connue | la ligne `cellHttp::cellHttpInit` contient la raison du tableau **verbatim** et l'étiquette `, reason: ` |
| ligne inconnue | la ligne `cellPad::cellPadInit` ne contient pas `, reason: ` et répond quand même `0x80010003` |
| absence d'artefacts | ni `0x8001003f` ni `CELL_OK` dans tout le journal |
| comptage | 4 slots = 4 lignes `-> CELL_ENOSYS` = `unresolved_import_count()` |
| résumé | total `4 import(s)`, `cellHttp: 2 import(s) -- <raison>`, `cxml: 1`, `cellPad … no reason recorded` |

## 6. Limites, assumées

- **La table est de la documentation en code : elle vieillit.** Chaque entrée cite
  le scan qui l'a décidée, et le test impose que les huit modules y soient ; il ne
  peut pas savoir qu'un PRX a été déchiffré depuis. Une entrée périmée dit encore
  « not loaded », ce qui reste vrai tant que `recomp/lle_modules.txt` ne le liste
  pas — c'est vérifiable dans l'arbre au moment où on lit la ligne.
- **Un module hors table reste sans raison**, volontairement. Le résumé le nomme et
  le compte ; c'est un manque de recensement, pas un refus muet.
- **Pas de raison par NID**, seulement par module : `cellHttpInit` et
  `cellHttpCreateClient` partagent la raison du PRX, ce qui est exact mais ne dit pas
  laquelle des 181 fonctions couvre le besoin. C'est le champ que le prochain
  recensement peut ajouter sans changer le contrat.
- **Le test ne remplace pas un run réel** : il prouve la ligne et le résumé, pas
  qu'un titre donné s'arrête sur ces modules. Le journal
  `unresolved_import.log` du worktree (3 lignes, `cellSail`/`cellCelpEnc`/`sys_net`)
  vient du test, pas d'un jeu.
