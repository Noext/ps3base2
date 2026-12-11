# Plan d'unification

Branche d'intégration : `unifie`, créée depuis `main` (`78853439`), worktree
`.agents/worktrees/unifie`. Aucune branche source n'est réécrite : uniquement
des `git merge --no-ff` de leur tête dans `unifie`.

## 1. Ordre d'intégration

Du socle le plus large au plus spécifique. « Large » se mesure ici en fichiers
du runtime commun couverts, pas en commits : c'est ce qui décide de la taille
des fusions suivantes.

| # | branche | commits | fichiers | pourquoi cet ordre |
|---|---|---|---|---|
| 1 | `gta-xbox-runtime` | 592 | 235 | le socle le plus large : 133 fichiers runtime, 47 tests, tout le durcissement HLE/LV2 de la lignée GTA. Contient déjà `gta-sa-runtime` (385 commits sur 396) |
| 2 | `gta-sa-runtime` | 11 restants | 163 | quasi vide après l'étape 1 : ses 11 commits propres (dont `np : eight handlers were registered twice`, `cellGame` complet, `cellJpgDec`) sont des correctifs communs |
| 3 | `ssx-rt` | 91 propres (134) | 56 | contient `spurs-rc2` jusqu'à `819d001e` : amène 43 commits SPU/GPU déjà éprouvés sur R&C 2, plus le SPU AOT et le fragment program de SSX |
| 4 | `spurs-rc2` | 33 restants | 50 | le reliquat GPU/SPU de R&C 2, sur un arbre qui a déjà ses 43 commits |
| 5 | `hle-conformite` | 44 | 85 | conformité des services ; 62 fichiers de documentation pure, 15 fichiers runtime, 10 tests |
| 6 | `lego-rt` | 36 | 37 | HLE LEGO : cellGame, cellNetCtl, cellSaveData, VFS, fp_decompiler |
| 7 | `banc-rt` | 8 | 23 | banc de test : `bench_events`, `build_id`, `pad_commands`, OSD. Consommateur, pas producteur de correctifs GPU |
| 8 | `discovery-split-interior` | 2 de ménage | 41 | seulement pour les motifs `.gitignore` de licences (`*.rap *.rif *.act *.idps`) ; le reste est déjà dans `unifie` par `spurs-rc2` |

Justification des deux inclusions, mesurée :

```
git rev-list --count gta-sa-runtime..gta-xbox-runtime   -> 385
git rev-list --count gta-xbox-runtime..gta-sa-runtime   ->  11
git rev-list --count spurs-rc2..ssx-rt                  ->  91
git rev-list --count ssx-rt..spurs-rc2                  ->  33
```

L'ordre inverse coûterait la fusion de 385 commits deux fois, et ferait arriver
les 91 commits SSX en dernier sur un arbre déjà remué par les 235 fichiers de
GTA — même résultat, plus de conflits.

`web-perf-2` n'est **pas** intégrée : son ancêtre commun avec `main` est
`acf35919`, il manque 258 commits de `main`, et ses 946 commits sont une
exploration WebAssembly d'un autre titre. L'intégrer imposerait de fusionner
`main` dans une branche qui l'a explicitement contournée. À traiter séparément.

`lift-rs` n'est pas fusionnée séparément : `git merge-base --is-ancestor
lift-rs spurs-rc2` est vrai, elle arrive avec `spurs-rc2`.

## 2. Conflits attendus, et ce qui décide

Mesurés par `git merge-tree --write-tree --name-only` entre têtes, avant toute
fusion. Douze fichiers, listés dans `00-etat.md` § 3.

Règle de décision, dans cet ordre :

1. **La console tranche.** Le dépôt exige qu'un handler fasse ce que fait la
   console, ce qui en pratique veut dire ce que fait RPCS3 (`AGENTS.md`,
   « An implemented syscall answers what the console answers »). Un côté qui
   cite RPCS3 avec fichier et ligne gagne sur un côté qui cite une intuition.
2. **Le mesuré tranche.** Un correctif accompagné d'une mesure (journal, fps,
   nombre de draws, capture) gagne sur un correctif accompagné d'un argument.
3. **Le validé sur matériel tranche** pour le rendu Xbox : les correctifs
   Xbox validés sur la console par Maxime (frontFace, texel_to_float, cache
   borné, plein écran) restent tels quels, ils ne sont pas « améliorés » par un
   raisonnement PC.
4. **Deux comportements incompatibles et également prouvés** : les deux restent,
   derrière un réglage par jeu (`PS3BASE_*` / profil de jeu), documenté, et
   signalé. On n'invente pas un gagnant.

Décisions par fichier, une fois les deux relevés de conflits terminés :
`docs/unification/03-conflits.md`.

## 3. Porte de qualité après chaque intégration

Aucune étape suivante ne commence avant que celle-ci soit verte :

1. `cmake` configure sans erreur (`Export coverage gate: PASS`).
2. `ninja -j8` complet, zéro erreur (sandbox `unif-xl`, lift R&C 2).
3. `ctest` : tous les tests unitaires passent.
4. Le binaire boote : `unif-gpu`, R&C 2, jusqu'au menu au moins (`--no-launcher`,
   `PS3BASE_LOG=info`), journal conservé.
5. Le commit de la branche intégrée est noté dans le message de fusion.

Un test qui échoue après une intégration est un test qui n'était pas vert avant,
ou une régression : les deux se prouvent en relançant `ctest` sur `main` puis sur
le commit précédent de `unifie`, dans la même sandbox, dans la même minute.

## 4. Ce qui peut mal tourner, et où je m'arrête

| risque | signe | réaction |
|---|---|---|
| la branche Xbox casse le build Linux (dépendance wgpu/UWP non gardée) | `cmake` échoue sur un `find_package` ou un `#include <winrt/...>` | garder le fichier hors du GLOB Linux, ou `#ifdef _WIN32` ; ne pas fusionner tant que le build Linux n'est pas vert |
| `rsx_renderer.cpp` : deux implémentations de la soumission des sommets immédiats | rendu noir ou géométrie décalée sur R&C 2 après fusion | réglage par jeu, les deux chemins restent, signalé |
| `cellSpurs.cpp` : deux implémentations des files SPURS | R&C 2 ne sort plus du boot | idem |
| `cellSaveData.cpp` : arité et décalage d'arguments corrigés deux fois | LEGO ou GTA perdent leur sauvegarde, `tests/savedata` échoue | garder la version qui passe les tests des deux côtés ; si aucune ne le fait, les deux derrière le profil |
| `banc-rt` attend `bench_events.h` + `build_id` que personne d'autre n'a | le banc ne compile plus sur `unifie` | c'est un consommateur : il se rebase sur `unifie`, il n'impose rien |

## 5. Non-régression, par jeu

« Au moins aussi bien que la branche du jeu », prouvé par journal et image.

| jeu | critère | où |
|---|---|---|
| R&C 2 | boot → menu principal → en jeu (flips qui montent, image non noire) | `unif-gpu`, lift `ps3-port-rc2/lift`, données `Game/` |
| SSX | boot → écran titre → course | `unif-gpu`, lift du port SSX |
| LEGO Marvel | boot → menu | `unif-gpu`, lift du port LEGO |
| GTA SA PC | boot → en jeu | `unif-gpu`, lift `out-gta` |
| GTA SA Xbox/WebGPU | **compile** (cross mingw) ; le test console reste à l'agent Xbox | `unif-xl`, toolchain mingw64 |

Un seul jeu par sandbox et par affichage. Captures avec
`PS3BASE_DUMP_FRAMES`, comparaison du nombre de pixels non noirs et du compte de
flips, jamais d'un `grep crash`.

## 6. Ré-intégration finale

Les agents committent pendant le chantier. En fin de parcours, pour chaque
branche : comparer la tête notée lors de la fusion à la tête courante, et
refusionner le delta. Même porte de qualité. C'est cette passe qui rend `unifie`
 réellement à jour, pas la première.

## 7. Livraison

- `docs/unification/00-etat.md` — état des lieux (fait).
- `docs/unification/01-plan.md` — ce document.
- `docs/unification/02-doublons.md` — correctifs dupliqués, spécifiques cachés.
- `docs/unification/03-conflits.md` — chaque conflit et sa résolution.
- `docs/unification/04-bascule.md` — procédure par agent pour passer sur
  `unifie`, et la règle de suite : les correctifs du code commun vont sur
  `unifie`, une branche de jeu ne garde que ce qui est propre à son jeu.
