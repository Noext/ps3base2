# `cellMusicDecodeUtility` — porter le correctif de `ssx-rt` vers `hle-conformite`

> **Mis a jour le 2026-12-11** : la carte a ete regeneree (19:35) et n'est plus
> « perimee des le port » : `console-map.json` donne
> `cellMusicDecodeUtility` 7/7 imports servis et 7 handlers, et
> `00-inventaire.md:58` porte `7/7` et non plus `absent`. Les 7 handlers sont dans
> `runtime/src/hle/cellMusicDecode.cpp`.
> Source : `console-map.json`, `00-inventaire.md:58`, `cellMusicDecode.cpp`.

Rôle : analyste. Aucun code modifié, aucun build, aucun jeu lancé.
Commandes exécutées : `git -C <worktree> log/show/format-patch/apply --check`,
`diff`, `rg`, `python3` en lecture sur `tools/nid_db.py`. Aucune écriture hors de
ce fichier.

Entrées lues : `.agents/worktrees/ssx-rt` (branche `ssx-rt`, tête `5512bae0`),
`.agents/worktrees/hle-conformite` (branche `hle-conformite`, tête `8a1fd4d0`),
`docs/conformite/audit/import-priority.md:86,124,146`,
`docs/conformite/00-inventaire.md:58,865-875,1312`,
`/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMusicDecode.{cpp,h}`,
`/root/Dev/ps3/ports/ps3-port-ssx/docs/JOURNAL.md:93`.

---

## 0. Verdict

**Un commit, un fichier neuf, 65 lignes. Le cherry-pick est propre** — vérifié par
`git apply --check` et `git apply --check --3way`, pas par lecture d'œil.

Trois réserves, toutes mesurées dans ce document :

1. **il ne couvre qu'1 des 7 imports de `ssx`** (`cellMusicDecodeInitialize2`).
   L'audit dit « 3 `implemented` + 4 `partial` » (`import-priority.md:86`) : ces 3
   sont l'état **RPCS3** des 7 lignes importées, pas ce que le commit apporte. Le
   commit n'en sert qu'une.
2. **aucun test** : `rg -i musicdecode tests/` sur `ssx-rt` ne rend rien.
3. **la seule preuve de mesure est hors de cet arbre** :
   `/root/Dev/ps3/ports/ps3-port-ssx/docs/JOURNAL.md:93` (manche 45, run32). Ce
   qu'elle prouve est « l'évènement est livré et l'avertissement `unimplemented`
   disparaît », **pas** « le jeu avance » : le journal dit que l'intro reboucle
   exactement comme avant.

---

## 1. Antécédents (ce qui est déjà établi, et où)

| antécédent | ce qu'il établit | s'applique ici ? |
|---|---|---|
| `audit/import-priority.md:124` | le travail existe, manche 45 / run32, « porter, pas réécrire » | oui — c'est la consigne d'origine, vérifiée ci-dessous |
| `audit/import-priority.md:86` | 7 imports, 7 `fns`, 0 de « chez nous » | oui — le port change la colonne `chez nous` |
| `00-inventaire.md:865-875` | les 7 imports `ssx` sont **tous** les variantes `…2` | oui — décisif : seule `Initialize2` est écrite |
| `scan/sweep-modules.json:808` | RPCS3 `cellMusicDecode.cpp` = 20 entrées, décodeur BGM réel | oui — `Read2`/`SetDecodeCommand2` reposent sur ce décodeur, que nous n'avons pas |
| `ssx-rt` commit `bfb1a5ca` | l'implémentation et son commentaire de référence | oui — c'est l'objet du port |
| `ppu_runtime.cpp:941-945` | le stub générique pose `r3=0` et n'écrit rien | oui — c'est le comportement que le port remplace (et qui mentait) |
| `cellSysutil.cpp:64,106` | `sysutil_post` et son drain par `cellSysutilCheckCallback` | oui — la livraison de l'évènement passe par là |
| `tools/nid_db.py` | le nom d'import est dérivé du `REG_FUNC` RPCS3, pas du binaire | oui — il conditionne le binding `HLE_FUNC(module, name)` |

---

## 2. Le commit à récupérer

```
bfb1a5ca149b8fe865261d335deb4784e5890eb2   2026-12-10 11:43
hle: implement cellMusicDecodeInitialize2 faithful to RPCS3
parent 527c0df7 · 1 file changed, 65 insertions(+)
```

Présent **uniquement** sur `ssx-rt` et `remotes/dev/ssx-rt` :

```
$ git branch -a --contains bfb1a5ca
+ ssx-rt
  remotes/dev/ssx-rt

$ git merge-base --is-ancestor bfb1a5ca origin/main   # -> non
```

Divergence des deux branches depuis `78853439` :

```
hle-conformite : +75 commits
ssx-rt         : +54 commits
```

Le commit est **déjà dans la base d'objets partagée** des deux worktrees
(`git cat-file -e bfb1a5ca` réussit depuis `hle-conformite` : les deux `.git` sont
des `gitdir:` vers `/root/Dev/ps3/moteur/ps3base2/.git/worktrees/…`). Aucun
`fetch` n'est nécessaire pour le cherry-pick.

Aucun second commit ne touche le fichier :

```
$ git log --oneline --follow -- runtime/src/hle/cellMusicDecode.cpp
bfb1a5ca hle: implement cellMusicDecodeInitialize2 faithful to RPCS3
```

---

## 3. Fichiers ajoutés/modifiés

| fichier | nature | taille | blob |
|---|---|---|---|
| `runtime/src/hle/cellMusicDecode.cpp` | **ajouté** (seul fichier du commit) | 65 lignes, 2606 octets | `5af28bec` |

Aucun `CMakeLists.txt` touché, et il n'y en a pas besoin :
`CMakeLists.txt:48` globbe `runtime/src/hle/*.cpp` avec `CONFIGURE_DEPENDS`, dans
les deux arbres, à l'identique.

Contenu réel du fichier : un `HLE_FUNC(cellMusicDecodeUtility,
cellMusicDecodeInitialize2)`, deux constantes (`0x8002C102`, `448*1024`), un
mutex et deux globales (`g_mdecode_func`, `g_mdecode_userdata`), un
`sysutil_post` qui rappelle `call_guest(c, func, 1, 0, user_data)`.

### Ce qui dépend de `ssx-rt` (et qui n'y est pas)

Rien. Le fichier ne référence que l'infrastructure commune, et les quatre en-têtes
sont **identiques octet pour octet** entre les deux arbres :

```
$ diff ssx-rt/runtime/include/runtime/hle.h        hle-conformite/…/hle.h        -> identique
$ diff ssx-rt/runtime/include/runtime/log.h        hle-conformite/…/log.h        -> identique
$ diff ssx-rt/runtime/include/runtime/sysutil_events.h hle-conformite/…        -> identique
$ diff ssx-rt/runtime/src/hle/common.h             hle-conformite/…/common.h     -> identique
```

Ce que le fichier appelle et qui doit exister **au link**, présent dans
`hle-conformite` :

| symbole | fournisseur dans `hle-conformite` | état |
|---|---|---|
| `hle::Reg`, `HLE_FUNC` | `runtime/include/runtime/hle.h:33` | identique |
| `a32/s32/ret` | `runtime/src/hle/common.h:13-16` | identique |
| `hle::sysutil_post` | `runtime/src/hle/cellSysutil.cpp:64` | présent |
| drain de la file | `runtime/src/hle/cellSysutil.cpp:106` (`cellSysutilCheckCallback`) | présent |
| `hle::call_guest` | `runtime/src/hle/support.cpp:25` | présent |
| `LOG_INFO` | `runtime/include/runtime/log.h` | identique |

Aucun symbole de la branche `ssx-rt` (pas de `jsedge::*`, pas de `edge::gpu::*`,
pas de hook) n'est requis : le fichier ne définit que des symboles `static` et
n'en référence aucun des répertoires toujours linkés. `gowa_stubs.cpp` n'est pas
concerné — **ne pas y toucher** (`tools/check_no_dup_symbols.sh` après toute
modification de ce fichier, par principe).

Le commentaire d'en-tête nomme `SSX NPUB30892` : c'est cosmétique, et c'est le
seul lien au titre.

---

## 4. Ce que le commit ne couvre pas : les 7 imports de `ssx`

Les 7 imports de `ssx` sont les **variantes `…2`** (`00-inventaire.md:865-875`).
Noms confirmés par le générateur de NID sur RPCS3 (`tools/nid_db.py`,
`build('/root/Dev/ps3/refs/rpcs3/…/Emu/Cell')`) :

| NID | nom | état RPCS3 | couvert par `bfb1a5ca` ? |
|---|---|---|---|
| `F80E31E5` | `cellMusicDecodeInitialize2` | implemented | **oui** (`cellMusicDecode.cpp:464-488`) |
| `B2D054DF` | `cellMusicDecodeRead2` | implemented | non — délègue à `utils::audio_decoder` |
| `2EF701EC` | `cellMusicDecodeSetDecodeCommand2` | implemented | non — `set_decode_command` pilote ce décodeur |
| `4AEF2877` | `cellMusicDecodeFinalize2` | partial | non — état seulement |
| `1576E4F2` | `cellMusicDecodeGetDecodeStatus2` | partial | non — état seulement |
| `491D6BA5` | `cellMusicDecodeSetSelectionContext2` | partial | non — état seulement |
| `25EA7AC0` | `cellMusicDecodeGetContentsId2` | partial | non — état seulement |

Deux conséquences pour la suite, à ne pas découvrir après le port :

- **`Read2` et `SetDecodeCommand2` ne sont pas portables.** RPCS3 les marque
  `implemented` parce qu'il a un décodeur (`utils::audio_decoder`, ffmpeg) ;
  `cell_music_decode_read` (`cellMusicDecode.cpp:178-279`) lit
  `dec.decoder.read(...)`. Nous n'avons pas de décodeur : les écrire sans lui
  serait un faux succès. Le stub générique est **pire** qu'un refus, parce qu'il
  rend `r3=0` = `CELL_OK` avec `readSize` non écrit (`ppu_runtime.cpp:941-945`).
- **`Finalize2`/`GetDecodeStatus2`/`SetSelectionContext2`/`GetContentsId2` sont
  portables mais demandent d'abord un état.** Le commit ne stocke que `func` et
  `userData` ; RPCS3 a un `music_decode2` (`cellMusicDecode.cpp:123-126`) qui
  porte en plus `speed`, `decode_status`, `current_selection_context`. Porter ces
  quatre fonctions sans remplacer les deux globales par cette structure donnerait
  des handlers qui répondent `DORMANT` et un contexte vide.

Note annexe : le port **n'enregistre pas `speed`** (`dec.speed = speed` chez
RPCS3, `:479`). Sans effet aujourd'hui, bloquant le jour où `Read2` lira la
vitesse.

---

## 5. Cherry-pick : propre, et pourquoi

Vérification faite avec le patch réel du commit, pas avec une intuition :

```
$ git -C ssx-rt format-patch -1 --stdout bfb1a5ca > /tmp/opencode/music.patch
$ git -C hle-conformite apply --check -p1 /tmp/opencode/music.patch
                                          -> APPLIES CLEANLY
$ git -C hle-conformite apply --check --3way -p1 /tmp/opencode/music.patch
                                          -> 3WAY OK (fallback direct)
```

Raisons structurelles, indépendantes de la chance :

- le fichier **n'existe pas** dans `hle-conformite` :
  `rg -i cellMusicDecode runtime/` n'y rend **rien** (seuls les JSON de
  documentation le nomment) ;
- aucun handler `cellMusicDecode*` n'y est enregistré, donc aucune collision de
  `hle::Reg` ni de nom `module::name` ;
- le commit ne touche aucun fichier partagé (pas de `CMakeLists.txt`, pas de
  `common.h`, pas de `gowa_stubs.cpp`) — les 75 commits de divergence de
  `hle-conformite` (dont `cellSysutil.cpp` : `SysCacheMount`, VFS) sont hors
  périmètre.

### Conflits attendus

**Aucun sur ce commit.** Deux frictions à prévoir *après*, qui ne sont pas des
conflits de cherry-pick :

| friction | où | traitement |
|---|---|---|
| ajout d'une cible de test | `CMakeLists.txt`, autour de `tests/sysutil_handlers.cpp` (l.836-840) | hunk neuf, aucun chevauchement |
| régénération de la carte | `00-inventaire.md:58,872` dit encore `absent` ; le générateur parse `HLE_FUNC` (`tools/conformite_map.py:261-278`) | relancer le générateur, ne pas éditer le Markdown à la main |
| fusion en file | règle `AGENTS.md` « merge queue » | rebase sur `origin/main` **avant** de committer et **juste avant** de déclarer fini, puis `git merge --ff-only`, un à la fois |

---

## 6. Commandes exactes

### Le port

```
# 1. le commit est déjà dans la base d'objets partagée ; rien à fetcher pour lui
cd /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite

# 2. rebase d'abord (règle de la file de merge)
git fetch && git rebase origin/main

# 3. le port, avec la provenance dans le message
git cherry-pick -x bfb1a5ca149b8fe865261d335deb4784e5890eb2

# 4. contrôles mécaniques
git show --stat HEAD                 # 1 fichier, 65 insertions
rg -n 'cellMusicDecode' runtime/     # 1 seul fichier, runtime/src/hle/cellMusicDecode.cpp
tools/check_no_dup_symbols.sh       # doit rester vert (gowa_stubs.cpp non touché)
```

`-x` inscrit `(cherry picked from commit bfb1a5ca…)` : la provenance est dans
l'historique, ce qui compte pour un port dont la preuve est un run d'un autre
arbre.

### Les tests (à écrire : il n'en existe aucun)

`ssx-rt` n'a **aucun** test de ce module :

```
$ rg -i musicdecode tests/            # (aucune sortie)
```

Le patron est celui de `tests/cellNetCtl.cpp` (le plus proche : il inclut le
`.cpp` du module et fournit des versions locales de ce que le module appelle
hors mémoire invitée) :

| élément à fournir | patron | ce qu'il prouve |
|---|---|---|
| `hle::Reg::Reg` qui remplit une `std::map` | `tests/cellNetCtl.cpp:53-63` | le nom enregistré est `cellMusicDecodeUtility::cellMusicDecodeInitialize2` (une faute de frappe compile et ne résout nulle part) |
| `hle::sysutil_post` + file locale | `tests/cellNetCtl.cpp:86-89` | l'évènement est **posté**, pas appelé immédiatement |
| `hle::call_guest` qui capture `opd` et les arguments | `tests/cellNetCtl.cpp:90-96` | `(1, 0, userData)` : évènement `INITIALIZE_RESULT`, `param=CELL_OK`, `userData` intact |
| `cbwatch::note_register` vide | `tests/cellNetCtl.cpp:99-101` | — |

Les propriétés à vérifier, toutes lues dans RPCS3
(`cellMusicDecode.cpp:464-488`) :

1. `mode != 0` → `0x8002C102`, rien n'est stocké, rien n'est posté.
2. `spuPriority` hors `0x10..0xFF` → `0x8002C102` (tester `0x0F` et `0x100`).
3. `bufSize < 448*1024` → `0x8002C102` (`448*1024 - 1` et `448*1024`, la borne
   passe).
4. `func == 0` → `0x8002C102`.
5. `speed` ∈ {0, 2} acceptés, `speed == 1` → `0x8002C102`.
6. succès : `r3 == 0`, **`call_guest` n'a pas encore été appelé** ;
   après drainage de la file : un appel, `opd == func`, `a0 == 1`, `a1 == 0`,
   `a2 == userData`.
7. `container` (a1) n'est **pas** validé par RPCS3 : ne pas en inventer un.

Le test est une cible CMake de plus (`add_executable` + `add_test`), sur le modèle
`CMakeLists.txt:820-829`, puis :

```
cmake --build build --target music_decode && ctest -R music_decode --output-on-failure
```

La suite complète de l'arbre :

```
ctest --test-dir build --output-on-failure
```

### La mesure (celle qui manque, voir §7)

```
tools/machine_lock.sh status                      # aucun run, aucune compilation
pgrep -f 'ps3base --no-launcher'                  # doit être vide
tools/machine_lock.sh run music-decode -- \
  env PS3BASE_DISC_DIR=/root/Dev/ps3/ports/ps3-port-ssx/Game \
      PS3BASE_LOG=info PS3BASE_RESOLVE_LOG=1 \
      timeout --foreground 120 ./build/ps3base --no-launcher 2>&1 | tee /tmp/opencode/ssx-music.log
```

Attendu dans le log, et c'est la preuve à joindre :

```
cellMusicDecode Initialize2 func=0x… -> OK, INITIALIZE_RESULT queued
```

et **absence** de la ligne suivante :

```
import: unimplemented cellMusicDecodeUtility::cellMusicDecodeInitialize2 (0xf80e31e5) …
```

Le disque `ssx` est présent (`/root/Dev/ps3/ports/ps3-port-ssx/Game/` :
`EBOOT.BIN`, `PARAM.SFO`, `game/NPUB30892`), donc la mesure est possible depuis
cet arbre.

---

## 7. Ce qui manque en preuve

### Ce qui existe

| preuve | où | ce qu'elle établit |
|---|---|---|
| l'implémentation | `ssx-rt` `bfb1a5ca` | le corps, fidèle ligne à ligne à `cellMusicDecode.cpp:464-488` (relu et comparé ici : même ordre de validation, mêmes bornes, même évènement, mêmes trous assumés) |
| une mesure | `/root/Dev/ps3/ports/ps3-port-ssx/docs/JOURNAL.md:93` (manche 45, run32) | `Initialize2 func=0x01a7ed20 -> OK, INITIALIZE_RESULT queued` à **28,10 s**, plus aucun `unimplemented` musicdecode, thread `UserMusicFramework::DecodeContr` créé à 28,10 s |
| une seconde mesure | même journal, `:94` (manche 46, run33) | le run 33 porte musicdecode **et** search : « plus aucun unimplemented search/musicdecode » |

### Ce que ces preuves ne disent pas

Le journal est explicite, et c'est la phrase à ne pas perdre en route :

> « Capture ouverte et décrite : `win32_music` = logo EA SPORTS de l'intro,
> inchange. Donc l'evenement musicdecode n'etait pas l'attente qui bloque
> l'intro »

Donc « mesuré vert » = **l'évènement est livré, le mensonge du stub a disparu**.
Ce n'est pas « le jeu progresse ». Un rapport qui écrirait « mesuré vert, débloque
l'intro » serait faux, et c'est exactement le genre de faux rapport que
`AGENTS.md` interdit.

### Ce qui manque, dans l'ordre d'importance

1. **Aucun test unitaire.** Le module n'a jamais été exercé hors d'un run de jeu :
   aucun des sept cas de paramètres n'a de vérification, et une faute de frappe
   dans `HLE_FUNC(cellMusicDecodeUtility, …)` passerait sans être vue (le handler
   compilerait, l'import ne résoudrait nulle part, et le log dirait
   `unimplemented`).
2. **Aucune mesure dans cet arbre.** `hle-conformite` n'a jamais lancé `ssx` :
   pas de journal de run `ssx` dans `docs/` (`rg NPUB30892 docs/` → rien), et
   `docs/JOURNAL.md` n'y existe pas. Le run cité est celui de `ssx-rt` à la
   manche 45.
3. **La carte est périmée dès le port.** `00-inventaire.md:58` et `:872` disent
   `absent` et `0/7` ; `conformite_map.py` lit `runtime/src/hle/*.cpp`
   (`:261-278`) et produira `1/7` après régénération. Tant que la carte n'est pas
   régénérée, l'audit d'imports (`import-priority.md:146`) continue de classer
   `cellMusicDecodeUtility` en « HLE à écrire ».
4. **Aucune preuve que le port ne régresse rien.** La règle du dépôt est l'A/B
   même machine, même minute. Ici l'A/B est trivial (un ajout pur), mais la
   formulation à écrire est « 1 fichier ajouté, 0 fichier modifié, 0 suppression
   dans le diff » — c'est ce qui rend la revue mécanique.

### Critère d'acceptation proposé (à écrire dans `docs/progress.md`)

- `ctest -R music_decode` : vert, les 5 familles de refus avec leurs bornes plus
  le succès avec livraison.
- un run `ssx` de 120 s sous `tools/machine_lock.sh` : la ligne `Initialize2 …
  INITIALIZE_RESULT queued` présente, la ligne `unimplemented …Initialize2`
  absente, et `boot_movie_eng.vp6 ENOENT` toujours là (l'intro ne progresse pas
  plus qu'avant — c'est le résultat attendu, pas un échec du port).
- la carte régénérée : `cellMusicDecodeUtility` à `1/7` couvert, plus `0/7`.

---

## 8. Après ce commit : l'ordre pour les six autres

1. **Remplacer l'état** par une structure `music_decode2` (champs de
   `cellMusicDecode.cpp:44-126` : `func`, `userData`, `speed`, `decode_status`,
   `decode_command`, `read_pos`, `current_selection_context`). Sans elle, les
   quatre fonctions d'état répondent toutes `DORMANT`/contexte vide. C'est une
   modification du fichier porté, donc un commit séparé — ne pas la mélanger au
   cherry-pick, qui est la seule partie prouvée.
2. **`Finalize2`, `GetDecodeStatus2`, `SetSelectionContext2`, `GetContentsId2`** :
   portables, corps courts, même contrat (`0x8002C102` sur pointeur nul,
   `EVENT_FINALIZE_RESULT`/`SET_SELECTION_CONTEXT_RESULT` postés,
   `CELL_MUSIC_DECODE_ERROR_GENERIC` si `func` est nul).
   Attention : `GetContentsId2` s'appuie sur `music_selection_context`
   (playlist + hash) — c'est un objet, pas un champ ; sans lui, refus nommé.
3. **`Read2` et `SetDecodeCommand2`** : refus nommé explicite, pas le stub
   générique. Argument : `Read2` doit écrire `readSize`/`position`/`startTime` ;
   rendre `CELL_OK` sans les écrire est précisément le « fake success » que
   `AGENTS.md` interdit. Le refus doit être *dans le handler*, avec le nom dans
   le log, pour que l'auteur du prochain run lise la raison au lieu de
   `unimplemented` (qui, lui, rend `r3=0`).

---

## 9. Pièges spécifiques à ce port

- **Ne pas « améliorer » en même temps.** Le commit est prouvé tel quel ; le
  refactor d'état et les autres fonctions sont des commits suivants. Un
  cherry-pick modifié n'est plus la chose mesurée à la manche 45.
- **Ne pas renommer le module.** `HLE_FUNC(cellMusicDecodeUtility, …)` doit porter
  exactement le nom du PRX. Le nom d'import vient de `REG_FUNC` RPCS3 via
  `tools/nid_db.py` (vérifié : `F80E31E5 -> cellMusicDecodeInitialize2`), pas du
  binaire du jeu. Un `cellMusicDecode` sans `Utility` ne résoudrait rien.
- **`sysutil_post` livre au drain, pas à l'appel.** Un test qui vérifie le
  callback immédiatement après l'appel du handler conclut à tort qu'il n'y a pas
  de callback ; le drain est `cellSysutil.cpp:106`.
- **Le stub générique et le handler ne peuvent pas coexister pour le même nom** :
  `hle::find` est consulté avant le stub (`ppu_runtime.cpp:195`), donc l'ajout
  suffit, mais il faut vérifier dans le log du run que c'est bien le handler qui
  répond (`Initialize2 … -> OK`) et pas le stub (`unimplemented`).
- **`check_no_dup_symbols.sh`** ne concerne pas ce fichier (aucun symbole des
  répertoires toujours linkés), mais la règle reste : ne pas satisfaire un symbole
  dans `gowa_stubs.cpp`.
