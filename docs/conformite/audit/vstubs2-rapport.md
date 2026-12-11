# vstubs2 — émission des imports de variable, rebasée sur varimp

Portée : `recomp/lift-rs/src/{analysis,codegen,elf}.rs` uniquement. Base = `HEAD` du
worktree `hle-conformite`, commit **`1da4f3dd`** (« runtime: un import de variable rend son
ADRESSE, pas le premier mot de l'OPD », lot `varimp`). Ce lot n'a **pas** été touché : même
aucune des quatre autres régions qu'il modifie (`runtime/*`, `tests/*`, `CMakeLists.txt`,
`tools/check_*`). Le worktree `hle-conformite` n'a reçu aucune écriture.

Livrable : **`/tmp/opencode/work/vstubs2/vstubs2.patch`** — 149 insertions, 4 suppressions,
3 fichiers, applicable par `git apply -p1` depuis la racine du dépôt.

A/B et arbres de travail : `/tmp/opencode/work/vstubs2/`.

---

## 0. Verdict

Le lot `vstubs` s'appliquait à `61d77426` (le parent de varimp) et entrait en collision avec
varimp sur `analysis.rs`, `codegen.rs` et `elf.rs` : `git apply` échouait sur les trois
hunks de `analysis.rs` et sur les deux de `codegen.rs`. Le merge a été refait **à la main, hunk
par hunk**, en gardant le `kind` de varimp intact.

Une seule divergence avec `vstubs.patch`, délibérée : la table émise est typée
**`ImportVarRef`**, pas `ImportRef`. varimp a nommé la structure ainsi dans
`runtime/include/runtime/image.h:104` et `table.cpp` inclut ce header en tête
(`#include "runtime/image.h"`), donc émettre `const ImportRef import_var_refs[]` aurait produit
une table **qui ne compile pas**. Vérifié : le `table.cpp` généré compile tel quel contre les
headers de varimp (§4.4).

Le reste est identique à `vstubs.patch`, y compris les bornes (64 variables, 64 refs), les
refus nommés (`vstubs=0`, liste tronquée) et l'émission conditionnée à `!var_imports.is_empty()`.

---

## 1. Ce qui a été mergé, et où

Repère de lecture : dans chaque fichier, le merge est posé **à côté** des lignes de varimp,
jamais dessus.

### `recomp/lift-rs/src/elf.rs`

| ajout | emplacement | contenu |
|---|---|---|
| `ImportRef { ty, addr, addend }` | avant `ImportMod` (l. 188) | une relocation `ppu_patch_refs` |
| `ImportVar { nid, name, refs }` | idem | une variable importée et sa ref-list |
| `ImportMod.variables` | l. 207 | troisième champ, `functions` et `module` inchangés |
| `num_var` typé `usize` | l. 224 | varimp n'y touchait pas |
| `vnid_p` (0x1c) lu, `vstubs` (0x20) lu | l. 227-233 | le champ 0x20 n'était jamais lu |
| parcours des ref-lists | l. 243-278 | arrêt sur `ty == 0`, borne 64, lecture courte nommée |

Le `kind` de varimp (`ExportEnt.kind`, l. 234-244) et la boucle `exports()` (l. 275-283) sont
intacts : `git diff` entre le fichier mergé et `vstubs.patch` appliqué à `61d77426` ne montre
que les hunks `kind`, plus la ligne `ImportVarRef`.

### `recomp/lift-rs/src/analysis.rs`

- `ImgVarImport { module, nid, name, refs }` après `ImgExport` — le `kind: u8` de varimp est
  conservé tel quel juste au-dessus.
- `Image.variable_imports: Vec<ImgVarImport>`, inséré entre `imports` et `stubs`.
- remplissage dans `Image::new` : `for v in m.variables { ... }`, dans la même boucle que les
  fonctions. `vref` n'entre jamais dans `stubs`.
- `Ok(Image { .., variable_imports, .. })`.

### `recomp/lift-rs/src/codegen.rs`

- `RefOut` / `VarOut` après `ExpOut` (qui garde son `kind: u8` de varimp).
- accumulateurs `var_refs` / `var_imports` à côté de `imports` / `exports`.
- collecte par image après la boucle `exports` ; les corps de fonctions ne voient rien.
- émission après `export_count`, sous `if !var_imports.is_empty()`.
- `println!("variable imports {} refs {}", ...)` quand la table n'est pas vide.

`imports[]` n'est pas touché : `import_base + idx` des corps émis garde sa valeur, raison
mécanique documentée par le rapport vstubs §1.

Aucun autre fichier n'est modifié : `diff -rq --exclude=target` entre l'archive HEAD et l'arbre
mergé ne liste que ces trois fichiers.

---

## 2. Compilation

```
$ cd /tmp/opencode/work/vstubs2/fresh/recomp/lift-rs     # arbre = archive HEAD + patch appliqué
$ PATH=$PATH:/root/.cargo/bin cargo check
    Checking lift-rs v0.1.0 (/tmp/opencode/work/vstubs2/fresh/recomp/lift-rs)
    Finished `dev` profile [unoptimized + debuginfo] target(s) in 0.39s
warnings=0
```

Zéro avertissement (`grep -c '^warning'` = 0). Même résultat sur l'arbre de travail
`tree/` avant fabrication du patch.

---

## 3. Le diff, mesuré

### 3.1 A/B sur la même copie de port

Port copié depuis `/tmp/opencode/dmux2` (images `libdmuxpamf` puis `libdmux`, `reloc/*.elf`) en
`/tmp/opencode/work/vstubs2/port`. Deux binaires, **mêmes entrées**, même minute, lancements
sous `/var/lock/ps3-machine.lock` (`tools/machine_lock.sh run`) :

- `baseline` = archive `1da4f3dd` non patchée ;
- `tree` = archive `1da4f3dd` + émission vstubs.

```
$ lift-rs <baseline> images.json ref/nid_db.json out-base
total functions 91 imports 21 exports 31
unimplemented: []

$ lift-rs <tree>     images.json ref/nid_db.json out-new
total functions 91 imports 21 exports 31
unimplemented: []
variable imports 2 refs 2
```

### 3.2 Ce qui bouge, et seulement ça

```
$ diff -rq out-base out-new
Files out-base/table.cpp and out-new/table.cpp differ
```

Les deux `.cpp` de corps, `funcs.h` et `layout.txt` sont **identiques** (pas une ligne du
`diff -rq`). `table.cpp` : 282 lignes avant, 294 après.

```
$ diff -u out-base/table.cpp out-new/table.cpp
@@ -279,4 +279,16 @@
 };
 const uint32_t export_count = 31;

+const ImportVarRef import_var_refs[] = {
+    {1, 0x101025d8, 0},
+    {1, 0x101025dc, 0},
+};
+const uint32_t import_var_ref_count = 2;
+
+const ImportVarEntry import_vars[] = {
+    {"cellDmuxPamf", 0x28B2B7B2u, "g_cell_dmux_core_ops_pamf", 1, 0, 1},
+    {"cellDmuxPamf", 0x9728A0E9u, "g_cell_dmux_core_ops_raw_es", 1, 1, 1},
+};
+const uint32_t import_var_count = 2;
+
 }
```

Un seul hunk, purement additif, à la fin. Les deux refs sont celles de l'audit :
`type=1`, `0x101025d8` / `0x101025dc`, addend 0 ; `image` vaut 1 (l'image importatrice est
`libdmux`, d'indice 1 dans `images[]`).

### 3.3 Aucun export changé — preuve par empreinte

Bloc `exports[]` extrait par `sed -n '/const ExportEntry exports\[\]/,/export_count/p'` :

```
$ sha256sum exp-base.txt exp-new.txt
2fb8ba4f9d14594a4c0a83e317e328ae54826ccf99188365ec1451dda89cddac  exp-base.txt
2fb8ba4f9d14594a4c0a83e317e328ae54826ccf99188365ec1451dda89cddac  exp-new.txt
```

31 lignes d'export, identiques à l'octet, `kind` de varimp compris : les exports de variable
portent leur `, 1`, les exports de fonction restent à cinq champs.

```
    {"", 0xBC9A0086u, "", 0, 0x1000b948},                                  # fonction : inchangé
    {"cellDmuxPamf", 0x28B2B7B2u, "g_cell_dmux_core_ops_pamf", 0, 0x1000b8d8, 1},   # varimp
```

### 3.4 La table générée compile contre le runtime de varimp

`table.cpp` commence par `#include "runtime/image.h"` ; compilé tel quel :

```
$ g++ -std=c++20 -c -I tree/runtime/include -I port/out-new port/out-new/table.cpp -o table.o
rc=0
```

C'est ce qui a tranché `ImportRef` → `ImportVarRef` : avec `ImportRef`, ce `g++` échouerait sur
« no type named 'ImportRef' in namespace 'image' ».

---

## 4. Le patch

```
$ git -C patchrepo diff --stat
 recomp/lift-rs/src/analysis.rs | 22 +++++++++++++
 recomp/lift-rs/src/codegen.rs  | 61 ++++++++++++++++++++++++++++++++++++++++++++
 recomp/lift-rs/src/elf.rs      | 70 +++++++++++++++++++++++++++++++++++++++++++---
 3 files changed, 149 insertions(+), 4 deletions(-)
```

Les `index` du patch sont ceux des blobs de varimp (`analysis.rs 0619316..`, `codegen.rs`
`d9d2481..`, `elf.rs 82a35c9..`), donc il s'applique sur l'arbre qui contient déjà le lot
précédent.

Application sur une archive neuve :

```
$ cd fresh          # git archive 1da4f3dd | tar -x
$ git apply --check /tmp/opencode/work/vstubs2/vstubs2.patch
APPLY-CHECK OK
$ git apply /tmp/opencode/work/vstubs2/vstubs2.patch
APPLIED
$ diff -rq --exclude=target fresh tree
diff-rc=0
```

L'arbre patché est identique à l'octet à celui qui a servi aux mesures et à `cargo check`.

Contrôle de non-divergence avec l'original : `vstubs.patch` appliqué à `61d77426`, comparé au
fichier mergé, ne diffère que par (a) les hunks `kind` de varimp et (b) la ligne
`const ImportVarRef import_var_refs[]`. Rien d'autre n'a été perdu ni ajouté.

---

## 5. Dette connue, héritée et non aggravée

**Parité Python.** `check-parity.sh` compare `table.cpp` à ce qu'émet `recomp/ppu/codegen.py`.
Ce lot ne touche, comme `vstubs`, que le lifter Rust. L'émission étant conditionnée à
`!var_imports.is_empty()`, une image qui n'importe aucune variable produit un `table.cpp`
identique : la parité reste vraie sur les ports actuels (mesuré vide sur Lego par le rapport
vstubs). Elle divergerait sur une image qui importe une variable (`libdmux`, `libadec`), qu'aucun
port ne lifte aujourd'hui. Le correctif serait le même ajout dans
`recomp/ppu/{analysis,codegen}.py` (≈40 l., et la partie `kind` y est déjà depuis varimp) ; il
n'est pas dans ce patch pour rester au périmètre demandé.

**Rien d'autre.** Pas de symbole runtime défini ici, pas de fichier généré, pas de modification
de `runtime/` : le patch est strictement l'émetteur.

---

## 6. Repro

```sh
cd /tmp/opencode/work/vstubs2

# patch
git apply --check vstubs2.patch            # dans une archive de 1da4f3dd

# A/B (déjà fait ; les sorties sont conservées)
port/out-base   # binaire baseline
port/out-new    # binaire mergé
diff -u port/out-base/table.cpp port/out-new/table.cpp

# compilation
( cd fresh/recomp/lift-rs && PATH=$PATH:/root/.cargo/bin cargo check )

# la table générée, contre les headers de varimp
g++ -std=c++20 -c -I tree/runtime/include -I port/out-new port/out-new/table.cpp
```
