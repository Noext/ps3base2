# Import de données dans le lifter — faisabilité

Portée : `recomp/lift-rs/src/{elf,analysis,codegen}.rs`, `runtime/src/{ppu_runtime,loader}.cpp`,
`runtime/include/runtime/image.h`, et la chaîne `tools/prx_relocate.py`.
Worktree de référence : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`.
Lecture seule : aucun fichier du dépôt modifié. Les artefacts de mesure sont hors dépôt,
sous `/tmp/opencode/dmux2/` (voir §11).

---

## 0. Verdict

**La plomberie est petite et le risque est mesuré, mais « libdmux marche » n'est pas la
même question que « libdmux se lie ».**

| lot | contenu | délai |
|---|---|---|
| A. émission | le lifter lit `vstubs`, parcourt les listes de refs et émet une table `import_vars[]` | **1 jour** |
| B. liaison | le runtime patche les refs au chargement d'image | **1 jour** |
| C. preuve | tests + diff des trois ports (aucune ligne existante ne bouge) + `libdmux` lié et loggé | **1 jour** |
| D. activation | `libdmuxpamf` lifté, `cellDmux` atteint, démux réel | **non chiffrable aujourd'hui** (§8.4) |

Donc : **1 semaine** pour A+B+C, pas 1 jour. **Hors de portée** pour `libadec` (§9).
Et un point dur qui n'est pas dans le brief : les deux tables `cellDmuxPamf` sont des
**structures statiques de 14 pointeurs de fonction** dans `.data` — elles n'ont besoin
d'aucun code d'init, ce qui rend le lot B mécanique. C'est le seul point qui rend la
semaine crédible.

---

## 1. Vérification sur les PRX réels (item 5 du brief) — trois corrections

Mesure : `tools/inventory.py` + lecture directe des `libent` à `tools/inventory.Elf`.

| module | module exporté | attr | `nf` | `nv` | `nt` | nature de la table |
|---|---|---|---|---|---|---|
| `fw/4.91/libdmux.prx` | `cellDmux` | 0x9 | **21** | **0** | 0 | **fonctions** |
| `fw/4.91/libadec.prx` | `cellAdec` | 0x9 | **10** | **0** | 0 | **fonctions** |
| `libdmuxpamf.prx` (déchiffré) | `cellDmuxPamf` | 0x9 | **0** | **2** | 0 | **données** |

**Correction 1 — `attr=0x9` ne dit rien.** Les trois modules portent `attr=0x9`
(`PRX_EXPORT_LIBRARY_FLAG|0x8` ; RPCS3 n'interprète que `1` et `0x8000`,
`refs/rpcs3/.../PPUModule.cpp:664-670`). Le discriminant fonction/donnée est
`num_func` (= `nf`, offset `0x06`) contre `num_var` (= `nv`, offset `0x08`).
Le module `cellDmux` de `libdmux.prx` exporte **21 fonctions et 0 variable** : sa table
est du code, et le premier mot de chaque descripteur est bien une adresse de code
(`0xd64`, `0x2d4`, … dans le texte du fichier, `0x0-0x25d0` à la base 0).

**Correction 2 — `0xba20` n'est pas dans le texte.** C'est vrai dans la fiche sœur
(`libsail-transitif.md` §4.1) et j'avais d'abord lu l'inverse :

```
libdmuxpamf  PT_LOAD #0  flags 0x400005  va 0x10000000  fs 0xb880   <- text
             PT_LOAD #1  flags 0x600006  va 0x1000b880  fs 0x2e0    <- .data
             g_cell_dmux_core_ops_pamf   @ 0x1000b8d8  mot0 = 0x1000ba20
             g_cell_dmux_core_ops_raw_es @ 0x1000b910  mot0 = 0x1000ba20
```

`0x1000ba20 > 0x1000b880` : le premier mot est **hors texte**, c'est l'adresse d'un
**OPD** (à `0x1000ba20` on lit `{0x10000fb0, 0x10013b20}`). Donc la ligne 229 de
`tools/check_export_coverage.py` (`if not (text_lo <= code < text_hi)`) **rejetterait**
cette ligne si elle la voyait.

**Mais elle ne la voit pas, et le gate passe.** `module_function_exports()`
(`check_export_coverage.py:89-95`) ne parcourt que `range(num_func)`, avec pour
docstring « Variables and TLS are data, not code ». Exécuté sur une table qui contient
`libdmuxpamf` et `libdmux` :

```
$ python3 tools/check_export_coverage.py /tmp/opencode/dmux2/out/table.cpp --root /tmp/opencode/dmux2
module         funcs lifted  miss rowmiss badopd badtoc impmiss
libdmuxpamf        2     2     0     0     0     0      0
libdmux           23    23     0     0     0     0      0
PASS: every exported function of every LLE module has lifted code
```

Les `2` de `libdmuxpamf` sont les `module_start`/`module_stop` du module anonyme `''` :
`cellDmuxPamf` fournit **0 fonction** et n'est donc pas jugé. Le gate est déjà correct
vis-à-vis des variables (il les ignore) — il est seulement **aveugle** à elles : il ne
peut pas dire « ces 2 variables sont servies ». La fiche sœur
(`libsail-transitif.md` §4.1) conclut « libdmuxpamf échouerait le gate » : c'est
l'inverse, et c'est mesurable en une commande.

**Correction 3 — le chiffre 1388.** Il vient de `libsail-transitif.md` §4.1
(`grep -c '"g_' …/table.cpp` → 0 sur 1388 exports). La table qu'il cite en dit
aujourd'hui **1457** (`/root/Dev/ps3/ports/ps3-port-lego-avengers/lift/ppu/table.cpp`,
`export_count = 1457`, `import_count = 878`). Aucune des deux valeurs ne change de toute
façon (§7.1).

**Ce que `libdmux` fait réellement, mesuré :** `libdmux.prx` a **un seul module importé**
(`cellDmuxPamf`), **0 fonction et 2 variables** — pas une seule fonction importée :

```
cellDmuxPamf  g_cell_dmux_core_ops_pamf   28B2B7B2  vref 0x2570
cellDmuxPamf  g_cell_dmux_core_ops_raw_es 9728A0E9  vref 0x2588
```

Et le lifter, lancé tel quel, produit **32 fonctions et 0 import** : les deux variables
disparaissent sans une ligne de journal.

---

## 2. La forme exacte d'un import de données

### 2.1 Les deux structures (RPCS3 `ppu_prx_module_info`, `PPUModule.cpp:677-696`)

Import (`libstub`, entrée de 0x2c octets par module) :

| offset | champ | lu par `lift-rs` aujourd'hui |
|---|---|---|
| 0x00 | `size` | oui |
| 0x02 | `version` | non |
| 0x04 | `attributes` | **non** |
| 0x06 | `num_func` | oui (`be16(b,6)`) |
| 0x08 | `num_var` | **lu puis jeté** (`elf.rs:204`, `:219`) |
| 0x0a | `num_tlsvar` | lu puis jeté |
| 0x10 | `name` | oui |
| 0x14 | `nids` (FNIDs) | oui |
| 0x18 | `addrs` (adresses d'usage) | oui (`stub_target`) |
| 0x1c | `vnids` (VNIDs) | **lu, jamais utilisé** |
| 0x20 | `vstubs` (un pointeur de liste de refs par variable) | **jamais lu** |

Le champ manquant est donc **un seul `u32` à `0x20`**. `tools/inventory.py:86-90` le lit
déjà (parité Python), `lift-rs` non.

### 2.2 Ce qu'est un « ref »

`vstubs[i]` ne pointe pas sur une donnée : il pointe sur une **liste de relocations**
terminée par `type == 0`, chacune `{ type, addr, addend }` en 12 octets, sémantique
`ppu_patch_refs` (`PPUModule.cpp:607-664`) : on écrit à l'adresse invitée `addr` la valeur
`&variable + addend`, avec `type ∈ {1, 4, 6, 57}` (32 bits, 16 lo, 16 ha, 16 ds).

Mesuré sur `libdmux.prx` relogé à `0x10100000` (`tools/prx_relocate.py` a déjà patché la
liste, donc les adresses sont absolues) :

```
stub cellDmuxPamf @0x101023f4  nf=0 nv=2  vnids=0x10102560 vstubs=0x10102568
  var0 28B2B7B2  ref-list @0x10102570 : (type=1, addr=0x101025d8, addend=0)
  var1 9728A0E9  ref-list @0x10102588 : (type=1, addr=0x101025dc, addend=0)
```

Deux refs, un mot chacune, dans le segment `-WR` de `libdmux`. C'est tout.

### 2.3 Pourquoi l'adresse de la donnée suffit — la chaîne mesurée

`libdmux` ne lit pas ces deux mots par un stub : il les lit comme des globales, et le code
invité fait lui-même la déréférence d'OPD. Extrait du code déjà émis par `lift-rs` pour
`libdmux` (`/tmp/opencode/dmux2/out/libdmux_000.cpp:140-155`, dans `f_101000a8`, atteinte
depuis le dispatcheur) :

```cpp
ctx.gpr[11] = ld32(base, ctx.gpr[2] + -32768);   // r11 = *(toc-0x8000) = &0x101025d4
ctx.gpr[9]  = ld32(base, ctx.gpr[11] + 4);       // r9  = *(0x101025d8) = &ops_pamf   <-- le ref patché
ctx.gpr[10] = ld32(base, ctx.gpr[9] + 0);        // r10 = ops_pamf[0] = 0x1000ba20 (OPD)
ctx.gpr[0]  = ld32(base, ctx.gpr[10] + 0);       // r0  = code
ctx.ctr     = ctx.gpr[0];
ctx.gpr[2]  = ld32(base, ctx.gpr[10] + 4);       // r2  = toc
ctx.lr = 0x1010018c; ppu::call_indirect(ctx, base, uint32_t(ctx.ctr));
```

Donc : **patcher `0x101025d8` avec `0x1000b8d8` suffit** pour que l'appel atterrisse sur
`f_10000fb0` du module fournisseur. Rien d'autre à inventer côté runtime.

Et les deux tables sont **statiques et complètes après relocation** — 14 pointeurs d'OPD
chacune, tous dans la table d'OPD du module (mesuré, `ops_pamf` +0x00…+0x34) :

```
0x1000b8d8: ba20 ba18 ba10 ba08 ba00 b9f8 b9c8 b9f0 b9b8 b9a8 b9e8 b9e0 b9d8 b9d0
0x1000b910: ba20 ba18 ba10 ba08 ba00 b9f8 b9c0 b9f0 b9b0 b9a0 b9e8 b9e0 b9d8 b9d0
```

Aucun code d'init, aucun callback d'enregistrement : c'est de la donnée déjà bonne.
C'est la différence de nature avec RPCS3, où `REG_VNID(...).init` remplit la structure
(`cellDmuxPamf.cpp:2878-2879`).

---

## 3. Le lifter : ce qu'il faut émettre (item 1)

### 3.1 Faut-il un symbole `g_<module>_<name>` ? Non.

La variable n'est **pas** un objet C du binaire hôte : elle vit dans la mémoire invitée
d'une **autre** image, à l'adresse que la table d'exports de cette image contient déjà
(`ExportEntry.opd = 0x1000b8d8`, déjà produite aujourd'hui — vérifié dans
`/tmp/opencode/dmux2/out/table.cpp:252`). Le runtime n'a donc besoin que de
`(module, VNID) → adresse` ; le nom ne sert qu'au journal et aux outils d'audit, et il
vient de `ref/nid_db.json` (`g_cell_dmux_core_ops_pamf` y est déjà).

Émettre un symbole `g_cell_dmux_core_ops_pamf` demanderait de définir un objet hôte dont
personne ne veut l'adresse : ce serait une couche de plus pour zéro information. **La
forme juste est une ligne de table, pas un symbole.**

### 3.2 `elf.rs` (+35 lignes)

- `ImportMod` gagne `variables: Vec<ImportVar>` (~8 l.) ;
- `pub struct ImportVar { nid: String, name: Option<String>, refs: Vec<(u32, u32, u32)> }` ;
- dans `imports()`, lire `vstubs = be32(b, 0x20)` ; pour `i in 0..num_var` :
  `vnid = elf.u32(vnid_p + 4i)`, `vref = elf.u32(vstubs + 4i)`, puis parcourir au plus
  64 triplets de 12 octets jusqu'à `type == 0` (~20 l.). Remplacer `let _ = num_var;`
  (`elf.rs:219`) par la boucle ;
- garder `type == 0` et un `read` court comme bornes (une ref-list tronquée ne doit pas
  paniquer : `elf.u32` panique hors segment).

Point de vigilance : **ne pas** mettre `vref` dans `Image.stubs` (`analysis.rs:176-179`).
`stubs` est consulté à chaque `bl` (`codegen.rs:45,59`, `analysis.rs:724`) et associe une
adresse de **code** à un index d'import ; `vref` est une adresse de **donnée**. L'y mettre
ferait remplacer un appel par un `call_import` sur une adresse qui n'est jamais appelée.

### 3.3 `analysis.rs` (+15 lignes)

`ImgVarImport { module, nid, name, refs }` et `Image.variable_imports: Vec<ImgVarImport>`,
rempli dans `Image::new` à côté de la boucle `elf::imports` (`analysis.rs:170-175`).

### 3.4 `codegen.rs` (+30 lignes)

Deux tables ajoutées **après** `exports[]` dans `table.cpp` (`codegen.rs:845-863`) :

```cpp
struct ImportRef      { uint32_t type, addr, addend; };
struct ImportVarEntry { const char* module; uint32_t vnid; const char* name;
                        uint32_t image; uint32_t ref_first, ref_count; };
const ImportRef      import_var_refs[]  = { /* {1, 0x101025d8, 0}, ... */ };
const ImportVarEntry import_vars[]      = { {"cellDmuxPamf", 0x28B2B7B2u,
                                            "g_cell_dmux_core_ops_pamf", 2, 0, 1}, ... };
const uint32_t import_var_count       = 2;
const uint32_t import_var_ref_count   = 2;
```

Rien d'autre ne bouge : `imports[]` reste la table des **fonctions** dans le même ordre,
donc `import_base + idx` (`codegen.rs:44,57`) garde ses valeurs. C'est ce qui rend la
non-régression démontrable par un diff (§8.3).

### 3.5 Parité Python

`check-parity.sh` compare `table.cpp` octet pour octet avec `recomp/ppu/codegen.py`
(`docs/lift-rs.md:118-160`). Émettre les deux tables côté Rust seulement **casse la
parité** : il faut le même ajout dans `recomp/ppu/analysis.py:145-147` et
`recomp/ppu/codegen.py:1308-1310,1397-1399` (+40 l.), ou documenter explicitement la
fin de la parité. Le premier choix coûte deux heures et garde le critère vivant.

---

## 4. Le runtime : comment les imports sont résolus aujourd'hui (item 2)

**Résolution actuelle : par NID, avec le nom seulement en secours.**

- `resolve()` (`runtime/src/ppu_runtime.cpp:181-208`) : boucle sur `image::exports[]`,
  apparie `e.nid == imp.nid && strcmp(e.module, imp.module) == 0 && loader::image_loaded(e.image)`,
  rend l'**index** de l'export ; sinon `hle::find(module, name)` ; sinon `kNone` et, sous
  `PS3BASE_RESOLVE_LOG`, une ligne `unresolved <module>::<name> (NID)`.
- `call_import_inner()` (`:709`) : pour un export LLE, la branche `st >= 0` (`:872`)
  fait `uint32_t code = ld32(base, e.opd); ctx.gpr[2] = ld32(base, e.opd + 4);` (`:876-877`)
  puis `call_indirect(ctx, base, code)`. **C'est la seule ligne qui distingue une fonction
  d'une variable** : `e.opd` y est un descripteur dont le premier mot est le code ; pour
  une variable, `e.opd` **est** l'adresse et il n'y a rien à déréférencer.
- `Slot` d'import = `ImportSlot` (`:166-176`), un `state` atomique par entrée
  **de la table des fonctions**. Un import de donnée ne peut pas s'y brancher : il n'est
  jamais « appelé », il est lu par le code invité. Donc **pas de résolution paresseuse
  possible** — il faut patcher.

### 4.1 Ce qu'il faut toucher

| fichier | lignes | quoi |
|---|---|---|
| `runtime/include/runtime/image.h` | après `:59` | 2 structs + `extern const ImportVarEntry import_vars[]`, `import_var_refs[]`, les 2 compteurs — **en `__attribute__((weak))`** comme `images[]`/`landmarks[]` (`:83-96`), sinon `tests/hook_flags.cpp:36` (qui définit `import_count = 0`) casse au lien |
| `runtime/src/ppu_runtime.cpp` | après `resolve()` | `void link_variable_imports()` : pour chaque `import_vars[i]` dont l'image est chargée, chercher l'export par NID+module, puis pour chaque ref écrire `pgw::write(...)` de `e.opd + addend` selon le type (1 → 32 bits ; 4/6/57 → 16 bits) ; une ligne `LOG_INFO("import", "%s::%s -> &0x%08x")` au premier lien, et `LOG_WARN` nommé si l'export n'existe pas encore |
| `runtime/src/loader.cpp` | `:105` | appeler `ppu::link_variable_imports()` **juste après** `g_loaded[index] = true;` — c'est le seul entonnoir par lequel toute image passe, y compris le titre |
| `runtime/include/ppu/ops.h` | `:18` | déclaration de la fonction |
| `tools/check_export_coverage.py` `tools/check_lle_exports.py` | — | **rien** pour que ça marche : le premier ignore déjà les variables (`range(num_func)`), le second les compte `ok` sans les regarder. Les toucher n'a de sens que si la couverture doit **compter** les variables (§4.3, optionnel) |

**Pourquoi au chargement et pas une fois pour toutes :** les images sont chargées
paresseusement par `lv2::prx::load()` (`runtime/src/lv2/prx.cpp:35-47`), dans l'ordre que
le titre décide. `libdmux` peut arriver avant `libdmuxpamf` et réciproquement. La passe
doit donc tourner à **chaque** `load_image`, sur toutes les lignes non encore liées : 28
lignes au maximum sur tout le firmware, coût nul, et l'écriture est idempotente (elle
réécrit la même valeur).

### 4.2 Le type d'écriture

`pgw::write()` (`runtime/include/runtime/pgwrite.h:1-40`) est le seul entonnoir correct :
il passe par `rsv::store_range`, donc une réservation `lwarx` sur cette ligne est
invalidée. `memcpy(vm::ptr(...))` ne le ferait pas — et `libdmux` lit justement ces mots
comme des globales ordinaires.

Risque d'écriture en zone marquée immuable : `loader.cpp:83` appelle `mark_immutable` pour
un segment non inscriptible (`!(flags & 2) && filesz == memsz`). **Mesuré : les 28 refs du
firmware 4.91 visent toutes un segment `-WR` et fichier-backed** (§7.3), donc aucune n'est
concernée. Le cas général (une ref de type 4/6 dans `.text`) demanderait un `mprotect` :
à refuser explicitement plutôt qu'à improviser.

### 4.3 Faut-il un champ `kind` sur `ExportEntry` ?

Pour le runtime, non : une variable ne se résout jamais par `call_import`, donc le
`ld32(base, e.opd)` de `:876` n'est jamais atteint pour elle.

Pour les outils, non plus — mais par accident, et les deux se trompent différemment :

- `tools/check_export_coverage.py:89-95` ne parcourt que `range(num_func)` : il **ignore**
  les variables (mesuré au §1 : `PASS`, `libdmuxpamf funcs 2 lifted 2`). Il est correct
  mais **muet** : rien dans sa sortie ne dit que les 2 variables sont servies ;
- `tools/check_lle_exports.py:55-104` parcourt `num_func + num_var + num_tls` : il
  **inclut** la variable, lit son premier mot (`0xba20`), constate qu'il n'est pas dans le
  texte et… ne dit rien (`if in_text and code not in funcs`), donc la compte `ok`. C'est
  exactement le trou « G » que `tests/export_coverage.py:5-14` décrit : « the old tool
  called that "data" and passed it ».

Donc `kind` n'est **pas** nécessaire à la correction : il ne sert qu'à faire dire aux
deux outils ce qu'ils ne savent pas dire aujourd'hui (« 2 variables exportées, servies »).
Le champ est gratuit si on le place **juste après `nid`** : `ExportEntry` fait 32 octets
dont 4 de remplissage (`{const char*, u32, const char*, u32, u32}` = 28 utilisés), et un
`u8` en offset 12 occupe ce remplissage — la structure garde sa taille et ses 860 lignes.
Se remplit depuis `i < num_func` dans `elf.rs::exports()`. **Optionnel**, à faire dans un
second temps si le rapport de couverture doit compter les variables ; séparable du lot A.

---

## 5. Chiffrage (item 3)

| # | fichier | lignes ajoutées | nature |
|---|---|---|---|
| 1 | `recomp/lift-rs/src/elf.rs` | ~35 | `vstubs` + parcours de ref-list + `ImportVar` |
| 2 | `recomp/lift-rs/src/analysis.rs` | ~15 | `ImgVarImport`, `Image.variable_imports` |
| 3 | `recomp/lift-rs/src/codegen.rs` | ~30 | deux tables + compteurs (et `kind` d'export : +8) |
| 4 | `runtime/include/runtime/image.h` | ~20 | 2 structs + 4 externes faibles |
| 5 | `runtime/src/ppu_runtime.cpp` | ~50 | `link_variable_imports()` |
| 6 | `runtime/src/loader.cpp` | ~3 | point d'appel |
| 7 | `runtime/include/ppu/ops.h` | ~2 | déclaration |
| 8 | `runtime/src/lv2/prx.cpp` | 0 | (rien : c'est `load_image` qui patch) |
| 9 | `recomp/ppu/{analysis,codegen}.py` | ~40 | parité `check-parity.sh` |
| 10 | `tools/check_export_coverage.py`, `tools/check_lle_exports.py` | ~20 | **optionnel** : compter les variables servies (§4.3) |
| 11 | `tests/variable_imports.cpp` | ~90 | patch nominal + export absent + ref type inconnu |
| 12 | `tests/import_vars_lift.py` | ~120 | PRX synthétique (comme `tests/export_coverage.py`), 2 lignes attendues |

**≈ 410 lignes, 11 fichiers** (+20 si l'on veut que la couverture compte les variables). Un
`diff` de `table.cpp` avant/après sur un port doit montrer **uniquement** les deux tables
ajoutées (§8.3) : c'est la preuve que le reste n'a pas bougé.

Le coût n'est pas dans l'écriture, il est dans la preuve : le lifter ne peut pas être
testé sur `libdmux` (firmware non commité), d'où le PRX synthétique du point 12 — c'est
exactement le choix déjà fait pour le gate (`tests/export_coverage.py:1-22`).

---

## 6. Risques, chacun borné par une mesure

| risque | mesure | verdict |
|---|---|---|
| **R1 — `ld32` sur une variable** : le runtime lirait `0x1000ba20` comme une adresse de code (c'est un OPD) et appellerait `f_10000fb0` au hasard, avec la mauvaise signature | `ppu_runtime.cpp:876` n'est atteint que par `call_import`, et aucun `call_import` n'est émis pour une variable | **nul** si on ne touche pas `resolve()`/`call_import` ; c'est la raison de garder les deux tables séparées au lieu d'ajouter `kind` à `imports[]` |
| **R2 — casser les 1457 exports** | aucune ligne d'`exports[]` n'est modifiée ; `imports[]` garde son ordre, donc `import_base + idx` aussi | **nul**, et démontrable par diff |
| **R3 — ordre de chargement** | la passe tourne à chaque `load_image` (`loader.cpp:105`), sur les lignes non liées | couvert par construction, 28 lignes max |
| **R4 — ref de type 4/6/57 dans `.text`** (écriture dans du code marqué immuable) | sur les 28 refs du firmware : **28/28 `type=1`, 28/28 dans un segment `-WR` fichier-backed** | **nul aujourd'hui** ; refuser explicitement les autres types plutôt que les écrire |
| **R5 — ref-list tronquée / `vref` nul** | `num_var > 0` avec `vstubs == 0` donnerait `u32(0)` = mot à l'adresse 0 | borne : `num_var` borné à 64, `read` court = stop, `vstubs == 0` = refus nommé |
| **R6 — `-Wunused` / parité Python** | `check-parity.sh` est manuel, pas dans ctest | à traiter explicitement (§3.5), sinon la parité meurt en silence |
| **R7 — « corriger » la variable en la lisant comme un OPD** : `0x1000ba20` est un OPD valide, donc `ld32(ld32(e.opd))` atterrirait sur `f_10000fb0` — une vraie fonction liftée, appelée avec la mauvaise signature. Ça *fonctionne*, et c'est faux | `0x1000ba20` → `{0x10000fb0, 0x10013b20}` ; la valeur est un membre de la table d'ops, pas une entrée d'export | **réel** : c'est le faux succès à refuser. Le patch de ref écrit l'**adresse** de la variable ; personne ne déréférence `e.opd` pour une variable |

---

## 7. Ce que la mesure dit du reste du firmware

### 7.1 Blast radius : zéro

| jeu de modules | imports fonction | imports **variable** | exports |
|---|---|---|---|
| `out-rdr/gen/reloc` (10 images) | 151 | **0** | 860 |
| `out-gta/gen/reloc` (8 images) | 245 | **0** | 781 |
| `out-mc/gen/reloc` (11 images) | 273 | **0** | 781 |
| `fw/4.91/*.{prx,sprx}` (45 fichiers) | 971 | **28** | 3041 |

**Les trois ports actuellement liftés n'importent aucune variable.** Le mécanisme ne
touche donc que des modules qui ne sont pas encore dans une table de port : `libdmux` (2)
et `libadec` (26), et rien d'autre dans tout le firmware 4.91.

### 7.2 Le fournisseur de `libdmux` est disponible et liftable

`donnees/devflash-out/dev_flash/sys/external/libdmuxpamf.sprx` est un SELF chiffré
(`SCE\0`, `self_type=4`, `key_revision=0x1c`) ; `tools/unself.py` le déchiffre sans
clé de contenu (54 152 octets). Sur les 144 `.sprx` du dossier : **142 déchiffrés, 0
échec** (les 2 restants sont `flashATRAC.pic`, `flashMP3.pic`).

`libdmuxpamf.prx` relogé à `0x10000000` puis lifté par `lift-rs` **tel quel** :

```
cellDmuxPamf_Library  base 0x10000000 toc 0x10013b20 start 0x1000b948 relocs {6:21, 4:21, 1:205}
libdmuxpamf  functions 59  files 1  imports 21  exports 6
libdmux      functions 32  files 1  imports  0  exports 25
total functions 91 imports 21 exports 31   unimplemented: []
```

Les 21 imports du fournisseur sont **tous servis** par des images déjà liftées :
`cellSpurs` 18 (→ `libsre`), `sysPrxForUser` 3 (→ `liblv2`). `unimplemented: []` : aucune
instruction invalide sur 59 fonctions. Et les deux lignes d'export produites portent bien
`0x1000b8d8` / `0x1000b910`.

Autrement dit : **le fournisseur n'est pas le problème. Il n'y a qu'un lien manquant.**

### 7.3 Les 28 refs, en une ligne

Parcours de tous les `libstub` de `fw/4.91` : 28 imports de variable, dont
`(type=1, segment=-WR, fichier-backed)` **28 fois sur 28**. Aucun cas 4/6/57, aucune
écriture dans du code.

### 7.4 Les providers des 28, par module

Croisement des 142 PRX déchiffrés avec les 28 VNID : **19/28 ont un fournisseur**
(17 modules distincts : `libac3dec`, `libac3dec2`, `libat3dec`, `libat3multidec`,
`libatxdec`, `libatxdec2`, `libcelp8dec`, `libcelpdec`, `libddpdec`, `libdmuxpamf`,
`libdtslbrdec`, `libm2bcdec`, `libm4aacdec`, `libm4aacdec2ch`, `libmp3dec`, `libmpl1dec`,
`libwmadec`). Les 2 de `libdmux` sont parmi eux. Les 9 sans fournisseur sont tous côté
`libadec` : DTS Core, DTS-HD, DTS-HD Core, WMA Pro, WMA LSL, TRHD, 2AAC, MP3S,
M4Aac2chmod.

---

## 8. Le chemin minimal pour `libdmux` (item 4)

### 8.1 Étape A — le lifter émet (1 jour)

§3.2–§3.4. Critère : `lift-rs` sur `libdmux` + `libdmuxpamf` écrit 2 lignes dans
`import_vars[]` et 2 dans `import_var_refs[]`, et les 25 + 6 lignes d'`exports[]` sont
identiques à avant.

### 8.2 Étape B — le runtime lie (1 jour)

§4.1. Critère, dans une exécution qui charge les deux images :

```
import cellDmuxPamf::g_cell_dmux_core_ops_pamf   -> &0x1000b8d8 (1 ref @0x101025d8)
import cellDmuxPamf::g_cell_dmux_core_ops_raw_es -> &0x1000b910 (1 ref @0x101025dc)
```

et l'absence de `unresolved`. Si l'export manque, une ligne `variable import <module>::<nom>
(0x<NID>) has no provider` — jamais un zéro silencieux.

### 8.3 Étape C — la preuve (1 jour)

1. Les 12 emplacements de test du §5 (dont le PRX synthétique).
2. Sur un port : relifter, puis
   `diff <avant>/ppu/table.cpp <après>/ppu/table.cpp` ne montre que les deux nouvelles
   tables, `import_count` et `export_count` inchangés, et les 1457 lignes d'`exports[]`
   identiques.
3. `libsail` : les 13 imports `cellDmux` passent de `kNone` à l'index d'un export lifté
   (`resolve()` les apparie par NID dans `libdmux`, qui exporte 21 fonctions — les 13 de
   `libsail` sont toutes couvertes, mesuré : 13/13).
4. `ctest` sur les suites existantes ; `tools/check_no_dup_symbols.sh` après toute
   retouche de stubs (aucune ici).

### 8.4 Étape D — ce que « marcher » demanderait encore (non chiffrable)

`libdmuxpamf` **ne décode pas en PPU** : il lance le dépaquetage en **tâches SPURS**, avec
un programme **SPU de 31 140 octets** (ELF embarqué, entrée `0x3050`) et 18 imports
`cellSpurs` (`cellSpursCreateTasksetWithAttribute`, `cellSpursCreateTask`,
`cellSpursQueuePushBody/PopBody`, `…TaskGetContextSaveAreaSize`).

La chaîne existe en partie : `libsre` est lifté dans les trois ports
(`out-rdr/gen/reloc/libsre.elf`), `runtime/src/spu/interpreter.cpp` interprète le jeu
d'instructions SPU, `runtime/src/jobsys/` fournit le scheduler dont les jobs des titres
déjà portés se servent, et `runtime/src/lv2/spu.cpp:95-136` implémente
`sys_spu_image_open` / `_sys_spu_image_import` (155-159). Mais **rien dans le dépôt ne
prouve qu'un taskset `cellSpurs` de ce type démarre et pousse une tâche dans une file** —
c'est un chantier qui se mesure, pas qui s'estime, et il est indépendant du présent sujet.

Deuxième raison de ne pas promettre D : **le titre n'appelle pas**. `libsail-transitif.md`
et `sail-decision.md` §5.1 relèvent 0 appel `cellSail` mesuré sur les manches d'intro de
lego. Tant que la ligne de journal n'existe pas, « libdmux marche » n'a pas de preuve
possible — et le lot B ne doit pas être présenté comme elle.

Ce que le lot B garantit, lui, est vérifiable sans jeu : la première fonction de `libdmux`
qui passe par la table (`f_101000a8`) lit `0x101025d8`, y trouve `0x1000b8d8`, en
déréférence le membre 0 et `call_indirect` atterrit sur `f_10000fb0` — une fonction liftée
du fournisseur, avec `r2` remis à `0x10013b20`. Cette chaîne se vérifie en une exécution
instrumentée, avant tout SPU.

---

## 9. `libadec` : même plomberie, autre chantier

La plomberie A+B sert `libadec` sans une ligne de plus (26 variables, même forme,
`type=1` partout). Ce qui change est le **nombre de fournisseurs à lifter** : 17 modules
pour 19 variables, plus 9 variables **sans fournisseur dans le firmware 4.91** (§7.4), et
chacun de ces modules a sa propre fermeture d'imports (le précédent `libvdec`, lifté et
dont 91 imports sur 131 ne mènent nulle part, est déjà dans le port :
`libsail-transitif.md` §4.4). Sans compter que ces décodeurs sont eux aussi des programmes
SPU (`libcelpdec` : 41 Ko de SPU, `adec-faisabilite.md` §0.4).

Verdict : **hors de portée en l'état**, et le refus nommé actuel
(`runtime/src/hle/cellAdec.cpp`, 10 refus) est le bon état. Le lot A+B ne change pas ce
verdict ; il le rend seulement *atteignable* le jour où un titre appellera.

---

## 10. Ce qu'il ne faut pas faire

- **Fabriquer les deux tables en HLE.** Écrire `g_cell_dmux_core_ops_pamf` avec des
  pointeurs vers des handlers vides rendrait `CELL_OK` à un dispatcheur qui croit avoir un
  décodeur : c'est le faux succès que `AGENTS.md` interdit, et il serait invisible (le
  titre ne se plaint pas, il rend des tampons vides).
- **Faire passer la variable par `resolve()` + `ld32`.** R7 : ça *fonctionne* et appelle la
  mauvaise fonction.
- **Mettre `vref` dans `Image.stubs`.** Ça transforme un appel en import sur une adresse de
  données.
- **Lifter `libdmux` seul en se disant « les 13 imports de libsail sont servis ».** Les 13
  imports se résoudraient, puis le premier passage par la table lirait `0x101025d8` = 0 et
  déréférencerait l'adresse 0 (le mot suivant vaut 4, il ne sauve rien). C'est le scénario
  exact décrit par `AGENTS.md` pour `libnet` (7081 flips → 0, diagnostic minutes plus tard).

---

## 11. Repro

```sh
# 1. le lifter jette bien les variables
cd /root/Dev/ps3/moteur/ps3base2
grep -n "num_var" recomp/lift-rs/src/elf.rs          # 204, 219
python3 tools/inventory.py fw/4.91/libdmux.prx ref/nid_db.json /tmp/i.json | head -4

# 2. le fournisseur se déchiffre et se lifte
python3 tools/unself.py \
  /root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external/libdmuxpamf.sprx \
  /tmp/opencode/dmux2/src/libdmuxpamf.prx
python3 tools/prx_relocate.py /tmp/opencode/dmux2/lle_layout.json \
  /tmp/opencode/dmux2/src /tmp/opencode/dmux2/reloc
/tmp/opencode/lr/debug/lift-rs /tmp/opencode/dmux2/images.json \
  ref/nid_db.json /tmp/opencode/dmux2/out

# 3. les deux lignes d'export existent déjà, les imports non
grep -n "cellDmuxPamf" /tmp/opencode/dmux2/out/table.cpp   # 252-253 : 0x1000b8d8 / 0x1000b910
grep -c "import_vars" /tmp/opencode/dmux2/out/table.cpp    # 0

# 4. la chaîne guest mesurée (§2.3)
sed -n '140,155p' /tmp/opencode/dmux2/out/libdmux_000.cpp
```

`/tmp/opencode/dmux2/` contient : `src/` (les deux PRX, dont `libdmuxpamf.prx`
déchiffré), `lle_layout.json`, `reloc/` (les ELF relogés), `out/` (`table.cpp`,
`libdmux_000.cpp`, `libdmuxpamf_000.cpp`). Le lifter utilisé est un build **debug** dans
`/tmp/opencode/lr/debug/lift-rs` (aucun `target/` écrit dans le dépôt ;
`~/.cargo/bin/cargo` n'est pas dans le `PATH`).

---

## 12. Corrections à porter dans les documents existants

| où | dit | mesuré ici |
|---|---|---|
| brief de cette fiche | « libdmux … attr=0x9, premier mot 0xba20 » | vrai du **fournisseur** `libdmuxpamf` ; le module `cellDmux` de `libdmux` exporte 21 **fonctions** (`nf=21, nv=0`) |
| brief | « 1388 exports existants » | 1457 dans la table du port lego, 781/860 dans `out-gta`/`out-mc`/`out-rdr` ; le chiffre 1388 vient de `libsail-transitif.md` §4.1 |
| brief et `libsail-transitif.md` §4.1 | « le gate exige que le premier mot soit dans le text de l'image, donc `libdmuxpamf` échouerait » | la ligne 229 existe, mais `module_function_exports()` ne parcourt que `range(num_func)` : les variables ne sont jamais vues, et le gate **passe** (`PASS … libdmuxpamf funcs 2 lifted 2`, mesuré §1). Le vrai défaut n'est pas un faux échec, c'est un **silence** |
| `libsail-transitif.md` §4.1 | « premier mot 0xba20, **hors** texte » | exact : c'est l'adresse d'un OPD de `libdmuxpamf` (`0x1000ba20` → `{0x10000fb0, 0x10013b20}`) |
| `libsail-transitif.md` §4.1 | « le runtime lit le premier mot du descripteur comme une adresse de code ; sur une variable, ça donne 0x0000ba20 » | exact, et j'ajoute la conséquence : `0x1000ba20` est un **OPD valide**, donc un « correctif » naïf appellerait le mauvais membre au lieu de planter (R7) |
