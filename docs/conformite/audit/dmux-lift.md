# `libdmux` + `libdmuxpamf` liftés — le premier port qui importe une variable

Port : `/root/Dev/ps3/ports/ps3-port-lego-avengers` (modifié : `port.json`, entrée
`docs/JOURNAL.md` ; `lift/` et `Game/` sont git-ignorés).
Runtime / lifter : `hle-conformite` au tip `e831c9aa`, c'est-à-dire
`5f4d6e01` `runtime: un import de variable rend son ADRESSE…` et
`68135a79` `lifter: les deux tables d'imports de variable…` — **lecture seule, rien
n'y a été modifié ni commité**.
Machine : load average `22.07 18.25 13.63` au moment des mesures. Toutes les preuves
ci-dessous sont **structurelles** (comparaisons d'octets et de lignes), donc
insensibles à la charge ; aucun chiffre de temps n'est avancé.

---

## 0. Verdict

| question | réponse mesurée |
|---|---|
| les deux modules se lifent-ils ? | oui : `libdmux` 32 fonctions / 25 exports, `libdmuxpamf` 59 fonctions / 6 exports, `unimplemented: []` |
| les tables d'import de variable sont-elles dans `table.cpp` ? | oui : `import_vars[]` (2) et `import_var_refs[]` (2) |
| les 13 NID `cellDmux` de `libsail` sont-ils couverts ? | **13/13**, chaque NID a sa ligne d'export dans `libdmux` (image 19) |
| le diff de `table.cpp` est-il purement additif ? | oui, sauf **37 lignes d'export qui gagnent `, 1`** (le champ `kind`) — aucun déplacement, aucune suppression |
| imports morts de `libsail` | **21 → 8** (les 8 restants sont tous `cellAdec`) |
| le port compile-t-il ? | `table.cpp` et les deux nouveaux morceaux passent `g++ -std=c++20 -fsyntax-only` contre les en-têtes du nouveau runtime ; **aucun build complet n'a été lancé** (voir §6) |

---

## 1. Ce que le lifter reçoit

`port.json` gagne deux entrées **à la fin** de `files.firmware` — l'ordre est la
propriété qui garantit que les index d'image des 19 entrées existantes ne bougent pas :

```
   "libsail_avi",
+  "libdmux",
+  "libdmuxpamf"
```

| fichier | provenance | taille | base au lift |
|---|---|---|---|
| `Game/fw/libdmux.elf` | `fw/4.91/libdmux.prx`, déjà un ELF clair (pas un SELF) | 13 000 o | 0 → `0x44000000` |
| `Game/fw/libdmuxpamf.elf` | `donnees/devflash-out/.../libdmuxpamf.sprx` via `tools/unself.py` | 54 152 o (SELF type 4, rev 0x1c) | 0 → `0x45000000` |

```sh
python3 tools/unself.py \
  /root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external/libdmuxpamf.sprx \
  Game/fw/libdmuxpamf.elf
cp /root/Dev/ps3/moteur/ps3base2/fw/4.91/libdmux.prx Game/fw/libdmux.elf
```

Les deux modules sont à la base 0, donc `lift.sh` les reloge au-delà du titre
(`layout_for.py` les ajoute après les 10 modules de `lle_modules.txt` et les 10 du
port) ; `lift/images.json` nomme ensuite `lift/reloc/libdmux.elf` et
`lift/reloc/libdmuxpamf.elf`, c'est-à-dire les fichiers que le runtime chargera.

---

## 2. Le lift

```sh
cd /root/Dev/ps3/ports/ps3-port-lego-avengers
PS3_MACHINE_WAIT=1800 /root/Dev/ps3/moteur/ps3base2/tools/machine_lock.sh run \
  "lego lift with libdmux+libdmuxpamf" -- \
  sh -c 'PATH=$HOME/.cargo/bin:$PATH \
  PS3BASE=/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite sh tools/lift.sh'
```

```
lift: 21 image(s): … libsail_avi, libdmux, libdmuxpamf
lift:   libdmux          base 0x44000000 toc 0x4400a6e0
lift:   libdmuxpamf      base 0x45000000 toc 0x45013b20
lift: published 427 changed file(s), 28 unchanged, 3 removed
```

Compteurs de `lift/ppu/table.cpp` (sha256 `3119f7c6…fab022`, 147 532 lignes) :

| | avant | après | delta |
|---|---|---|---|
| `image_count` | 19 | 21 | +2 |
| `function_count` | 72 612 | 72 703 | **+91** = 32 (`libdmux`) + 59 (`libdmuxpamf`) |
| `import_count` | 878 | 899 | **+21** = les 18 `cellSpurs` + 3 `sysPrxForUser` de `libdmuxpamf` |
| `export_count` | 1 457 | 1 488 | **+31** = 25 (`libdmux`) + 6 (`libdmuxpamf`) |
| `import_var_count` | absent | **2** | les deux tables de `cellDmuxPamf` |
| `import_var_ref_count` | absent | **2** | |

Les deux imports de `libdmux` sont **exactement** ceux de la fiche de faisabilité
(`data-import-lifter.md` §2.2), et `libdmux` n'importe aucune fonction :

```
cellDmuxPamf  g_cell_dmux_core_ops_pamf    28B2B7B2  variable
cellDmuxPamf  g_cell_dmux_core_ops_raw_es  9728A0E9  variable
```

---

## 3. Les tables de variables, telles qu'émises

`lift/ppu/table.cpp:147520-147530`, **après** `export_count` (le lifter n'émet rien
quand une image n'importe aucune variable : les 3 autres ports gardent donc un
`table.cpp` identique à l'octet) :

```cpp
const ImportVarRef import_var_refs[] = {
    {1, 0x440025d8, 0},
    {1, 0x440025dc, 0},
};
const uint32_t import_var_ref_count = 2;

const ImportVarEntry import_vars[] = {
    {"cellDmuxPamf", 0x28B2B7B2u, "g_cell_dmux_core_ops_pamf", 19, 0, 1},
    {"cellDmuxPamf", 0x9728A0E9u, "g_cell_dmux_core_ops_raw_es", 19, 1, 1},
};
const uint32_t import_var_count = 2;
```

`type = 1` est la sémantique `ppu_patch_refs` (écriture de 32 bits de `&var + addend`) ;
`19` est l'image **importatrice** (`libdmux`), et le fournisseur est trouvé par
`(module, VNID)` dans `exports[]`, pas par l'index :

```cpp
{"cellDmuxPamf", 0x28B2B7B2u, "g_cell_dmux_core_ops_pamf", 20, 0x4500b8d8, 1},
{"cellDmuxPamf", 0x9728A0E9u, "g_cell_dmux_core_ops_raw_es", 20, 0x4500b910, 1},
```

`kind = 1` (`kExportVariable`) est ce que `ppu::link_variable_imports()` exige
(`runtime/src/ppu_runtime.cpp:319-328`) : un NID qui matche une export de type
*fonction* est refusé par son nom plutôt qu'écrit.

### 3.1 La chaîne, mesurée dans les ELF relogés

| adresse | contenu | sens |
|---|---|---|
| `0x440025d8` (dans `libdmux`, segment `0x600006` RW, filesz `0x134` ≠ memsz `0x140`) | `0x00000000` | slot de ref, **non patché** — ce que le runtime doit écrire |
| `0x440025dc` | `0x00000004` | second slot, l'addend du placeholder |
| `0x4500b8d8` (`libdmuxpamf`) | `4500ba20 4500ba18 4500ba10 …` | la table `ops_pamf`, 14 OPD, déjà complète après relocation |
| `0x4500b910` | `4500ba20 …` | la table `raw_es` |

Autrement dit : **sans le patch, `libdmux` lit `0` et déréférence l'adresse 0** (c'est
le scénario « 0 flips » décrit dans `AGENTS.md` pour `libnet`). Avec, le mot vaut
`0x4500b8d8`, le code invité en déréférence le membre 0 (`0x4500ba20`, un OPD valide) et
`call_indirect` atterrit dans le texte de `libdmuxpamf`. Le segment est inscriptible et
`filesz != memsz`, donc `mark_immutable` ne s'y applique pas : `pgw::write` est permis.

---

## 4. Preuves demandées

### 4.1 Les 13 NID `cellDmux` de `libsail` — 13/13

`libsail` (image 12) importe 13 fonctions de `cellDmux` ; `libdmux` (image 19) les
exporte toutes, `kind = 0`, dans son texte `0x44002…` :

| NID | nom | `exports[]` de `libdmux` |
|---|---|---|
| 8C692521 | cellDmuxClose | 0x440026d8 |
| 05371C8D | cellDmuxDisableEs | 0x44002690 |
| 7B56DC3F | cellDmuxEnableEs | 0x440026b8 |
| EBB3B2BD | cellDmuxFlushEs | 0x440026b0 |
| 42C716B5 | cellDmuxGetAu | 0x44002670 |
| E075FABC | cellDmuxOpenExt | 0x44002630 |
| 2750C5E0 | cellDmuxPeekAu | 0x44002668 |
| A2D4189B | cellDmuxQueryAttr | 0x44002600 |
| 02170D1A | cellDmuxQueryEsAttr | 0x44002610 |
| 24EA6474 | cellDmuxReleaseAu | 0x440026a8 |
| 21D424F0 | cellDmuxResetEs | 0x440026a0 |
| 5D345DE9 | cellDmuxResetStream | 0x440026d0 |
| 04E7499F | cellDmuxSetStream | 0x440026c0 |

Les `0x4400 26xx` sont des **descripteurs** (OPD) dans le `.data` du module, pas du
code : le gate lit leur premier mot et le trouve dans le texte. C'est ce que mesurent
`miss = rowmiss = badopd = badtoc = 0` pour `libdmux` ci-dessous.

### 4.2 Le gate de couverture, avant / après

`check_export_coverage.py lift/ppu/table.cpp --root . --imports` :

| module | avant | après |
|---|---|---|
| `libdmux` | — | 23 exports, 23 liftés, `0 0 0 0 0` |
| `libdmuxpamf` | — | 2 exports, 2 liftés, `0 0 0 0 0` |
| **`libsail`** | **impmiss 21** | **impmiss 8** |
| `libvdec` | impmiss 91 | impmiss 91 (inchangé, `libavcdec`/`libdivx*` non liftés) |
| `libsre` / `libgcm_sys` / `libspurs_jq` | 2 / 1 / 2 | 2 / 1 / 2 (inchangés, `cellFiber` et consorts) |

Les « 2 exports » de `libdmuxpamf` sont ses `module_start`/`module_stop` : le gate ne
juge que `range(num_func)`, et `cellDmuxPamf` fournit **0 fonction** — ses deux
variables ne sont donc pas jugées par lui (le gate est correct mais muet sur elles, cf.
`data-import-lifter.md` §1).

Les 8 imports morts restants de `libsail` sont **tous `cellAdec`** :
`1529E506, 487B613E, 7E4A4A49, 847D2380, 97FF2AF1, BD75F78B, DF982D2C, E2EA549B`.
Le code de sortie du gate reste 1, pour les 5 mêmes modules qu'avant (2+1+91+2+8 = 104
imports morts contre 117 avant) — la part `libdmux`/`cellDmux` a disparu.

`libdmuxpamf` n'a **aucun** import mort : ses 21 imports sont servis par `libsre`
(`cellSpurs` ×18) et `liblv2` (`sysPrxForUser` ×3), déjà dans la table.

### 4.3 Le diff de `table.cpp` : insertions seules

`before/table.cpp` sauvegardé avant le lift, comparaison par `difflib` sur chaque
tableau, appariement exact ligne à ligne :

| tableau | avant | après | opérations |
|---|---|---|---|
| `images[]` | 19 | 21 | `insert 0 +2` |
| `functions[]` | 72 612 | 72 703 | `insert 0 +91` |
| `function_spans[]` | 72 231 | 72 322 | `insert 0 +91` |
| `imports[]` | 878 | 899 | `insert 0 +21` |
| `exports[]` (champ `kind` retiré) | 1 457 | 1 488 | `insert 0 +31` |

**Zéro `replace`, zéro `delete`, zéro déplacement** : les 1 457 lignes d'export
d'origine se retrouvent dans le même ordre, aux mêmes index. Les lignes ajoutées sont
les deux modules et leurs dépendances (`imports[]` gagne les 21 imports de
`libdmuxpamf` en queue, ce qui ne change aucun `import_base + idx`).

**La seule chose non additive, et il faut la nommer :** 37 des 1 457 lignes d'export
préexistantes gagnent le champ `kind`, `, 1}`, et rien d'autre (37 sur 37 vérifiées
comme `after == before[:-2] + ", 1},"`, zéro autre différence) :

```
-    {"", 0xD7F43016u, "", 1, 0x6001271c},
+    {"", 0xD7F43016u, "", 1, 0x6001271c, 1},
```

Ce sont les exports **données** que le lifter Python écrivait sans le champ :
18 × `module_start` (`D7F43016`), 17 × `module_stop` (`6D0F6CAE`) — les images d'avant
ne les déclarent pas toutes — plus `libvdec`/`_cell_vdec_prx_ver`
(`085A7ECB`) et `sysPrxForUser`/`sys_prx_version` (`7DF066CF`). Dans la chaîne
`libent` ils sont **après** `num_func`, donc des variables, et le lifter Rust le dit
maintenant. La table du port ayant été produite par le lifter Python (qui n'écrit pas
ce champ), c'est un rattrapage, pas une régression : vérifié qu'aucun de ces NID
n'apparaît dans `imports[]` (0 occurrence sur les 899 lignes), donc aucun `resolve()`
ne peut les prendre pour une fonction et changer de comportement.

### 4.4 Compilation de ce qui est nouveau

```
g++ -std=c++20 -fsyntax-only -I<runtime>/runtime/include -I<runtime>/runtime/src -Ilift/ppu \
    lift/ppu/table.cpp lift/ppu/libdmux_000.cpp lift/ppu/libdmuxpamf_000.cpp
```
→ 0 erreur, 0 avertissement. `check_no_dup_symbols.sh` : `no known duplicate definitions`.

---

## 5. Ce qui a changé dans le port

```
 M port.json          # + "libdmux", "libdmuxpamf" en queue de files.firmware
 M docs/JOURNAL.md    # une ligne
```
`Game/fw/libdmux.elf`, `Game/fw/libdmuxpamf.elf` et tout `lift/` sont git-ignorés : rien
de dérivé n'entre dans un commit.

---

## 6. Dettes et pièges, nommés

1. **`PS3BASE` doit être le worktree `hle-conformite`, pas `/root/Dev/ps3/moteur/ps3base2`.**
   Le checkout principal est sur `discovery-split-interior`, qui ne contient **ni** les
   tables du lifter, **ni** `ImportVarRef` dans `image.h` : `table.cpp` n'y compilerait
   pas. Utilisé ici : `.agents/worktrees/hle-conformite`. Le jour où
   `hle-conformite` atterrit sur `main`, cette contrainte disparaît.
2. **`ref/nid_db.json` manque dans le worktree** (`/ref/` est git-ignoré et un worktree
   ne l'hérite pas) ; le lift a échoué une première fois avec
   `ppu-codegen: …/ref/nid_db.json: No such file or directory`. Copié depuis le
   checkout principal (fichier de données, ignoré par git) — c'est une dépendance à
   connaître pour tout worktree qui lifte.
3. **Le lift est re-découpé en morceaux.** Le lifter Rust plafonne chaque `.cpp` à
   `LIFT_RS_MAX_FILE_KB` = 1 024 Ko par défaut, là où le lifter Python découpait par
   tranches d'adresse : le titre passe de **256 à 387** fichiers, tous les morceaux
   changent de nom, donc **un build complet est nécessaire** (~435 Mo de C++).
   Vérifié que le re-découpage ne change aucun corps : l'union triée des lignes de tous
   les `.cpp` générés avant/après est identique **à l'exception des 37 lignes `kind`
   ci-dessus** (mesure faite sur un lift témoin du manifeste d'avant, mêmes 72 612
   fonctions). `LIFT_RS_MAX_FILE_KB=0` rétablirait exactement le découpage Python.
4. **`tools/check_lle_exports.py` (dépôt runtime) rate maintenant les exports de
   variable** : sa regex `\{"…", 0x…u, "…", \d+, 0x…\}` exige la fermeture juste après
   l'`opd`, donc une ligne avec `, 1` n'est pas vue. Mesure :
   `cellDmuxPamf 2 exports: 0 ok, 2 missing` — **faux échec** ; les deux lignes sont
   dans `exports[]` (§3). Le gate de `cmake` (`check_export_coverage.py`) n'a pas ce
   défaut (il ne parcourt que `range(num_func)` et ignore les variables, ce qui est
   correct mais muet). À corriger côté runtime, pas ici.
5. **Aucun build complet ni run de jeu.** `work/build` n'existe pas : un build serait
   un build à froid de ~435 Mo de C++ sur une machine à charge 22, pour un titre qui,
   d'après les fiches précédentes, n'appelle encore ni `cellSail` ni `cellDmux` sur les
   manches d'intro. La preuve s'arrête donc à : tables correctes, chaîne de pointeurs
   mesurée dans les ELF, code généré qui compile.
6. **`libdmuxpamf` ne décode rien en PPU** : il lance le dépaquetage en tâches SPURS
   (programme SPU de 31 140 o) avec 18 imports `cellSpurs`. « `libdmux` se lie » n'est
   pas « la vidéo marche » — la preuve de bout en bout demandera un appel réel du titre.

---

## 7. Défauts de document à corriger ailleurs

| où | disait | mesuré ici |
|---|---|---|
| `libsail-transitif.md` §4.1 | « 21 imports morts, `cellDmux` 13 + `cellAdec` 8 » | exact, et c'est **8** après ce lift |
| `libsail-transitif.md` §4.1 | le gate refuserait `libdmuxpamf` | il passe (les variables ne sont pas parcourues) — déjà corrigé dans `data-import-lifter.md` §1 |
| `docs/GETTING-FILES.md` | « les 8 modules » que `lift.sh` exige | `port.json` en liste 20 depuis ce lift (libsail, libhttp, libpamf, … étaient déjà au-delà du texte) |

---

## 8. Repro

```sh
PORT=/root/Dev/ps3/ports/ps3-port-lego-avengers
RT=/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite

# 1. les deux entrées, le déchiffrement et les copies
python3 -c "import json;print(json.load(open('$PORT/port.json'))['files']['firmware'][-2:])"
python3 $RT/tools/unself.py \
  /root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external/libdmuxpamf.sprx \
  $PORT/Game/fw/libdmuxpamf.elf                       # type 4 rev 0x1c, 54152 o
cp /root/Dev/ps3/moteur/ps3base2/fw/4.91/libdmux.prx $PORT/Game/fw/libdmux.elf

# 2. le lifter Rust du worktree (cargo n'est pas dans le PATH)
PATH=$HOME/.cargo/bin:$PATH cargo build --release \
  --manifest-path $RT/recomp/lift-rs/Cargo.toml

# 3. le lift, sous le verrou machine
cd $PORT && PS3_MACHINE_WAIT=1800 /root/Dev/ps3/moteur/ps3base2/tools/machine_lock.sh run \
  "lego lift with libdmux+libdmuxpamf" -- \
  sh -c "PATH=\$HOME/.cargo/bin:\$PATH PS3BASE=$RT sh tools/lift.sh"

# 4. les tables et les compteurs
grep -n "import_var" lift/ppu/table.cpp
grep -n "^const uint32_t .*_count" lift/ppu/table.cpp

# 5. la couverture et la preuve d'insertion seule
python3 $RT/tools/check_export_coverage.py lift/ppu/table.cpp --root . --imports | grep libsail
diff /tmp/opencode/dmux-lift/before/table.cpp lift/ppu/table.cpp | head
cat /tmp/opencode/dmux-lift/gate-before.txt /tmp/opencode/dmux-lift/gate-after.txt
```

Artefacts hors dépôt, conservés : `/tmp/opencode/dmux-lift/` (`before/` le
`table.cpp` d'avant, `table.diff`, `gate-before.txt`, `gate-after.txt`,
`parity-root/` le lift témoin du manifeste d'avant pour la comparaison d'union) ; le
`libdmuxpamf.elf` déchiffré est aussi dans `/tmp/opencode/dmux/`.
