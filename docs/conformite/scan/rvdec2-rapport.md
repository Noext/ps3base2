# cellVdec — intégration du patch vdec2 sur le HEAD courant

Patch : `/tmp/opencode/work/rvdec2/rvdec2.patch` (649 lignes, 4 fichiers, +554/−23).
SHA-256 : `869d1b714eaca8f4dd62f031337e0dbea63effa57c8bcfa2a58ac99c9901a2f1`.
HEAD de référence : `hle-conformite` @ `5f79938a` (`runtime/src/hle/cellVdec.cpp` = blob
`0c6f5c28` ; le patch d'origine visait `43e4226e`, soit `ae9eb09d^`).
Arbre de travail : `/tmp/opencode/work/rvdec2/tree` (copie de `git archive 5f79938a`,
`git init` + commit « HEAD », patch appliqué puis résolu).

La branche a avancé deux fois pendant l'intégration (`32b27bff` SPU, `5f79938a` imports
non résolus). Le patch a été rebasé sur `5f79938a` et **tout a été rejoué** sur cette
base : les quatre fichiers du patch y sont octet pour octet ceux de la résolution faite
sur `3d13dd2a` (`cmp` OK), et aucun fichier compilé ici n'a bougé entre les deux commits
(`git diff --stat 3d13dd2a 5f79938a -- memory.cpp regions.cpp mem.cpp reservation.cpp
codewatch.cpp symbols.cpp backtrace_port.cpp host.cpp log.cpp media/ cellVdec.cpp
tests/*.cpp` : vide). Les comptes ci-dessous sont ceux de `5f79938a`.
Compilé avec `g++ 13.3.0`, `-std=c++20 -O1 -g0 -march=x86-64-v3 -ffp-contract=off
-fno-strict-aliasing -pthread`, sous `tools/machine_lock.sh` (charge 13–15 pendant les
compilations ; un seul compile à la fois).

## Résultat

```
$ ./build/vdec_codec            → ok: 79 checks                    (rc 0)
$ ./build/netctl                → netctl: 141 checks, 0 failures   (rc 0)
$ ./build/refusal_handlers      → refusal_handlers: 38 checks, 0 failures (rc 0)
$ python3 tests/check_hle_guard_budget.py → ok: reads 21/21, writes 20/20
$ ./hle_unique tree             → ok: 506 handlers, no duplicates, across 42 files
```

`netctl` et `refusal_handlers` sont identiques au HEAD : le patch ne touche ni
`tests/cellNetCtl.cpp` / `runtime/src/hle/cellNetCtl.cpp`, ni `tests/refusal_handlers.cpp` /
`cellUsbd.cpp` / `cellAdec.cpp`. Vérifié dans les deux sens — mêmes binaires reconstruits
depuis un export neuf de `5f79938a` :

```
$ /tmp/opencode/work/rvdec2/build_head/netctl            → netctl: 141 checks, 0 failures
$ /tmp/opencode/work/rvdec2/build_head/refusal_handlers  → refusal_handlers: 38 checks, 0 failures
```

Le patch s'applique à une archive neuve de `5f79938a` et l'arbre patché obtenu est
identique à l'arbre de travail :

```
$ git apply --check /tmp/opencode/work/rvdec2/rvdec2.patch   → APPLY-CHECK OK
$ git apply        /tmp/opencode/work/rvdec2/rvdec2.patch   → APPLIED
$ diff -r --exclude=.git tree verify                        → TREES IDENTICAL
$ (build depuis verify)                                     → ok: 79 checks
```

## Le conflit, et pourquoi il est résolu ainsi

Un seul hunk rejette : celui de `g_smvd2_override`. Le patch (écrit avant `ae9eb09d`)
supprimait la ligne ; HEAD l'a neutralisée (`[] { return false; }`) et reformulée
(`3d13dd2a`, pour que le scan textuel de `hle_unique` ne lise plus une 507e clé fantôme).
Les deux commits sont donc conservés : l'objet reste enregistré avec un prédicat qui
répond faux, et le commentaire de HEAD est étendu, sans jamais réintroduire le motif
littéral `HLE_FUNC(libsmvd2` (`hle_unique` : 506, sans doublon).

Ce choix a un coût mesuré, et c'est la mesure qui l'a tranché : l'assertion O3 du patch
testait l'**absence de la clé** dans la table des overrides. Avec la ligne de HEAD
conservée, cette assertion échoue :

```
$ (arbre patché, assertion d'origine : count("libsmvd2.sprx") == 0)
[FAIL] libsmvd2.sprx is not forced to HLE any more
FAILED 1 of 79 checks
```

Remplacer l'assertion par le seul comportement (`!module_overridden(...)`) **ne détecte
plus le défaut** : `hle_enabled()` de cellVdec rend déjà faux dans ce processus, faute de
décodeur MPEG-2 natif à activer. Mesuré en remettant le prédicat bugué :

```
$ (override = hle_enabled, assertion de comportement seule)  → ok: 79 checks
```

La propriété qui discrimine est donc l'**identité** du prédicat : l'entrée `libvdec.sprx`
est exactement le `hle_enabled()` qu'utilisait le bug, celle de `libsmvd2` doit être une
autre fonction, et répondre faux. Le test pinte cela en deux `check` — celui de
`libvdec.sprx`, qui existait déjà, et un nouveau (le compte reste 79) :

```cpp
const auto& ovs = test_overrides();
const auto smvd2 = ovs.find("libsmvd2.sprx");
check(ovs.count("libvdec.sprx") == 1, ...);
check(smvd2 != ovs.end() && smvd2->second != ovs.at("libvdec.sprx") &&
          !hle::module_overridden("libsmvd2.sprx"), ...);
```

Vivacité prouvée dans les deux sens sur l'arbre rebasé, chaque fois 1 échec sur 79 :

```
$ (override = hle_enabled)   → [FAIL] libsmvd2.sprx is registered with its own false predicate…
                               FAILED 1 of 79 checks
$ (ligne d'override retirée)  → [FAIL] (même check, smvd2 == end())
                               FAILED 1 of 79 checks
```

Aucune autre modification de `tests/vdec_codec.cpp` n'a été nécessaire ; le total reste
**79 checks**. La variante « supprimer l'override » (celle du patch d'origine) ferait
passer l'assertion d'origine mais perdrait la décision de `ae9eb09d` ; l'équivalence des
deux formes est écrite dans le commentaire (`runtime/src/hle/support.cpp:20-23` :
absent et « prédicat faux » rendent tous deux `false`).

## Ce que le patch apporte (vérifié, pas résumé)

- `runtime/include/runtime/vdec_codec.h` (neuf) : l'espace d'erreur du module
  (`cellVdec.h:4-14`), les `CellVdecCodecType` (0,1,2,3,5,7,9,11,13 — 4/6/8/10/12 absents),
  `check_codec_type` (`cellVdec.cpp:1214-1217`), les quatre niveaux MPEG-2, et une seule
  fonction `write_attr()` pour les 16 octets de `CellVdecAttr`.
- `cellVdec.cpp` : `query_verdict()` remplace `codec_ok()`. MPEG-2 ≤ `MP_HL` → `CELL_OK` +
  attribut complet ; tout autre type légal → **`CELL_ENOSYS` nommé dans le log, aucune
  écriture** ; type illégal pour la console → `CELL_VDEC_ERROR_ARG` avec `memSize = 0`
  d'abord (l'ordre de la référence). `cellVdecOpen` refuse de la même façon **sans créer
  de contexte ni écrire de handle**.
- `CMakeLists.txt` : cible `vdec_codec` + `add_test`, mêmes sources et mêmes flags que les
  autres tests unitaires du fichier.

Le log de la campagne porte les dix refus, un par codec et par variante :

```
W vdec: cellVdecQueryAttr: codec 1 (H.264/AVC) level 0 is not implemented -- this runtime
        decodes MPEG-2 only -> CELL_ENOSYS, attr left untouched
… idem MPEG-4, VC-1, DivX, JVT, DivX 3.11, MVC, MVC2 …
W vdec: cellVdecQueryAttr: codec 1 (H.264/AVC) level 30 … attr left untouched
W vdec: cellVdecOpen:      codec 1 (H.264/AVC) level 30 … no handle written
```

## AVC n'écrit rien, MPEG-2 marche encore — les deux sont testés

Le test empoisonne la mémoire invitée avec `0xEE` sur 0x20 octets avant chaque appel
(`poison`/`untouched`, `tests/vdec_codec.cpp:140-147`), puis vérifie :

- AVC (et les sept autres) sur `cellVdecQueryAttr` **et** `cellVdecQueryAttrEx` :
  `CELL_ENOSYS`, `untouched(attr, 0x20)` — donc `memSize` lui-même n'est pas zéroé ;
- AVC sur `cellVdecOpen` : `CELL_ENOSYS`, `untouched(handle, 4)`, `g_decoders.size()`
  inchangé ;
- MPEG-2 niveaux `MP_LL..MP_HL` : `CELL_OK` et `memcmp` des 16 octets écrits contre
  l'attribut attendu ; niveau 4 et `0xFFFFFFFF` : `ERROR_ARG` avec `memSize = 0` et la
  queue intacte ; variante `Ex` : mêmes réponses.

Le test est vivant : en remettant le `cellVdec.cpp` de HEAD (même include, pour que le
TU compile), **24 checks sur 79** échouent, dont exactement ces deux propriétés :

```
$ (cellVdec de HEAD)  → FAILED 24 of 79 checks
[FAIL] codec 1 (avc) answered 0x80610101, not CELL_ENOSYS
[FAIL] and writes nothing into the caller's CellVdecAttr
… les huit codecs, QueryAttrEx, Open …
[FAIL] MPEG-2 writes all 16 bytes of CellVdecAttr   (×4 niveaux)
```

Les quatre échecs MPEG-2 ne sont pas un décodeur cassé : ils montrent un second défaut du
code d'origine, que le patch corrige au passage — l'ancien handler n'écrivait que
`memSize`, `cmdDepth`, et les deux mots de version, laissant les octets de padding 5–7
tels que l'appelant les avait fournis. `write_attr()` zérote les 16 octets.

**Observation, non corrigée** : RPCS3 non plus n'écrit pas ce padding (il écrit les
champs un par un dans `CellVdecAttr`, `cellVdec.h:104-110`), donc « écrit les 16 octets »
est une contrainte plus stricte que la console. C'est sans effet observable (padding) et
c'est le contrat posé par l'auteur du patch ; je le nomme plutôt que de le réécrire.

## Limites

- `vdec_codec` a été compilé avec la liste de sources et les flags **exacts** de sa cible
  CMake, mais pas via `cmake` : la configuration exige `PS3BASE_GAME_DIR`/`PS3BASE_FW_DIR`
  (absents de cette copie) et `out/ppu`. La cible ajoutée au `CMakeLists.txt` n'a donc pas
  été exercée par une configuration réelle.
- Seul `cellVdec.cpp` change côté runtime ; il est compilé ici par inclusion dans le TU de
  test (même texte, mêmes includes), pas dans `ps3base_runtime`.
- Artefacts : `tree/` (arbre patché), `verify/` (patch appliqué sur archive neuve),
  `base_repo/` (export nu de `5f79938a`), journaux `run_vdec_codec.log`,
  `run_netctl.log`, `run_refusal.log`, `run_netctl_head.log`, `run_refusal_head.log`,
  `run_mutant_final.log`, `run_probe_hle.log`, `run_probe_absent.log`,
  `run_probe_key.log`, `run_verify.log`.
