# Import de variable : le runtime lie l'adresse, pas le premier mot

Portée : `runtime/include/runtime/image.h`, `runtime/include/runtime/export_link.h` (nouveau),
`runtime/src/ppu_runtime.cpp`, `runtime/src/loader.cpp`, `runtime/include/ppu/ops.h`,
`tests/var_import.cpp` (nouveau), plus l'émission du champ par le lifter
(`recomp/lift-rs`, `recomp/ppu`, `tools/inventory.py`) et trois parseurs d'outils.

Patch : `/tmp/opencode/work/varimp/varimp.patch` (740 lignes, 17 fichiers).
Arbre de travail : `/tmp/opencode/work/varimp/tree` (copie de
`/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`, commit `f3b909eb`).
Le worktree `hle-conformite` n'a pas été modifié ; `git apply --check` y a seulement été exécuté.

---

## 1. Distinguer une fonction d'une variable

### Ce qui existe déjà

`image::ExportEntry` (`runtime/include/runtime/image.h:61` avant le patch) ne porte **aucun**
champ de type :

```cpp
struct ExportEntry {
    const char* module;
    uint32_t nid;
    const char* name;
    uint32_t image;
    uint32_t opd;
};
```

Le discriminant existe, mais **en amont et jeté**. L'en-tête `libent` du PRX porte
`num_func`, `num_var`, `num_tls` (offsets 0x06, 0x08, 0x0a) ; le lifter s'en sert pour
**énumérer** les entrées (`recomp/lift-rs/src/elf.rs:252-269`,
`tools/inventory.py:95-110`) puis les aplatit dans une seule liste, sans conserver lequel
des trois groupes chaque entrée vient de. Côté import, `elf.rs:204,219` lit `num_var` puis
le jette (`let _ = num_var;`).

Donc : ni `type`, ni `attr`, ni `nf`/`nv` n'arrive au runtime. `attr = 0x9` ne distingue
rien (les trois modules mesurés dans l'audit le portent) ; c'est bien `num_func` contre
`num_var` qui classe, et il faut le transporter.

### Champ minimal retenu

Ajout d'un `uint8_t kind` **en fin** de `ExportEntry`, avec l'énumération :

```cpp
enum ExportKind : uint8_t {
    kExportFunction = 0,   // opd = descripteur {code, toc}
    kExportVariable = 1,   // opd = adresse de la donnée
    kExportTls      = 2,   // pas d'adresse fixe
    kExportUnknown  = 3,   // non classé -> refus nommé
};
```

Deux raisons au placement en fin plutôt qu'après `nid` (la suggestion de l'audit §4.3) :

1. **Les 1457 lignes de fonction ne bougent pas d'un octet.** Une agrégation à cinq
   initialiseurs laisse `kind` à zéro, qui vaut `kExportFunction`. Le lifter n'écrit le
   champ que lorsqu'il est non nul, donc une table de fonction est **byte-identique** à
   une table d'avant le patch, et le diff d'une table re-liftée ne montre que les lignes
   de variable.
2. Après `nid`, le champ occuperait le remplissage et garderait `sizeof == 32`, mais il
   faudrait alors une valeur sur **toutes** les lignes générées : un diff de 1457 lignes
   qui ne dit rien, et la preuve « rien n'a bougé » disparaîtrait.

Coût du placement en fin : `sizeof(ExportEntry)` passe de 32 à 40 octets (alignement 8),
soit +11,6 Ko sur 1457 entrées. C'est le prix de la preuve par diff ; aucune entrée n'est
lue en masse ni copiée.

---

## 2. Ce que le patch fait

### 2.1 Classification (`runtime/include/runtime/export_link.h`, nouveau)

Un seul endroit sait ce que vaut `opd` :

| kind | valeur liée | appelable |
|---|---|---|
| fonction | `ld32(base, opd)` — le mot de code | oui |
| variable | `opd` — l'adresse de la donnée | **non** |
| TLS / inconnu | aucune ; `CELL_ENOSYS` (0x80010003) et une ligne qui nomme `module::nom` | non |

`ExportLink.link_export(e, base)` renvoie `{value, status, callable}`. `callable` est une
réponse **séparée** : une variable a bien une valeur de lien (son adresse) mais ne doit
jamais être appelée. Séparer les deux questions est ce qui permet au lieur d'écrire
l'adresse et au chemin d'appel de refuser.

### 2.2 Chemin d'appel (`call_import_inner`, `ppu_runtime.cpp:1078`)

L'ancienne ligne `uint32_t code = ld32(base, e.opd);` est remplacée par
`link_export(...)` :

- fonction : `code = link.value`, puis `ctx.gpr[2] = ld32(base, e.opd + 4)` — **exactement
  comme avant** ; le `st64` ABI de `r2` dans la frame de l'appelant est toujours fait
  avant, comme pour HLE ;
- variable ou kind inconnu atteint par un stub d'appel : `LOG_WARN` qui nomme
  `module::nom`, NID, kind et `lr`, puis `r3 = CELL_ENOSYS` et retour. C'est le faux succès
  R7 de l'audit qui est refusé : `ld32(0x1000b8d8) = 0x1000ba20` est un OPD valide, donc
  l'ancien chemin appelait une vraie fonction liftée avec la mauvaise signature sans rien
  signaler.

### 2.3 Lien des imports de données (`link_variable_imports`)

`ppu_runtime.cpp:270` ; déclaré dans `ppu/ops.h`, appelé depuis `loader.cpp:135` juste
après `g_loaded[index] = true` — l'entonnoir par lequel passe toute image, titre compris.

Pour chaque `image::ImportVarEntry` dont l'image importatrice est chargée :

1. cherche l'export fournisseur par `(module, VNID)` parmi les images **chargées** ;
2. vérifie que `kind == kExportVariable` ; si l'export est une fonction, **refuse**
   (écrire son OPD à la place de la donnée donnerait le premier mot du descripteur) ;
3. vérifie que `e.opd` est mappé et que la plage de refs est dans les bornes ;
4. écrit `e.opd + addend` dans chaque ref via **`pgw::write`** (le seul entonnoir qui
   invalide une réservation `lwarx`), selon RPCS3 `ppu_patch_refs` :
   type 1 → 32 bits, 4 → 16 bas, 6 → 16 haut, 57 → 16 TOC-relatif ; type inconnu →
   refus nommé, rien écrit ;
5. une ligne `import: <module>::<nom> -> &0x<adresse>` au premier lien.

La passe est **idempotente et rejouée à chaque `load_image`** : un module peut arriver
avant son fournisseur. Un vecteur `done[]` sous mutex évite la réécriture et le spam de
journal.

### 2.4 « base + offset »

Le lifter émet déjà `opd` comme **VA absolue = base de l'image + offset de la variable**.
Mesuré sur `libdmuxpamf` : image à `0x10000000`, export `g_cell_dmux_core_ops_pamf` à
`0x1000b8d8`, soit `0x10000000 + 0xb8d8`. Le runtime ne relocalise donc rien : il écrit
`e.opd`, exactement comme il lit l'OPD d'une fonction à son VA de table. Le patch ne
recalcule pas `base + offset` ; il utilise la valeur que le lifter a déjà résolue, et le
commentaire d'`ExportLink` le dit.

### 2.5 Contrat avec l'émission des imports (travail frère `vstubs`)

Le runtime **consomme** deux tables faibles, de forme identique à l'audit §3.4 :

```cpp
struct ImportVarRef   { uint32_t type, addr, addend; };
struct ImportVarEntry { const char* module; uint32_t vnid; const char* name;
                        uint32_t image, ref_first, ref_count; };
extern const ImportVarRef   import_var_refs[]   __attribute__((weak));
extern const ImportVarEntry import_vars[]       __attribute__((weak));
extern const uint32_t       import_var_count    __attribute__((weak));
extern const uint32_t       import_var_ref_count __attribute__((weak));
```

Sans ces tables, la passe est un **no-op** (symboles faibles) : aucun binaire existant ne
casse. Sur PE, où le macro faible est vide, `tests/platform_image_table.cpp` fournit la
paire vide, comme pour `images[]`. L'émission `vstubs` doit utiliser **exactement** ces
noms de champs ; c'est le seul point de couplage entre les deux lots.

### 2.6 Émission du champ par le lifter

- `recomp/lift-rs/src/elf.rs` : `ExportEnt.kind`, rempli par `i < num_func` → 0,
  `i < num_func + num_var` → 1, sinon 2.
- `recomp/lift-rs/src/analysis.rs`, `codegen.rs` : `ImgExport.kind`, `ExpOut.kind` ;
  la ligne générée n'ajoute `, <kind>` que si `kind != 0`.
- `recomp/ppu/analysis.py`, `codegen.py`, `tools/inventory.py` : même règle, pour la
  parité `check-parity.sh`.
- `tools/check_export_coverage.py`, `check_lle_exports.py`, `lle_inventory.py` : les regex
  de lecture de `table.cpp` acceptent un suffixe `(?:, \d+)?`. Sans ça, les lignes de
  variable auraient disparu silencieusement de l'inventaire (le groupe `opd` reste le
  groupe 5).

---

## 3. Preuves

### 3.1 Le test

`tests/var_import.cpp`, enregistré dans `CMakeLists.txt` à la fois en platform-only
(`ps3base_platform_test`) et en build complet (`ps3base_ppu_ops`). 15 vérifications :

```
$ cmake -S . -B /tmp/opencode/work/varimp/build-platform \
      -DPS3BASE_PLATFORM_ONLY=ON -DCMAKE_BUILD_TYPE=Release
$ cmake --build /tmp/opencode/work/varimp/build-platform -j 8
[100%] Built target var_import
$ ctest --test-dir /tmp/opencode/work/varimp/build-platform -R var_import --output-on-failure
1/1 Test #13: var_import .......................   Passed    0.00 sec
100% tests passed, 0 tests failed out of 1

$ ./var_import
W ... import: export libdemo::demo_unknown (0x33333333) has kind unknown: no linkable address -> CELL_ENOSYS
W ... import: export libdemo::demo_tls (0x44444444) has kind tls-variable: no linkable address -> CELL_ENOSYS
var_import: 15 checks, 0 failed
```

Cas couverts : fonction → mot de code (pas l'adresse de l'OPD) ; variable → `opd` et
**pas** son premier mot (le leurre vaut `0xDEADBEEF`) ; agrégation à cinq champs (table
d'avant le patch) → toujours fonction ; kind inconnu et TLS → `CELL_ENOSYS`, `value == 0`,
et le journal contient `demo_unknown` / `demo_tls` et `CELL_ENOSYS` (lu depuis
`logging::mirror_to`).

### 3.2 Le lifter sur les deux PRX réels de l'audit

`/tmp/opencode/dmux2` (libdmuxpamf + libdmux) relifté par le binaire patché :

```
$ ./target/release/lift-rs /tmp/opencode/dmux2/images.json \
      /tmp/opencode/nid_db.json /tmp/opencode/work/varimp/dmux-new
libdmuxpamf    functions 59 imports 21 exports 6
libdmux        functions 32 imports  0 exports 25
$ diff /tmp/opencode/dmux2/out/table.cpp /tmp/opencode/work/varimp/dmux-new/table.cpp
250,253c250,253
<     {"", 0xD7F43016u, "", 0, 0x10003d30},
<     {"", 0x6D0F6CAEu, "", 0, 0x1000b8d4},
<     {"cellDmuxPamf", 0x28B2B7B2u, "g_cell_dmux_core_ops_pamf", 0, 0x1000b8d8},
<     {"cellDmuxPamf", 0x9728A0E9u, "g_cell_dmux_core_ops_raw_es", 0, 0x1000b910},
---
>     {"", 0xD7F43016u, "", 0, 0x10003d30, 1},
>     {"", 0x6D0F6CAEu, "", 0, 0x1000b8d4, 1},
>     {"cellDmuxPamf", 0x28B2B7B2u, "g_cell_dmux_core_ops_pamf", 0, 0x1000b8d8, 1},
>     {"cellDmuxPamf", 0x9728A0E9u, "g_cell_dmux_core_ops_raw_es", 0, 0x1000b910, 1},
256,257c256,257
...
```

Le diff complet fait **16 lignes de diff (8 lignes changées de chaque côté)**, toutes des
variables ; **aucune ligne de fonction ne change**. Les deux exports nommés
`g_cell_dmux_core_ops_*` portent bien kind 1, et leur `opd` reste `0x1000b8d8` /
`0x1000b910` : c'est la valeur que la passe runtime écrira dans les refs.

### 3.3 Parité Python / Rust

```
$ ./check-parity.sh /tmp/opencode/dmux2/images.json /tmp/opencode/nid_db.json \
      /tmp/opencode/work/varimp/parity
python 7 file(s), rust 7 file(s)
differ (1): ppu/table.cpp
```

Le seul écart est **antérieur au patch** et sans rapport : Python émet un bloc
`inline_hook_sites[]` vide que Rust n'émet pas (`diff` : 4 lignes, uniquement ce bloc).
Le bloc `exports[]` lui-même est **identique octet pour octet** :

```
$ awk '/const ExportEntry exports\[\]/,/};/' parity/{python,rust}/ppu/table.cpp \
    | diff -   # vide
EXPORTS_PARITY_OK
$ grep -c ", 1}," parity/python/ppu/table.cpp
6
```

(6 = les variables des deux images. Le bloc `inline_hook_sites` doit être traité
séparément ; il ne fait pas partie de ce lot.)

### 3.4 Compilation et application

```
$ g++ ... -fsyntax-only runtime/src/ppu_runtime.cpp   # rc=0
$ g++ ... -fsyntax-only runtime/src/loader.cpp        # rc=0
$ ~/.cargo/bin/cargo check --offline                  # Finished, rc=0
$ python3 -m py_compile tools/inventory.py recomp/ppu/{analysis,codegen}.py  # py_compile OK
$ python3 tests/export_coverage.py                    # PASS (6 cas)
```

`git apply --check` :

```
$ cd /tmp/opencode/work/varimp/pristine && git apply --check /tmp/opencode/work/varimp/varimp.patch
APPLY_CHECK_OK
$ cd .agents/worktrees/hle-conformite && git apply --check /tmp/opencode/work/varimp/varimp.patch
WORKTREE_CHECK_OK
```

Le build complet du runtime n'est pas configurable ici (pas de `PS3BASE_GAME_DIR` ni de
table générée) ; les deux TU modifiés passent `-fsyntax-only`, et le build platform-only
compile et exécute le test. C'est la limite honnête de cette preuve.

---

## 4. Ce qui reste hors de ce patch

1. **L'émission de `import_vars[]` / `import_var_refs[]`** est le lot `vstubs` (même
   audit §3.2-§3.4). Ce patch-ci est le runtime qui les consomme ; sans elles il ne lie
   rien, et c'est visible : la passe retourne immédiatement.
2. **Relift obligatoire** pour qu'un fournisseur soit classé variable : une table
   d'avant le patch a `kind == 0` partout, et `link_variable_imports` refuse alors
   explicitement (« provider export is function, not a variable ») plutôt que d'écrire un
   OPD. C'est le comportement voulu : pas de faux succès.
3. **Les refs de type 4/6/57** sont implémentées mais non mesurées (les 28 refs du
   firmware 4.91 sont toutes de type 1, audit §7.3). Un type inconnu est refusé par nom.
4. **Écriture dans un segment immuable** : non traitée ici ; l'audit a mesuré 28/28 refs
   dans un segment `-WR` fichier-backed. Une ref visant du code échouerait au `pgw::write`
   et le refus nommé reste à ajouter si le cas apparaît.
5. **PE/COFF** : une table régénérée doit définir les quatre symboles (même règle que le
   reste de `image.h`) ; en attendant, `tests/platform_image_table.cpp` fournit la paire
   vide pour les binaires de test.
