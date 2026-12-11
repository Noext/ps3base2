# pypar — les tables d'imports de variable dans le lifter Python

Rapport d'implémentation. Cible : `recomp/ppu/{analysis,codegen}.py` + `tools/inventory.py`,
mesuré sur la base `hle-conformite` HEAD = `e2409868` (qui contient `1da4f3dd` et `cca1d5a2`).
Patch : `/tmp/opencode/work/pypar/pypar.patch` (md5 `71b02503750945001a287242d91bf0ac`, 143 lignes).

> **L'arbre cible a bougé pendant la session** : à 20:49 HEAD était `1edc9176` et contenait
> déjà, à l'octet, la partie `analysis.py` + `codegen.py` de ce patch ; `tools/inventory.py`
> n'y est appliqué que dans le working tree, non commité. Voir §8 — c'est à lire avant de
> conclure quoi que ce soit sur l'état du lifter.

---

## 1. Ce qui manquait, exactement

Le champ `0x20` du bloc d'import (`vstubs`) était lu puis jeté :

```
name_p, nid_p, stub_p, vnid_p, _ = struct.unpack(">5I", b[0x10:0x24])
```

et les variables étaient collectées par nom seulement (`{"nid", "name"}`), sans jamais
suivre `vstubs[i]` vers la liste de refs `(ty, addr, addend)` terminée par `ty == 0`.
Conséquence : le Python savait qu'un module importait `cellDmuxPamf::g_cell_dmux_core_ops_pamf`,
mais pas **où** le loader doit écrire l'adresse du fournisseur. C'est la moitié du chaînon
que `cca1d5a2` a ajoutée côté Rust (`elf.rs:201-275`, `analysis.rs:137-197`).

## 2. Où chaque lifter émet

| | Rust | Python |
|---|---|---|
| point d'émission | `recomp/lift-rs/src/codegen.rs:911-929` | `recomp/ppu/codegen.py:1459-1500` |
| condition | `if !var_imports.is_empty()` | `if var_imports:` |
| collecte | `codegen.rs:687-699` (après `exports`, ordre des images) | `codegen.py:1371-1381` |
| modèle | `elf.rs:201-222` (`ImportVar`/`ImportRef`), `analysis.rs:140-145` (`ImgVarImport`) | `tools/inventory.py:79-118`, `analysis.py:90-99` (`Image.variable_imports`) |

Les noms de structures et l'ordre des champs sont ceux de `runtime/include/runtime/image.h:104-119` :
`ImportVarRef {type, addr, addend}` et `ImportVarEntry {module, vnid, name, image, ref_first, ref_count}`.

## 3. Le patch

Trois fichiers, aucun autre :

1. **`tools/inventory.py`** — `imports()` lit `vstubs` (0x20) au lieu de `_` ; pour chaque
   variable, suit `vstubs[i]`, lit les refs `(ty, addr, addend)` sur 12 octets, s'arrête sur
   `ty == 0` ou une lecture courte, borne à 64 entrées et à `min(num_var, 64)`. Les cas
   dégradés sont **nommés sur stderr** (`vstubs=0`/`vnids=0` → variables non émises, liste
   tronquée, variable sans ref, >64 variables) — même texte et même politique que `elf.rs`.
   Les dicts de variable gagnent `vstub` et `refs`.

2. **`recomp/ppu/analysis.py`** — `Image.variable_imports`, rempli depuis `m["variables"]`,
   **séparé de `Image.imports`** : `Image.stubs` mappe une adresse de CODE et est consulté à
   chaque `bl` ; l'adresse d'une ref est une donnée, jamais une cible d'appel.

3. **`recomp/ppu/codegen.py`** — accumule `var_refs` (plat) et `var_imports` (`ref_first`/
   `ref_count`) dans l'ordre des images, après `exports[]`, puis émet les quatre déclarations
   après `export_count` et avant la fermeture du namespace. Ajoute la ligne de log
   `variable imports N refs M` au même endroit que le Rust (après `unimplemented:`).

Le formatage est celui de `format!` Rust, à l'octet : `    {1, 0x101025d8, 0},`,
`    {"cellDmuxPamf", 0x28B2B7B2u, "g_cell_dmux_core_ops_pamf", 1, 0, 1},`.

## 4. Preuves

Environnement : `loadavg` 21.89 au moment des mesures ; binaire Rust construit une fois
(`cargo build --release`, 9.58 s, `CARGO_BUILD_JOBS=8`) depuis la copie de référence
`/tmp/opencode/work/pypar/refv` (= `git archive HEAD` de `hle-conformite`), puis copié à
l'identique dans l'arbre patché : les deux lifteurs comparés tournent sur **le même binaire**.

### P1 — compilation Python

```
$ python3 -m py_compile tools/inventory.py recomp/ppu/analysis.py recomp/ppu/codegen.py
PYCOMPILE_OK
```

### P2 — le patch s'applique

Mesuré à 20:48, HEAD de `hle-conformite` étant alors `e2409868` (état traité en §8 ensuite) :

```
$ cd /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite
$ git apply --check -v /tmp/opencode/work/pypar/pypar.patch
Checking patch tools/inventory.py...
Checking patch recomp/ppu/analysis.py...
Checking patch recomp/ppu/codegen.py...
GIT_APPLY_CHECK_OK
```

Appliqué sur une copie neuve de `refv` (`applytest/`), il reproduit exactement l'arbre de
travail (`PATCH_REPRODUCES_TREE`).

### P3 — image SANS variable : sortie identique octet pour octet

`manifest-pamf.json` = `libdmuxpamf` seul (21 imports de fonction, **0** variable).
Avant = Python de `refv` (non patché), après = Python de `tree` (patché) :

```
$ diff -r pamf-before/python pamf-after/python
BYTE_IDENTICAL_ALL_FILES
$ md5sum pamf-before/python/ppu/table.cpp pamf-after/python/ppu/table.cpp
7e0ad625b00484ec48bcb752c0eaa448  pamf-before/python/ppu/table.cpp
7e0ad625b00484ec48bcb752c0eaa448  pamf-after/python/ppu/table.cpp
$ grep -c import_var pamf-after/python/ppu/table.cpp
0
```

### P4 — manifest large : 5 modules sans variable + `libdmux`

`manifest-wide.json` : libfiber, libfs, libnet, libsre, libsysmodule, libvdec (0 variable
chacun) et `libdmux` (2 variables importées de `cellDmuxPamf`).

```
$ diff -r wide-before/python wide-after/python
5219a5220,5231
> const ImportVarRef import_var_refs[] = {
>     {1, 0x101025d8, 0},
>     {1, 0x101025dc, 0},
> };
> const uint32_t import_var_ref_count = 2;
>
> const ImportVarEntry import_vars[] = {
>     {"cellDmuxPamf", 0x28B2B7B2u, "g_cell_dmux_core_ops_pamf", 6, 0, 1},
>     {"cellDmuxPamf", 0x9728A0E9u, "g_cell_dmux_core_ops_raw_es", 6, 1, 1},
> };
> const uint32_t import_var_count = 2;
```

C'est **tout** le delta : les 19 autres fichiers (les 6 `*.cpp` de corps, `funcs.h`,
`layout.txt`, les 6 seeds) sont identiques (md5 comparés un par un).

### P5 — tables identiques entre les deux lifteurs

```
$ diff <(sed -n '/const ImportVarRef import_var_refs/,/import_var_count/p' parity-tree/python/ppu/table.cpp) \
       <(sed -n '/const ImportVarRef import_var_refs/,/import_var_count/p' parity-tree/rust/ppu/table.cpp)
IMPORT_VAR_BLOCKS_IDENTICAL
$ md5sum py_vars.txt rs_vars.txt
8c86984eae51ec4936cff8340787a9bb  py_vars.txt
8c86984eae51ec4936cff8340787a9bb  rs_vars.txt
```

### P6 — `table.cpp` complet : identique au Rust à un écart près, **antérieur au patch**

```
$ diff wide-after/python/ppu/table.cpp wide-after/rust/ppu/table.cpp
2151,2154d2150
< const uint32_t inline_hook_sites[] = {
< };
< const uint32_t inline_hook_site_count = 0;
```

Ce bloc est émis par le Python **et pas par le Rust à ce commit** ; il est présent aussi dans
la mesure « avant » (`parity-refv`), donc ce n'est pas un effet du patch. Une fois ce bloc
retiré, les deux `table.cpp` sont égaux :

```
wide: py==rs once inline_hook_sites removed: True
```

### P7 — le `table.cpp` généré compile

```
$ g++ -std=c++17 -fsyntax-only -I tree/runtime/include -I parity-tree/python/ppu parity-tree/python/ppu/table.cpp
PY_TABLE_COMPILES
$ g++ -std=c++17 -fsyntax-only -I tree/runtime/include -I parity-tree/rust/ppu parity-tree/rust/ppu/table.cpp
RS_TABLE_COMPILES
```

## 5. Le script de parité

`recomp/diff_parity.sh` n'existe pas. L'équivalent est **`recomp/lift-rs/check-parity.sh`** :

```
sh recomp/lift-rs/check-parity.sh <images.json> <nid_db.json> <work_dir>
```

Il lifte le même manifest avec les deux outils dans deux arbres et compare tous les md5.
Utilisé ici avec `/tmp/opencode/dmux2/images.json` et `ref/nid_db.json`. À ce commit il sort
**1** à cause de `inline_hook_sites` (Rust ne l'émet pas), avant comme après mon patch — voir P6.

## 6. Limites et écarts qui ne sont pas de ce patch

- `inline_hook_sites` (P6) : trou côté Rust, pas côté Python. Tant qu'il existe,
  `check-parity.sh` ne peut pas être vert ; la preuve de parité de ce patch est donc
  l'égalité des blocs (P5) et l'égalité après retrait du bloc (P6), pas un exit 0 du script.
- Python ne peuple `self.exports` que dans la branche **sans** section headers
  (`analysis.py:118-147`) ; le Rust le fait pour tout PRX. Les deux fichiers comparés ici
  n'ont pas de shdrs, donc la mesure est valide, mais la parité des exports sur un PRX à
  shdrs reste un écart antérieur, hors périmètre.
- Le chemin d'erreur d'un PRX malformé diffère : Rust `eprintln` + `break` sur un en-tête
  court (`elf.rs:230-235`, `size == 0`), Python lève sur `b[0]` d'un `None`. Antérieur.
- Aucun titre complet (mc / rdr / gta) n'a été lifté : la preuve porte sur six modules
  firmware réels et sur `libdmux` (le seul importateur de variable disponible sur la
  machine). Le coût d'un lift complet et l'absence de gain de preuve ne le justifiaient pas.

## 7. Artefacts

```
/tmp/opencode/work/pypar/pypar.patch            le patch complet (3 fichiers), base e2409868
/tmp/opencode/work/pypar/pypar-inventory.patch  ce qui reste à appliquer sur 1edc9176 (1 fichier)
/tmp/opencode/work/pypar/refv/                  copie de hle-conformite e2409868 (référence)
/tmp/opencode/work/pypar/refv2/                 copie de hle-conformite 1edc9176
/tmp/opencode/work/pypar/tree/                  refv + patch (Python patché)
/tmp/opencode/work/pypar/manifest-pamf.json     image sans variable
/tmp/opencode/work/pypar/manifest-wide.json     6 images, dont libdmux
/tmp/opencode/work/pypar/{pamf,wide}-{before,after}/   sorties des deux lifters
/tmp/opencode/work/pypar/parity-{refv,tree}/    exécutions complètes de check-parity.sh
/tmp/opencode/work/pypar/{py,rs}_vars.txt       blocs d'imports de variable comparés
```

## 8. État de l'arbre cible (relevé, pas hypothèse)

Relevé à 20:49:32 :

```
$ git -C .../hle-conformite log -1 --format=%H
1edc9176ff48d497a480a0711a72a4725ab5c046
$ git -C .../hle-conformite status --short
 M tools/inventory.py
$ diff -q refv2/recomp/ppu/codegen.py   tree/recomp/ppu/codegen.py   # aucun écart
$ diff -q refv2/recomp/ppu/analysis.py  tree/recomp/ppu/analysis.py  # aucun écart
$ git show HEAD:recomp/ppu/codegen.py | grep -c var_imports
7
$ git show HEAD:tools/inventory.py  | grep -c vstubs
0
```

Autrement dit : `analysis.py` et `codegen.py` de ce patch sont **déjà dans HEAD**, identiques
à l'octet ; `tools/inventory.py` — la moitié qui lit réellement `vstubs` et produit `refs` —
n'est présent que dans le working tree. C'est un état cassé pour tout lift d'une image qui
importe une variable :

```
$ python3 -c "sys.path=... refv/tools (inventory avant) + tree/recomp/ppu (analysis après); Image('.../libdmux.elf')"
KeyError: 'refs'
```

attendu à `analysis.py:99`. **Un `git checkout -- tools/inventory.py` ou un `git clean` dans
ce worktree rend le lifter Python inopérant sur `libdmux`** (et sur toute image à variable),
sans aucun message : la KeyError sort d'un fichier qui, lui, est à jour.

Deux conséquences pour le merge :

1. `git apply --check pypar.patch` était vert contre `e2409868` (P2), il ne l'est plus contre
   `1edc9176` : les deux fichiers Python sont déjà appliqués, seul `tools/inventory.py` reste.
   C'est exactement `pypar-inventory.patch` (md5 `d180071e21b1bfb3cb012c5f154ad4f9`),
   vérifié contre l'index de HEAD :

   ```
   $ git -C .../hle-conformite apply --cached --check -v pypar-inventory.patch
   Checking patch tools/inventory.py...
   ```

2. Le lifter tel qu'il est dans le worktree **à cet instant** produit bien les tables — vérifié
   en lançant son propre `codegen.py` sur `libdmux`, sortie dans `wtcheck/` :

   ```
   variable imports 2 refs 2
   const ImportVarRef import_var_refs[] = {
       {1, 0x101025d8, 0},
       {1, 0x101025dc, 0},
   };
   ...
   const ImportVarEntry import_vars[] = {
       {"cellDmuxPamf", 0x28B2B7B2u, "g_cell_dmux_core_ops_pamf", 0, 0, 1},
       {"cellDmuxPamf", 0x9728A0E9u, "g_cell_dmux_core_ops_raw_es", 0, 1, 1},
   };
   ```

   (index d'image 0 dans ce manifest à une seule image ; 6 dans `manifest-wide.json`.)

