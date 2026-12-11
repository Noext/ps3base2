# `celp_handlers` — le journal de refus, enfin lu

Rôle : implémenteur. Livrables dans `/tmp/opencode/work/celp3/`. Le worktree
`/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite` n'a été que
**lu** : seul `git apply --check` y a été lancé (aucune écriture). Base au moment
de la rédaction : `ead9d244` ; `tests/celp_handlers.cpp` y est inchangé depuis
`24c0015a`.

Trou fermé, cité par `/tmp/opencode/fiches/etat-chantier.md:46-47` :

> Reste ouvert : `celp_handlers`, qui ne lit jamais le journal de refus -- budget
> de log a zero passe toujours 50/50.

Livrables :

| fichier | quoi |
|---|---|
| `celp3.patch` | le test, **seul fichier touché** : `tests/celp_handlers.cpp` (+148/−2) |
| `mutate.sh` | rejoue les trois mutations ci-dessous dans la copie |
| `out_*.txt`, `journal_*.log` | sorties et journaux des mesures |
| `before/`, `tree/` | copie de `HEAD` avant/après ; `applytest/` la même après `git apply` |

---

## 0. Ce qui a été lu

**`tests/bgdl_handlers.cpp`, le patron.** La capture ne passe pas par un fichier
temporaire ni par une redirection : `logging::mirror_to(log_path)` après
`vm::init` (`:132`), puis lecture du fichier. `mirror_to` (`log.cpp:40`) ouvre
le miroir en `"w"` ; `write()` (`log.cpp:76`) formate **un enregistrement par
ligne** (`<tag> <t> [<tid>] <canal>: <message>`), donc un `find` sur le texte du
fichier est un `find` sur des enregistrements. Le test de BGDL vérifie le canal,
le nom de l'export, `CELL_ENOSYS`, et **la valeur** `0x%08x` que son handler
imprime (`cellBGDL.cpp:175-178`), puis compte les lignes par appel.

**`tests/celp_handlers.cpp`, l'état d'avant.** 50 checks, aucun `ifstream`,
aucun `mirror_to` : les cinq clauses documentées portent sur le code de
retour, les écritures du buffer, l'indépendance aux arguments et le nom de
registre. Le journal n'était que **commenté** dans l'en-tête du handler
(`cellCelpEnc.cpp:64-67` : « budgeted at three lines per export »,
`warned.fetch_add(1) < 3` à `:84`, `LOG_WARN("cellCelpEnc", "<export>: … ->
CELL_ENOSYS")` à `:85`).

---

## 1. Le patch

`celp3.patch` ne touche que `tests/celp_handlers.cpp`. Aucun changement de
`CMakeLists.txt` n'est nécessaire : la cible lie déjà `runtime/src/log.cpp`
(`CMakeLists.txt:1543`) et `logging::mirror_to` est déclaré dans
`runtime/log.h`, atteint via `common.h` que le handler inclus tire.

Deux sections, aux deux moments où chacune a un sens :

**a) Le journal, avant les boucles.** Le budget est un `static std::atomic<int>`
**par export et par processus** : seul le premier appel de chaque export est
garanti d'être journalisé. La section appelle donc une fois chacun des dix
exports, puis relit le fichier :

- `!log.empty()` — le miroir a bien été capturé ;
- `warn_records == journal_calls` — dix premiers refus, dix enregistrements
  WARN, pas un de plus (c'est le check qui tombe à 0 avec un budget nul) ;
- par export, trois checks : **un** enregistrement porte la clé
  `"cellCelpEnc: <export>: "` ; il est de niveau `W` ; il nomme
  `CELL_ENOSYS`.

La clé garde son `": "` final : sans lui, la ligne de `cellCelpEncOpen`
satisfairait aussi celles de `cellCelpEncOpenEx` et `cellCelpEncOpenExt`.

**b) Le budget, après les boucles.** Chaque export a alors été appelé 7 à 8 fois
(les deux exports que ssx n'importe pas : 2 fois). La seconde lecture du journal
vérifie `lignes == min(appels, 3)` par export, le `3` **en littéral** et non
comparé à une constante du handler — la leçon de `spu91_test` (budget comparé à
lui-même) appliquée ici. Le nombre d'appels est compté par `call()` lui-même
(`call_counts()`), pas recopié à la main.

Comptes : **50 → 92 checks** (+42 = 2 globaux + 10 exports × 3 journal +
10 exports × 1 budget).

---

## 2. Avant / après

Même machine, même minute. La version d'avant est compilée à la main avec les
options de la cible CMake (`celp_handlers`, `CMakeLists.txt:1539-1547`) ; celle
d'après par la cible elle-même :

```
cd /tmp/opencode/work/celp3/before
g++ -std=c++20 -O2 -march=x86-64-v3 -ffp-contract=off -fno-strict-aliasing \
    -Iruntime/include -Iruntime/src -Iruntime/src/hle tests/celp_handlers.cpp \
    runtime/src/{memory,regions,mem,reservation,codewatch,symbols,backtrace_port,host,log}.cpp \
    -o /tmp/opencode/work/celp3/celp_handlers_base -lpthread -ldl
./celp_handlers_base
  celp_test: 50 checks, 0 failures                      # avant, handler intact

cd /tmp/opencode/work/celp3/tree
cmake --build build --target celp_handlers -j 4
./build/celp_handlers
  celp_test: 92 checks, 0 failures                      # après, handler intact
```

`ctest -R celp_handlers` : `100% tests passed, 0 tests failed out of 1`.

---

## 3. Mutation : le budget de log à zéro

Mutation demandée, dans `runtime/src/hle/cellCelpEnc.cpp:84` :
`fetch_add(…, …) < 3` → `< 0`. Recompilation de la seule cible, exécution.
`sh mutate.sh` rejoue tout (source restaurée par `cp` à la fin, `cmp` le
confirme) :

```
== pristine ==
pristine: celp_test: 92 checks, 0 failures | exit=0 | [FAIL] lines=0
== mutation: log budget 3 -> 0 ==
mut0: celp_test: 72 checks, 21 failures | exit=1 | [FAIL] lines=21
== mutation: log budget 3 -> 100 ==
mut100: celp_test: 92 checks, 8 failures | exit=1 | [FAIL] lines=8
== mutation: WARN -> INFO ==
mutinfo: celp_test: 92 checks, 11 failures | exit=1 | [FAIL] lines=11
```

| mutation (`cellCelpEnc.cpp`) | avant (50 checks) | après |
|---|---|---|
| budget `3 → 0` | **50 checks, 0 échec** — le trou | **21 échecs**, exit 1 |
| budget `3 → 100` | non mesuré (le budget n'était pas lu) | 8 échecs |
| `LOG_WARN` → `LOG_INFO` | non mesuré | 11 échecs |

Les 21 échecs du budget nul, nommés :

```
[FAIL] 0 WARN records for 10 first refusals: a refusal is named or it is silence
[FAIL] cellCelpEncQueryAttr refuses without naming itself in the journal
… (les dix exports)
[FAIL] cellCelpEncQueryAttr left 0 journal lines for 7 calls, the budget is 3
… (les dix exports ; OpenEx/OpenExt : « 2 calls, the budget is 2 »)
```

Le total passe de 92 à 72 checks dans cette exécution : `journal_check`
s'arrête au premier constat (l'enregistrement manque) et saute donc les deux
checks de niveau et de code pour chacun des dix exports. C'est voulu — un
message qui nomme l'export vaut mieux que trente lignes de bruit.

Les 8 échecs de `3 → 100` sont tous de la forme
`left 7 journal lines for 7 calls, the budget is 3` ; `OpenEx`/`OpenExt`
(appelés deux fois) passent, `min(2, 3) = 2`. Le budget est donc épinglé **des
deux côtés** : zéro et le surplus échouent.

Les 11 échecs de `WARN → INFO` : `0 WARN records for 10 first refusals` + dix
`is not a WARN record`.

---

## 4. Compilation et `git apply`

- La copie `/tmp/opencode/work/celp3/tree` est configurée par CMake ; l'absence
  de code lifté y exige trois stubs (aucun n'entre dans la cible de test) :
  `out/ppu/table.cpp`, `out/gen/spu/generated.txt`, `out/spu/spu_registry.cpp`.
  Cible seule : `cmake --build build --target celp_handlers -j 4`.
- `git apply --check` depuis le worktree, sur son HEAD courant `ead9d244` :

```
$ git apply --check --verbose /tmp/opencode/work/celp3/celp3.patch
Checking patch tests/celp_handlers.cpp...
check=0
```

- Le patch a aussi été appliqué pour de vrai sur une copie vierge
  (`applytest/`) : `git apply` exit 0, et le fichier obtenu est **identique
  octet pour octet** à celui qui a été compilé et mesuré.
- Le worktree n'a rien reçu : `git status --porcelain` y montre les mêmes
  quatre journaux non suivis qu'à l'ouverture de la session
  (`bgdl_test.log`, `reasons_test.log`, `rsx2_test.mirror.log`,
  `unresolved_import.log`) et deux fichiers modifiés par d'autres agents
  (`runtime/src/hle/cellUsbd.cpp`, `tests/refusal_handlers.cpp`) — aucun des
  miens.

---

## 5. Décisions et limites, explicitement

1. **La ligne porte `CELL_ENOSYS`, pas le littéral `0x80010003`.** Le texte du
   handler est `"… -> CELL_ENOSYS"` ; le test vérifie donc le nom et le label,
   et la **valeur** est épinglée juste à côté par les checks `r3 ==
   0xFFFFFFFF80010003` (extension de signe) que le test faisait déjà. Le
   handler de BGDL, lui, imprime `CELL_ENOSYS 0x%08x` (`cellBGDL.cpp:175-178`).
   Si le parent veut la même chose ici, c'est **une ligne de handler** —
   `#export ": " why " -> CELL_ENOSYS"` → `… " -> CELL_ENOSYS (0x80010003)"` —
   puis un `record.find("0x80010003")` dans `journal_check`. Je ne l'ai pas
   inclus : le patch reste test-only, donc applicable seul sans changer le
   journal que la session courante produit.
2. **Le budget `3` est un littéral du test.** C'est la contrepartie assumée :
   changer le budget du handler demandera de changer le test (comme le `8` de
   `spu91_test`). Sans cela, le budget n'était comparé à rien.
3. **La page d'audit de l'arbre ne porte pas encore ce constat.**
   `docs/conformite/audit/mutations-tests.md` a pour `celp` la mutation du code
   de retour (`27/50`, mordante) ; le trou du journal est consigné dans
   `/tmp/opencode/fiches/etat-chantier.md`. Si le parent veut que la page
   d'audit le cite, c'est un commit de docs, hors de ce patch.
4. **Écriture du journal de test.** Défaut `celp_test.log`, comme
   `bgdl_test.log` ; `ctest` l'écrit dans le répertoire de build, jamais dans
   l'arbre des sources.

---

## 6. Reproduire

```
cd /tmp/opencode/work/celp3
sh mutate.sh                       # pristine + 3 mutations, source restaurée
diff -u before/tests/celp_handlers.cpp tree/tests/celp_handlers.cpp | head
cd /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite
git apply --check /tmp/opencode/work/celp3/celp3.patch
```
