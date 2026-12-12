# Progress

Proof is a command and its output. A milestone without one is not done.

## Phase 0 -- the fork

### 0.1 Skeleton -- GREEN

**Criterion:** configuring without the game-derived inputs stops at once and
names the missing step.

```
$ cmake -S . -B build -G Ninja
CMake Error: No generated PPU code in .../out/ppu.
  python3 tools/setup.py --steps ppu --elf <decrypted title.elf>
```

Without the guard a GLOB over an empty directory produced a library with no
sources and a link error hundreds of lines later.

### 0.2 The game profile -- GREEN

**Criterion:** the runtime contains no title identity.

```
$ grep -rn 'BCES01741' runtime/ | wc -l
0
$ grep -cE 'BCES01741|"gowa"|GOWA\.SELF|God of War' runtime/src/main.cpp
0
```

Four leaks were silent ones: the VFS resolved the disc and update folders by a
literal title id, the launcher defaulted to that same path, the presenter named
its window after the game, and the cellSysutil cache path carried the id as a
fallback label. Each made every other disc fail quietly rather than loudly.

### 0.3 The empty profile boots a foreign title -- GREEN

**Criterion:** a title with no profile starts, runs and presents frames.

```
$ GOWA_HEADLESS=1 ./build/ps3base
I main: game profile: '(none)' -- generic runtime only
I loader: loaded mc (bin/mc/mc.elf) text 0x00010200 toc 0x00bd7998 entry 0x00bbe520
I spu: group_create 'MinecraftCellSpursKernelGroup' num 5
I ppu: _sys_ppu_thread_create 'MinecraftSpursHdlr1' entry 0x012313a4
I rsx: context at 0x40100000
I rsx: flip 841 (buffer 0)
```

841 flips, 4 PPU threads, 12 SPURS registrations, **0 crashes**, no stubs.

The earlier attempt at this measurement needed 46 no-op stubs and still
faulted, because two things install the God of War layer and only one was
gated: `hooks::init()` at startup and `install_builtin()` lazily from the first
SPU thread. Both now ask the profile.

**What the flips are:** `draw 0.0%`, `clear 0.0%`, `methods 0.0% (2k/s)`.
The game runs its loop and presents, but submits no geometry. That is the
next question, and it is the RSX front end, not the profile seam.

### 0.4 The GoWA profile still works -- GREEN

**Criterion:** the title that owns the special layer still selects it, and an
unknown name selects nothing.

```
$ ./profile_test
profiles: 1
find(gowa): yes
find(nope): no
first: 'gowa'
```

The check found a real defect: `namespace spu { void install_gowa_natives(); }`
sat inside the anonymous namespace that wraps the profile class, so it declared
a **different** `spu::` and the definition in `hle_builtin.cpp` was never
reached. Every build would have linked a profile whose SPU natives silently did
nothing. Declared at file scope, it resolves.

## Phase 1 -- what the old tree kept

### 1.1 The LV2 table, with ENOSYS -- GREEN

**Criterion:** every number the specification dispatches is accounted for, and
an unimplemented one refuses rather than succeeding.

```
$ ./lv2_enosys
lv2: 451 listed, 180 implemented (39.9%), 3 checks

$ python3 tools/lv2/gen_syscall_table.py
gen_syscall_table: 451 syscalls listed, 180 implemented (39.9%)
  process        5/17    29.4%
  ppu_thread    18/32    56.2%
  event_queue   10/10   100.0%
  filesystem     1/9     11.1%
  modules        0/43     0.0%
```

**The dispatch was returning a fabricated success.** In `ppu_runtime.cpp` an
unimplemented syscall logged a warning and then set `r3 = 0` -- `CELL_OK` from
something that did not run. Every caller believed its object had been created.
It now returns `0x8001003F` with the specification name of the number in the
log, which is what makes the gap actionable.

**Coverage is measured, not claimed.** The generator reads the LV2
specification for the numbers and names, then scans this tree's own
`LV2_SYSCALL(n, ...)` registrations to decide what is implemented. The first
run reported 0/451 because it was looking for a definition named after the
syscall and for `.c` files; this tree registers by number and its sources are
`.cpp`. Both fixed, and the numbers above are the real state.

### 1.2 The PS3 memory map, tested -- GREEN

**Criterion:** the map's guarantees about the PS3 address space are checked,
not assumed.

```
$ ./memory_map
memory: 22 checks passed (0 failed)
```

Covers what fails silently: two allocations must not alias, an allocation
honours its alignment, a store lands inside its own range and not in the
neighbour's, the big-endian accessors round-trip (a byte-swapped load still
looks plausible and is wrong), a range spanning an unmapped page is refused,
freeing an unknown address is refused, and immutability is per-range.

The test caught its own bad assumption first: it asserted that a range twice
an allocation's size is unmapped, but the allocator legitimately places the
next allocation there. The check now uses an address far from anything,
because a test that encodes a layout it does not control is a test that will
lie later.


## World creation: the wall at "Finalizing..." (rounds 18-85)

The crash that blocked world creation is **fixed**: `sys_vm_get_statistics` wrote
64 bytes into a 48-byte structure and clobbered the caller's saved registers.
Eight further defects were found and fixed on the same path:

| commit | defect |
|---|---|
| `0663ea9` | `sys_vm_memory_map` (300) missing -> null pool pointer -> crash |
| `d5f3ea5` | `sys_vm_get_statistics` 64 bytes instead of 48 |
| `611b678` | `sys_vm_return_memory` OK instead of `CELL_EBUSY` |
| `e9d4a54` | `sys_vm_append_memory` accepted 4 GiB behind a 64 MiB mapping |
| `28af660` | `pmem_total`/`pmem_used` are u32, not u64 |
| `f23af51` | `cellRtc` entirely absent (four functions) |
| `4857bd2` | `cellAudioOutSetCopyControl` missing |
| `ae01b76` | `pmem_total` reported vsize, so the title computed a bogus append |

The title now creates its world (`sys_vm_memory_map -> 0x100c0000`), the server
thread runs and exits cleanly, and no run of any length crashes.

**What remains**: the screen stays on "Finalizing..." with the bar full, and no
workload generating terrain ever reaches the SPUs. Measured, in order:

- the progress bar reaches 10140 green pixels and does not change over 15 samples;
- `cellSpurs` is fully initialised (60 calls, every one returning 0) and
  `cellSpursEventFlagSet` alone runs ~19922 times per run;
- SPUs are not dead: `spuIdling` cycles through `0x1f 0x0f 0x1e 0x17 0x1b 0x1d`,
  so at least one SPU is busy in about 31 % of samples, and the kernels execute
  tens of millions of instructions;
- the thread `(4J) Chunk update` waits on LV2 event flag `0x98046c00` for bits
  `0x3` while the single set on that flag carries `0x2`; bit 0 is never set by
  anything we execute, and `flag_match` matches RPCS3 exactly;
- no `UserAutoSave`, no world directory, no world textures and no chunk geometry
  are ever requested.

### A trap worth remembering

Three conclusions in this stretch were wrong **because the log was capped**:
`sys_fs_read` looked like a hang, `cellSpursEventFlagSet` looked like it was
never called, and the SPURS loop looked like it stopped at t=1.3 s. Each cap
(`n < 60`, `n < 30`) truncated the very evidence that contradicted the guess.
Sample a counter in time, and never read "the log ends here" as "the title
stopped".

## Portage d'un second titre -- GTA San Andreas (BLES02219)

Le runtime est générique depuis la phase 0 ; ce qui suit est la mise en service
d'un **second** disque à côté de Minecraft, et les défauts d'outillage que cela a
révélés. Recon complète : `docs/recon/gta-sa.md`.

### G-1 -- Le disque se déchiffre et se lifte, isolé de Minecraft -- GREEN

**Critère :** un second titre produit ses propres sources PPU sans toucher à
`out/` (donc sans recompiler ni casser le premier).

Les clés se **dérivent** de `refs/rpcs3` (elles n'existent nulle part sur le
disque en tant que fichier) :

```
$ python3 tools/extract_keys.py refs/rpcs3/rpcs3/Crypto/key_vault.cpp keys/self_keys.json
89 keys ['APP', 'ISO', 'LDR', 'LV0', 'LV1', 'LV2', 'NPDRM', 'UNK7']
```

```
$ python3 tools/setup.py --steps ppu --images recomp/images-gta.json \
    --elf bin/gta/EBOOT.elf --out-root out-gta --gen-root out-gta/gen --allow-unknown
[setup] ELF bin/gta/EBOOT.elf: unknown sha256 f8da31bd..., continuing
[setup] PPU recompilation into out-gta/ppu from recomp/images-gta.json
gta            functions  20082 files  71 imports  116 exports    0
total functions 22085 imports 361 exports 781
unimplemented: []
```

20 082 fonctions, 116 imports, **zéro import non implementé**, et `out/` intact.
La ligne d'image générée porte bien l'identité du titre :

```
{"gta", "bin/gta/EBOOT.elf", false, 0x10200, 0x6fccdc, 0x7855e8, 0x77b718},
```

**Deux défauts d'outillage corrigés pour y arriver**, tous deux invisibles tant
qu'un seul titre existait :

| Défaut | Symptôme mesuré | Correction |
|---|---|---|
| `tools/decrypt_all.py` ouvrait `EBOOT.BIN` dans **chaque** sous-dossier de `bin/` | ajouter `bin/gta/` faisait échouer le lot sur `bin/mc/EBOOT.BIN` inexistant, donc cassait Minecraft | sauter un dossier sans `EBOOT.BIN` au lieu d'abandonner |
| `tools/setup.py --elf` ne pilotait **que** les blocs SPU ; le PPU venait toujours de `recomp/images.json` | un lift « de GTA » produisait en réalité 20 682 fonctions **Minecraft**, avec `gta` seulement dans le message | nouveau `--images`, défaut inchangé |

Le second est le plus dangereux : la commande affichait `PPU recompilation into
out-gta/ppu`, sortait `exit=0` et `unimplemented: []` — mais `out-gta/ppu/table.cpp`
contenait `{"mc", "bin/mc/mc.elf", ...}`. Un lift réussi en apparence, sur le
mauvais ELF. C'est la règle « mesurer, pas supposer » appliquée à un outil :
lire la ligne d'image produite, pas le message de l'outil.

### G-2 -- Ce que le second titre change dans le bilan

Mesuré sur la table d'imports (détail dans la recon) :

| | Minecraft (BLES01976) | GTA SA (BLES02219) |
|---|---|---|
| imports | 345 | **116** |
| `cellSpurs*` | oui, 12 enregistrements | **aucun** |
| `cellGcmSys` | indirect | **25 imports directs** |
| `cellSync2` | non | **13 imports, module absent du dépôt** |

Le firmware lifté (`fw/4.91/reloc/`) couvre **52 des 116** imports : tout
`cellGcmSys`, `sys_fs` et `sysPrxForUser`. Les 64 restants sont du HLE à écrire,
`cellSync2` en tête (13), puis `cellSysutil` (19) et `cellGame` (11).

`cellSync2` n'existe **nulle part** dans `runtime/` : c'est le premier module
entièrement neuf que ce port demande.


### G-3 -- Le manifeste SPU et la table d'images sont propres a GOWA -- GREEN

**Critere :** un lift de GTA qui ne porte **aucune** adresse de GOWA.

Deux fichiers de `recomp/` sont, a la lecture, uniques au titre d'origine :

| Fichier | Mesure | Consequence |
|---|---|---|
| `recomp/images.json` | 1re entree `{"name":"mc", "elf":"../bin/mc/mc.elf"}` | tout lift "GTA" produisait le code de **Minecraft** (voir G-1) |
| `recomp/spu/block_manifest.txt` | 19 703 lignes, **17 181** nomment `gowa` | `block 04050 out of range in gowa` : les offsets pointent l'ELF de GOWA |

Le manifeste est le plus pernicieux : c'est une liste de blocs SPU avec leur
**offset dans l'ELF**, donc chaque ligne est un fait sur un fichier precis. Un
manifeste d'un titre lu contre un autre ELF ne produit pas une erreur de sens,
il produit soit un depassement (`out of range`), soit des blocs faux.

**Correction :** `recomp/images-gta.json` cree, et pour GTA un manifeste **vide**,
parce que la mesure dit que ce titre n'a pas de SPU a lifter :

```
$ python3 tools/setup.py --steps spu --images recomp/images-gta.json --elf bin/gta/EBOOT.elf ...
[setup] 0 SPU blocks extracted into out-gta/gen/blocks/run_manifest.bin
[setup] SPU AOT codegen into out-gta/spu
0 blocks, 0 instructions, 0 files, 0 regions covering 0 blocks
[setup] 0 native SPU sources in out-gta/gen/spu
```

Le pipeline accepte **0 bloc** et ecrit quand meme `spu_registry.cpp`, ce qui est
le comportement correct : `GOWA_SPU_GENERATED_DIR` exige ce fichier, pas des
blocs. Un titre sans SPU n'a rien a faire interpreter.

La table d'imports corrobore : **aucun `cellSpurs*`**, aucun import SPU. Le
titre est entierement PPU + RSX.

### G-4 -- L'arbre de build est isolable sans toucher a `out/` -- GREEN

**Critere :** compiler GTA ne recompile ni ne casse Minecraft.

Trois variables CMake suffisent, toutes deja en cache :

```bash
cmake -S . -B build-gta -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DPS3BASE_GENERATED_DIR=$PWD/out-gta/ppu \
  -DGOWA_SPU_GENERATED_DIR=$PWD/out-gta/spu \
  -DPS3BASE_SPU_NATIVE_GEN_DIR=$PWD/out-gta/gen/spu
```

La detection des dependances de `out-gta/ppu` se fait par `cmake` sur les
`#include` des sources generees, donc un `out-gta` propre donne un arbre propre.
`out/` (Minecraft) reste intact : verifie par `ls out/ppu/table.cpp` et par le
fait que `build/` n'a pas ete recompile.

Ce qui manque et qui n'est **pas** bloquant pour ce titre : `libavcodec` est
absent de la machine, donc `cellVdec` tombe en LLE. GTA n'importe pas
`cellVdec`, donc la question ne se pose pas ici.


## GTA San Andreas : le jeu tourne

**Etat mesure, capture a l'appui :** ecran-titre -> cinematique d'intro (CJ au
poste de police) -> **en jeu a Grove Street**, avec HUD complet : heure 07:05,
argent $350, barre de vie, radar en bas a gauche, un BMX devant le joueur.
11 a 26 fps selon la scene. Aucun forcage actif.

```
I  131.451837 rsx: flip 2821 (buffer 0) worst 154.9 ms, >50ms 60, >100ms 16
I  89.991625 gpu: window closed, exiting      <- ce n'etait pas un crash
```

### Ce qui a rendu cela possible, dans l'ordre

1. **Le `std r2` des stubs d'import** (commit `1e1c5f5`). Le lifter remplace le
   stub entier par un appel a `call_import`, donc le `std r2, 0x28(r1)` que le
   stub executait sur console doit etre refait par nous. Le chemin LLE le
   faisait, le HLE non. Apres correction : premiere image presentee, et le jeu
   sort de son ecran-titre.
2. **`cellSync2`** (`runtime/src/hle/cellSync2.cpp`), 13 imports, module absent
   du depot. Implemente avec de vrais `std::mutex`/`condition_variable` et un
   semaphore compteur par objet invite -- PAS des stubs `CELL_OK`, parce que
   D-002 interdit de dire a un titre que son mutex existe quand il n'existe pas.
   RPCS3 lui-meme est en `todo()` + `CELL_OK` sur ce module, donc il ne pouvait
   pas servir d'oracle de comportement ; seules ses signatures et ses tailles de
   structures ont ete reprises (`cellSync2.h`).

Apres ces deux corrections il ne reste que **3 imports non implementes**, tous
sur des chemins non bloquants a ce stade :
`cellSysutil::cellVideoOutGetNumberOfDevice`,
`cellGame::cellGameGetParamInt`, `cellAudio::cellAudioAddData`.

### Deux erreurs de methode, mesurees et corrigees

**1. Mon compteur de "nonblack" etait faux, et j'en ai conclu que le jeu ne
rendait rien.** Les PPM dumps sortaient a `nonblack 0/921600` alors que l'ecran
affichait un menu lisible a 53 fps. Le dump part du principe que le presentateur
est sur le GPU reel ; sous Xvfb avec `PS3BASE_DUMP_FRAMES` il ne l'est pas. La
lecon est celle deja ecrite dans `docs/RUN.md` (« une frame noire sous ce
variable veut dire pas de renderer, pas rien de dessine ») : j'ai lu un nombre
sans verifier ce qu'il mesurait. **Le seul juge qui vaut ici est une capture de
la fenetre.**

**2. J'ai lance chaque run avec `timeout N`, et cela a ferme la fenetre pendant
que l'operateur jouait.** La trace est explicite : `gpu: window closed, exiting`
a 74,99 s et 89,99 s, exactement les deux budgets. Un run qu'on veut mesurer se
borne en temps ; un run qu'on veut *regarder* ne se borne pas. Desormais :
`nohup setsid ... & disown`, sans `timeout`, et on tue par groupe de processus
avec `kill -9 -- -$PID` quand c'est fini.

### Ce qui reste

- 3 imports non implementes (voir ci-dessus), aucun fatal pour l'instant.
- Les textures de shaders ne sont pas sur le disque : le titre demande
  `Shaders/*.vert` et `*.pix` en ENOENT ; ils ne sont ni dans l'arbre du disque
  ni dans les deux `.obb` (les index listent 76 + 244 entrees, aucune n'est un
  shader). Le jeu tourne quand meme, donc ce chemin est soit inactif, soit
  reimplemente par le titre.
- Un artefact bleu triangulaire visible pres du BMX sur la capture : a
  instruire, probablement une cible de rendu ou un marqueur de mission.
- Vitesse : 11-26 fps selon la scene. Non mesure sur GPU reel hors Xvfb.


## Red Dead Redemption (BLES00680) -- deux murs sur le chemin

Tentative de port du troisieme titre. Etat mesure, pas conclu.

### R1 -- Le disque se dechiffre et se lifte -- GREEN

```
self_type 4  key_revision 0x1  ->  EBOOT.elf 21 886 336 octets
sha256 b893b33fe63ccc3bb372b127503060f5df36c898755df5444bacd1d1afd48f0c
rdr            functions  74415 files 172 imports  343 exports 0
total functions 76418 imports 588 exports 781
unimplemented: []
```

**74 415 fonctions PPU** : 3,6 fois GTA San Andreas, 3,6 fois Minecraft. 343 imports,
tous resolus dans `ref/nid_db.json`, aucun non implemente au lift.

Profil d'import different des deux titres precedents :

| Module | Imports | Note |
|---|---|---|
| `cellSpurs` | 41 | SPU lourd, comme Minecraft |
| `sceNp` | 39 | |
| `cellSysutil` | 34 | |
| `sys_net` | 28 | **le reseau est importe directement** |
| `sceNp2` | 27 | |
| `sceNpCommerce2` | 26 | |
| `cellGcmSys` | 21 | |
| `sys_fs` | 21 | |
| `cellVoice` | 13 | chat vocal |
| `cellFiber` | 8 | fibres, absent des deux autres |

**106 des 343** sont fournis par le firmware lifte ; **227 sont du HLE a ecrire**, dont
92 rien que pour la pile reseau/PSN. C'est le profil le plus lourd des trois titres.

PS3_SYSTEM_VER est **03.3000**, soit un firmware de 2009 : plus ancien que les deux
autres titres, ce qui peut changer les structures attendues de certaines bibliotheques.

### R2 -- Les modules firmware chevauchent le titre -- CAUSE TROUVEE

Premiere compilation :

```
rdr_163.cpp:25295: multiple definition of 'f_01012534(...)';
  liblv2_000.cpp:23362: first defined here
```

Cinq collisions. La cause n'est pas le lifter mais le **layout** :

```
rdr      text 0x00010200 - 0x010d546c
liblv2   text 0x01000000 - 0x01013b68     <- DANS la plage du titre
```

Minecraft s'arrete a `0x8aa674` et GTA a `0x6fccdc`, tous deux **sous** `0x01000000`, donc
`recomp/lle_layout.json` n'avait jamais pose probleme. Red Dead s'etend au-dela et
avale les huit modules.

Le defaut est plus profond que les cinq symboles : `ppu_runtime.cpp:lookup()` rend la
**premiere** plage qui contient l'adresse. Avec ce chevauchement, tout appel a
`liblv2` a `0x01000000` serait resolu vers le code du jeu a la meme adresse.

**Correction :** `recomp/lle_layout-rdr.json` place les modules a `0x21000000` et
au-dela, au-dessus du titre et hors des regions heap. `tools/prx_relocate.py` les
reloge (verifie : 8 modules, relocations appliquees), et `recomp/images-rdr.json`
pointe dessus.

**A generaliser :** le layout devrait etre choisi en fonction de `text_hi` du titre,
pas fixe. Un titre dont le texte depasse `0x01000000` casse autrement, et la panne
se presente comme une erreur de link au lieu de dire pourquoi.

### R3 -- L'archive de donnees est du RPF6 -- mesure

`rdr2_layer0.rpf` (7,35 Go) commence par l'ASCII **`RPF6`** a l'offset 0. C'est le
format d'archive de Rockstar, pas un format PS3 : l'arbre RPCS3 ne contient aucun
lecteur RPF (`grep -rn 'RPF6' refs/rpcs3/` ne rend rien). Le runtime n'a donc rien a
en faire : le titre lit sa propre archive via son propre code fichier, comme pour
tout autre fichier. Extraire le membre de 7,35 Go avec 7z est inutile et assez lent
pour expirer.

A cote : `rdr2_installed.sdat` (539 Mo), des donnees installees que le titre
ecrit/relit, et deux cinematiques `.bik` (Bink).


## Red Dead Redemption -- where the port stands

### Proven

- The seven proven LLE modules plus libnet, libfiber, libssl, libhttp, librtc cover
  153 of 343 imports; 190 remain for HLE (docs/board.md, one ticket per module).
- No module overlaps a runtime region: modules occupy 0x30000000..0x3b004490, the
  RSX context at 0x40100000 and the video/stack/SPU regions are untouched.
- The allocator refuses image ranges, and each title has its own reloc tree.
- The title reaches its own engine: RAGE netThreadPool, DVD Reader and Streamer,
  HDD threads, LoadThread, FreeSpaceCheckThread, SPURS handlers, cellGame data
  checks and content permit, the 181 MB startup heap at 0x80000000.

### The blocker, measured

```
sys: 41 _sys_ppu_thread_exit lr=0x30004eac r3=0xdeadc0de
ppu: thread 0x100000e '[RAGE] LoadThread' exit 0xdeadc0de
```

Every RAGE worker thread is created through the shared entry OPD 0x01356420,
which is a table of {code, toc} pairs ABOVE the title's text_hi (0x10d9f74):

    00533064 0139ebb0   LoadThread's real entry
    005331e0 0139ebb0   the next one

call_opd() reads the pair correctly and lookup() finds f_00533064. The thread
runs, then liblv2 at 0x30004eac calls _sys_ppu_thread_exit with 0xdeadc0de --
the value a title passes when the work it wanted to do did not happen. So the
thread starts and gives up within a millisecond.

Consequence: the loader stops, the renderer receives nothing, and the frame
counter stays at zero. draw 0.0%, flip 0.0%.

### What changed and what it bought

| commit | effect |
|---|---|
| 6e921ef | lift covers the whole binary; interior seeds rejected |
| 584f96c | allocator and mmapper refuse image ranges; per-title reloc |
| 5bcbf49 | the five syscalls, now matching RPCS3 exactly |

At 584f96c the title reported:

    [FATAL] Cannot load archive 'gamedata:/rdr2_installed.sdat'

because the install never wrote the archive. Pre-placing it clears that and
moves the failure to the thread exit above. The remaining work is the 190 HLE
functions and this thread exit.

### Not done

No in-game capture. regress.sh is green on Minecraft (6841) and GTA (6481);
Red Dead Redemption reports alive with zero flips, which the script counts as a
failure and reports as one.


## 2026-11-11 -- the RAGE thread question, answered by measurement

The previous entry blamed `_sys_ppu_thread_exit(0xdeadc0de)` inside liblv2. That
was wrong twice over, and the correction matters.

First, `0xdeadc0de` is not a runtime sentinel. A search over runtime/, recomp/,
tools/, the generated tree, EBOOT.elf and liblv2.elf finds nothing: the word never
exists in a file. The title builds it with two instructions at 0x005331c0 --
`lis r3, 0xdead` then `oris r3, r3, 0xc0de` -- so it lives in a register and
nowhere else. That is why both a constant search and a memory search came up
empty, and it is a good reminder that "not found" is a fact about the search, not
about the program.

Second, the thread is not failing. `PS3BASE_THREAD_PROBE` (hooks.cpp) hooks the
worker entry at 0x533064 and prints its registers:

    threadprobe: ENTRY 0x533064 #0 th=0x1000005 r3=0x0165cc20 r2=0x0139ebb0
    ... eight entries, one exit through 0x5331e0

Eight workers arrive, each with its own work structure in r3 and the image TOC in
r2. The OPD at 0x01356420 resolves, lookup() finds f_00533064, and that function
contains its own _sys_ppu_thread_exit at 0x5331cc -- which is why only one thread
was ever seen leaving through the other trampoline. The machinery is correct.

## The install was never broken either

`GOWA_HDD0_DIR` defaults to `./vfs`, not to PS3BASE_DISC_DIR. The install had
been writing to `/root/Dev/ps3base2/vfs/dev_hdd0/game/BLES00680` all along and
succeeded:

    516M  vfs/dev_hdd0/game/BLES00680/USRDIR/rdr2_installed.sdat
          vfs/dev_hdd0/game/BLES00680/PARAM.SFO

The forcing in docs/forcings.md F-001 pre-placed the archive into a directory the
runtime never reads, so it documented a problem that did not exist. Removed.

## Where the title actually stops now

The main thread settles into a one-second idle loop:

    sys: 141 sys_timer_usleep lr=0x002a9180 r3=0xf4240     (1 s, forever)

after configuring video (`cellVideoOutConfigure res 2 format 1 pitch 5120`) and
mounting its cache. No dialog is open, no callback is pending, and the RSX reports
busy 100% with zero methods. The workers run and leave. Something the title waits
for never arrives, and it is not the loader: the loader is doing its job.


## 2026-11-11 (suite) -- the idle loop's leaf, found and fixed

The 1 s loop was NOT reached from the sites the lift suggests
(rdr_000.cpp lr 0x11a98/0x11b48/0x11e08/0x11f90). Those exist but are never taken.
Probing the f_002a9168 wrapper so ctx.lr is the caller's return address gives:

    usleepprobe: #1 th=0x1000000 'main_thread' ms=1000 lr=0x00550c18

so the loop lives in f_00550b34 (rdr_053.cpp:24883), back-edge L_550c10:

    L_550c10:
        ctx.gpr[3] = 0 + 1000;
        ctx.lr = 0x550c18; f_002a9168(ctx, base);
        goto L_550c10;      <-- unconditional, no test in the back-edge

The exit condition is a byte tested ONCE at function entry: guest byte at
**0x01669DCC**, measured 0x00 every turn. It is a "cache is valid" flag, and the
only writer in the whole lift is f_005074a4 (rdr_050.cpp:24972).

### The leaf

    import 210 = sys_fs::cellFsWriteWithOffset
    args:   fd=0x3 offset=0x0 buf=0x0166c360 size=0x2000
    return: 0xFFFFFFFF8001002A  (CELL_FS_EBADF)

and above it, in event order:

    fs: open '/dev_hdd1/cache.dat' flags 01102 -> 3
    cellFsAllocateFileAreaWithoutZeroFill(0x166bef0, 0x6fe02000) -> 0x80010003 ENOSYS
    [DiskCache] Error: Allocate file area failed, code 80010003
    Fatal disc error encountered (EBADF) ... simulating infinite retry
    usleepprobe: ms=1000

So: the DiskCache asks the filesystem to reserve 1.87 GiB, gets ENOSYS because
sys_fs_fcntl had no case for 0xE0000017, cannot write its header, and falls into
the title's own "simulate infinite retry" path -- which is the unconditional
one-second sleep.

### Fixed

sys_fs_fcntl now implements 0xE0000017 (cellFsAllocateFileAreaWithoutZeroFill) as
RPCS3 does at sys_fs.cpp:3029: validate the lv2_file_e0000017 header
(size >= 0x28, _x4 == 0x10, _x8 == 0x20), then truncate the file to the requested
size and write the result into out_code at +0x3C. The structure's field offsets
are read from refs/.../sys_fs.h:612-623, not from memory.

### Effect, measured

    before:  sys_timer_usleep 0xf4240 called every second, forever
    after:   zero sys_timer_usleep calls in a 60 s run

The idle loop is gone. The main thread now completes the disk-cache path and
stops after sceNpTrophyGetRequiredDiskSpace, and the title still presents no
frame -- so a second, independent stall was hiding behind the first.

### Next

That next stall is what the remaining work is: the title reports
"kernel: free_size=-2147418051/free_min=-2147418051" (0x8001003D, CELL_ENOTSUP)
and "No interface found", then does nothing. cellFsGetFreeSize is imported
(0xAA3B4BCD, table.cpp) and resolved through libfs's LLE, so the ENOTSUP is
produced downstream of it in a sys_fs path that has no handler.

## 2026-11-11 (suite) -- two error codes were wrong, and the save-load ordering

### The error codes were not what RPCS3 says they are

tests/error_codes.cpp pins every code in runtime/kernel.h against
refs/.../ErrorCodes.h. It found one immediately:

    [FAIL] CELL_EBADF: runtime has 0x8001002A, RPCS3 :20 says 0x80010008

The test was wrong, not the runtime -- 0x80010008 is CELL_EDEADLK (:111) and
CELL_EBADF really is 0x8001002A (:167). But chasing that found a real defect:
CELL_ENOTSUP was 0x8001003D in kernel.h, and 0x8001003D is CELL_ENOLICDISC
(:164). The correct value is 0x80010037 (:158), which runtime/src/lv2/fs.cpp had
already been using -- so the two disagreed, and a title asking "is this
supported" was being told "your disc licence is wrong".

Both are now right and pinned by a test: 12 checks, 0 failures.

### sys_net_* returned ENOTSUP where the console returns CELL_OK

Found by the 3-minute error sweep: it was one of only four warnings the whole run
produced. refs/.../sys_net.cpp:2019 is a todo() then CELL_OK, and the infoctl
switch ends in CELL_OK for every command it does not handle. Both syscalls now
return CELL_OK and log the ignored command at INFO.

### The save-load ordering was wrong, and that was the retry

Deep-diving the RAGE workers established that they are not skipping work at all:
the branch at 0x533148 tests the work-structure POINTER, never zero, so the work
path always runs. Their real leaf is

    cellSaveDataAutoLoad2(version=0, 'BLES00680RDR2OPTIONS_SAV', 0, setBuf)
    -> 0x8002b40b CELL_SAVEDATA_ERROR_NODATA

and the three saves it asks for are absent, so LoadThread exits at 0x5331cc and
the main thread recreates one every second, forever.

Our handler returned NODATA BEFORE calling the title's funcStat. RPCS3 calls
funcStat first (cellSaveData.cpp:1694) and only then decides it has no data
(:2340), and it reports isNew through statGet so the title can take its
"create a fresh save" path. Returning first meant the title never entered its own
callback and could not tell "no save yet" from "the save system is broken".

Fixed: fill_stat, call funcStat, and only then return NODATA for a load.

### Effect, measured

    before:  savedata: load 'BLES00680RDR2OPTIONS_SAV' -> no data
    after:   savedata: 'BLES00680RDR2OPTIONS_SAV' stat callback result -4

The title's own callback now runs and answers -4, which is
CELL_SAVEDATA_CBRESULT_ERR_NODATA -- the game's decision, not ours. That is the
correct shape: it is told the truth and chooses. It still retries, so a third
stall remains behind this one.

### Isolation

The WASM agent works in /root/Dev/ps3base2-wasm (branch wasm-main), a separate
git worktree. It must stay there; the RDR work is /root/Dev/ps3base2 on main.## 2026-11-11 -- the fcntl structure offsets were wrong, and the disk error is gone

### The defect

sys_fs_fcntl 0xE0000017 read its argument structure at the wrong offsets. It took
read32(arg + 0x10) for _x4 and read32(arg + 0x20) for _x8 -- treating the VALUES
0x10 and 0x20 as offsets into the struct. The real layout, from
lv2_file_e0000017 (refs/.../sys_fs.h:612, CHECK_SIZE 0x28) whose base
lv2_file_op is empty:

    +0x00 u32 size        +0x04 u32 _x4 (0x10)    +0x08 u32 _x8 (0x20)
    +0x0C u32 reserved    +0x10 u32 file_path     +0x18 u64 file_size
    +0x20 u32 out_code

So every call failed its own validation and returned CELL_EINVAL (0x80010002),
the exact code the title printed:

    [DiskCache] Error: Allocate file area failed, code 80010002

0x80010002 is CELL_EINVAL, not a storage failure. The disk was never involved.

### Fixed

Offsets corrected with the layout written out in the comment, and a unit test
(tests/fs_fcntl_e0000017.cpp, 10 checks) that builds the structure byte for byte
the way a title sends it, asserts a well-formed call passes, and asserts that
breaking _x4 or _x8 at their real offsets is rejected -- so the offsets are
proven rather than assumed.

### Effect, measured, fresh VFS

    AllocateFileAreaWithoutZeroFill '/dev_hdd1/cache.dat' size 0x6fe02000 -> OK
    cache.dat = 1876959232 bytes
    'Allocate file area failed' : 0 occurrences (was 1)
    EBADF                       : 0 occurrences (was 1)

and the title moved past the disk entirely:

    [DiskCache] Cache is ready to go in 0.001s (2 valid blocks, cache is NOT primed).
    ppu: thread '[RAGE] DiskCache Reader' start
    ppu: thread '[RAGE] DiskCache Worker' start
    rsx: flip 361, draw 1.3% (30k/s)

against flip 0 / draw 0.0% before. The 'Fatal disc error ... simulating infinite
retry' line is gone, so f_00550b34 is no longer entered: it is the title's
fatal-I/O retry routine, not a cache wait.

### The new leaf

    ppu: unknown indirect target 0x00d1bbec (lr=0x0085c000)

Same shape as the previous one (0x00d19e04, now lifted via a discovery seed): an
indirect call from f_00d19278 to a target the lifter never produced. Worked
through the discovery loop, one seed at a time.
## 2026-11-11 -- the 0x00d1bbec stop was an empty switch, not an unfilled buffer

### What the stop actually is

The interpreter was running correctly. Its dispatch computed the right target
and the generated function had no case for it.

    F ppu: unknown indirect target 0x00d1bbec (lr=0x0085c000, thread 0x1000000)
      r3=0x0 r4=0x2 r9=0xffffffff000000ab r31=0x731cce80 ctr=0xd1bbec
      r16 = 0x013f6400   r28 = 0x73470975   r30 = 0x71835a40

`ctr` already holds the target, so the table read succeeded. `r16` is the
table base the function builds at 0xd192a4/0xd192b4, and 0xd1bbec is its entry
0x95:

    table[0x95] at 0x013f6654 = 0x00d1bbec

Replaying the guest block 0xd19fd0..0xd1a028 with the dumped registers, against
the byte stream reconstructed from the dump's own word lines:

    0xd19fd0  ori   r3, r28      r3 = 0x73470cf4
    0xd19fd4  addic r28, r28, 1 r28 = 0x73470cf5   == dumped r28
    0xd19fd8  lbz   r3, 1(r3)   r3 = byte[0x73470cf5] = 0x95
    0xd19fdc  slwi  r5, r3, 2   r5 = 0x254
    0xd19ff0  lwzx  r5, r16, r5 r5 = word[0x013f6654] = 0x00d1bbec == dumped r5

0x95 is a real RAGE opcode. Nothing was uninitialised on this path.

### The 0xCD / 0xDF were a different object

The dump prints `cdcdcdcd` / `dfdfdfdf` in the r6, r7, r25, r27, r30 slots.
Those are other heap objects, printed at UNALIGNED offsets (the dump walks
`r + k*4` from an odd address), and none of them is the byte the interpreter
consumed. The hypothesis that a buffer had not been filled is refuted: no file
read, decrypt or SPURS job is skipped here.

### The defect: an empty switch, twice over

`table_dispatch_bctr` makes two shape assumptions the title breaks.

1. It required `mtctr` at `bctr-4`. Of f_00d19208's 163 bcctr, 130 put it
   there, but 26 put it at -2, 3 at -3 and 4 at -4, with real work in the gap:

       0xd19e90  mtctr r5
       0xd19e94  subfc r30, r3, r30
       0xd19e98  bctr

   That site was rejected, so the lift emitted

       switch (uint32_t(ctx.ctr)) {  default: ppu::call_indirect(...); return; }

   -- a switch with no cases at all -- and the run stopped on a target the
   table had listed all along.

2. It took the first `lwzx` in the window without checking which register it
   wrote. At 0xd1a028 that is the loop consumer's `lwzx r9, r3, r6`, so it
   rebuilt a one-entry 'table' at 0x013323f0 instead of the real base.

### Fixed

The mtctr is searched for within 8 instructions, the feeding lwzx must write
the mtctr's source register, and the look-back window is 40 instructions.
Measured after: **163 of 163** shared-table dispatches in f_00d19208 resolve to
base 0x013f6400 (was 126).

`tests/ppu_dispatch_table.py` pins both rules synthetically (no disc needed) and
is registered as the ctest `ppu_dispatch_table`. Reverting either rule stops it
at the first check, which is what makes it a regression test rather than a
description.

### Effect, measured (same VFS, same 100 s budget, DISPLAY :79)

    baseline (pristine bdf5066 binary, main/build-rdr):
      F ... unknown indirect target 0x00d1bbec (lr=0x0085c000)   at t=29.4 s
      last flip 721

    with the fix:
      'unknown indirect target' : 0 occurrences
      fatal lines              : 0
      last flip                : 2581 at t=96.2 s

The stop is gone and the boot continues past the point where it died.

### How the failing site was named

`PS3BASE_DISPATCH_PROBE=<lr>` logs the host return address of every
`call_indirect` for one guest lr, which `addr2line` maps to one line of
generated code. It reported `ctr=0x00d1bbec r16=0x013f6400`, confirming that
the dispatch itself was correct and only the switch was empty.

### The I/O audit the 0xcd/0xdf hypothesis asked for -- and what it shows

The premise was that the interpreter read an unfilled buffer, so every read
around the load was logged with file, offset, size and return. `sys_fs_read`'s
`PS3BASE_FS_LOG=1` line now carries the guest path and the pre-read offset
(runtime/src/lv2/fs.cpp); before, it printed only `read fd 4 req N got M`, so
the file and the hole were both invisible.

Fresh VFS, `PS3BASE_FS_LOG=1`, 60 s:

    16474 sys_fs_read calls, all returning 0x0 (no error)
    16471 from '/dev_bdvd/PS3_GAME/USRDIR/rdr2_installed.sdat'  (the decrypted
          .dec, 539174912 bytes, offsets 0x0..0x20232800)
        3 from '/dev_bdvd/PS3_GAME/ICON0.PNG'
        0 from '/dev_bdvd/PS3_GAME/USRDIR/rdr2_layer0.rpf'

Two short reads, both legitimate end-of-file: ICON0.PNG req 32768 got 10460,
and sdat off 0x20230000 req 32768 got 10240 (file ends at 0x20232800).

The archive is opened and announced, and then never read:

    I 2.733487 fs: open '/dev_bdvd/PS3_GAME/USRDIR/rdr2_layer0.rpf' flags 00 -> 4
    I 2.733772 tty: [0] [PACKFILE] Loading archive 'game:/rdr2_layer0.rpf' from optical layer 0

(`flags 00` is O_RDONLY and correct; both facts reproduce on two independent
fresh VFS runs.) So on this path there is no missing read to blame for
uninitialised data -- which agrees with the direct finding that the interpreter
consumed a valid opcode and the switch was empty. The RPF is the next link, not
this one: the title mounts the archive, writes its cache, and does its reading
from the SDAT.

One further observation, recorded but not chased here because it is outside
this task's frame: `gamedata:/rdr2_installed.sdat` is announced as loaded, and
the reads all come from the decrypted SDAT, which is the NPDRM path working as
documented. No unimplemented-syscall, ENOSYS or refusal line appears anywhere
in the run.

## Phase 3 -- the RDR reference point (T5)

### 3.1 RDR passes on the Social Club notice, not on liveness -- GREEN

**Criterion:** tools/regress.sh calls RDR PASS only when the Rockstar Social
Club legal notice is read back from the captured frame, the flip count is at
least 2000, and no SPURS abort happens before 60 s. Verified by a run, and by
two negative controls in which each half is moved and the run fails.

```
$ cd /root/Dev/wt-T5 && DISPLAY_NUM=:920 SECONDS_PER_GAME=120 tools/regress.sh rdr
regress: 120s per game on display :920
rdr          PASS  SPURS abort     flips=2101   crashes=0 screen=socialclub@10s abort=at 76s

regress: all present games passed (0 skipped)
```

The screen is read from the pixels the title presented, not inferred from a
counter. The frame the script captured and matched prints, through tesseract:

```
$ tesseract /tmp/regress-rdr-shots/hit.png -
Your gameplay information may be displayed on web pages and leaderboards, including those
located at http:/Avww.rockstargames.com/socialclub

Playing the game may make you eligible to claim some prizes. Check out
http:/www.rockstargames.com/socialclub/events.
```

Negative controls, both of which fail as they must:

```
$ sed -i 's/screen=socialclub/screen=ZZNOTONSCREEN/' docs/regress-baseline.md
$ tools/regress.sh rdr
rdr          FAIL  SPURS abort     flips=2341   crashes=0   screen=MISSING abort=at 85s

$ sed -i 's/abort_after=60/abort_after=200/' docs/regress-baseline.md
$ tools/regress.sh rdr
rdr          FAIL  SPURS abort     flips=2641   crashes=0   screen=socialclub@14s abort=at 98s
```

The bar lives in one line of `docs/regress-baseline.md` -- `rdr flips=2000
screen=socialclub abort_after=60` -- and minecraft 6500 / gta-sa 6300 are
unchanged and still pass (6721 and 6481 flips measured on an idle machine).

The SPURS side still aborts at 78-97 s with `PS3 SDK INTERNAL ASSERTION
FAILURE: libspurs ... "handler.c", line 198, spurs_handler_entry` after two
`SecondaryCellSpursKernel0` DMA GETs of `ea 0x00000000`, which is the next
milestone, not this one: the criterion records that it happens *after* the
notice and *after* 60 s, so progress on it is visible as a moved number.
## T4 -- the SPURS abort path is named, and the seed form that keeps naming it

The RDR abort reported `lr=0x3000c7e8 (not lifted)`. Both halves were wrong: the
byte is INSIDE liblv2's `_sys_panic` (f_3000c790, in the dispatch table at HEAD),
and it is not an entry because it is the return address of the `bl 0x3000fad0` at
0x3000c7e4. `has_code_at()` is keyed by entry, which is the right question for an
indirect call and the wrong one for a report.

Added: a `<image>+<offset>` seed form resolved at lift time (recomp/ppu/codegen.py
parse_seed/resolve_seeds), committed landmarks (recomp/landmarks.txt), a
FunctionSpan table, `lv2::describe_address()`, and a boot-time landmark listing.
See docs/decisions.md D-011 and D-012.

    I   0.067782 main: landmark 'spurs-abort-tail' at 0x3000c7e8 = liblv2+0xc7e8 spurs-abort-tail (_sys_panic+0x58)
    I 142.085019 ppu: process exit -2147418100 from thread 0x1000004 lr=0x3000c7e8 liblv2+0xc7e8 spurs-abort-tail (_sys_panic+0x58)

What the abort path DOES: `_sys_panic(code, va_list)` spills the varargs save
area, calls syscall 988 (sys_dbg_register_ppu_exception_handler), calls
0x3000fad0 to print the formatted dump to the tty, then checks a global panic
flag and calls `_sys_process_exit(CELL_EABORT = 0x8001000c)` at 0x3000c81c. The
SPURS watchdog reaches _sys_panic; the 0x8001000c in the log is EABORT, not
CELL_SPURS_TASK_ERROR_FATAL (which is 0x80410914, cellSpurs.h:64).

Lift diff against HEAD: table.cpp only, 76793 functions both sides. Minecraft
5401 flips, GTA 5761 flips, both alive; tests/ppu_seed_forms.py 16 checks.

## Milestone: the Red Dead Redemption title screen, captured

RDR reaches its title screen at about 22 s: **RED DEAD REDEMPTION** with
**Press START**, on black. The capture is committed as evidence because the
screen is the milestone's whole criterion and a description of it is not proof:

    docs/evidence/rdr-title-screen-raw.png      69897 bytes, 1280x720, frame b017
    docs/evidence/rdr-title-screen-bright.png   the same frame at x20
    docs/evidence/rdr-title-text.png            the title area at x30

The logo is dark red on black -- 829862 pixels #000000 and 41204 pixels #370000 --
which is why it reads as an almost empty frame in a colour count and was missed
on the first pass. Captured by sampling the window every 0.4 s; the title is on
screen for only about 1.2 s before the SPURS abort.

Proof commands:

    $ grep -a 'rsx: flip [0-9]' /tmp/burst.log | tail -1
    I  22.059848 rsx: flip 601 (buffer 0) worst 57.3 ms, >50ms 1, >100ms 0

    $ python3 -c "..."  # bounding box of the non-black region
    the two-line title block near the top centre, Press START below it

An A/B against a binary built from 22d2a0c, before every fix below, gives the
same 601 flips and the same 23 s abort, so the fixes do not move this number:

    reference (22d2a0c) : flip 601, abort 23.0 s
    current   (adedf57) : flip 601, abort 23.2 s

What is still wrong, stated so it is not mistaken for done: the SPURS abort at
23 s is a refused DMA GET whose effective address is 0, and the title never gets
past Press START. The chain established since:

    count = 1 because flag 0x40 of the descriptor word 0x10ca is set
    -> bne cr7 at 0x920054 skips the store to 0x0177cda8
    -> +0x60 of 0x0177cc00 stays 0
    -> the SPU loads that 0 and issues wrch ch18 with it

That is a configuration condition, not a race: an earlier reading of the guard
word at 0x0177caa8 as a contended counter was refuted by measurement.

## Milestone: RDR's 17-entry dispatch table resolves, and the title reaches its chapter card

The table at `0x013e5c8c` is recovered on the real image. Measured on
`bin/rdr/EBOOT.elf`, not on a synthetic shape:

    jump_table(0x00ae5178) -> base 0x013e5c8c, 17 targets, 0x00ae517c..0x00ae58b8
    explore(0x00ae50f0)    -> 522 insns, 0 errors, 0 indirect jumps left
    all 17 targets are labels of the function
    17 bcctr sites (0x00ae5178..0x00ae58b4) all resolve to 0x013e5c8c

The hand-written table path was verified to reach `explore()` and not only the
log, which is the failure the resume prompt names: a lift with
`PS3BASE_NO_AUTO_TABLES=1` produces `switch table at bctr 0x00ae5178: 17
target(s)` from the file alone, emits `L_ae5818`, and yields 76 788 functions
-- five FEWER than the automatic lift, which is the expected sign: the automatic
pass had split what it could not see into extra function entries.

The prompt's `bctr = 0x00adc030` is wrong and is corrected in the finding:
`0x00adc030` is `lbz r26, 0x8c(r1)`, the instruction after the `bl` that calls
the dispatcher -- the return address the crash report printed as `lr`. The real
dispatch is `0x00ae5178 = 4e800420 bcctr`.

Runs, one instance at a time under a lock, 240-250 s, `--branch cross`:

    A  load 5.46  4921 flips  0 crashes  0 unknown indirect  EXODUS IN AMERICA
    B  load 4.85  6061 flips  0 crashes  0 unknown indirect  EXODUS IN AMERICA
    C  load 11.09 5341 flips  0 crashes  0 unknown indirect  EXODUS IN AMERICA
    D  load 22.55 3421 flips  1 crash    0 unknown indirect  LOADING

The `unknown indirect target 0x00ae5818` that ended the previous session does
not appear in any run. Run D crashed after the chapter card on a cellFiber
defect -- `JoinFiber` returns CELL_OK with status 0 for a fibre the log says is
"still in state 3", then the next CreateFiber faults at guest
`0xffff8b2d24000000`. That is a distinct fault from the old LLE fibre crash
(guest 0x10) and it is the next thing to fix, not something this milestone
claims.

Proof commands:

    $ ulimit -v 4000000 && python3 tests/ppu_run_extent_real_bytes.py
    6 checks passed, 0 skipped

    $ python3 tools/check_export_coverage.py out-rdr/ppu/table.cpp --imports
    PASS: every exported function of every LLE module has lifted code

    $ ./tools/check_no_dup_symbols.sh
    gowa_stubs: no known duplicate definitions

The A/B against the reference binary does NOT attribute the chapter to the
table: that binary's lift has no switch at all, and it crashed first at 220 s on
the old LLE fibre fault, so it never reached the dispatch. The attribution rests
on the lift-level measurements above. See docs/findings/f-rdr-dispatch-table.md.


## Milestone: the PPU lift in Rust, 22x, and the output is identical

**Criterion:** every file the lift writes has the same md5 as the Python's, on
three games, in a quarter of the time or better.

The Python lift is one process, image by image and function by function: 100.16 s
on Ratchet & Clank 2 on a 16-core machine, 118.32 s on Minecraft, 27.76 s on GTA
San Andreas. `static_seeds` is 1% of it; cProfile puts 49% in `discover`
(175,811 function explorations) and 40% in `Emitter.function` (4.1M
instructions translated).

`recomp/lift-rs` replaces both tools, keeps their command lines and files, and
parallelises the explorations, the island scan, the covered-set union and the
emission of every body (src/par.rs). The island fixed point stays sequential by
construction; what changed is that a round no longer walks 1.9M instructions to
find what became stale.

```
$ cd /workspace && LIFT=ps3base2/recomp/lift-rs/target/release/lift-rs
$ python3 bench.py rc2 ps3base2/recomp/images-rc2.json
TOTAL 100.16s
$ python3 bench.py rc2-rs ps3base2/recomp/images-rc2.json $LIFT
TOTAL 4.51s
$ python3 cmpdirs.py run/rc2 run/rc2-rs
IDENTICAL: 209 files, every md5 equal

$ python3 cmpdirs.py run/mc run/mc-rsA
IDENTICAL: 111 files, every md5 equal
$ python3 cmpdirs.py run/gta run/gta-rsA
IDENTICAL: 94 files, every md5 equal
$ python3 cmpdirs.py run/rc2-rsA run/rc2-rsB     # parallel, twice
IDENTICAL: 209 files, every md5 equal
```

Two Python behaviours had to be reproduced rather than repaired, and one cost a
debugging session each: `islands()` never flushes the run it has open when the
scan ends (flushing it added 345 functions to Minecraft), and `Image.word` is
given negative offsets that Python resolves from the end of the slice. Details
and the measurements: docs/lift-rs.md.

## Milestone: the lift bounds the size of a file, and the floor is one function

**Criterion:** a lifted .cpp can no longer be as large as the packing makes it,
and the difference from the Python is provably only the packing.

`codegen.py` cuts by guest address, so nothing bounds the emitted size: on
Ratchet & Clank 2, `rc2_001.cpp` is 2.53 MB and one of its functions is 1.92 MB
of C. That file is the critical path of a 16-core build (325.4 s measured, against
258 s of ideal parallel work).

`lift-rs` now bounds the emitted size (`LIFT_RS_MAX_FILE_KB`, default 1024 KB,
`0` = the Python's grouping) and cuts only between two functions.

```
$ cd ps3base2/recomp/lift-rs
$ ./check-parity.sh ../../recomp/images-rc2.json ../../ref/nid_db.json /tmp/p-rc2
IDENTICAL: 209 files, every md5 equal            # LIFT_RS_MAX_FILE_KB=0 inside

$ ./check-repartition.sh /tmp/p-rc2/rust/ppu /tmp/c1024/ppu
A: 197 file(s), 296119956 byte(s), biggest rc2_001.cpp (2534832)
B: 303 file(s), 296157996 byte(s), biggest rc2_005.cpp (2199264)
functions: A 27079, B 27079
SAME FUNCTIONS: 27079, every body md5 equal
```

The full build (`tools/lift.sh` then `tools/build.sh`, cmake+ninja, target
`ps3base`, empty build dir each time, ccache off):

```
python grouping  197 lift files  build 392 s  401 ninja steps  ps3base linked  (load 12.6)
1 MB cap         303 lift files  build 369 s  507 ninja steps  ps3base linked  (load 17.9)
```

6 min 32 s -> 6 min 09 s, -5.9%, the second pass under a heavier load. The critical
path, compiled alone on the same machine, back to back:

```
python grouping  rc2_001.cpp 2534832 B (one 1.92 MB function + 31 others)  245.9 s
cap 1 MB         rc2_003.cpp 1916699 B (the same function, alone)           241.8 s
```

So the repartition buys 4 s, not a minute: the giant function is 97% of that file.
Parallel builds (-j16, shared host, load recorded) range 325/282 s for the Python's
grouping and 256 s for the 1 MB cap, which is host noise, not the packing; what is
not noise is the 256 KB cap being 38% worse in CPU work (5691 s against 4122),
because every translation unit pays 1.65 s to parse funcs.h before compiling a
line.

The floor that remains is one function -- 2.2 MB of C from a single guest function,
242 s alone -- which no cut between functions can split. Numbers and scope in
docs/lift-rs.md, "The size of one file".

## Unification -- the integrated branch builds and its tests pass

`unifie` = `main` + `gta-xbox-runtime` + `gta-sa-runtime` at `b439a66e`.
The first Linux build of the Xbox branch stopped on four defects that only
mingw had hidden: `__declspec` and `THREAD_PRIORITY_HIGHEST` in common code,
`symbols.cpp` missing beside `codewatch.cpp` in fifteen test targets, and a
`wgpu::clear` stub whose signature had not followed the header from four
parameters to ten. All four are fixed on `unifie`; none changes console
behaviour.

```
ninja -C build-rc2 -j16          -> ps3base and spu_live linked, 0 errors
ctest -j4 -E '^(crash_stack|commit_if_merge|check_tests)$'
                                 -> 100% tests passed, 0 failed out of 94
```

The three excluded tests need `clang++`, address sanitizer, or a nested ctest
layout; none touches the merged code. Build and log:
`docs/unification/05-build-rc2.md`.

## conformite hle : 0 import sans reponse, 62 ecarts soldes

Carte regeneree avec les tables des trois ports : **558 imports des 4 jeux,
0 absent** (322 corps, 22 refus nommes et testes, 214 servis par une image
liftée). Les 80 lignes reseau/http et les 37 de cellSail sont fermees par le
lift de libnet/libssl/librtc/libhttp (+ libsail pour lego), ajoutes aux
files.firmware et aux tables des trois ports.

Preuves : `docs/conformite/audit/correspondance-finale.md` (62 ecarts, verdict
par ligne), `audit/lle-apres-lifts.md` (les NID couverts, port par port),
sandbox `hle-conformite-xl` : 133 cibles, 129 vertes, 4 sans verdict pour une
dependance absente (wgpu, refs/, out/ppu). 17 verificateurs du depot lances,
1 rouge corrige (`vdec_codec.h` citait un chemin hote absolu).

Laisses hors perimetre, mesures : cxml (0 import sur 4 jeux, 35 symboles) et
cellFont/cellFontFT/cell_FreeType2 (0 import, 283 fonctions ; lift possible et
total si un titre les importe).

## conformite hle : 27 imports de libsail fermes, 17 tests mordent

**Media.** Les 5 modules importes par libsail sans fournisseur sont liftes --
libpamf (16), libapostsrc_mini (5), libvpost (4), libmp4 (1), libsail_avi (1) --
ajoutes a `files.firmware` et a la table lego, bases 0x3f000000 a 0x43000000.
Imports morts de libsail : **48 -> 21** (`check_export_coverage.py <lego>
--imports` -> `libsail 139 139 0 0 0 0 21`).

**Tests.** Revue par mutation des 17 suites recentes : 17 mordent sur la
mutation principale. Un second tour a trouve 3 trous, **2 fermes** --
`vdec_codec` (attribut compare a `write_attr`, 79 -> **82**), `spu91_test`
(`BUDGET` compare a lui-meme, 75 -> **76**). Reste ouvert : `celp_handlers`,
le journal de refus n'est jamais lu.

**Docs.** **33 fiches** portent une note datee quand le code les a contredites ;
table dans `docs/conformite/audit/docs-perimes.md`.

## conformite hle : fusion dans unifie

`hle-conformite` est arrivee dans `unifie` en fast-forward, 34 commits lineaires,
sans conflit (rebase sur `55de1998` puis `git merge --ff-only`). Pour l'agent unif :
ces commits sont dans `unifie`, plus rien a fusionner depuis cette branche ; les
comptes a jour sont 558 imports / 0 sans reponse, 277 corps, 20 refus nommes,
261 LLE (registre 560), et `01-ecarts.md` donne 62 ecarts dont 60 fermes -- les
deux restants, cxml et cellFont, n'ont AUCUN import dans les quatre jeux.

## Milestone: GTA en jeu sur PC depuis `unifie`

**Critère :** un binaire construit depuis l'arbre `unifie` affiche le monde, prouvé par
une capture ouverte.

```
$ cmake -S . -B build-gta -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DPS3BASE_GENERATED_DIR=.../out-gta/ppu -DGOWA_SPU_GENERATED_DIR=.../out-gta/spu \
    -DPS3BASE_SPU_NATIVE_GEN_DIR=.../out-gta/gen/spu
$ tools/machine_lock.sh run "unifie build-gta pc" -- cmake --build build-gta -j 8
[1152/1152] Linking CXX executable spu_live
stat -c %s build-gta/ps3base  ->  603128856
```

```
$ env DISPLAY=:0 GOWA_ROOT=<repo> PS3BASE_DISC_DIR=/root/Dev/ps3/donnees/gta-port/disc \
    GOWA_AUTOPAD='cross@3:0.5,...' build-gta/ps3base --no-launcher
$ xdotool search --name "GTA San Andreas" | head -1   ->  6291623
$ import -window 6291623 /tmp/unif/preuve/gta-pc-unifie.png
$ md5sum /tmp/unif/preuve/gta-pc-unifie.png
d761a84c3161c47a799d7328f9e673e3
```

Capture ouverte et décrite : Carl Johnson de dos, débardeur blanc et jean, dans
l'allée de Grove Street (murs de briques, palmiers, ciel de fin de journée), HUD
complet — `06:50`, `$350`, barre de vie, icône de poing, radar en bas à gauche avec
le marqueur `CJ`. Le titre de fenêtre est `GTA San Andreas`, le compteur OSD est en
haut à gauche. Aucun écran noir, aucune image figée.

Le profil est `(none)` et le jeu se charge quand même : c'est le comportement
attendu d'un build sans profil compilé (le lift décide de l'image), et c'est la
preuve que `unifie` n'a pas besoin d'un profil pour démarrer GTA.

## Milestone: `unifie` contient hle et lego-xbox, et sa suite de tests est verte

**Critère :** les deux branches sont des ancêtres de `unifie` (donc déjà fusionnées),
et `ctest` rend 100 % sur l'arbre.

```
$ git rev-parse --short HEAD                 ->  938feccd   (puis f897ed55)
$ git merge-base --is-ancestor hle-conformite HEAD; echo $?   ->  0
$ git merge-base --is-ancestor lego-xbox     HEAD; echo $?    ->  0
$ git rev-list --left-right --count HEAD...hle-conformite     ->  22  0
$ git rev-list --left-right --count HEAD...lego-xbox          -> 441  0
$ git diff --name-only HEAD...lego-xbox | wc -l               ->  0
```

Zéro commit propre à `lego-xbox` ou à `hle-conformite` n'est absent de `unifie`,
et le diff de fichiers est vide : la fusion est faite, pas à faire.

```
$ cmake -S . -B linux -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DPS3BASE_GENERATED_DIR=.../out-gta/ppu -DGOWA_SPU_GENERATED_DIR=.../out-gta/spu \
    -DPS3BASE_SPU_NATIVE_GEN_DIR=.../out-gta/gen/spu
$ cmake --build linux -j 8
$ ctest --test-dir linux --output-on-failure -j 4
100% tests passed, 0 tests failed out of 140
The following tests did not run:
	  87 - error_codes_ref (Skipped)
Total Test time (real) =   7.60 sec
```

Le seul « non lancé » est `error_codes_ref`, qui sort 77 quand `refs/rpcs3` est absent :
c'est un skip explicite, pas un vert déguisé.

Deux corrections ont été nécessaires pour arriver à ce vert, toutes deux des défauts
de l'arbre et non de l'environnement :

- `tests/pad_handlers.cpp` inclut `cellPad.cpp`, qui appelle désormais
  `gpu::overlay::level/cycle_level/persist` : la cible ne liait pas `overlay.cpp`,
  donc l'édition de liens échouait. Les quatre symboles sont maintenant déclarés
  en stubs dans le test, ce qui garde le test centré sur les octets du pad.
- `tools/check-tests.sh` réclamait un exécutable pour `build_id_generator` et
  `error_codes_ref`, qui sont des tests Python, pas des cibles compilées. Ils sont
  ajoutés à sa liste de tests-scripts.

## Milestone: GTA en jeu sur la VM Windows avec le binaire de `unifie`

**Critère :** l'exe construit depuis `unifie` (et non un ancien binaire) affiche le
monde sur la VM Windows, prouvé par une capture ouverte.

```
$ ninja -C /workspace/uwp2 -j8 ps3base.exe          # build mingw de unifie
$ ls -la /workspace/uwp2/ps3base.exe
-rwxr-xr-x 72416665  ps3base.exe        md5 5e3ddaa8587559f754df16b5020149ee

$ bash /tmp/unif/vm/deploy.sh /tmp/unif/ps3base-unifie.exe
SESSION1_OK
$ ssh maxime@192.168.100.13 "certutil -hashfile C:\agent-gta\ps3base-unifie.exe MD5"
5e3ddaa8587559f754df16b5020149ee        # le md5 sur la VM est celui du binaire construit

$ bash /tmp/unif/vm/capture.sh
   /tmp/unif/vm/win.png: PNG image data, 1280 x 720, 8-bit/color RGBA
$ md5sum /tmp/unif/preuve/gta-vm-unifie.png
902c96d740f8bb367b37e3733a0b911c
```

Capture ouverte et décrite : Carl Johnson de dos dans l'allée de Grove Street, HUD
complet — `07:07`, `$350`, barre de vie, icône de poing, radar en bas à gauche avec
le marqueur `CJ`, vélo posé contre le mur de droite. Le rendu est net, sans bande
noire, et la fenêtre est bien en session 1 (l'exe est un binaire CUI, il ne rend
rien en session 0).

Le binaire est autonome : `objdump -p` ne liste que des DLL système plus
`wgpu_native.dll` (les runtimes mingw sont liés statiquement), et la VM n'a donc
que `wgpu_native.dll` à côté de l'exe.

### Provenance de la DLL de la capture console

La capture en jeu de la console (`/tmp/unif/nuit/m2.png`, md5 `aab7e68e`, le taxi)
a été prise avec `ps3base_uwp.dll` md5 `d15e792c`, dont la chaîne de provenance est
vérifiable :

```
$ sha256sum /tmp/unif/final/hashes.txt      # le manifeste du paquet construit le 2026-12-11
9efa7b6cf24112a0fafc9bbdd3710f83ddf55df564c10dff2a5a444e57156ab7  ps3base_uwp.dll
$ sha256sum /tmp/opencode/dll-audio-on.dll
9efa7b6cf24112a0fafc9bbdd3710f83...     # mêmes octets
$ git merge-base --is-ancestor 6ce30d1e HEAD; echo $?
0                                       # le commit qui a produit ce paquet est dans unifie
```

La DLL de la capture console est donc bien un binaire produit par `unifie` (commit
`6ce30d1e`), et non un binaire d'un autre arbre.

### DLL Xbox construite depuis HEAD, prête pour l'essai manette

```
$ git clone -b unifie /workspace/head.bundle /workspace/unifie3
$ git -C /workspace/unifie3 log --oneline -1
50eeb8da tests: le rasteriseur de l'overlay a son test, et pad_handlers a ses stubs
$ cmake -S unifie3 -B uwp3 -G Ninja -DCMAKE_TOOLCHAIN_FILE=.../toolchain-mingw64.cmake \
    -DPS3BASE_BUILD_UWP_DLL=ON ... -DWGPU_DIR=/workspace/wgpu-hdr
-- WebGPU backend: wgpu-native at /workspace/wgpu-hdr
$ ninja -C uwp3 ps3base_uwp.dll        ->  B3_RC=0, 0 erreur
$ stat -c %s uwp3/ps3base_uwp.dll      ->  69055814
$ md5sum uwp3/ps3base_uwp.dll          ->  87c793b2ecbe03a0297bbc19fce9eb69
$ objdump -p uwp3/ps3base_uwp.dll | grep -c 'DLL Name: wgpu_native.dll'  ->  1
$ strings uwp3/ps3base_uwp.dll | grep -c 'overlay level'                 ->  2
```

C'est la première DLL dont la provenance est un commit précis de `unifie`
(`50eeb8da`), construite dans un clone neuf avec `WGPU_DIR` explicite. Elle porte
les deux chemins de l'overlay (`hotkey: select+L1+R1 held 1s -> overlay level %d`
et `runtime: LocalState fps_overlay -> overlay level %d`).

Le dépôt sur le partage et l'essai de la combinaison manette demandent la console :
le verrou `/root/Dev/ps3/console.lock` est tenu par `xboxprep` depuis 00:06 avec
une application en cours (`Grove.exe` pid 1568), donc l'essai attend son tour.

## Milestone: la combinaison manette change le niveau de l'overlay, prouvé en console

**Critère :** sans relancer, `select`+L1+R1 tenus font défiler les niveaux, le
journal le dit, le fichier est réécrit, et la capture montre le panneau du niveau
atteint.

```
$ smbclient … put dll-head-87c793b2.dll ps3base_uwp.dll     # DLL de HEAD 50eeb8da
$ dépôt LocalState\\fps_overlay = 3 ; lancement 200
$ dépôt LocalState\\vpad.txt = select@0.5:2.5,l1@0.5:2.5,r1@0.5:2.5
$ grep -a hotkey gowa.log
I  43.113944 [ 4440] pad: hotkey: select+L1+R1 held 1s -> overlay level 0 (saved)
I  57.613169 [ 4440] pad: hotkey: select+L1+R1 held 1s -> overlay level 1 (saved)
I  64.860021 [ 4440] pad: hotkey: select+L1+R1 held 1s -> overlay level 2 (saved)

$ curl … filename=fps_overlay | od -c
0000000   2
```

Trois maintiens ont fait 3 → 0 → 1 → 2 ; chaque bascule a été persistée
(`(saved)`) et le fichier contient bien `2` à la fin.

Captures ouvertes :

- `/tmp/unif/preuve/console-niveau3.png` (md5 `e282487d…`) — écran légal de San
  Andreas avec le panneau **niveau 3** complet : `FPS 59 17MS`,
  `MIN 11 AVG 17 MAX 17 MS`, `CPU 105% THR 16 MEM 48MB`, `DRAW 12 TOT 6392 SINCE L3`,
  `PIPE 0/3 SHAD 0/6`, `TEX/BUF`, `READ 0F 0KB TOT 2994F 32890KB`,
  `SLOWSC 16/11748 WORST #141 9990US`, `SPUGRP 0`, la ligne rouge
  `LVL 3 SPIKE 88MS/2F PIPE 0 SHAD 0 TEX 6826KB READ 0/0KB DRAW 10 SC 47 #141 1673…`
  et le graphe des temps de trame.
- `/tmp/unif/preuve/console-niveau2-manette.png` (md5 `54a1b868…`) — le même jeu,
  au menu `Start Game`, avec le panneau **niveau 2** obtenu par la manette :
  `FPS 60 17MS`, `MIN 11 AVG 17 MAX 33 MS`, `CPU 109% THR 16 MEM 49MB` et le
  graphe, sans les lignes du niveau 3.

C'est la preuve que le réglage d'affichage est commun au runtime, changé à chaud
par la manette, et persisté dans le fichier — pas une condition par jeu.

### La DLL de HEAD joue : capture en jeu avec l'overlay

La DLL `87c793b2` (build de `50eeb8da`, wgpu importé) a été déployée puis poussée
jusqu'au monde par trois pressions `vpad` (`cross@1:0.6`, `cross@1:0.8`, `cross@1:0.8`),
et la capture ouverte le montre :

```
$ md5sum /tmp/unif/preuve/console-head-87c793b2-en-jeu.png
9dc282e8530ec1c33671540958203aa3        (2 012 764 o, 1920x1080)
```

Image : Carl Johnson de dos dans l'allée de Grove Street (murs de briques, palmiers,
ciel d'après-midi), HUD complet — `07:52`, `$350`, barre de vie, icône de poing,
radar avec le marqueur `CJ`, vélo contre le mur — **et le panneau niveau 2 en haut à
gauche** : `FPS 30 34MS`, `MIN 33 AVG 34 MAX 36 MS`, `CPU 281% THR 16 MEM 70MB`,
avec le graphe des temps de trame en jaune (34 ms ≈ 30 fps).

C'est le premier en-jeu obtenu avec un binaire dont la provenance est un commit de
`unifie` (`50eeb8da`), et non un ancêtre.

### La suite verte, cette fois sur l'arbre de HEAD

Le premier `ctest` vert avait été obtenu sur un clone ancien (`514bf065`). Refait
sur le clone de HEAD (`50eeb8da`), avec le nouveau test `fps_overlay`, donc 141
tests et non 140 :

```
$ cmake -S /workspace/unifie3 -B /workspace/linux3 -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DPS3BASE_GENERATED_DIR=.../out-gta/ppu -DGOWA_SPU_GENERATED_DIR=.../out-gta/spu \
    -DPS3BASE_SPU_NATIVE_GEN_DIR=.../out-gta/gen/spu
$ cmake --build /workspace/linux3 -j 8      ->  100% Built target ps3base / spu_live
$ ctest --test-dir /workspace/linux3 --output-on-failure -j 4
100% tests passed, 0 tests failed out of 141
The following tests did not run:
	  87 - error_codes_ref (Skipped)
```

Le seul test non lancé reste `error_codes_ref`, qui sort 77 quand `refs/rpcs3`
est absent — un skip explicite.

### Les données de GTA sont intactes, contrairement à ce qui a été annoncé

Vérifié sur la console, fichier par fichier, par requêtes de plage :

```
LocalState\disc\PS3_GAME\USRDIR\PS3Data.obb        708 640 703
LocalState\disc\PS3_GAME\USRDIR\PS3DataMain.obb  1 479 813 213
LocalState\disc\PS3_GAME\USRDIR\EBOOT.BIN            8 113 656
LocalState\disc\PS3_GAME\USRDIR\PS3DataText.zip     11 400 486
LocalState\disc\PS3_GAME\USRDIR\PS3DataText2.zip     9 523 770
+ les 4 .idx, PARAM.SFO, ICON0.PNG
somme des 9 fichiers USRDIR = 2 217 513 439 octets
```

Les en-têtes sont ceux des vrais fichiers (`PK\x03\x04` pour les archives, `SCE\0`
pour EBOOT.BIN, `\x7fELF` pour les ELF) et la lecture de la queue de chaque fichier
répond 206 : ce ne sont pas des fichiers creux. Rien n'a été supprimé du LocalState
de GTA unifié.

Le partage, lui, n'a **pas** de `gta-unif\Game` : la lecture depuis le NAS n'est donc
pas encore ce que fait cette DLL, et c'est sans conséquence pour l'instant puisque
les données sont locales.

## Milestone: GTA en jeu sur Xbox avec la DLL du partage, niveau 3 à l'écran

**Critère :** le partage contient une DLL construite depuis la tête de `unifie`,
et une capture ouverte montre le monde avec l'overlay à niveaux.

```
$ smbclient … get ps3base_uwp.dll ; md5sum
87c793b2ecbe03a0297bbc19fce9eb69        # build de 50eeb8da, wgpu importé

$ md5sum /tmp/unif/preuve/console-en-jeu-niveau3-87c793b2.png
3abc867edab064e8f2af4ad94b65024a        (1 628 975 o, 1920x1080)
```

Capture ouverte et décrite : la scène d'introduction dans le monde (l'allée de
Grove Street, la voiture de police, le dialogue « I thought you said you were
innocent, Carl? That you don't bang? »), avec le panneau **niveau 3** complet :
`FPS 23 43MS`, `MIN 33 AVG 58 MAX 300 MS`, `CPU 307% THR 16 MEM 75MB`,
`DRAW 1107 TOT 3845183 SINCE L3`, `PIPE 0/175 SHAD 0/73 0KW`,
`TEX 0N/4076N 0/916193KB BUF 6N/53370N 32121/151133290KB`,
`READ 0F 0KB TOT 9009F 99198KB`, `SLOWSC 18/218211 WORST #141 10056US`,
`SPUGRP 0`, la ligne rouge `LVL 3 SPIKE 71MS/1F … DRAW 2003 SC 36 #141 …` et un
graphe majoritairement rouge.

### Ce que le niveau 3 dit des chutes

`PIPE 0/175` et `SHAD 0/73` : **175 pipelines et 73 modules de shader créés**
depuis l'entrée au niveau 3, tous au premier usage, sur le thread RSX. Le journal
le date :

```
W   6.158584 wgpu: SLOWCREATE shader 2467 words 93.5 ms
W   6.303283 wgpu: SLOWCREATE pipeline vp a3eca64… fp 2b5e76a… 143.7 ms
W  21.750533 wgpu: SLOWCREATE pipeline vp 1123da4… fp 88f36af… 156.7 ms
W  21.926664 wgpu: SLOWCREATE pipeline vp c4de2e7… fp d962a5a… 134.8 ms
16 × SLOWCREATE pipeline, 1 × SLOWCREATE shader dans ce run
```

Corroboré sur les journaux longs (`r8.log`) : 9 chutes > 500 ms en phase de
marche, **97,7 % du temps dans `draw()`**, 150 pipelines créés pendant la marche,
**72 ms par pipeline**, et un coût par draw qui retombe de 13,9 ms à 0,022 ms une
fois le programme en cache (`wgpu: chunk 424: 400 draws in 5572.5 ms (13.931
ms/draw)` contre `chunk 1524: 5.8 ms (0.015 ms/draw)`). La cause n'est donc ni le
streaming ni le disque : c'est la création de pipeline au premier usage, dans la
trame qui en a besoin.

## Milestone: `check_no_game_conditions` existe dans `unifie` et il est vert

**Critère :** le test est dans l'arbre, enregistré dans ctest, et il ne trouve
aucune identité de jeu hors des profils.

```
$ python3 tools/check_no_game_conditions.py
clean: no title identity in 296 files of runtime/src outside game/ (0 justified)
EXIT=0

$ ctest --test-dir /workspace/linux3 -j 1
141/142 Test #141: check_no_game_conditions ..........   Passed    1.67 sec
100% tests passed, 0 tests failed out of 142
The following tests did not run:
	  87 - error_codes_ref (Skipped)
Total Test time (real) =  31.56 sec
```

Le test vient de la branche `xboxprep` (`a81818d4`, `a68ed8db`, `6810c8a1`), porté
dans `unifie` avec ses corrections : profils à identité seule (`name()` seul, plus
de `address_hooks`, `install_spu_natives`, `install_ppu_shims` ni `self_path`),
plus de sélection de profil par comptage, `argv[0]` qui suit le SFO, et les 21
occurrences de marque/title id/journal corrigées dans le code commun.

Deux conflits ont été résolus à la main, et ils valent d'être notés :

- `overlay.cpp` : on garde `stamp_frame()` — la coquille ne présente que si le hash
  de la trame change, donc une image fixe n'atteint jamais la TV — **et** notre
  `draw_frame()` à quatre niveaux, pas l'ancien compteur ;
- `tools/check-tests.sh` : liste fusionnée (`build_id_generator`,
  `error_codes_ref`, `check_no_game_conditions`).

`write_paths` vérifiait `gowa.log` ; le renommage du journal en `ps3base.log`
étant voulu par le même commit, le test lit maintenant le nouveau nom. Le run
`-j 4` échoue parfois sur `reservation_race` (test de course de 1 M de snapshots)
et sur `check_tests` quand le script n'est pas exécutable ; en série, 142/142.

### Reste du correctif des chutes : le plan de pipelines (conception, non codé)

Le coût mesuré est la création du PSO au **premier usage** d'une clé : 134-157 ms
par pipeline, 175 clés pendant la marche, 97,7 % du temps des chutes dans
`draw()`. Ce qui est corrigé aujourd'hui est la fragmentation illégitime de la
clé (`-0.0f` canonisé) ; ce qui reste ne peut pas être supprimé dans la trame qui
découvre la clé, mais peut l'être **dès la deuxième exécution** :

1. écrire les `PipeKey` vues dans `shader_cache/wgpu-pipeplan.bin` (hash vp/fp +
   état complet), à la création réussie ;
2. au chargement d'un programme (`wgpu_variant`, sur le pool de compilation),
   créer d'avance les pipelines du plan qui portent ce couple `(vp, fp)` — les
   modules SPIR-V 1.5 existent à cet instant, donc la création ne dépend plus
   d'un draw ;
3. garder `pipeline_for()` inchangé comme chemin de secours pour une clé jamais
   vue.

Contrainte de fidélité : la clé contient le format de la cible et l'état de
mélange/profondeur, qui ne sont connus qu'au draw. Le plan ne peut donc pré-créer
que des états **déjà observés** ; la première exécution paie encore ses
créations, les suivantes non. Un patch qui créerait des états devinés changerait
le rendu, ce qui est exclu.

### Plan des pipelines : ce qui est mesurable est en place, la pré-création a une limite dure

`wgpu_backend.cpp` écrit maintenant chaque `PipeKey` qui a coûté une création dans
`shader_cache/wgpu-pipeplan.bin` (magic **`PPK2`**, compteur, `sizeof(PipeKey)`
enregistré puis comparé — la version `PPK1` a existé entre `7b60c0d1` et
`5f90ec85` et n'est plus lue), et logue :

```
pipeplan: none yet (first run records the keys)
pipeplan: %zu keys loaded from the previous run
pipeplan: %u keys written for the next run
```

DLL reconstruite avec ce plan et la canonisation `-0.0f` :

```
ninja -C uwp3 ps3base_uwp.dll   ->  RC=0, 0 erreur
69067060 octets, md5 9332949c47d109d9fac6882f6946b928
strings | grep -c 'pipeplan:'   ->  4
```

**La pré-création au chargement du programme, telle qu'elle était spécifiée, n'a
pas de point d'ancrage**, et c'est vérifié dans le code, pas supposé :

- `PipeKey` porte le format de la cible et l'état de passe liés **au moment du
  draw** (`g.bound_color_format`, `wgpu_backend.cpp:1100-1103`) ;
- un couple `(vp, fp)` n'existe qu'au draw : `win.vs_spirv`/`win.fs_spirv` sont
  assemblés dans `draw()` (`rsx_renderer.cpp:4623-4626`), et `wgpu_variant()` ne
  voit qu'un shader à la fois.

Pré-créer une paire avant son premier draw demanderait donc un cache des SPIR-V
par hash, la reconstruction d'une paire dès que ses deux shaders sont connus, et
l'extraction du corps de création de `pipeline_for()` en une fonction qui ne
dépend que de la clé -- un refactor de ~180 lignes dont la récompense n'apparaît
qu'au **deuxième** lancement (les clés du plan), et qui doit être mesuré en
console avant d'être déclaré correctif. Le plan écrit ici est exactement la
mesure qui dira si ce travail vaut son risque : si le fichier ne grossit plus
après le premier run, la création au premier usage se paie une fois dans la vie
du cache et la pré-création ne peut rien y gagner ; s'il grossit encore, le cas
est réel et chiffré.

### Pré-création des clés planifiées : écrite, compilée

`pipeline_for` garde les mots SPIR-V par hash au premier usage et, dès qu'une
paire `(vp, fp)` a servi une fois, crée les autres clés du plan qui portent ce
couple :

```
wgpu: pipeplan: %u planned pipelines pre-created for vp %016llx fp %016llx
```

Les états pré-créés sont **ceux déjà observés** (le plan) ; une clé absente du
plan n'est jamais devinée, parce qu'un état inventé changerait le rendu.
`pipeline_for` reste le chemin pour une clé jamais vue, et une garde
`thread_local` empêche la récursion.

DLL reconstruite :

```
ninja -C uwp3 ps3base_uwp.dll   ->  RC=0, 0 erreur
69073746 octets, md5 f4e1e04e08b0d637ffc5396f4b2179b4
strings | grep -c 'planned pipelines'  ->  1
```

**Conséquence opérationnelle : le gain apparaît au deuxième lancement.** Le
premier run remplit `shader_cache/wgpu-pipeplan.bin` (les clés de ce run ; 96
après la première exécution mesurée, 112 après la seconde — 175 est le nombre de
créations depuis l'entrée en niveau 3, pas la taille du plan), le second
les pré-crée au moment où chaque paire apparaît. La mesure en console doit donc
être : run 1 (plan vide, référence), run 2 (plan plein), et comparer les lignes
`SLOWCREATE pipeline` et leur durée. **Pas le champ `PIPE` du panneau** : c'est
`créations de la trame` / `créations depuis l'entrée en L3` (`overlay.cpp:553`),
pas une progression sur le plan (voir la correction plus bas).

### Les deux vérifications, rejouées après le plan et la pré-création

```
cmake --build linux3 -j 8   ->  build=0, 0 erreur
ctest --test-dir linux3 -j 1 ->  100% tests passed, 0 tests failed out of 142
                                87 - error_codes_ref (Skipped)
python3 tools/check_no_game_conditions.py
  clean: no title identity in 296 files of runtime/src outside game/ (0 justified)  EXIT=0
```

Ce run est postérieur aux commits du plan (`d72e6865`, `7b60c0d1`) et de la
pré-création (`c7ec4755`, `e9118303`) : la suite et le test d'identité restent
verts avec le correctif.

## Milestone: le plan de pipelines agit en jeu, et la DLL corrigée tourne

**Critère :** la DLL du correctif est dans le partage, elle joue en jeu, et le
journal montre le plan lu puis les paires pré-créées.

```
$ smbclient get ps3base_uwp.dll ; md5sum      -> c8deeafe15b86fd7f9b6a2781f2bd4b0
$ md5sum /tmp/unif/preuve/console-fix-c8deeafe-en-jeu.png
  e4945e5b6c8911b3738d7c2ecacaf766 (capture ouverte, 1920x1080)

run 2 (plan déjà rempli par le run 1) :
I 5.864594 wgpu: pipeplan: 96 keys loaded from the previous run
I 21.314371 wgpu: pipeplan: 8 planned pipelines pre-created for vp 1123da4b… fp 88f36af…
I 21.528593 wgpu: pipeplan: 8 planned pipelines pre-created for vp c4de2e7c… fp d962a5a2…
I 151.888008 wgpu: counters: draws 710000 … pipelines 107 (created 107)
```

Capture ouverte et décrite : la scène d'intro dans le monde (CJ au sol, les deux
policiers au-dessus de lui, la voiture de police) avec le panneau **niveau 3** :
`FPS 29 43MS`, `MIN 33 AVG 41 MAX 69 MS`, `CPU 213% THR 16 MEM 71MB`,
`DRAW 800 TOT 680800 SINCE L3`, **`PIPE 0/106 SHAD 0/59`**,
`TEX 0N/1581N 0/664720KB BUF 6N/14375N 31571/26622373KB`,
`READ 0F 0KB TOT 8131F 74560KB`, `SLOWSC 18/79102 WORST #141 9991US`,
`SPUGRP 0`, la ligne rouge `LVL 3 SPIKE 608MS/1F …`.

Comparé au run de référence (`3abc867e`, même scène, même panneau) :

| | référence `87c793b2` | corrigée `c8deeafe` |
|---|---|---|
| pipelines créés | **175** | **107** |
| modules de shader | 73 | 59 |
| `MAX` dans la fenêtre d'une seconde | 300 ms | **69 ms** |

> **Attribution corrigée plus bas.** La baisse 175 → 107 est la canonisation
> `-0.0f` : `87c793b2` est un build de `50eeb8da`, qui précède `e89fc517`.
> Pré-créer ne peut pas réduire le nombre de clés **distinctes**, et les 16 pics
> de premier usage subsistent — voir « Ce que la mesure corrige ».

Le plan est lu (96 clés), les paires sont pré-créées par grappes de 8 là où le
plan les connaît, et la scène tourne. La pré-création paie les clés **suivantes**
d'une paire déjà vue (~4,6 ms chacune contre ~150 ms pour la première). Aucune
régression visible : même scène, même HUD, même panneau, aucun écran noir, aucune
image figée.

### Le personnage est contrôlable : marche dans le monde prouvée

La capture du correctif montrait l'intro (CJ au sol, les deux policiers), ce qui
ne prouve pas un personnage contrôlable. Quatre `cross` de plus passent la
cinématique, et deux entrées `vpad` le font marcher :

```
m2.png  (CJ debout, dos tourné, devant le muret)      md5 467916ecabc224e4642a9f50fe6a84d9
  FPS 31 32MS  MIN 4 AVG 34 MAX 69 MS
  PIPE 0/107 SHAD 0/59  DRAWN 864 TOT 1304596 SINCE L3
  horloge 07:11  $350  minimap avec le marqueur CJ

m3-moved.png (après up@0.2:4.0 puis up@0.2:3.0,left@1.0:3.0)
                                                     md5 4706fad2a9ef47b222786763b4485a1a
  FPS 29 34MS  MIN 34 AVG 35 MAX 53 MS
  PIPE 0/107 SHAD 0/57  DRAWN 1052 TOT 2064400 SINCE L3
  READ 1F 21KB  TEX 0N/448N  horloge 07:33
```

La preuve du contrôle n'est pas « ça a l'air d'aller » mais trois compteurs qui
ne peuvent bouger que si le personnage avance : `DRAWN` 864 → 1052,
`TOT` 1304596 → 2064400, `READ 0F → 1F 21KB` (lectures de texture de zones
nouvelles), et l'horloge du jeu 07:11 → 07:33. La position par rapport au vélo et
au muret a changé sur les deux images.

`PIPE 0/107` sur les deux : le correctif tient pendant une marche réelle, pas
seulement sur une cinématique. Arrêt par `DELETE taskmanager/process?pid=1952`,
verrou rendu, `grove after stop: []`.

### Les deux vérifications, vertes sur l'arbre exact de la tête

Le run précédent datait de `e9118303` ; entre-temps le durcissement (`5f90ec85`,
`6eb16859`) et quatre commits d'un autre agent (`12e002d3`, `e2e11b6f`,
`2fee05b1`, `9d159c11`) ont atterri. La suite est donc rejouée sur l'arbre de la
tête, dans un bac à sable qui porte exactement ces fichiers :

```
md5 runtime/src/gpu/wgpu_backend.cpp   9a7b78bcb9cc380990895bee430508a8
md5 runtime/src/reservation.cpp        db869d363caef6f598df0f0284a81f55
  (identiques hôte / bac à sable, vérifié)

cmake --build linux3 -j 8   ->  build=0, 0 erreur
ctest --test-dir linux3 -j 1
  100% tests passed, 0 tests failed out of 142
  Total Test time (real) = 26.21 sec
  87 - error_codes_ref (Skipped)

python3 tools/check_no_game_conditions.py
  clean: no title identity in 296 files of runtime/src outside game/ (0 justified)  EXIT=0
```

Le seul test qui ne tourne pas est `error_codes_ref`, qui sort 77 sans
`refs/rpcs3` : c'est le skip explicite du banc, pas un échec.

### Le plan s'écrit sur la console : six écritures journalisées, 0 → 96 clés

La revue avait posé la question juste : un plan écrit au destructeur statique
n'existe jamais sur une console, qui tue le processus. La réponse est mesurée,
avec un plan déployé **vide** (`PPK2`, compteur 0) pour partir de zéro :

```
I   5.924603 wgpu: pipeplan: 0 keys loaded from the previous run
I  73.170808 wgpu: pipeplan: 16 keys written for the next run
I  75.421315 wgpu: pipeplan: 32 keys written for the next run
I  81.632264 wgpu: pipeplan: 48 keys written for the next run
I  82.273707 wgpu: pipeplan: 64 keys written for the next run
I  83.644175 wgpu: pipeplan: 80 keys written for the next run
I 118.382135 wgpu: pipeplan: 96 keys written for the next run
I 129.112508 wgpu: counters: draws 1455000 ... pipelines 97 (created 97)
```

Six écritures, toutes à un multiple de 16, sur un processus qui a ensuite été
tué par `DELETE` : la sauvegarde périodique sur le thread de rendu fonctionne sur
la console, et le fichier relu par le portail fait 12 + 96 × 96 = 9228 octets
avec `PPK2`, `n=96`, `rec=96`.

### Ce que la mesure corrige : 175 → 107 est la canonisation, pas la pré-création

La section « le plan agit en jeu » attribuait la baisse de 175 à 107 pipelines au
plan. C'est faux, et le code le dit : pré-créer ne peut pas réduire le nombre de
**clés distinctes**, elle les crée plus tôt. Le compteur `PIPE a/b` de l'overlay
est `créations de la trame` / `créations depuis l'entrée en niveau 3`
(`overlay.cpp:553`), pas une progression sur le plan.

- `87c793b2` est un build de `50eeb8da`, qui **précède** `e89fc517` ; sans la
  canonisation `-0.0f`, `-0.0f` et `+0.0f` font deux clés `memcmp`-différentes
  pour un pipeline identique → 175.
- `c8deeafe` contient `e89fc517` → les doublons fusionnent → 107.

La pré-création n'a donc **pas** réduit les 16 pics de premier usage : sur le
run `r1.log`, les 16 paires qui apparaissent dans `SLOWCREATE` ont toutes payé
leur première création **avant** d'être réchauffées (la ligne `planned pipelines
pre-created` suit la ligne `SLOWCREATE` de 1 à 8 lignes dans les 9 cas où elle
existe). C'est structurel : `precreate_planned` n'est appelé que depuis la
branche de succès de `pipeline_for` (`wgpu_backend.cpp:1656`), donc après le
pipeline qui vient de coûter 139-690 ms. Le gain réel est sur les clés
**suivantes** d'une paire déjà vue : 8 clés en 36,5 ms (~4,6 ms chacune) là où la
première coûte ~150 ms.

Ce qui reste à faire, et qui est chiffré : la première création de chaque paire
(16 sur la séquence mesurée, 2 957,6 ms au total) ne peut disparaître qu'en
pré-créant **avant** le draw qui la demande, donc en assemblant la paire au
moment où ses deux modules existent, ou en étalant ces créations hors des trames.
Le plan est la donnée dont ce travail a besoin, et il est maintenant écrit.

### A/B prévu pour isoler le plan : interrompu, et une collision à déclarer

Le protocole prévu était une seule variable — même DLL, plan vide contre plan
plein — pour séparer l'effet du plan de celui de la canonisation. Le run à plan
vide est complet (`16 SLOWCREATE`, `97 pipelines créés`, les six écritures
ci-dessus). Le run à plan plein a démarré (`112 keys loaded`, deux grappes de 8
pré-créées à 7,45 s et 7,68 s) mais s'est arrêté à **20,6 s** (`submit(frame):
exit`) : la capture a répondu `500`, et la comparaison 3 contre 16 SLOWCREATE
porte sur deux portions de route différentes. **Elle n'est donc pas une mesure**
et n'est pas citée comme telle.

La cause est une collision de verrou : j'ai pris `/root/Dev/ps3/console.lock` à
`02:04:32`, et l'agent LEGO l'a réécrit à `02:07:01` pendant mon run. Mon script
a ensuite arrêté un `Grove.exe` (pid 3584) qui pouvait être **son** application et
non la mienne. C'est signalé plutôt que dissimulé : la règle de partage impose un
seul agent à la fois, et je n'ai pas vérifié à qui appartenait le processus avant
de l'arrêter. La console est rendue, le verrou est à LEGO, et je n'y touche plus.

### Ce que le plan ne fait pas : il ne sort pas la création de la trame

Deux logs, même DLL, plans différents, mais **routes différentes** : le run à plan
vide a fait 1 455 000 draws en 39 trames avec 427 textures, celui à 96 clés
710 000 draws en 48 trames avec 1 153 textures. Leurs totaux d'à-coups ne sont
donc pas comparables, et je ne les compare pas.

Ce qui reste comparable est le **coût de compilation par paire**, qui est local :

| paire (vp/fp) | plan vide | plan 96 clés | écart |
|---|---|---|---|
| `1803b8cd…/d962a5a2…` | 514,7 ms | 523,3 ms | +8,6 |
| `f8d24087…/70ce6812…` | 639,2 ms | 690,0 ms | +50,8 |
| 13 autres paires communes | — | — | tous dans ±9 ms |

Et les horodatages disent pourquoi : pour `1803b8cd…/d962a5a2…`, la ligne
`planned pipelines pre-created` est à **100,941649** et le `SLOWCREATE` de la même
paire à **100,940535** — la pré-création est l'appel lent, elle ne le déplace pas.
Elle s'exécute **dans** le draw qui déclenche la paire, sur le thread RSX, donc
elle ne retire pas de temps de la trame : elle en ajoute, une fois, pour les clés
suivantes (8 clés en 36,5 ms, ~4,6 ms chacune).

Conclusion honnête : le correctif générique **prouvé** est la canonisation
`-0.0f` (175 → 107 clés distinctes sur la même séquence). Le plan et la
pré-création **fonctionnent** (fichier écrit, relu, paires réchauffées, 42 clés
pré-créées) mais **aucune mesure ne montre une réduction des à-coups** : les 16
premiers usages coûtent ce qu'ils coûtaient, et le réchauffement se paie dans une
trame. Pour retirer ces 16 pics, il faut soit étaler les créations hors des
trames (création asynchrone, ou une clé par trame au lieu de huit d'un coup),
soit enregistrer les mots SPIR-V dans le plan pour assembler les modules sans
draw. Les deux sont des changements mesurables, et aucun n'est déclaré correct
avant le run console qui les compare à extent égal.

## perf/bind -- bind group key and last-set memo (2026-12-12)

**Criterion:** creation/set cost per draw measured on the GPU path, before and
after, on the same sandbox in the same minute. Micro-bench
`tools/perf-bind/perf_bind_bench.cpp` (wgpu-native v29.0.1.1, Vulkan/RADV in
Harbor `perf-bind`, N=2224 draws, REP=20, three runs):

```
A create+set/draw        : best 17-21 us/draw
B string+map+set         : best 1.4-1.6 us/draw   (before, 04734e67)
C cle64+map+set          : best 0.8-1.1 us/draw   (after)
D C+memo dernier set     : best 0.8-1.3 us/draw, 0 skipped (dyn changes per draw)
```

The 64-bit FNV key (ring + 44 resource identities) replaces the ~352-byte
`std::string` key in `std::map`; the last-set memo (pass + key + dyn) skips a
redundant `SetBindGroup` and is invalidated at every `begin_pass()`. Gain
measured on Vulkan/RADV: ~0.6 us/draw. On the Xbox D3D12 backend the dominant
cost remains `SetBindGroup` itself (0.52 ms/draw measured in 0.8.15.0): that
number must be re-read on console with `PS3BASE_LEDGER_PROBE=1` and the new
always-on `perf-bind fenetre` counter window. Full build not run here
(`out/ppu/fw/disc` absent); syntax check on a minimal tree in Harbor: no
errors on the patched lines.
## perf/vslots (0.8.290.0) : entrelacement des vertex buffers, 8→1 SetVertexBuffer/draw

Base `04734e67` (branche `perf/vslots`). Le profil de `perf/prof`
(`docs/perf/profil-draws.md` §8.1) mesurait 0,92 µs/slot/draw en situation et
estimait −3,7 µs/draw pour 8→4 slots. En mode dense (défaut), chaque attribut
arrive déjà décodé en `float4` stride 16 (`DrawInputs::vertex[i]`,
`rsx_renderer.cpp:decode_vertices`) : l'entrelacement se fait donc dans le
backend wgpu, sans toucher aux shaders ni à la géométrie.

- `pipeline_for` (`wgpu_backend.cpp`) : en dense, UN `VertexBufferLayout`
  (arrayStride = N·16, attribut k à offset k·16, mêmes `shaderLocation`
  réelles 0,3,8,…). Le mode sparse garde le layout historique.
- `draw()` : les N flux sont entrelacés dans le staging du ring en UNE
  allocation alignée 256 (au lieu de N) et liés par UN
  `SetVertexBuffer(0)`. Flux manquant (edge-compute) = zéros répétés, comme
  le stand-in historique. Désactivé par `PS3BASE_WGPU_NO_VSLOTS=1` et
  automatiquement sous `ALIAS_SLOT`/`CONST_ATTR` (diagnostics par slot).
- Compteurs `vslots:` dans la fenêtre 5 000 draws : appels émis vs slots
  historiques, draws entrelacés, octets de padding évités.

Mesure A/B dans le bac `perf-prof` (RADV RX 6600, wgpu-native v29,
`tests/rsx_vslotsbench.cpp`, 2 224 draws, 5 reps alternées même minute,
charge ~29) — même séquence que `draw()` sur un hit de cache :

| config | historique | entrelacé | gain |
|---|---|---|---|
| 8 slots, 12 verts | 8,42 µs/draw (17 792 appels) | 4,13 µs/draw (2 224) | −51 % |
| 8 slots, 30 verts | 8,21 µs/draw | 4,90 µs/draw | −40 % |
| 4 slots, 12 verts | 3,33 µs/draw (8 896 appels) | 2,27 µs/draw (2 224) | −32 % |

Preuve readback : FNV-1a du target 1280×720 identique entre les deux modes
(8 slots : `88e5ad8e1f518383` ; 4 slots : `27a778e18528c383`), 0 erreur de
validation, 921 600/921 600 pixels non noirs. Le shader du harnais somme tous
les attributs dans la couleur : un mauvais stride/offset changerait le FNV.
`wgpu_backend.cpp` passe `g++ -fsyntax-only -std=c++20` dans le bac.
Non mesuré : le chemin Xbox/D3D12 (même code, autre backend wgpu) — à rejouer
sur console ; le run jeu complet du miroir (le backend est Windows/UWP à
cette base, les chiffres ci-dessus sont l'encodage wgpu-native, pas le titre).
## perf/uniform — constantes par draw mesurées en ns (04734e67)

- `t_bf_uniform_us` (handover : 0 us / 11 890 053 appels) est un
  artefact de troncature µs par appel ; la sonde ns
  `PS3BASE_UNIFORM_PROBE` mesure 2,35-3,00 us/draw reels
  (reserve 0,10, copie stage 2,15-2,73), banc perf_mirror Harbor RADV.
- `StageU` manuel sans zero-fill des trous d'alignement (actif) ;
  reutilisation de slot `PS3BASE_UNIFORM_REUSE` gatee, defaut OFF :
  +1,5 us/draw si contenu identique, -2,3 si variable (0 hit).
  Preuve : readback FNV identique `b8d44cde73ae5ce5` dans les 5
  variantes A/B, skipped=0. Voir docs/perf-uniform.md.

## perf/combine-v2 — vslots + uniform sur v1 (texupload exclue)

Base `perf/combine-v1` (`0d994d2c`), puis `perf/vslots` (`70365553`) et
`perf/uniform` (`91b5af05`). Conflits gardés : mirror corrigé + passes
dans `bind_for`/`pipeline_for` (cle exacte `BgKey`, memo invalide par
generation, StageU manuel avec zero des queues, `be_buf[44]`) ; de
`uniform` ne sont repris que la sonde ns et la reutilisation opt-in
`PS3BASE_UNIFORM_REUSE` (defaut OFF), adaptees a `be_push`. L'entrelacement
vslots est adapte au StageU manuel (repli WriteBuffer si alloc refusee).

**`perf/texupload` (`7c4d5e50`) volontairement exclue de combine-v2.**
Sa voie directe est prouvee sur RGBA8 (FNV identique, x2,94 sur le poste
upload du micro-banc), mais pas sur les deux autres formats directs :
(1) BGRA8 : l'ancien chemin convertit en RGBA8 (`texel_to_float` echange
R/B explicitement) alors que le patch stocke une texture BGRA8Unorm mais
la vue `bind_for` reste forcee en RGBA8Unorm — R/B inversés a l'echantillon,
pas une preuve d'identite ; (2) RGBA16F : l'ancien chemin clamp/quantifie
en RGBA8Unorm, le direct echantillonne des floats non bornes non quantifies
— couleur rendue differente par construction hors [0,1]. A reintegrer
seulement avec vue au format stocke (BGRA8 / sRGB coherent) + readback
rendu (pas seulement octets source) par format, ou en la limitant a RGBA8.

## perf/combine-v3 — correctifs audit combine-v2 (aacd4f32)

Base `perf/combine-v2` (`aacd4f32`). Cinq points de l'audit independant :

1. **BLOQUANT auto-echantillonnage** (`guard_sampled_before_draw`) : si
   l'entree de la passe du draw existe, `live_flush_pass` est appele MEME
   si `pass==null` (apres clear/flush/frontiere), puis copie `g.color` vers
   scratch et remplissage de `g_self_scratch` TOUJOURS. Avant, la sonde
   sortait sans scratch, `begin_pass` rouvrait et `bind_for` liait
   l'attachee comme texture (validation/abandon).
2. **MOYEN clears differes vs target-backed** (`bind_for`) : le pending de
   la cible LUE est materialise AVANT le bind
   (`live_materialize_shared_clears` : flush des passes partageantes
   d'abord, jamais avant leurs draws anterieurs). Meme regle cote garde
   cross-cible. Self-sampling exclu (deja en scratch).
3. **MOYEN StageU multi-fenetres** : recupere `perf/mirror` `e732ac37`
   (fenetres a taille exacte) : `ring_reserve(size, 0)`, binding declare
   exactement `size` octets copies, 4 tailles dans `BgKey` (45->49),
   compteur `Stats::undef_window_bytes` (invariant a zero), suppression
   de `g_stageu_zero_done` et du memset de queue. Banc : `audit-stageu`.
4. **MOYEN memo pipeline** : le fold est STOCKe pres du memo
   (`pipe_memo_fold`/`pipe_memo_fold2`) et compare tel quel ; avant,
   `memo_valid` refoldait a chaque hit, annulant le gain perf/pipe.
5. **FAIBLE** : `pit` invalide par `erase` ramene a `end()` (sonde NDC) ;
   cibles CMake ajoutees pour `index_bench`, `perf_mirror_bench` et
   `perf_bind_bench` (GPU, bloc wgpu-native comme `rsx_vslotsbench`).

**`perf/passes` appliquee** : le correctif ordre/clears etait encore non
commite dans son worktree (`first_seq`/`last_seq` + compteur global,
`live_ensure_order_ready`, `live_materialize_shared_clears`) ; adapte a
la main dans `begin_pass` (aucun flush quand cibles distinctes). Le
correctif mirror `e732ac37` etait deja pousse sur `origin`.

## perf/combine-v3 — fix regression pipeline + passes officiel + texupload sur + callcount

Cause racine prouvee (logs perf-alloc, A/A base) : `pipeline_for` appelait
`precreate_planned(k.vs,k.fs)` a CHAQUE creation reussie ; la pre-creation
drainait jusqu'a 8 cles du plan EN LIGNE, chacune incrementant
`g_pipe_created` (~1 creation/draw : 4 148/5 000, p50 explose). Le plan
`shader_cache/wgpu-pipeplan.bin` accumule entre runs amplifiait le phenomene.
Correctif : appel en ligne supprime ; drain borne HORS chemin draw
(`precreate_drain_one`, 1 cle/present_frame apres `flush_all_live`, curseur
global, saut des paires non cachees / formats lies incompatibles) ; compteurs
distincts `g_pipe_created` (total) / `g_pipe_created_ondemand` (draw seul) /
`g_pipe_warming` ; dedup au chargement du plan + borne 100 000 cles dans
`pipeplan_add` ; `PS3BASE_WGPU_NO_PIPEPLAN=1` desactive le drain.

**`perf/passes` `62d95df3` (officiel) reconcile** : l'adaptation manuelle v3
(`7c7b53d5`) couvrait seq/ordre ; ajout des ecarts officiels restants --
reset `first_seq/last_seq` au flush, tri chronologique (`first_seq`) dans
`flush_all_live`/`live_ensure_order_ready`/`live_materialize_shared_clears`,
Moyen 3 (`clear()` materialise immediatement si une passe vivante partage
la texture), Moyen 4 (garde auto-sample : `live_materialize_shared_clears`
avant la copie scratch, remplace le flush nu).

**`perf/texupload` `7c4d5e50` sur (sous-ensemble)** : voie directe seulement
si format decode deja wgpu 8 bits (RGBA8 prouve / BGRA8 si la vue suit
`BGRA8Unorm`) ET mapping identite ; RGBA16F garde la conversion historique
clamp/quantize en `RGBA8Unorm`. Ventilation create/convert/write + compteurs
direct/convertis. Porte documentee (`texupload_direct_format`) ;
`PS3BASE_WGPU_DIRECT_OFF` = A/B.

**`perf/callcount`** : pas de branche origin ; worktree local non committe
sur base v2 (`PS3BASE_CALL_PERF`, CSV par trame, stats par draw) porte en
version adaptee v3 (Begin/EndPass, Clear logique, SetBindGroup hit/miss/skip,
CreateBindGroup, SetVertex/IndexBuffer, SetPipeline, DrawIndexed, Submit/Poll/
WriteBuffer/WriteTexture gate par `call_any_on`). Chemin par defaut inchange
(branche statique).

Multi-thread : NON integre (mesure separee ulterieure).

**`perf/pipekeyfix` `1d9befb6` integre (cause racine COMPLETE)** :
`PipeKey::operator==` etait un memcmp sur sizeof=96 dont 4 octets de padding
de queue [92,96) non specifies -- `PipeKey k{}` les zero sous g++ mais laisse
des octets de pile sous clang (mesure : 12 paddings distincts, 556/624 records
du plan = doublons champ-par-champ). Le fold ignore le padding (bucket trouve),
`==` echoue, `pipeline_for` evince et recree (~1/draw). Correctif :
egalite champ par champ sur les 21 champs, `canon_padding()` zero [92,96),
`pipeplan_load` canonicalise + dedoublonne, `pipeplan_add` canonicalise ;
test `tests/pipekey_roundtrip.cpp` (100/100 rates avant, 0 apres, gcc+clang).
Combine au drain differe borne ci-dessus : les deux causes (precreate en
ligne + padding) sont fermees.

### Preuve A/B capture (perf-bind, RelWithDebInfo/clang, 3 470 draws x3 reps, charge hote ~30-38)

Base (`03d627dc...`, plan froid) : 147 pipelines / 10 000 draws, plan
144 cles dont 3 tails de padding != 0 ; p50 reps 29,5 / 21,9 / 21,7 us.
v3 (`0edbaccc`, plan froid) : 68 pipelines / 10 000 draws, plan 64 cles,
tails tous `00000000` ; run2 (plan charge, 64 cles) : toujours 68, p50
22,1 / 28,5 / 20,8 us vs base 21,7-29,5 us (bruit de charge d'hote, meme
minute). 0 erreur des deux cotes. Le compteur `pipelines created total
/on-demand` (`report_at_exit`, commit 4cb53c6c) distingue drain vs draw.
Objectif <= ~250/10 000 atteint avec marge (68).

### Combine-v4 (`perf/combine-v4` `02ddddc6`) : ubuild + bindlayout

`perf/ubuild` (`318a0988`, stores non temporels du bloc VP) et le WIP
`perf/bindlayout` (branche jamais poussee, stash `d6c257a2` partant de v3 ;
declarations anticipees `4ca8a348`, cle BG apres reparation `69e64931`,
masque decompile prioritaire `270dd17b`) integres sur v3 `6a34d5b2` (merge
sans conflit). `perf/mt2` vide (identique a v3) et `perf/mt` (`aca763dc`,
1,29x < seuil 1,3x) exclus.

Preuve A/B capture (bac `perf-alloc`, RelWithDebInfo/clang, `capture-
cutscene.gta` 3 470 draws, cache BG ON des deux cotes, entrelace v4/v3 x3,
rep0 jetee, charge hote ~30) : v4 p50 median 5,27 us/draw (p95 14,14) vs v3
6,49 (p95 14,85), ratio median 1,23x (paires 1,10 / 1,44 / 1,03) ; v3 reste
sous son 7,88 historique dans la paire 1 (5,60) -- fenetre plus calme que le
banc 6x8, a corroborer. bindlayout actif : 14,80 entrees/draw (vs 44 legacy),
stages bind 2,31 vs 3,05 et units 1,68 vs 2,11 us/draw ; ubuild present
(binaire, `PS3BASE_UBUILD_PROBE`). Pipelines created 68 des deux cotes,
0 erreur wgpu. Objectif 2x (<= 6,75 vs base 13,50) : 5,27 <= 6,75 atteint sur cette fenetre,
sans gonfler : le poste restant est `draw` (~15-16 us/draw des deux cotes).
