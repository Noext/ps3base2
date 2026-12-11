# redisp — réintégration du patch « import non résolu » sur le HEAD courant

Date : 2026-12-11. Arbre de référence : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`
à `HEAD = b3b93408` (« codes d'erreur: huit constantes fausses, et un verificateur qui ne
verifiait rien »). Arbre d'intégration : `/tmp/opencode/work/redisp/tree`.

Livrable : `/tmp/opencode/work/redisp/redisp.patch` (403 lignes, 6 fichiers).

---

## 1. Application et conflit

`git archive HEAD | tar -x` dans `/tmp/opencode/work/redisp/tree`, puis commit local de
référence `7a2311e` pour que le diff final soit calculé contre HEAD et non contre l'arbre
de travail.

`git apply --reject /tmp/opencode/work/disp/disp.patch` :

```
Applied patch runtime/include/runtime/hle.h cleanly.
Applied patch runtime/src/hle_unresolved.cpp cleanly.
Applied patch runtime/src/ppu_runtime.cpp cleanly.
Applied patch runtime/src/thread.cpp cleanly.
Applied patch tests/unresolved_import.cpp cleanly.
Applying patch CMakeLists.txt with 1 reject...
Rejected hunk #1.
```

**Un seul conflit, dans `CMakeLists.txt`.** Le hunk s'ancrait sur

```
add_test(NAME error_codes COMMAND error_codes)

add_executable(commerce2 tests/commerce2.cpp)
```

Or le HEAD courant a gagné entre les deux le bloc `error_codes_ref` (le vérificateur
Python qui compare les constantes à `refs/rpcs3`, `CMakeLists.txt:1218-1230`). Le contexte
avait donc disparu, pas le point d'insertion.

Résolution : le bloc `unresolved_import` est inséré juste après
`add_test(NAME error_codes COMMAND error_codes)`, et `error_codes_ref` est laissé intact
derrière lui. C'est la position d'origine du patch, à la ligne près ; seul le voisin
suivant a changé. Différence avec le patch d'origine : une ligne d'index
(`86afd09..c5590d7` au lieu de `f1bc3c7..f1fe13d`) — les 12 lignes ajoutées sont
identiques au caractère près.

Aucun autre fichier n'est touché : `git status` après application donne exactement les
6 fichiers du patch. Rien n'a été pris dans la version courante d'un fichier non concerné,
parce qu'aucun n'était concerné.

Point vérifié au passage : `runtime/src/ppu_runtime.cpp` inclut **déjà** `runtime/hle.h`
(ligne 8), donc l'appel `hle::unresolved_import(...)` n'a pas besoin d'un include
supplémentaire. `thread.cpp` reçoit le sien du patch.

---

## 2. Compilation

**CMake ne peut pas configurer cet arbre** : `CMakeLists.txt:216` s'arrête sur

```
CMake Error at CMakeLists.txt:216 (message):
  No generated PPU code in /tmp/opencode/work/redisp/tree/out/ppu.
```

Le code PPU est lifré depuis le disque du jeu et n'est jamais versionné ; l'archive
`git` ne le contient donc pas. Ce n'est pas un défaut du patch — c'est le cas de tout
checkout neuf de ce dépôt.

Les cibles ont donc été compilées à la main en reproduisant **exactement** leur définition
de `CMakeLists.txt` : mêmes sources, mêmes `target_include_directories`, mêmes
`PS3BASE_ARCH_FLAGS` (`-march=x86-64-v3 -ffp-contract=off -fno-strict-aliasing`), et
`CMAKE_CXX_STANDARD 20`. Scripts : `/tmp/opencode/work/redisp/build.sh` (patché) et
`build_base.sh` (baseline, mêmes flags).

Vérifications de compilation supplémentaires :

- `runtime/src/ppu_runtime.cpp` et `runtime/src/thread.cpp` : `-fsyntax-only` propre
  (`ppu_runtime.cpp` réclame `-Iruntime/src/lv2` pour `syscall_table.h`). Les deux
  fichiers modifiés compilent.
- `runtime/src/hle_unresolved.cpp` et `tests/unresolved_import.cpp` : **zéro warning** en
  `-Wall -Wextra`.
- `hle_unresolved.cpp` tombe dans le glob `runtime/src/*.cpp` (`CMakeLists.txt:154`) et
  n'est dans aucun `REMOVE_ITEM` : il est donc bien lié dans `ps3base`, pas seulement
  dans le test.
- `tools/check_no_dup_symbols.sh` : `gowa_stubs: no known duplicate definitions`.

---

## 3. Comptes exacts

| cible | source (`CMakeLists.txt`) | checks | échecs | exit |
|---|---|---|---|---|
| `unresolved_import` | nouvelle, l.1224 | **24** | **0** | 0 |
| `np` | l.1442 `tests/np.cpp` | 145 | 0 | 0 |
| `np_restants` | l.1450 | 154 | 0 | 0 |
| `np3_handlers` | l.1458 | 64 | 0 | 0 |
| `netctl` (`cellNetCtl`) | l.1280 `tests/cellNetCtl.cpp` | 141 | 0 | 0 |
| `sysutil_handlers` | l.1561 | 211 | 0 | 0 |

Total : **739 checks, 0 échec**.

Sortie du nouveau test, telle quelle :

```
W import: unimplemented cellSail::cellSailPlayerInitialize (0x1a2b3c4d) -> CELL_ENOSYS 0x80010003, lr=0x8008dead, r3_in=0x11 r4_in=0x22, unresolved #1
W import: unimplemented cellCelpEnc::cellCelpEncOpen (0x55667788) -> CELL_ENOSYS 0x80010003, lr=0x00112233, r3_in=0x55 r4_in=0x66, unresolved #2
W import: unimplemented sys_net::? (0xdeadbeef) -> CELL_ENOSYS 0x80010003, lr=0x0badf00d, r3_in=0x77 r4_in=0x88, unresolved #3
W import: at test exit: 3 import(s) answered CELL_ENOSYS -- no lifted export and no handler
unresolved_import: 24 checks, 0 failed
```

Les 24 checks couvrent : la valeur exacte (`0x80010003`) et son extension de signe dans
r3 ; `0x8001003F` en négatif (présent nulle part) ; `r3 != 0` ; une ligne et un compteur
pour deux appels sur le même slot ; un deuxième slot = un deuxième compte ; un nom vide
rendu `?` ; le résumé qui porte le compte ; et l'égalité
`nombre de lignes "-> CELL_ENOSYS" == unresolved_import_count()`, qui est l'invariant sur
lequel un rapport s'appuie quand il cite le compte au lieu de grepper.

---

## 4. Non-régression : A/B sur la même machine

Baseline = HEAD sans patch, extrait du même commit `7a2311e`, compilé avec les mêmes
flags, lancé à la suite du patché. Les sorties sont comparées après normalisation de
l'horodatage et du PID (`^[A-Z] +[0-9.]+ \[[0-9]+\] `) puis de la base guest
(`vm: guest base 0x…`, qui est de l'ASLR).

```
np: IDENTICAL to baseline
np_restants: IDENTICAL to baseline
np3_handlers: IDENTICAL to baseline
netctl: IDENTICAL to baseline
sysutil_handlers: IDENTICAL to baseline
```

Aucune ligne de log de ces cinq cibles ne change, et aucun check ne change de valeur. Le
patch ne touche que `ppu_runtime.cpp` (non lié par ces cibles), `thread.cpp` (non lié non
plus) et une déclaration ajoutée dans `hle.h`.

---

## 5. Patch livré

```
/tmp/opencode/work/redisp/redisp.patch     403 lignes, 6 fichiers
  CMakeLists.txt
  runtime/include/runtime/hle.h
  runtime/src/hle_unresolved.cpp        (nouveau, 110 lignes)
  runtime/src/ppu_runtime.cpp
  runtime/src/thread.cpp
  tests/unresolved_import.cpp           (nouveau, 158 lignes)
```

Contrôle de round-trip : une archive fraîche de HEAD dans
`/tmp/opencode/work/redisp/verify`, `git apply --check` puis `git apply` :

```
APPLIED CLEAN
```

et `diff -r` entre l'arbre vérifié et l'arbre d'intégration ne produit **rien** : le
patch reconstruit exactement l'état testé. Il n'y a pas de rustine manuelle hors patch.

---

## 6. Ce qui change pour un import non résolu

Le chemin concerné est le dernier `if` de `call_import_inner` : `st` n'est ni `kLle` ni
`kHle` — pas d'export lifré, pas de handler.

### Le code

| | avant (HEAD) | après |
|---|---|---|
| r3 | `0x8001003F` | `CELL_ENOSYS` = `0x80010003` |
| nature | sentinelle inventée, une au-dessus de `CELL_ENOLICENT` (`0x8001003E`), absent de toute énumération | code SDK, « The feature is not yet implemented » |
| cohérence | divergeait du chemin syscall du **même** dispatcher, qui renvoie déjà `lv2::CELL_ENOSYS` (`ppu_runtime.cpp:1113`) | un dispatcher, une réponse |

`0x8001003F` vient du projet prédécesseur (`refs/ps3recomp/.../ppu_hle.cpp:187-211`,
`CELL_ERROR_ERROR`), pas de la console. Le patch le documente et le test le pin en
négatif.

### Le log

Avant, une ligne par slot, qui **ne disait pas la réponse** et dont le `r3=` était
l'entrée de l'appelant :

```
unimplemented cellSail::cellSailPlayerInitialize (0x1a2b3c4d) r3=0x11 r4=0x22
```

Après, toujours **une seule ligne par slot d'import** (pas par appel, pas par module —
`slot.warned` reste le verrou), et elle porte le code, l'appelant et un ordinal :

```
unimplemented cellSail::cellSailPlayerInitialize (0x1a2b3c4d) -> CELL_ENOSYS 0x80010003, lr=0x8008dead, r3_in=0x11 r4_in=0x22, unresolved #1
```

Les entrées sont renommées `r3_in`/`r4_in` : l'ancien `r3=` se lisait comme la réponse.
Le nombre de lignes `-> CELL_ENOSYS` et `hle::unresolved_import_count()` sont le même
entier par construction (même `exchange` sur le même compteur).

### La ligne de synthèse — la seule vraie addition de volume

Nouveau : `thread.cpp` appelle `hle::unresolved_import_report()` à la sortie du processus
et dans `status_dump()`, à côté de `syscall_error_report`.

- N > 0 : `W import: at process exit: N import(s) answered CELL_ENOSYS -- no lifted export and no handler`
- N = 0 : `I import: at process exit: no import reached CELL_ENOSYS`

`LOG_INFO` n'est pas filtré par le niveau (`runtime/include/runtime/log.h:20`), donc un
titre sans aucun import non résolu gagne malgré tout **une ligne INFO par sortie de
processus et par status dump**. C'est une mesure explicite (« 0 » est une réponse, le
silence n'en est pas une) et non un défaut, mais c'est le seul changement de log qui
touche tous les titres, y compris ceux qui n'atteignent jamais la branche : à garder en
tête si un relevé compare des volumes de log avant/après.

### La mémoire guest

Inchangé : la branche n'écrit que `ctx.gpr[3]`. Ni l'ancienne ni la nouvelle ne touche une
structure de l'appelant, et le test ne prend aucune mémoire guest pour que ce contrat soit
vérifiable par construction.

---

## Commandes

```sh
# arbre
mkdir -p /tmp/opencode/work/redisp/tree
git -C .../hle-conformite archive HEAD | tar -x -C /tmp/opencode/work/redisp/tree
cd /tmp/opencode/work/redisp/tree && git init -q . && git add -A && git commit -qm baseline

# application
git apply --reject /tmp/opencode/work/disp/disp.patch   # 1 rejet: CMakeLists.txt
# (bloc unresolved_import réinséré après add_test(NAME error_codes ...))
rm -f CMakeLists.txt.rej

# compilation et tests
/tmp/opencode/work/redisp/build.sh
cd build && ./unresolved_import && ./np && ./np_restants && ./np3_handlers \
  && ./netctl && ./sysutil_handlers

# patch
git add -A && git diff --cached 7a2311e > /tmp/opencode/work/redisp/redisp.patch
```
