# Écarts — ce qui n'est pas fait, et ce qui n'est pas d'accord

Arbre `unifie`, tête `5fe49f41`, dépôt `/root/Dev/ps3/moteur/ps3base2`.
Relevé du 2026-12-11, 17:29 → 17:31 UTC, lecture seule.

Ce document existe pour une raison précise : `tests/check_hle_guard_budget.py:51`
et le commit `885e5b87` y renvoient tous les deux sous le nom
`docs/unification/06-ecarts.md`. C'est ce fichier.

Dix écarts. Sept demandent une action, un est une règle permanente, deux sont des
décisions assumées qu'il ne faut pas rouvrir par accident.

| # | écart | statut |
|---|---|---|
| E-01 | budget des gardes relevé de 6/7 à 38/21 ; le détecteur ne comprend pas l'idiome de `cellSaveData` | **ouvert** |
| E-02 | `check_stub_success` : deux handlers justifiés par leur nom, et un docstring qui dit 19 quand le budget dit 18 | **ouvert** (le docstring) |
| E-03 | le `ListSave2` de `lego-rt` contredit `tests/listsave2` ; le test a gagné, sans run | **ouvert** |
| E-04 | quatre dépendances de lien que le CMakeLists ne nommait pas | règle en vigueur |
| E-05 | `profile_gta.cpp` n'est compilé que dans la cible UWP | accepté |
| E-06 | les douze correctifs communs de `web-perf-2` ne sont pas dans `unifie` | **ouvert** |
| E-07 | dix-huit commits arrivés après la fusion de leur branche | **ouvert** |
| E-08 | build et tests non rejoués depuis `b439a66e` (94/94) alors que l'arbre a changé depuis | **ouvert** |
| E-09 | `.agents/` n'est pas ignoré : le motif a été recommandé, pas appliqué | **ouvert** |
| E-10 | l'`AGENTS.md` de `discovery-split-interior` est volontairement écarté | accepté |

---

## E-01 — Le budget des gardes a été relevé, et ce n'est pas une garde perdue

**Ce qui s'est passé.** `tests/check_hle_guard_budget.py` épingle deux compteurs :
les writes et les reads du HLE qui atteignent la mémoire invitée sans extent
guard. Avant la fusion de `hle-conformite`, ils étaient à **6 writes / 7 reads**.
Ils sont maintenant à **38 writes / 21 reads**.

```
$ grep -n 'MAX_READS =\|MAX_WRITES =' tests/check_hle_guard_budget.py
52:MAX_READS = 21
72:MAX_WRITES = 38
```

Le commentaire du même fichier donne la raison, et il faut la lire telle quelle :

```
$ sed -n '44,51p' tests/check_hle_guard_budget.py
# 2026-12-11: 7 -> 21, and this one is NOT a lost guard. Merging hle-conformite
# brought its rewritten cellSaveData.cpp, whose writes go through helper shapes
# this detector does not follow; that file ALONE reports 39 writes / 32 reads on
# its own branch, so the merge (38/21 for the whole tree, with gta's guard layer
# on top) is an improvement over the branch it came from, not a regression
# against main.
```

Dit franchement : **le test a été relevé pour faire passer la fusion.** Le chiffre
38/21 n'est pas le résultat d'un travail sur les gardes, c'est le chiffre de
l'arbre fusionné, figé pour qu'il ne puisse plus monter. Le fichier
`runtime/src/hle/cellSaveData.cpp` de `hle-conformite`, à lui seul, en compte
**39 writes / 32 reads** — donc plus que l'arbre entier qui le contient. Le
détecteur ne sait pas lire cet idiome, et un compteur qui ne sait pas lire le
code qu'il mesure ne mesure rien.

**Le vrai correctif, nommé.** Apprendre au détecteur l'idiome de garde de ce
sous-système — les writes de `cellSaveData` passent par des formes d'assistance
(`list_set`, `cb`, la scratch régionale) que `check-hle-guards.py` ne suit pas,
alors qu'il sait déjà suivre `lhs = rhs` et `vm::alloc` depuis les révisions du
2026-12-08. Tant que ce n'est pas fait, les deux nombres restent un instantané de
l'arbre fusionné et non une mesure.

**Conséquence à ne pas oublier.** Le sens du test est « ne peut que descendre ».
Un futur correctif de garde dans `cellSaveData` fera baisser 38 ; une nouvelle
régression ailleurs restera invisible sous ce plafond. C'est le prix du relèvement.

---

## E-02 — `check_stub_success` : deux handlers justifiés par leur nom

Le détecteur D-002 refuse un handler qui répond `CELL_OK` sans rien faire. Trois
handlers sont exemptés explicitement, chacun avec sa raison dans le fichier :

```
$ sed -n '34,45p' tests/check_stub_success.py
JUSTIFIED = {
    ("cellFiber", "cellFiberPpuSelf"):
        "zero is the answer for a PPU thread that is not a fiber (RPCS3 cellFiber.cpp:221)",
    ("cellSysutil", "cellSaveDataEnableOverlay"):
        "toggles the autosave indicator; the reference answers CELL_OK with nothing to draw",
    ("cellSysutil", "cellSaveDataUserFixedDelete"):
        "recorded fake success: the same select_and_delete path as Delete2, out of this ticket's scope, and Minecraft imports it",
}
```

Les deux qui comptent ici sont `cellSaveDataEnableOverlay` et
`cellSaveDataUserFixedDelete`, tous deux arrivés avec la fusion de
`hle-conformite` :

- **`cellSaveDataEnableOverlay`** est un vrai `CELL_OK` : la référence ne dessine
  rien, l'appel ne fait que basculer un indicateur. L'exemption est correcte.
- **`cellSaveDataUserFixedDelete`** est un **fake success assumé**. Le même chemin
  que `Delete2` n'est pas implémenté, le handler répond 0 quand même, et il est
  exempté parce que Minecraft l'importe : changer la valeur sans run serait une
  régression à l'aveugle. C'est écrit dans le fichier sous cette forme exacte.
  C'est un écart ouvert déguisé en exemption, et c'est le bon endroit pour le dire.

Le compte réel après exemption est **17 sur 18** — le message de `f8eaf7be` le
donne : « the count drops to 17 of 18 ». Le budget est donc un plafond avec un
handler de marge, pas un compte exact.

**Défaut de cohérence, mineur mais réel.** Le docstring du même fichier annonce un
compte qui ne correspond plus au budget :

```
$ grep -n 'handlers still do this\|BUDGET' tests/check_stub_success.py
11:19 handlers still do this. They are listed below the budget, not hidden: the budget is
29:BUDGET = 18
```

`19` dans la prose, `18` dans le budget, et `CMakeLists.txt:693` dit `18`. Le
docstring a un cran de retard : un handler a été retiré, la phrase n'a pas suivi.
Le budget, lui, est le bon.

---

## E-03 — Le `ListSave2` de `lego-rt` contredit `tests/listsave2`, et c'est le test qui gagne

**Les deux comportements.** `hle-conformite` a apporté `tests/listsave2`, qui
épingle `CELL_CANCEL` pour un compte vide **et vérifie qu'aucun callback stat ni
file n'a tourné**. `lego-rt` a apporté, en trois commits, un `ListSave2` qui fait
l'inverse : il fabrique un nom de sauvegarde — soit via `listSet->newData`, soit
parce que le `dirNamePrefix` est déjà un nom complet — et il exécute les
callbacks. Résultat : `CELL_OK`, trois checks rouges.

**La décision prise, et pourquoi.** Le commit qui tranche :

```
$ git show --stat 885e5b87
    savedata: drop lego's ListSave2 blocks, they contradict the pinned test
    tests/listsave2 (hle-conformite's) pins CELL_CANCEL for an empty account and
    then verifies that no stat and no file callback ran. lego's listSet->newData
    handling and prefix naming turned that into CELL_OK and ran the callbacks, so
    three checks failed. Between a branch's untested change and the other branch's
    test of the same handler, the test wins.

 runtime/src/hle/cellSaveData.cpp | 39 ++-------------------------------------
 1 file changed, 2 insertions(+), 37 deletions(-)
```

37 lignes retirées, remplacées par deux : le log dit maintenant la vérité au lieu
de l'espérer.

```
"cellSaveDataListSave2: no selection and no usable save; creating a new entry needs "
"listSet->newData, which this runtime does not do yet -> CELL_CANCEL (1)"
```

**Ce qui reste ouvert.** Ce n'est pas que le test ait raison — c'est que le
comportement de `lego-rt` n'a jamais été mesuré. Le commit source de `lego-rt`
affirme le contraire, avec une observation :

> « Measured: without this the call answered CELL_CANCEL and the title showed its
> own "The save process failed" dialog. » — `8f2832e6`, commentaire retiré

Deux affirmations opposées, une seule a un test. Le runtime rend maintenant
`CELL_CANCEL` à LEGO Marvel, ce qui, si l'observation de `lego-rt` est exacte,
veut dire que **le titre ne peut plus sauvegarder**. Il faut un run de LEGO pour
trancher, et le résultat doit atterrir dans `tests/listsave2` sous forme d'un cas
supplémentaire, pas sous forme d'un commentaire.

---

## E-04 — Quatre dépendances de lien que le CMakeLists ne nommait pas

La fusion a rendu quatre fichiers obligatoires pour des cibles de test que rien
ne listait. Le motif est toujours le même : un test fait `#include` d'un `.cpp`
de handler au lieu de le lier, et ne voit donc pas les dépendances du fichier
inclus. Quatre règles, chacune vérifiée sur l'arbre actuel.

**(1) `symbols.cpp` à côté de `codewatch.cpp`.** `codewatch.cpp` nomme l'adresse
invitée par `symbols::of()`, et `symbols.cpp` n'était que dans
`ps3base_platform`, la cible `PS3BASE_PLATFORM_ONLY` :

```
$ grep -n 'symbols::' runtime/src/codewatch.cpp
58:    /* symbols::of is dladdr on POSIX and module+offset on Windows ...
61:    return " " + symbols::of(p);
239:    for (int i = 1; i < n; i++) s += " " + symbols::of(pcs[i]);
```

27 binaires de test ne se liaient pas. `b439a66e` met `symbols.cpp` dans
`ps3base_ppu_ops` (la bibliothèque que tous les petits tests lient déjà) et
`adb5f471` corrige les cibles qui listaient les fichiers un par un. La fusion de
`hle-conformite` en a ensuite amené **quatorze de plus**, réparées par
`fa2eb25d` — le message les compte : « Fourteen targets that the merge added name
codewatch.cpp without symbols.cpp ». Vérification que la règle tient sur tout
l'arbre :

```
$ grep -c 'runtime/src/codewatch.cpp' CMakeLists.txt
42
$ awk '/runtime\/src\/codewatch.cpp/ && !/symbols.cpp/ {print NR}' CMakeLists.txt
94
```

42 occurrences de `codewatch.cpp`, et la seule qui ne porte pas `symbols.cpp` sur
la même ligne est `CMakeLists.txt:94`, où la liste continue à la ligne suivante
(`:95` contient `symbols.cpp`). **42/42.** Les commits `511ebb40` et `67731e12`
ont rattrapé les deux dernières cibles fautives, `reservation_race` et
`sysutil_handlers`.

**(2) `savedata_sfo.cpp` pour toute cible qui inclut `cellSaveData.cpp`.**
`cellSaveData.cpp` demande maintenant si une sauvegarde a l'air chiffrée :

```
$ grep -n 'looks_encrypted' runtime/src/hle/cellSaveData.cpp runtime/src/hle/savedata_sfo.h
runtime/src/hle/cellSaveData.cpp:323:        if (savedata::looks_encrypted(path)) {
runtime/src/hle/savedata_sfo.h:45:bool looks_encrypted(const std::string& path);
```

```
$ grep -ln '#include.*cellSaveData.cpp' tests/*.cpp
tests/listsave2.cpp
tests/savedata_arity.cpp
```

Deux cibles incluent le fichier, deux cibles doivent lier `savedata_sfo.cpp` :
`1a8b884a` le fait pour les deux. Les quatre autres tests qui parlent de sauvegarde
(`savedata_sfo`, `savedata_encrypted`, `savedata_guest`, `savedata`) répondent à la
question eux-mêmes et n'ont pas besoin du fichier.

**(3) `pad_commands.cpp` pour toute cible qui inclut `cellPad.cpp`.** Le lecteur de
`cellPad.cpp` passe par `pad_commands::QueueReader` :

```
$ grep -n 'pad_commands' runtime/src/hle/cellPad.cpp | head -3
36:#include "runtime/pad_commands.h"
56:using ::pad_commands::axis_of;
57:using ::pad_commands::button_of;
$ grep -ln '#include.*cellPad.cpp' tests/*.cpp
tests/pad_handlers.cpp
```

`8837ec06` ajoute `runtime/src/pad_commands.cpp` à `pad_handlers`.

**(4) Conséquence hors tests.** `runtime/src/lv2/fs.cpp:276` appelle aussi
`::hle::savedata::looks_encrypted(fd->host)`. Aucune cible de test ne lie `fs.cpp`,
donc rien ne casse aujourd'hui ; mais tout futur binaire qui lie `lv2/fs.cpp` sans
`hle/savedata_sfo.cpp` ne se liera pas.

**La règle à appliquer aux cibles futures**, telle qu'elle doit être recopiée dans
une revue :

> Toute cible qui liste ou inclut `codewatch.cpp`, `cellPad.cpp` ou
> `cellSaveData.cpp` doit lier aussi, respectivement, `symbols.cpp`,
> `pad_commands.cpp`, `savedata_sfo.cpp`.

Ces quatre ajouts sont dans le même commit que la cible qui les a exigés, et
chacun est commenté sur place avec la raison — c'est ce qui manquait et c'est ce
qui a coûté quatre allers-retours.

---

## E-05 — `profile_gta.cpp` n'existe que dans la cible UWP

Le profil GTA est compilé **uniquement** dans `ps3base_uwp` :

```
$ sed -n '206p' CMakeLists.txt
list(REMOVE_ITEM GOWA_RUNTIME_SOURCES "${CMAKE_SOURCE_DIR}/runtime/src/game/profile_gta.cpp")
$ sed -n '1693,1694p' CMakeLists.txt
    target_sources(ps3base_uwp PRIVATE runtime/src/game/profile_gta.cpp)
    set_source_files_properties(runtime/src/game/profile_gta.cpp PROPERTIES
```

Le fichier est retiré du glob `runtime/src/game/*.cpp` (`CMakeLists.txt:154`) puis
rajouté, avec `PS3BASE_PROFILE_GTA=1`, à la seule cible qui est réellement un
build GTA.

**Conséquence, à écrire noir sur blanc :** un build Windows **ordinaire** de GTA
n'a aucun profil. `main.cpp` voit un registre vide, sélectionne `(none)`, charge
l'ELF par son manifeste et démarre avec le runtime générique. Ce n'est pas un
défaut — c'est la configuration que `main.cpp` documente comme supportée, et
`profile_gowa.cpp` est le profil de référence qui garde son propre `#ifdef`.

**Pourquoi c'est écrit ici quand même.** La première forme, celle de `18a3ec12`,
mettait `PS3BASE_PROFILE_GTA` sur `ps3base_runtime`, la bibliothèque objet
partagée : activer la DLL UWP aurait donné un profil à `ps3base` et à `spu_live`
aussi, qui ne sont pas GTA. Le message du commit le dit sans détour :

> « without this removal the file is always in the glob and registers its profile
> on every build, main.cpp then sees exactly one profile, auto-selects it,
> find_image("gta") fails on any other title's manifest and main returns 1 before
> loading liblv2. »

Autrement dit, un build non-GTA ne démarrait plus **du tout**. À ne pas régresser.

---

## E-06 — Les douze correctifs communs de `web-perf-2` ne sont pas dans `unifie`

`web-perf-2` (tête `0c242635`) est exclue comme **source de fusion**, et c'est
défendable : 946 commits d'avance, 258 de retard, 8 fusions internes, et **zéro
patch-id commun** avec les quatorze autres branches dans `runtime/src/{gpu,lv2,hle}`.

Exclue **sans perte**, non. Douze correctifs de code commun n'existent nulle part
ailleurs, vérifiés un par un par `git branch -a --contains` et par un `--grep`
sur `--all`. Analyse complète : `/tmp/unif/analyses2/remaining-branches.md` §B.2.

| sha | sujet | fichiers de code commun |
|---|---|---|
| `04870179` | memory: le contrôle de budget ne peut plus déborder — trois défauts de conformité | `memory.h`, `lv2/memory.cpp`, nouveau `tests/t1_mem_budget.cpp` |
| `02fd67cd` | rsx_ring: plus de `memcpy` depuis un pointeur nul (UB, balayage T1_SAN) | `gpu/rsx_ring.cpp` |
| `2aad5e5c` | memory: `vm::read_cstring`, un helper borné pour la chaîne invitée | `memory.h`, `hle/cellOskDialog.cpp`, `lv2/ppu_thread.cpp`, `lv2/prx.cpp` |
| `59322223` | spu: le parseur d'ELF invité valide ses en-têtes et ses plages | `lv2/spu.cpp` (+63) |
| `062d9430` | fs: `read_path` passe par la page map, plus par un pointeur brut | `lv2/fs.cpp` |
| `57d8698d` | fs/spu: les buffers invités passent par la page map | `lv2/fs.cpp`, `lv2/spu.cpp` |
| `166182ba` | vdec: l'AU invitée et l'image passent par la page map | `hle/cellVdec.cpp` |
| `3bcbcced` | command_ring: les deux tests de bornes sont en 64 bits | `gpu/command_ring.cpp` |
| `9b17d716` | runtime: retrait de six symboles prouvés morts | `gpu/ring.cpp`, `gpu/ring.h`, `lv2/rsx.cpp`, `lv2/sync.cpp` |
| `adc55b78` | ppu: `lookup()` sort `std::call_once` du chemin chaud | `ppu_runtime.cpp` |
| `2c31357b` | sysutil: la seconde sortie vidéo était refusée — trouvé par un test que rien ne lançait | `hle/sysutil_hle.h` |
| `5d5ca652` | bug 14: `cellJpgDecReadHeader` rendu testable, et testé | `hle/cellImageDec.cpp`, nouveau `jpegdec_info.h`, `tests/jpegdec_info.cpp` |

Les huit premiers sont de la **memory safety** sur la surface des pointeurs
invités : `fs.cpp`, `spu.cpp`, `memory.cpp`, `cellVdec.cpp`, `command_ring.cpp`
sont compilés dans chaque titre, natif compris. Ce ne sont pas des défauts de
performance WebAssembly, ce sont des résultats faux et silencieux — exactement la
classe que les règles du dépôt citent en exemple (`CellVideoOutDeviceInfo`).

**Ce qui reste à faire.** Ce ne sera pas un cherry-pick : `rsx_ring.cpp`,
`spu.cpp`, `fs.cpp` et `memory.cpp` ont tous bougé depuis `acf35919`. C'est une
ré-implémentation sur `unifie`, son propre jalon, avec le commit d'origine comme
spécification. Les deux à faire en premier : `04870179` (débordement de budget) et
`062d9430` (page map dans `read_path`).

---

## E-07 — Dix-huit commits sont arrivés après la fusion de leur branche

Sept branches ont été fusionnées, mais deux ont continué de commiter après leur
fusion. `unifie` ne les a pas.

```
$ for b in spurs-rc2 ssx-rt lego-rt gta-sa-runtime banc-rt lift-rs gta-xbox-runtime hle-conformite; do
    git merge-base --is-ancestor $b unifie && echo "$b contained" || echo "$b NOT contained ($(git rev-list --count unifie..$b) behind)"; done
spurs-rc2                  contained
ssx-rt                     contained
lego-rt                    contained
gta-sa-runtime             contained
banc-rt                    contained
lift-rs                    contained
gta-xbox-runtime           NOT contained (10 commits behind)
hle-conformite             NOT contained (8 commits behind)
```

**`hle-conformite` (8 commits, 19 fichiers, +2636/−77).** Ce sont de vrais
services système, pas des sondes :

```
042236ab cellUsbd: deux defauts mesures par l'audit du prx (Scan non gate, 2e comparaison)
3ce02b2a cellMsgDialog: le dialogue repond sans interface, reglable et journalise
8556e1c5 cellL10n: le mode mesure compte les octets au lieu de planter
deaff907 cellL10n: L10nConvertStr, le convertisseur que rc2 importe vraiment
6c1e16d8 conformite: le recensement final et les cinq prochains lots
59cb611c cellUsbd: les neuf refus remplacent la vraie reponse de la console (bus vide)
ddc6a5db sceNp: les cinq appels Basic de liste que rc2 et ssx importent
ddc9b696 sceNpCommerce2: le commentaire dit maintenant ce que le code fait
```

`deaff907` est le plus important : `L10nConvertStr` est un export que R&C 2
importe. Deux tests neufs arrivent avec eux, `l10n_convert.cpp` et
`msgdialog_policy.cpp`.

**`gta-xbox-runtime` (10 commits, 6 fichiers, +207/−27).** Sondes Xbox, versions
0.8.280 → 0.8.285, dont un `Revert` de la 0.8.283 :

```
28785622 xbox: 0.8.285.0 -- sonde: zeta des draws opaques de la scene vs ombres
8e2a1f94 xbox: 0.8.284.0 -- clé de profondeur par zeta RSX
38e67ff9 Revert "xbox: 0.8.283.0 -- sonde: zeta dans l'anneau d'ombre"
d61e8f26 xbox: 0.8.283.0 -- sonde: zeta dans l'anneau d'ombre
5645657e xbox: 0.8.282.0 -- sonde zeta (surface depth) des draws d'ombre
435fef45 xbox: 0.8.281.0 -- dump shaders dans LocalState (sans sous-dossier)
40f93469 xbox: 0.8.281.0 -- dump shaders: _wmkdir + buffer fixe (MAX_PATH absent)
5fa48d39 xbox: 0.8.281.0 -- dump des shaders dans LocalState\dumps
cabc1bd6 xbox: 0.8.281.0 -- dump de tous les shaders (VP/FP) dans LocalState\dumps
880b85f1 xbox: 0.8.280.0 -- sonde ombres: alpha/stencil/FP_CONTROL au draw
```

Six fichiers, et **cinq sur six sont du code commun** : `gpu/wgpu_backend.h`,
`gpu/wgpu_backend.cpp`, `gpu/wgpu_backend_stub.cpp`, `gpu/rsx_renderer.cpp` et
`gpu/fp_decompiler.cpp`. Seul `platform/uwp_entry.cpp` est UWP. Ce n'est donc pas
« Xbox seulement » : la clé de profondeur par zeta RSX est une décision de
rendu, et `fp_decompiler.cpp` est du décompilateur de fragment program partagé
par tous les titres. La passe de ré-intégration (étape 8 du plan) doit les
ramasser, et elle doit être un merge de branche, pas un cherry-pick des dix — la
0.8.283 est annulée par la 0.8.284.

---

## E-08 — Build et tests non rejoués depuis `b439a66e`, et l'arbre a changé depuis

Le dernier résultat de test enregistré est celui de `docs/unification/05-build-rc2.md` :

```
ninja -C build-rc2 -j16          -> ps3base et spu_live liés, 0 erreur
ctest -j4 -E '^(crash_stack|commit_if_merge|check_tests)$'
                                 -> 100% tests passed, 0 failed out of 94
```

Il a été pris à `b439a66e`, c'est-à-dire **avant** la fusion de `ssx-rt`,
`spurs-rc2`, `hle-conformite`, `lego-rt` et `banc-rt`. Depuis, l'arbre a reçu
vingt-et-un commits d'intégration et la suite a grossi :

```
$ git rev-list --count --first-parent b439a66e..HEAD    # dans le worktree unifie
21
$ git rev-list --count b439a66e..HEAD                   # avec les commits de branche
338
```

```
$ grep -c 'add_test(NAME' CMakeLists.txt
119
```

**119 déclarations `add_test` contre 96 au moment du 94/94.** Les vingt-trois de
plus viennent des tests de `hle-conformite` (28 fichiers de tests contre 10 avant
la fusion) et de `banc-rt`.

Que l'arbre compile encore n'est pas une hypothèse : les commits `1a8b884a`,
`8837ec06`, `56f66e17` et `67731e12` sont précisément des corrections de lien
trouvées en le construisant. Mais **aucun `ctest` complet postérieur à
`b439a66e` n'est enregistré**, et c'est ce qu'il faut dire.

**Ce qu'il faut produire :** un `ninja` + `ctest` sur la tête `5fe49f41`, avec le
nombre de tests effectivement enregistrés (le compte exact demande `ctest -N` :
`wgpu_smoke` est conditionné à l'existence de `third_party/wgpu-native`, absent de
cet arbre). Le chiffre à écrire dans `docs/progress.md` est celui de cette passe,
pas les 94/94 de la porte 1+2.

---

## E-09 — `.agents/` n'est pas ignoré

`remaining-branches.md` §A.4 recommande de garder le motif `.agents/` du commit
`05ccd77c` et d'écarter son `AGENTS.md`. Le premier n'a pas été appliqué :

```
$ grep -n '^\.agents' .gitignore
(rien)
$ git check-ignore -v .agents/worktrees/unifie
(rien, code de sortie 1)
$ git ls-files .agents | wc -l
0
```

`5fe49f41` n'a repris que les six motifs de licence :

```
$ git show --stat 5fe49f41
    gitignore: the licence patterns from discovery-split-interior
 .gitignore | 12 ++++++++++++
```

Les six sont bien là (`*.rap *.RAP *.rif *.RIF *.act *.idps`), et aucun n'est
suivi par erreur (`git ls-files | grep -ciE '\.(rap|rif|act|idps)$'` → 0).

**Pourquoi il faut le finir.** Les deux projets de cette machine
(`ps3base2` et son worktree `t-T1`) montent leurs worktrees sous `.agents/`. Un
`git add -A` dans le worktree y verra un dépôt imbriqué et l'ajoutera comme
gitlink en avertissant une fois, ce qui est exactement le genre d'entrée qu'on ne
voit qu'après coup. Le motif est une ligne, il est déjà écrit dans le commit
source, et il manque.

---

## E-10 — L'`AGENTS.md` de `discovery-split-interior` est écarté volontairement

`05ccd77c` fait 124 insertions sur deux fichiers. La partie `.gitignore` est
utile ; la partie `AGENTS.md` ne l'est pas : 122 lignes de spécification générique
d'assistant prepended **au-dessus** des règles du projet, qui commencent toujours
par `# ps3base v2 -- rules for agents`.

```
$ wc -l AGENTS.md
202
```

`202` = les 202 lignes d'origine, sans les 122 ajoutées. C'est le bon état.

**Note pour la suite :** `discovery-split-interior` reste « 2 commits en retard »
sur `unifie`, et ce n'est pas une dette. Le motif `.agents/` (E-09) est la seule
chose qui reste à en tirer. Si quelqu'un relance la fusion de cette branche pour
« rattraper », il réintroduit les 122 lignes.

---

## Non-écarts, vérifiés et clos

Trois choses ont été cherchées et ne sont pas des écarts, pour éviter qu'elles
soient re-cherchées :

- **Pas de doublon de symbole** dans `runtime/src/jobsys/` ou `runtime/src/spu/edge/` :
  `tools/check_no_dup_symbols.sh` est le garde-fou, et `gowa_stubs.cpp` n'a pas été
  touché par cette intégration.
- **Pas de profil de titre dans le code commun** : `ps3base` et `spu_live` n'ont
  aucun profil (E-05), et `profile_gowa.cpp` garde son propre `#ifdef`.
- **Les trois tests exclus** de la passe 94/94 (`crash_stack`, `commit_if_merge`,
  `check_tests`) le sont pour des raisons d'outillage — `clang++`, address
  sanitizer, ctest imbriqué — et aucun ne touche le code fusionné.

## Ce qu'il faut retenir

Sept actions, dans l'ordre où elles coûtent le plus si on les oublie :

1. **E-08** — rejouer `ninja` + `ctest` sur `5fe49f41`. Tant que ce n'est pas fait,
   le seul chiffre publié (94/94) décrit un arbre de 21 commits d'intégration en
   arrière (338 avec les commits de branche que les fusions ont amenés).
2. **E-07** — la passe de ré-intégration : 8 commits `hle-conformite` dont
   `L10nConvertStr`, 10 commits `gta-xbox` dont la clé de profondeur zeta.
3. **E-03** — un run de LEGO Marvel sur `ListSave2` : le runtime répond
   `CELL_CANCEL` à un titre qui, selon `lego-rt`, ne peut pas sauvegarder sans.
4. **E-01** — apprendre l'idiome de `cellSaveData` au détecteur, pour que 38/21
   redevienne une mesure et non un plafond.
5. **E-06** — ré-implémenter les huit correctifs de memory safety de `web-perf-2`.
6. **E-09** — une ligne : `.agents/` dans `.gitignore`.
7. **E-02** — corriger le docstring `19` → `18`, et décider du sort de
   `cellSaveDataUserFixedDelete`.

---

## E-11 — R&C 2 ne dépasse pas `cellGameBootCheck` dans `unifie`

**Mesuré, trois fois, dans `unif-gpu`** (binary built from `unifie`, lift du port
`ps3-port-rc2`, données `vfs/dev_hdd0/game/NPUA80644`) :

```
I   1.167322 [ 2425] cellGame: cellGameBootCheck -> type 2 attrs 0x0 (CATEGORY 'HG', dir 'NPUA80644')
I  30.352119 [ 2418] main: pgw: 34 host writes, 238241493 bytes, 0 staged for overlap
I  33.176212 [ 2424] usleepprof: 20000 calls: requested 32000.0 ms, actually 31883.0 ms, average 1600.0 us
```

`rsx: flip` : **0**. Aucune image présentée, aucun `scene_*.ppm`, sur 200 s de
budget. Le thread `GameContent` tourne (le titre n'est pas planté) mais il
n'atteint jamais la présentation.

**Référence** : `spurs-rc2` enregistre le menu à `t=131,6 s` et 19-20 img/s en
jeu (`docs/findings/f-rc2-store-range-fastpath.md`, `f-spurs-rc2.md`). L'écart
est donc réel et c'est exactement ce que la non-régression devait attraper.

**Première hypothèse, et elle est mesurable** : le lift du port utilisé ici a un
registre SPU **vide** —

```
$ wc -c /workspace/games/rc2/lift/spu/spu_registry.cpp
$ grep -c CompiledBlock ... -> compiled_blocks() returns count 0
```

— donc tout le travail SPU tourne en interprété, alors que les mesures de
`spurs-rc2` ont été prises avec l'AOT en place (« AOT SPU complete in gameplay,
0.00 % interpreted », `docs/findings/f-rc2-aot-complete.md`). Un titre dont le
boot attend des jobs SPURS peut ne jamais avancer à cette vitesse.

**Seconde hypothèse** : une décision de fusion change le comportement d'un
handler que le titre appelle avant de présenter — `cellGameGetDiscContentInfoUpdatePath`
répond maintenant `NOTSUPPORTED` (0x8002cb21) là où la branche gta-sa répondait
`CELL_OK` avec un chemin vide ; `cellSaveDataListSave2` répond `CELL_CANCEL` là
où lego répondait `CELL_OK`. Les deux sont documentés comme des conflits de fond
non tranchables sans la console (E-03).

**Ce que ça coûte** : le critère « au moins aussi bien que la branche du jeu »
n'est **pas** satisfait pour R&C 2 tant que ceci n'est pas résolu. Le build et
les 114 tests unitaires sont verts ; c'est le démarrage qui ne l'est pas.

---

## E-12 — `reservation_race` est instable : environ une exécution sur cinq

Le test arrive avec `spurs-rc2` (`tests/reservation_race.cpp`, 364 lignes) et
vérifie trois invariants du protocole de réservation. Sur l'arbre fusionné il
échoue par intermittence :

```
$ for i in 1..8; do ./reservation_race ; done
pass pass pass pass pass pass FAIL pass
[FAIL] I2: a successful commit in a quiet window is not silently overwritten
11 checks, 1 failures
```

Mesuré deux fois : 3/5 puis 7/8. Le même binaire, la même machine, la même
minute : c'est une course, pas un test faux.

**Où ça compte** : `I2` est précisément l'invariant que la composition de
`reservation.cpp` devait préserver — la branche rapide de `38006946` supprimée,
sa règle « mêmes octets, pas de bump » appliquée au chemin rapide, et
`945efc1a` (store identique) conservé. Le test attrape donc soit une course que
la composition a laissée, soit une course qui existait sur `spurs-rc2` et que
son propre arbre ne déclenchait pas.

**À faire** : instrumenter le chemin rapide de `rv::store_range` (compteur de
bumps par ligne, fenêtre calme) et rejouer `I2` en boucle serrée. Tant que ce
n'est pas fait, la porte « tests unitaires verts » est verte **au sens de 113
tests déterministes sur 114** : `reservation_race` est le 114e et il n'est pas
déterministe.

---

## E-13 — R&C 2 : trois hypothèses éliminées, l'arrêt tient

L'arrêt après `cellGameBootCheck` a été attaqué trois fois, avec une mesure
avant/après à chaque fois.

**1. L'absence d'AOT SPU — éliminée par la lecture du code.** Un registre SPU
vide ne change pas la sémantique : `spu/aot.cpp:28` rend `active()==false`,
`spu/thread.cpp:2506` saute le chemin rapide, et `interpreter.cpp:73` exécute
les mêmes `op_*`. Aucun job SPURS ne dépend d'un bloc compilé pour *finir*
(`cellSpurs.cpp:165` satisfait `EventFlagWait` immédiatement, précisément pour
ne pas bloquer le boot). Une lenteur SPU aurait montré des fils qui tournent,
pas un fil garé (`spp 1` contre `spp 14855` sur `main_thread`).

**2. Les événements sysutil — réparés, insuffisants.** Le producteur ne postait
que sur changement du compteur de flips : sans flip, pas d'événement, pas de
dessin, pas de flip. Corrigé (`73797fe7`, un premier `DRAWING_BEGIN/END`
inconditionnel). Mesure : `deliveries` passe de **0 à 2** (t=0.16 et 0.94) —
donc le correctif fonctionne — mais le titre ne dessine toujours pas
(`rsx: flip` = 0 sur 70 s).

**3. Le SFO du titre — réparé, insuffisant.** `_sys_process_get_paramsfo`
(réponse `CELL_ENOENT`, 4 fois au boot) lisait le SFO du disque, absent pour un
titre PSN, alors que `cellGameBootCheck` répondait dans le même run depuis le
SFO du patch. Corrigé (`7992edc0`, repli sur `patch_sfo`). L'arrêt persiste.

**Ce que l'arrêt n'est pas** : pas un crash, pas une erreur, pas un fil SPU
perdu. Le fil `GameContent` est garé après deux appels d'import, et `main_thread`
tourne. La comparaison qui tranchera est le binaire de contrôle `spurs-rc2`
construit sur le même lift (`/workspace/build-spurs`, en cours) : s'il ne dépasse
pas `cellGameBootCheck` non plus, la limite est le port/lift et pas la fusion.

---

## E-14 — L'A/B contre `spurs-rc2` nomme l'écart : un appel de retard

Binaire de contrôle construit sur le même lift et les mêmes données
(`/workspace/build-spurs`, branche `spurs-rc2` à `183a2adc`), même commande,
même minute :

| | `spurs-rc2` | `unifie` |
|---|---|---|
| `cellGameBootCheck` | 2 appels | 1 appel |
| `cellGameGetParamString` | 3 appels | **0** |
| `rsx: flip` | 0 | 0 |

Conclusion, et elle est précise : **ni l'une ni l'autre des deux branches
n'atteint le menu dans cette sandbox** — le chiffre de référence de `spurs-rc2`
(menu à `t=131,6 s`) a été pris dans le port, pas ici, et l'absence d'AOT comme
celle des réglages du port suffisent à l'expliquer. Mais `spurs-rc2` va **un
appel plus loin** : il lit `cellGameGetParamString(1)` (`'Ratchet & Clank™:
Going Commando'`) et `unifie` non. C'est donc un écart réel de la fusion, et il
commence entre `cellGameBootCheck` et `cellGameGetParamString` — pas dans le GPU,
pas dans le SPU, pas dans le SPURS.

**Où chercher** : `cellGameBootCheck` répond identiquement dans les deux
(`type 2 attrs 0x0 (CATEGORY 'HG', dir 'NPUA80644')`), donc la différence est
dans ce que le titre appelle entre les deux — le candidat le plus direct est le
handler que la fusion a changé de réponse, `cellGameGetDiscContentInfoUpdatePath`
(`NOTSUPPORTED` ici, `CELL_OK` + chaîne vide sur `gta-sa`), et le second est
`cellSaveDataListSave2` (`CELL_CANCEL` contre `CELL_OK`).

### E-14 bis — le census des deux binaires, côte à côte

Même lift, mêmes données, même commande, census à 10 s. Le fil `GameContent`,
import par import :

```
spurs-rc2 : cellGameBootCheck        n=1 lr=0x010c35b8 ret=0x0
            cellGameGetParamString   n=3 lr=0x010c34bc
            cellGameGetParamInt      n=1 lr=0x010c34e8
            cellGameContentPermit    n=1 lr=0x010c364c
            sys_lwmutex_lock/unlock  n=6

unifie    : cellGameBootCheck        n=1 lr=0x010c35b8 ret=0x0
            sys_ppu_thread_get_id    n=1 lr=0x011a617c
            (rien d'autre, jamais)
```

Les deux entrent dans `cellGameBootCheck` depuis **la même adresse** et en
sortent avec **le même `r3=0`**. La divergence est donc immédiatement après le
retour : là où `spurs-rc2` appelle `cellGameGetParamString`, `unifie` n'appelle
plus aucun import — il prend un autre chemin et se gare sur un syscall que le
census ne couvre pas (pas de `lwmutex` du tout, alors que `spurs-rc2` en prend
six). Ce n'est ni le GPU, ni le SPU, ni le rendu : c'est la branche que le titre
prend à la sortie de `cellGameBootCheck`, et elle dépend de ce que le handler a
écrit dans les quatre pointeurs de sortie.

Les trois écritures sont identiques dans les deux arbres (`type`, `attrs`,
`write_size(size_ea, HDD_FREE_SIZE_KB, SIZEKB_NOTCALC, 4)`, `put_str(dir_ea,
dir_name, DIRNAME_SIZE)`), et le log imprime `type 2 attrs 0x0 (CATEGORY 'HG',
dir 'NPUA80644')` des deux côtés. **Le champ qui reste à comparer est le contenu
de la structure `CellGameContentSize`** : `SIZEKB_NOTCALC` y est écrit comme
`sizeKB`, et si le titre boucle tant que cette valeur n'est pas calculée, c'est
là qu'il attend. C'est la prochaine mesure à faire, et elle tient en une ligne :
dumper les 12 octets de `size_ea` après l'appel, dans les deux binaires.
