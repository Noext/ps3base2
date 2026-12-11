# État des lieux des branches du runtime

Mesuré le 11 Dec 2026 entre 16:39 et 16:52 (Europe/Zurich), dépôt
`/root/Dev/ps3/moteur/ps3base2`, commandes données en fin de section.
Les agents de jeu committent pendant ce relevé : les têtes bougent, chaque
ligne porte le commit **réellement mesuré**, et la section 6 liste les têtes
qui avaient déjà changé pendant la rédaction.

Lecture seule sur toutes les branches : aucun `checkout`, `merge`, `rebase`,
`reset` ni `worktree` n'a été exécuté ailleurs que sur la branche `unifie`.

## 1. Base commune

`main` = **78853439** « gpu: a WGSL-target mode in both decompilers, off by
default », 2026-11-14. C'est l'ancêtre commun de **toutes** les branches de
travail — vérifié, pas supposé :

```
$ for b in spurs-rc2 ssx-rt lego-rt gta-xbox-runtime gta-sa-runtime hle-conformite banc-rt; do
    echo "$b $(git merge-base main $b)"; done
spurs-rc2          78853439...   (idem pour les sept)
```

`main` n'a reçu aucun commit depuis le 14 novembre. Les sept branches ont donc
entre 3 et 4 semaines de correctifs accumulés **hors** de la base commune, et
`main` est la seule chose qu'elles partagent.

## 2. Les branches, mesurées

| branche | tête mesurée | commits propres (main..b) | fichiers vs main | lignes | nature |
|---|---|---|---|---|---|
| `main` | `78853439` | 0 | — | — | base commune, 2026-11-14 |
| `spurs-rc2` | `183a2adc` | 76 | 50 | +8088 / −106 | R&C 2 : GPU RSX (ring, présentateur, immédiats), SPU (DMA, réservation, PUTLLC), cellSpurs, lift-rs |
| `ssx-rt` | `5512bae0` | 134 | 56 | +8848 / −138 | SSX : **contient `spurs-rc2` jusqu'à `819d001e`** (43 commits partagés) + 91 propres : SPU AOT, fragment program, mips, flush, autopilote, HLE audio/game/sysutil |
| `lego-rt` | `8aa57444` | 36 | 37 | +2167 / −162 | LEGO Marvel : HLE (cellGame, cellMouse, cellMusicDecode, cellNetCtl, cellSaveData, cellSearch, cellSysutil, np), VFS, crash_posix, fp_decompiler |
| `gta-xbox-runtime` | `412a3c2a` | 592 | 235 | +31983 / −548 | GTA SA Xbox : **contient `gta-sa-runtime` jusqu'à `d0ca90dd`** (207 commits partagés) + UWP, WebGPU/wgpu, cross-compile mingw, et beaucoup de durcissement HLE/LV2 commun |
| `gta-sa-runtime` | `4a9894d0` | 218 | 163 | +8518 / −525 | GTA SA PC : HLE, LV2, tests (45 fichiers de tests), durcissement des gardes |
| `hle-conformite` | `0e523d1d` → `5067c8d1` | 44 | 85 | +100723 / −155 | conformité des services système : `docs/conformite/` (62 fichiers, dont des scans JSON volumineux) + 15 fichiers runtime, 10 tests |
| `banc-rt` | `a9091359` | 8 | 23 | +2144 / −184 | banc de test : `bench_events`, `build_id`, `pad_commands`, OSD, snapshot de présentation |
| `lift-rs` | `b95611e1` | 9 | 24 | +5836 / −19 | **contenu dans `spurs-rc2`** (`git merge-base --is-ancestor lift-rs spurs-rc2` → vrai) |
| `discovery-split-interior` | `05ccd77c` | 37 | 41 | +7164 / −91 | **pas une branche de travail** : `spurs-rc2` à `ec358be8` + `lift-rs` + 2 commits de ménage (`.gitignore` licences, `AGENTS.md`) |
| `web-perf-2` | `0c242635` | 946 | 656 | +147081 / −949 | fork de `main` à `acf35919`, **258 commits de `main` absents** ; exploration WebAssembly/Minecraft, hors périmètre |

Répartition par domaine, fichiers modifiés par branche :

```
spurs-rc2          runtime=17 tests=1  docs=13 tools=1 recomp=17 other=1
ssx-rt             runtime=28 tests=0  docs=10 tools=1 recomp=17 other=0
lego-rt            runtime=26 tests=3  docs=4  tools=1 recomp=2  other=1
gta-xbox-runtime   runtime=133 tests=47 docs=33 tools=18 recomp=1 other=3
gta-sa-runtime     runtime=80  tests=45 docs=29 tools=6 recomp=1 other=2
hle-conformite     runtime=15  tests=10 docs=62 tools=1 recomp=0 other=1
banc-rt            runtime=11  tests=4  docs=1  tools=1 recomp=0 other=1
```

Deux inclusions à retenir pour l'ordre d'intégration :

- `gta-xbox-runtime` contient tout `gta-sa-runtime` sauf **11 commits**
  (`git rev-list --count gta-sa-runtime..gta-xbox-runtime` → 385 ;
  `gta-xbox-runtime..gta-sa-runtime` → 11). Fusionner d'abord Xbox rend la
  fusion de `gta-sa-runtime` quasi vide ; l'inverse obligerait à fusionner 385
  commits deux fois.
- `ssx-rt` contient tout `spurs-rc2` sauf **33 commits** (`ssx-rt..spurs-rc2`
  → 33 ; `spurs-rc2..ssx-rt` → 91). L'ordre inverse est possible mais amène les
  91 commits SSX en dernier, sur un arbre déjà modifié par le GPU de R&C 2 :
  plus de conflits pour le même résultat.

## 3. Matrice des chevauchements

Nombre de fichiers modifiés par les deux branches (intersection des
`git diff --name-only main...b`), et, entre parenthèses, le nombre de fichiers
qui **conflictent réellement** (`git merge-tree --write-tree`, git 2.43) :

```
                spurs   ssx   lego  xbox   sa   hlecon  banc
spurs-rc2         -     42(0) 23(1) 15(6) 13(5)  3(1)   9(0)
ssx-rt          42(0)    -    29(2) 19(5) 16(4)  3(1)   8(0)
lego-rt         23(1)  29(2)   -    18(4) 15(3)  9(4)   9(0)
gta-xbox        15(6)  19(5) 18(4)   -   160(0) 11(3)  10(6)
gta-sa          13(5)  16(4) 15(3) 160(0)  -    11(3)   6(3)
hle-conformite   3(1)   3(1)  9(4)  11(3) 11(3)   -     2(0)
banc-rt          9(0)   8(0)  9(0)  10(6)  6(3)  2(0)    -
```

`gta-xbox` + `gta-sa` : 160 fichiers communs, **zéro conflit** — c'est la même
lignée, pas deux travaux parallèles.

### Où sont les vrais conflits

Douze fichiers seulement portent tous les conflits du dépôt :

| fichier | branches en conflit | ce qui s'y joue |
|---|---|---|
| `runtime/src/gpu/rsx_renderer.cpp` | spurs/ssx vs lego vs gta-* | soumission des sommets immédiats, matching texture↔surface, front face |
| `runtime/src/gpu/ring.cpp` | spurs/ssx vs lego vs gta-* | comportement à la saturation de l'anneau de commandes |
| `runtime/src/gpu/presenter.cpp` | tous | présentateur, snapshots, OSD (conflit sémantique surtout) |
| `runtime/src/hooks.cpp` | spurs vs gta-* | sondes conditionnées par variable d'environnement |
| `runtime/include/runtime/codewatch.h`, `runtime/src/codewatch.cpp` | spurs vs gta-* | garde d'écriture en ligne dans `rsv::store_range` |
| `runtime/src/hle/cellSpurs.cpp` | spurs/ssx vs lego vs gta-* | files SPURS sans verrou, surface des workloads |
| `runtime/src/hle/np.cpp` | spurs/ssx vs lego vs gta-* vs hle-conformite | `sceNpDrmIsAvailable2`, NIDs PSN, codes de retour |
| `runtime/src/hle/cellSaveData.cpp`, `savedata_hle.h`, `tests/savedata.cpp` | lego vs gta-* vs hle-conformite | taille de buffer, arité, tests |
| `runtime/src/hle/cellGame.cpp` | gta-* vs hle-conformite | `cellGame*`, codes de retour console |
| `runtime/src/lv2/fs.cpp` | ssx vs gta-* | `sys_fs_*` : ce que la console accepte |
| `runtime/src/thread.cpp`, `runtime/src/spu/thread.cpp` | spurs vs ssx vs gta-* | piles hôtes larges, plateau de threads invité |
| `CMakeLists.txt`, `runtime/src/main.cpp`, `runtime/src/hle/cellPad.cpp`, `runtime/src/build_id.cpp` | banc-rt vs gta-* | cibles de test, entrée du binaire, pad, identité du binaire |

Tout le reste est additif : les branches ajoutent des fichiers, des fonctions et
des tests différents au même arbre sans se disputer les mêmes lignes.

## 4. Corrections dupliquées

Voir `docs/unification/02-doublons.md` (relevé détaillé, commit par commit).
Le cas qui a motivé ce chantier est documenté, et il est mécanique :

`banc-rt` a essayé d'obtenir un rendu correct en **cherry-pickant trois commits
de `spurs-rc2`** sur sa base `main` :

```
$ git reflog show banc-rt
c6ce6beb banc-rt@{2}: cherry-pick: gpu: match AA-wide textures to their clip surface when binding
014f53ea banc-rt@{3}: cherry-pick: gpu: submit and recycle the ring on overflow instead of dropping draws
7dac9003 banc-rt@{4}: cherry-pick: rsx: immediate-vertex submission draws; spurs: real lock-free queues
```

puis les a retirés (`reset` vers `a9091359`) : sa tête actuelle est `main` + ses
8 commits propres, sans les correctifs GPU. C'est exactement le symptôme décrit
— des captures noires parce que la base n'a pas le rendu — et la preuve que le
banc n'a pas à recopier le GPU : il doit partir d'une base qui l'a.

## 5. Ce qui est spécifique à un jeu dans du code commun

Voir `docs/unification/02-doublons.md`, section HIDDEN-SPECIFICS. Aucun cas
bloquant n'a été trouvé dans les fichiers communs ; les points relevés sont des
constantes commentées et des chemins de repli, listés avec fichier et ligne.

## 6. Têtes qui ont bougé pendant la rédaction

Les agents étant actifs, ces têtes ont changé entre le premier relevé (16:39) et
16:52 :

| branche | 16:39 | 16:52 | conséquence |
|---|---|---|---|
| `banc-rt` | `7dac9003` | `a9091359` | trois cherry-picks GPU retirés ; 8 commits propres |
| `hle-conformite` | `0e523d1d` | `5067c8d1` | un commit de plus (`sceNpTrophy`) |
| `gta-xbox-runtime` | `412a3c2a` | `3516f21f` | un commit de plus (sonde de clears) |

Chaque intégration note le commit qu'elle a réellement fusionné, et une passe
de ré-intégration en fin de chantier ramasse les commits arrivés entre-temps
(§ plan, étape 8).

## 7. Commandes du relevé

```bash
git merge-base main <b>                       # base de chaque branche
git rev-list --count main..<b>                # commits propres
git diff --name-only main...<b>               # fichiers touchés
git diff --stat main...<b> | tail -1          # lignes
git merge-tree --write-tree --name-only A B   # conflits réels, sans rien écrire
git reflog show <b>                           # ce que la branche a tenté puis défait
```
