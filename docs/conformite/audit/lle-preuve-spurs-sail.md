# LLE — preuve `cellSpurs` / `cellSail` (les 75 imports sans handler HLE)

> **Mis a jour le 2026-12-11** : la moitie `cellSail` du titre est perimee.
> `libsail.elf` est dechiffre, declare dans `files.firmware` et charge par le
> port lego (`lift/ppu/table.cpp:69`, image 12) : ses **37/37** imports
> repondent en LLE. Les chiffres `cellSpurs` restent exacts — 47 imports, 9 avec
> un handler, 38 sans handler HLE, tous servis par `libsre` (47/47 LLE). Le
> « 75 imports sans handler HLE » vaut donc encore pour spurs (38) et plus pour
> sail (0).
> Source : `ports/ps3-port-lego-avengers/{port.json,lift/ppu/table.cpp}`,
> `console-map.json`.

Rôle : vérificateur. Aucune modification du dépôt, aucun build, aucun lancement de jeu.
Toutes les mesures ci-dessous sont des lectures et des commandes reproductibles, données
avec leur sortie. Worktree examiné : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`
(branche `hle-conformite`, HEAD `252181f8`). Répertoire de référence : `/root/Dev/ps3/ports/ps3-port-rc2`.

Note préalable : `refs/` de ce dépôt est un lien mort (`refs -> /root/Dev/ps3base/refs`,
cible absente). Les références RPCS3 utilisées par les fiches vivent en réalité sous
`/root/Dev/ps3/refs/`. `ref/nid_db.json` est présent dans l'arbre principal
(`/root/Dev/ps3/moteur/ps3base2/ref/nid_db.json`) mais absent du worktree ; c'est lui qui a
servi aux mesures.

---

## 0. Tableau de synthèse

| module | PRX | déchiffré | exports couverts | décision (fichier:ligne) | imports non couverts |
|---|---|---|---|---|---|
| `cellSpurs` | `fw/4.91/libsre.prx` (239 344 o) ; copie relogée `Game/fw/libsre.elf` dans les 3 ports | **oui** — ELF `7f454c46`, 2 `PT_LOAD` + `PT_PRX_REL` ; le `dev_flash` d'origine est un SELF `SCE\0` | 149 exports ; **47/47** NID importés par les jeux qui l'importent (rc2, ssx, lego) ; gate lift **PASS** (267 fonctions liftées, 0 miss/badopd/badtoc) | `audit/spurs.md:241-245` ; `audit/imports-restants.md:224` ; `scan/lle-path.md:95,243` | **0** (les 38 sans handler HLE passent en LLE) |
| `cellSail` | `fw/4.91/libsail.prx` (203 400 o) ; **aucune** copie dans un `Game/fw/`, **aucun** manifeste | **oui** — ELF `7f454c46`, 2 `PT_LOAD` + `PT_PRX_REL`, 0 TLS | 137 exports ; **37/37** NID importés par `lego` ; mais **0/137** présents dans la table liftée | `scan/sail-decision.md:252,384` = **« rien, maintenant »** ; `scan/lle-path.md:329` = LLE *en dernier* ; contredit par `audit/imports-restants.md:225` (« LLE décidé ») | **37** aujourd'hui (aucun PRX lifté) ; **32** de plus si `libsail` était lifté (§5) |

Les 75 = 38 imports `cellSpurs` **sans handler HLE** + 37 imports `cellSail` (aucun handler).
Mesure du 38, exactement : 47 NID `cellSpurs` distincts importés par rc2/ssx/lego, dont 9 ont un
`HLE_FUNC` dans `runtime/src/hle/cellSpurs.cpp` (15 handlers au total, 9 utiles) → 38 restants.
66 lignes d'import au total (rc2 31, ssx 9, lego 26).

---

## 1. `cellSpurs` — prouvé LLE, dans les trois jeux qui l'importent

### 1.1 Le PRX existe et il est déchiffré

```
$ ls -l /root/Dev/ps3/moteur/ps3base2/fw/4.91/libsre.prx
-rw-r--r-- 1 root root 239344 Nov 10 16:18 libsre.prx
$ head -c 16 fw/4.91/libsre.prx | xxd -p
7f454c46020201660000000000000000          # ELF, pas SCE
$ ls -l /root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external/libsre.sprx
-rw-r--r-- 1 postgres 700 114254 Feb 18  2025 libsre.sprx
$ head -c 4 .../libsre.sprx | xxd -p
53434500                                   # 'SCE\0' = SELF chiffré, la source
```

`libsre.prx` est donc bien le module firmware déchiffré, pas une copie de commodité :
`tools/inventory.py` le parse comme un ELF à part entière.

```
$ python3 tools/inventory.py /root/Dev/ps3/moteur/ps3base2/fw/4.91/libsre.prx \
      /root/Dev/ps3/moteur/ps3base2/ref/nid_db.json /tmp/opencode/inv/libsre-prx.json
exports: [('', 2), ('cellSync', 42), ('cellSheap', 18), ('cellOvis', 4),
          ('cellSpurs', 149), ('cellDaisy', 52), ('cellSpudll', 2)]
segments: LOAD 0x0/0x2e000, LOAD 0x2e000/0x3fe0, PT_PRX_REL 0x700000a4
```

Provenance de la copie liftée : `fw/4.91/libsre.prx` (base 0) et
`ports/ps3-port-rc2/Game/fw/libsre.elf` (base `0x32000000`) ne diffèrent que de 1 400 octets,
tous situés après `0x1D81F`, et ces octets sont exactement `0x00` → `0x32` en tête de mot :
c'est `prx_relocate` qui ajoute la base `0x32000000` aux pointeurs. Les deux fichiers font
239 344 o.

### 1.2 Il exporte tous les NID importés — 47/47, pas un échantillon

```
cellSpurs            unique imports  not exported by PRX
rc2                           31                0
ssx                            9                0
lego                          26                0
union des trois               47                0
```

Échantillon de 6, avec le contenu du descripteur lu dans le fichier (big-endian, texte
`0x0-0x2e000`, TOC `0x39ab0`) :

| NID | nom | opd | `code` | `toc` | importé par |
|---|---|---|---|---|---|
| `AA6269A8` | `cellSpursInitializeWithAttribute` | `0x31274` | `0x59f4` | `0x39ab0` | rc2, lego |
| `07529113` | `cellSpursAttributeSetNamePrefix` | `0x31244` | `0x53b0` | `0x39ab0` | rc2, lego |
| `16394A4E` | `_cellSpursTasksetAttributeInitialize` | `0x31724` | — | `0x39ab0` | rc2 |
| `EFEB2679` | `_cellSpursWorkloadAttributeInitialize` | `0x3130c` | `0x6f8c` | `0x39ab0` | rc2, ssx |
| `4E153E3E` | `cellSpursGetWorkloadInfo` | `0x314d4` | — | `0x39ab0` | rc2 |
| `6C960F6D` | `cellSpursGetSpuThreadId` | `0x31294` | — | `0x39ab0` | ssx |

Chaque opd porte du code (premier mot < fin du texte) et le TOC de libsre : ce ne sont pas des
descripteurs nuls.

### 1.3 Il est dans le manifeste de lift des trois ports

`port.json`, `files.firmware` (lignes 24-33), identique dans `ps3-port-rc2`, `ps3-port-ssx`
et `ps3-port-lego-avengers` :

```json
"firmware": ["liblv2","libsysmodule","libsre","libgcm_sys",
             "libfs","libvdec","libsmvd2","libspurs_jq"]
```

Manifestes dérivés, tous avec `libsre` :

- `ports/ps3-port-rc2/lift/images.json` → 9 images, dont `libsre` ;
- `recomp/images-gta.json`, `recomp/images-mc.json`, `recomp/images-rdr.json` → 9/9/9 images avec `libsre` ;
- lego : `docs/dev/0003-bac-extraction-lift-build.md:46`
  `lift: 9 image(s): lego, liblv2, libsysmodule, libsre, libgcm_sys, libfs, libvdec, libsmvd2, libspurs_jq`
  (67 097 fonctions, 526 imports, 781 exports — mêmes 9 images que rc2).

### 1.4 Il est chargé en LLE au run — la ligne de journal

Ligne de référence, dans ce worktree, sept runs identiques :

```
$ grep -n libsre gowa-runE.log
35: loader: loaded libsre (out-rdr/gen/reloc/libsre.elf) text 0x32000000-0x3202e000 toc 0x32039ab0 entry 0x00000000
36: prx: load '/dev_flash/sys/external/libsre.sprx' -> 0x23001000 (LLE, start 0x00000000)
37: prx: started 'libsre.sprx'
```

Pour `lego`, la même preuve est écrite, mais pas conservée sous forme de journal dans cet
arbre : `ps3-port-lego-avengers/docs/dev/0005-premier-boot.md:18` —

> `- `prx: load ... (LLE)` pour `libsysmodule`, `libgcm_sys`, `libsre`, `libfs` ;`

Corroboration que du code de libsre s'exécute : la trame d'abandon SPURS relevée par T2 est
`0x3200cb24`, et le module de politique `0x32023680` — deux adresses dans
`[0x32000000, 0x3202e000)`, le texte de libsre. (`current_tasks/ORCHESTRATOR-T2-FINDING.txt`.)

Honnêteté sur la force de la preuve, jeu par jeu :

| jeu | dans `files.firmware` | manifeste | ligne de journal LLE |
|---|---|---|---|
| rdr (hors des 4 inventaires ; 41 NID `cellSpurs` de plus dans `out-rdr`) | pas de `port.json` : manifeste écrit à la main | `recomp/images-rdr.json` | **oui**, 7 logs `gowa-run*.log:35-37` |
| lego | oui | 9 images (`0003:46`) | **oui**, citée dans `0005:18` (journal non conservé) |
| rc2 | oui | `lift/images.json` | **non** — déduite, pas relevée dans cet arbre |
| ssx | oui | port.json seul, pas de `lift/` dans le checkout | **non** |

L'absence de journal pour rc2/ssx est la seule faiblesse de cette moitié de la preuve. Elle ne
change pas la conclusion (le PRX est déclaré, le manifeste le contient, `prx.cpp:47` ne le
neutralise par aucun `ModuleOverride`), mais elle interdit d'écrire « mesuré » pour ces deux
jeux.

### 1.5 Le gate d'exports passe sur la vraie table liftée

```
$ python3 tools/check_export_coverage.py /root/Dev/ps3/ports/ps3-port-rc2/lift/ppu/table.cpp --root .
module         funcs lifted  miss rowmiss badopd badtoc impmiss
libsre           267   267     0     0     0     0      0
...
PASS: every exported function of every LLE module has lifted code
```

Les 149 lignes `cellSpurs` de `exports[]` (`table.cpp:56166`) portent toutes une image 3
(`libsre`) et leur opd vaut exactement l'opd du PRX **+ 0x32000000** (149/149 vérifiées, 0
exception) : la surface `cellSpurs` de la table liftée *est* `libsre.prx`.

`tools/check_lle_exports.py` dit « 149 mismatched » sur `libsre.prx` : c'est l'offset de
relocation, pas une erreur — 0 `missing`, 0 `zero-opd`, 0 `no-code` par ailleurs.

### 1.6 Conséquence : les 38 sont couverts, les 15 handlers sont morts

`resolve()` cherche un export d'image **chargée** avant tout handler HLE et le met en cache
(`runtime/src/ppu_runtime.cpp:227`, `:729`). libsre étant chargé au démarrage (0,067 s dans le journal rdr),
les 47 NID `cellSpurs` se résolvent en LLE, **y compris les 38 qui n'ont pas de handler**.
Les 15 `HLE_FUNC(cellSpurs, …)` de `runtime/src/hle/cellSpurs.cpp` ne s'exécutent que si
libsre manque — ce que `audit/spurs.md:241-245` dit déjà.

Le balayage a deux exceptions, nommées et mesurées dans le code : `cellGcmSetFlipHandler`,
`cellGcmSetVBlankHandler` (`:239-245`) et `sys_ppu_thread_get_id` (`:246-248`) forcent le HLE.
Aucune ne touche `cellSpurs` ni `cellSail`.

**Imports `cellSpurs` non couverts : 0.**

---

## 2. `cellSail` — le PRX existe, il n'est chargé par personne

### 2.1 Le PRX existe, il est déchiffré, il exporte les 37

```
$ ls -l fw/4.91/libsail.prx → 203400 ; head -c 16 → 7f454c4602020166…   # ELF
$ ls -l /root/Dev/ps3/donnees/devflash-out/dev_flash/sys/external/libsail.sprx → 84133, 'SCE\0'
$ python3 tools/inventory.py fw/4.91/libsail.prx ref/nid_db.json /tmp/opencode/inv/libsail-prx.json
exports: [('', 4), ('cellSail', 137)]
segments: LOAD 0x0/0x259d0, LOAD 0x259d0/0x16bc, PT_PRX_REL 0x700000a4   # 0 TLS
```

37/37 des NID importés par `lego` sont exportés (**0 manquant**) :

| NID | nom | opd | `code` | `toc` |
|---|---|---|---|---|
| `346EBBA3` | `cellSailMemAllocatorInitialize` | `0x2616c` | `0xb40` | `0x2eee0` |
| `17932B26` | `cellSailPlayerInitialize` | `0x268d4` | `0xe0ac` | `0x2eee0` |
| `BDF21B0F` | `cellSailPlayerBoot` | `0x268fc` | — | `0x2eee0` |
| `C044FAB1` | `cellSailDescriptorOpen` | `0x2675c` | — | `0x2eee0` |
| `34ECC1B9` | `cellSailPlayerOpenStream` | `0x266e4` | — | `0x2eee0` |
| `E535B0D3` | `cellSailPlayerStart` | `0x2668c` | `0x93a8` | `0x2eee0` |

TOC `0x2eee0` = celui que `scan/sail-decision.md:195` annonce. Descripteurs réels, dans le
texte `0x0-0x259d0`.

### 2.2 Il n'est dans aucun manifeste, donc il n'est pas chargé

```
$ grep -c sail recomp/images.json recomp/images-gta.json recomp/images-mc.json \
              recomp/images-rdr.json ports/ps3-port-rc2/lift/images.json
0 0 0 0 0
$ grep -rn '"libsail"' /root/Dev/ps3/ports/*/port.json | wc -l
0
$ ls /root/Dev/ps3/ports/*/Game/fw/libsail.elf
ls: cannot access …: No such file or directory
```

Aucune table liftée ne le contient :

```
$ tools/check_lle_exports.py ports/ps3-port-rc2/lift/ppu/table.cpp fw/4.91/libsail.prx cellSail
cellSail       137 exports: 0 ok, 137 missing, 0 zero-opd, 0 mismatched, 0 no-code
FAIL
```

Et les 9 images de `table.cpp` sont `rc2, liblv2, libsysmodule, libsre, libgcm_sys, libfs,
libvdec, libsmvd2, libspurs_jq` : `libsail` n'y a pas d'index.

`scan/prx-lle.json:484-487` donne pourtant `libsail.sprx` à `flag 0` (« LLE ; framework SAIL
du firmware ») : le flag de RPCS3 dit seulement « si le PRX arrive, il s'exécute ». Il ne le
fait pas arriver, et chez nous la garde `prx.cpp:47` ne charge que ce qui a un index d'image.

### 2.3 Ce qui se passe donc à l'appel

Premier appel d'un NID `cellSail` : `resolve()` → aucun export d'image chargée → `hle::find`
→ rien (0 handler `cellSail` dans tout `runtime/src/hle/`) → branche « unimplemented ».

**Correction d'une prémisse périmée : ce n'est plus `r3 = 0`.** Le code de cet arbre
(`runtime/src/ppu_runtime.cpp:1013-1028`) logue puis rend **`0x8001003F` (CELL_ENOSYS)** :

```cpp
1013:    if (!slot.warned.exchange(true)) {
1014:        LOG_WARN("import", "unimplemented %s::%s (0x%08x) r3=0x%llx r4=0x%llx", …);
…
1028:    ctx.gpr[3] = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(0x8001003Fu)));
```

Identique dans l'arbre principal (`/root/Dev/ps3/moteur/ps3base2/runtime/src/ppu_runtime.cpp:1025`).
Les fiches qui citent `ppu_runtime.cpp:941-945` et « `r3 = 0` » (`audit/spurs.md:207-208`,
`audit/imports-restants.md:259`, `scan/sail-decision.md:290`) décrivent un état antérieur.

Conséquence pratique : un appel `cellSail` ne ment plus, il échoue nommément
(`unimplemented cellSail::cellSailPlayerInitialize (0x17932b26)`) — mais **la fonctionnalité
est absente**. Et aucun journal conservé ne montre qu'un jeu l'appelle : `lego` traverse sa
cinématique d'intro et atteint son menu sans un seul appel (`docs/JOURNAL.md:9`, cité par
`sail-decision.md:38` et `:269`).

**Imports `cellSail` non couverts aujourd'hui : 37/37.**

---

## 3. `docs/conformite/decisions/` — ce qui y est, et ce qui n'y est pas

Le répertoire ne contient **qu'un fichier** :

```
$ ls docs/conformite/decisions/
ui-systeme.md        # prompts SaveData / MsgDialog / Osk, 5115 o
```

Aucun fichier de `decisions/` ne documente `cellSpurs` ni `cellSail` ; `ui-systeme.md` ne les
mentionne pas. `audit/imports-restants.md:220-222` le dit d'ailleurs explicitement :

> `docs/conformite/decisions/` ne contient que `ui-systeme.md`, qui traite des dialogues et ne
> dit rien du LLE.

Les décisions réelles vivent donc ailleurs, et voici la ligne exacte de chacune :

| module | fichier:ligne | ce que la ligne dit |
|---|---|---|
| `cellSpurs` | `docs/conformite/audit/spurs.md:241-245` | « `cellSpurs` et `cellSpursJq` ne sont pas notre HLE : leurs 149 + 63 exports vivent dans `libsre` et `libspurs_jq`, que le titre charge en LLE … les 15 handlers de `cellSpurs.cpp` sont du code mort » |
| `cellSpurs` | `docs/conformite/audit/imports-restants.md:224` | « `cellSpurs` \| 38 \| `libsre.sprx` \| 0 \| 66 lignes, toutes LLE \| LLE ; `cellSpurs` HLE ne couvre que 15 entrées » |
| `cellSpurs` | `docs/conformite/scan/lle-path.md:95` et `:243` | `libsre` = `cellSpurs` 149 … ; « Deja LLE et a y laisser » |
| `cellSpurs` | `docs/conformite/00-inventaire.md:40` | `cellSpurs` … `47/47` … risque « cosmétique » |
| `cellSail` | `docs/conformite/scan/sail-decision.md:252` | « ## 5. Décision : **rien** aujourd'hui » |
| `cellSail` | `docs/conformite/scan/sail-decision.md:384` | « **Décision : rien, maintenant.** Lampe témoin : la première ligne `unimplemented cellSail::` dans un journal de `lego` » |
| `cellSail` | `docs/conformite/scan/lle-path.md:329` | « `libsail` … Risque **eleve, en dernier** : depend de `cellPamf` 16, `cellDmux` 13, … » |
| `cellSail` | `docs/conformite/00-inventaire.md:49` | `cellSail` … `0/37` … « bloquant probable » |
| — | `docs/conformite/decisions/` | **rien** |

**Contradiction à corriger** : `audit/imports-restants.md:225` écrit pour `cellSail`
« LLE décidé (`scan/sail-decision.md`) ». C'est faux. `sail-decision.md:282-291` (« LLE écarté
**maintenant** ») et `:384` (« rien, maintenant ») disent l'inverse : LLE est la voie choisie
*plus tard*, pas décidée. La conséquence visible est exactement le « 37 imports qui tombent
encore » du même fichier, ligne 259.

---

## 4. La seule partie actionnable

### 4.1 `cellSpurs` : rien à faire

0 import non couvert, à condition que `libsre` soit dans `files.firmware` — il l'est dans les
trois ports concernés. Le seul travail serait de **retirer** `runtime/src/hle/cellSpurs.cpp`
(code mort) ou de l'aligner sur libsre ; ce n'est pas une couverture manquante.

### 4.2 `cellSail` : 37 imports absents, et 32 de plus si on lift `libsail`

Deux options, chiffrées.

**(a) Ne rien faire** (état actuel, conforme à `sail-decision.md:384`). Coût : les 37 imports
`cellSail` de `lego` rendent `0x8001003F` et loguent leur nom. Aucun run conservé ne montre
qu'ils sont appelés. C'est honnête et visible.

**(b) Ajouter `libsail` à `files.firmware`** (une ligne + `Game/fw/libsail.elf`). Le PRX couvre
les 37/37 ; mais `libsail` importe lui-même 90 fonctions, et **32 n'ont aucun fournisseur
aujourd'hui** — mesuré sur cet arbre, contre la table liftée de rc2 et les 485 couples
`HLE_FUNC(module, nom)` distincts du runtime :

| module importé par libsail | non couverts | fournisseur |
|---|---|---|
| `cellDmux` | 13 | aucun (ni PRX, ni handler) |
| `cellAdec` | 8 | aucun (0 handler `cellAdec` dans le runtime) |
| `cellApostSrcMini` | 5 | aucun (5 NID sans nom dans `nid_db`) |
| `cellVpost` | 4 | aucun |
| `cellMp4` | 1 | aucun (NID sans nom) |
| `cellSailAvi` | 1 | aucun (NID sans nom) |
| **total** | **32** | |

Les 58 autres sont servis : `sysPrxForUser` 19 (liblv2), `cellPamf` 16 (**18 handlers HLE
depuis `runtime/src/hle/cellPamf.cpp`**), `libvdec` 10, `sys_fs` 5, `cellSpurs` 4,
`cellSysmodule` 4.

`scan/sail-decision.md:213,234` chiffre « 48 sans fournisseur ». C'est périmé : à l'époque
`cellPamf` était compté sans handler (0), il en a 18 maintenant. L'écart 48 → 32 est
entièrement `cellPamf` (16).

**Conclusion actionnable** : `cellSail` n'est pas « fourni en LLE » — le PRX existe et couvre
la surface, mais il n'est lifté par aucun port, donc les 37 imports ne sont pas couverts. La
décision documentée est de ne pas le lifter tant que `cellDmux` (13) et `cellAdec` (8) n'ont
pas de fournisseur : 21 des 32 manquants sont ces deux modules, et ce sont eux qui font la
lecture vidéo.

---

## 5. Quatre affirmations périmées rencontrées, avec la mesure qui les corrige

| affirmation | où | mesure |
|---|---|---|
| « un import non implémenté rend `r3 = 0` » | `audit/spurs.md:207-208`, `audit/imports-restants.md:259`, `scan/sail-decision.md:290` | `ppu_runtime.cpp:1013-1028` rend `0x8001003F` (ENOSYS) et logue le nom ; idem arbre principal `:1025` |
| « `cellSail` : LLE décidé » | `audit/imports-restants.md:225` | `scan/sail-decision.md:252,384` : « rien, maintenant » ; `libsail` absent de `files.firmware` (0 occurrence) |
| « `libsail` : 48 imports sans fournisseur » | `scan/sail-decision.md:213,234,288` | 32 mesurés ; `cellPamf` est passé de 0 à 18 `HLE_FUNC` |
| (bonus) « `libsre` = moteur regex » | `scan/prx-lle.json:529` | libsre exporte `cellSpurs` 149, `cellDaisy` 52, `cellSync` 42, `cellSheap` 18, `cellOvis` 4, `cellSpudll` 2 — aucun export de regex |

---

## 6. Ce qui manque pour clore la preuve à 100 %

1. **Un journal de `lego`** contenant `prx: load '/dev_flash/sys/external/libsail.sprx'`.
   Il prouverait que le titre demande le module (via `sys_prx_load_module` ou
   `cellSysmoduleLoadModule(0x1d)`), et donc que la ligne de `port.json` aurait un effet.
   Aujourd'hui, aucun journal de `lego` n'est conservé dans cet arbre.
2. **Un journal de `rc2` et de `ssx`** avec `loaded libsre … (LLE)`, sur le modèle des
   `gowa-run*.log` de rdr. Le manifeste suffit à la déduction, pas à la mesure.
3. Le déclencheur de `sail-decision.md:384` (première ligne `unimplemented cellSail::`) n'est
   pas encore apparu dans un run documenté : la décision « rien » tient, mais elle tient par
   absence de mesure, pas par mesure.

---

## Sources exécutées

```
tools/inventory.py fw/4.91/libsre.prx  ref/nid_db.json /tmp/opencode/inv/libsre-prx.json
tools/inventory.py fw/4.91/libsail.prx ref/nid_db.json /tmp/opencode/inv/libsail-prx.json
tools/check_export_coverage.py ports/ps3-port-rc2/lift/ppu/table.cpp --root .
tools/check_lle_exports.py ports/ps3-port-rc2/lift/ppu/table.cpp fw/4.91/libsre.prx  cellSpurs
tools/check_lle_exports.py ports/ps3-port-rc2/lift/ppu/table.cpp fw/4.91/libsail.prx cellSail
grep -n libsre gowa-run*.log ; head -c 16 fw/4.91/*.prx | xxd -p
```

Inventaires d'imports des quatre jeux (source des 38 et des 37) :
`/tmp/opencode/inv/{rc2,ssx,lego,gta}.json`, produits par `tools/inventory.py` sur chaque
`EBOOT.elf` et consommés par `tools/conformite_map.py --game`.

Tables liftées lues : `ports/ps3-port-rc2/lift/ppu/table.cpp` (référence),
`ps3base2/out-{gta,mc,rdr}/ppu/table.cpp` (contrôle : 149 lignes `cellSpurs`, 0 `cellSail`
dans les trois). Ces trois tables portent 60 NID `cellSpurs` distincts dont 26 n'apparaissent pas dans les
inventaires (union des deux ensembles : 73). Ce sont d'autres révisions des titres (l'inventaire
du quatrième port, `gta`, cite 12 modules et 116 imports, aucun `cellSpurs`). Les 60 NID sont
exportés par `libsre.prx` (0 manquant), donc la conclusion ne dépend pas de cet écart.
