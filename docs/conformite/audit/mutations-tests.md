# Revue par mutation — 17 tests HLE (audit indépendant)

Arbre audité : `.agents/worktrees/hle-conformite`, commit **58b928a8**
(2026-12-11 20:29 +0100). Copie de travail : `/tmp/opencode/mut2-audit/tree`
(dépôt jamais modifié).

Méthode, identique pour chaque test :

1. `cmake -B build -DPS3BASE_EXPORT_GATE=OFF -DCMAKE_BUILD_TYPE=Release`
   (les tests ne dépendent pas du code lifté ; `out/ppu` et `out/spu` vides) ;
2. baseline : les 17 binaires, **tous verts** avant mutation
   (`reasons 94/0`, `spu91 76/0`, `vdec 82/0`, `sd19 33/0`, `unresolved 24/0`,
   `fs4 51/0`, `syscb 29/0`, `osk2 55/0`, `np3 64/0`, `sync 23/0`, `clans 63/0`,
   `tus 66/0`, `l10n 23/0`, `msgdialog 29/0`, `mic 44/0`, `bgdl 63/0`,
   `celp 50/0`) ;
3. une mutation du source testé, recompilation de la seule cible, exécution
   (`timeout 120`), puis restauration du fichier depuis une copie ;
4. le test est déclaré mordant si au moins une assertion échoue **et** si
   l'échec nomme la faute introduite.

`Échecs` = nombre de lignes `[FAIL]` / `FAIL:` de la sortie mutée
(le total de checks est inchangé sauf mention).

## Tableau

| # | test | mutation (fichier:ligne) | échecs | verdict |
|---|------|--------------------------|--------|---------|
| 1 | `reasons_test` | `hle_unresolved.cpp:113` — raison `cellSail` remise au texte faux d'avant 2bca3e0a (« not loaded ») | **0 / 94** | **TROU** |
| 1b | `reasons_test` (contrôle) | `hle_unresolved.cpp:113` — deux modules partagent la même raison | 1 / 94 | mord |
| 2 | `spu91_test` | `channel_state.h:275` — suppression de `logged[k]++` (compteur du budget de log) | 1 / 76 | mord |
| 3 | `vdec_codec` | `cellVdec.cpp:451` — `ERR_NOSYS` → `VDEC_ERROR_ARG` sur un codec refusé | 9 / 82 | mord |
| 4 | `savedata_sd19` | `savedata_hle.h:406` — `list_delay_us()` rend 0 | 5 / 33 | mord |
| 5 | `unresolved_import` | `hle_unresolved.cpp:186` — `CELL_ENOSYS` → 0 | 7 / 24 | mord |
| 6 | `fs4_handlers` | `fs.cpp:551` — ancien chmod : `permissions()` + `CELL_EACCES` | 2 / 51 | mord |
| 7 | `syscb` | `cellSysutil.cpp:54` — borne `SYSUTIL_QUEUE_MAX` retirée de `post()` | 3 / 29 | mord |
| 8 | `osk2_handlers` | `cellOskDialog.cpp:178` — `ERR_PARAM` → `0x8002b502` (GET_SIZE_ERROR) | 7 / 55 | mord |
| 9 | `np3_handlers` | `sceNp_3.cpp:77` — codes INSUFFICIENT/INVALID échangés | 5 / 64 | mord |
| 10 | `sync_handlers` | `cellSync.cpp:78` — `vm::write32` → `memcpy` brut | 1 / 23 | mord |
| 11 | `clans_handlers` | `sceNpClans.cpp:88` — NULL test avant le test `s.init` | 1 / 63 | mord |
| 12 | `tus_handlers` | `sceNpTus.cpp:67` — `E_NP_NOT_INITIALIZED` 0x8002aa01 → 0x8002aa02 | 4 / 66 | mord |
| 13 | `l10n_convert` | `cellL10n.cpp:325` — les deux directions UTF-16↔UTF-8 échangées | 14 / 23 | mord |
| 14 | `msgdialog_policy` | `msgdialog.cpp:138` — `AutoCancel` ignoré (YES/NO rend toujours OK) | 1 / 29 | mord |
| 15 | `mic_handlers` | `cellMic.cpp:172` — `MIC_DEVICE_NOT_FOUND` → `CELL_OK` sur `cellMicOpen` | 4 / 44 | mord |
| 16 | `bgdl_handlers` | `cellBGDL.cpp:180` — écrit une entrée de 0x18 octets et rend 0 au lieu de refuser | 28 / 63 | mord |
| 17 | `celp_handlers` | `cellCelpEnc.cpp:86` — macro de refus rend 0 au lieu de `CELL_ENOSYS` | 27 / 50 | mord |

## Le trou : `reasons_test` ne pin aucun texte de raison

Mutation : dans `kAbsentModules`, la raison `cellSail` repasse de

```
libsail.prx absent; needs 48 imports (cellPamf 16 HLE, 21 blocked on data imports)
```

à l'ancien diagnostic faux

```
libsail.prx not loaded; 137 exports, needs cellPamf and cellDmux first
```

Résultat : **94 checks, 0 échec** — exactement le même score qu'à la baseline.
C'est précisément la régression que le commit 2bca3e0a (« cellSail etait dit
"pas charge" alors que libsail est lifte ») a corrigée, et le test ne la
détecte pas.

Pourquoi : toutes les assertions qui touchent au contenu relisent la table par
`hle::unresolved_reason()` (lignes 88-99, 154-156, 184-185), donc elles
comparent la table à elle-même. Les seules propriétés réellement indépendantes
sont la présence, la longueur ≤ 100, l'absence de `\n` et l'unicité :

- raison absente → échec (« a required module has a reason », taille du
  vecteur) ;
- raison dupliquée → échec (« two modules do not share one reason string »,
  vérifié en 1b : 1 échec) ;
- **raison fausse mais présente, courte et unique → aucun échec.**

La passe précédente (commit a47ea7fa) avait déjà fermé deux trous de la même
famille — `spu91_test` comparait `BUDGET` à lui-même et `vdec_codec` comparait
l'attribut attendu à la sortie de `write_attr`. Celui-ci est le troisième : la
table de raisons n'est jamais comparée à un littéral.

Assertion manquante : au moins un ancrage littéral sur les modules dont le
diagnostic a déjà été faux une fois, p. ex.

```cpp
check(std::strstr(hle::unresolved_reason("cellSail"), "libsail.prx absent") != nullptr,
      "cellSail dit que le PRX est absent, pas qu'il n'est pas charge");
```

ou, plus robuste, un fragment qui distingue les deux diagnostics
(`"absent"` / pas de `"not loaded"`) pour `cellHttp`, `cellSsl` et `cellSail`,
les trois entrées corrigées par 2bca3e0a. Le test garde alors son rôle de
census : une raison qui envoie lifter ce qui est déjà lifté est un échec, pas
une formulation.

## Ce que les autres mutations montrent

- **Codes de retour** : chacune des mutations de code est attrapée par plusieurs
  assertions, y compris la valeur exacte et l'extension de signe en r3
  (`unresolved_import`, `celp`, `tus`, `mic`, `vdec`, `osk2`, `np3`).
- **Ordre des contrôles** : `clans_handlers` n'a qu'une assertion qui mord
  (`double Init with NULL commId is ALREADY_INITIALIZED`), mais elle nomme
  exactement l'inversion (sceNpClans.cpp:89 vs :94) ; `osk2` couvre l'ordre
  PARAM-avant-BUSY par deux checks distincts.
- **Non-écriture sur échec** : `bgdl_handlers` attrape l'écriture sur 4 axes
  (code bas 32, code signé, buffer 0x200, service_id) ; `fs4_handlers` attrape
  à la fois le mode hôte modifié et le `CELL_OK` attendu là où l'hôte refuse
  (enfant non privilégié).
- **Funnel de réservation** : `sync_handlers` est le seul à distinguer
  `write32` d'un `memcpy` brut, via la version de ligne 128 octets ; la
  mutation le prouve (1 échec ciblé).
- **Délais** : `savedata_sd19` attrape la suppression du délai sur les cinq
  assertions de bornes (100 ms, 500 ms, après-funcStat, LIST et save modifié).
- **Budget de log** : `spu91_test` mord sur `logged[k]++` (1 échec) ; le budget
  lui-même est désormais épinglé au littéral 8 (commit a47ea7fa).

## Note sur l'arbre mouvant

Pendant l'audit, HEAD est passé de 17c42a33 à 58b928a8 (docs et deux
corrections de tests en a47ea7fa). La copie a été refaite sur 58b928a8 avant
les mesures ; les chiffres ci-dessus sont ceux de ce commit. Un audit lancé sur
une copie plus ancienne avait mesuré `vdec_codec` 78/79 : c'était le test
périmé d'avant 17c42a33, pas une régression du code.

## Reproduire

```
cd /tmp/opencode/mut2-audit
sh baseline.sh                      # 17/17 verts
sh one.sh reasons_test reasons_text # le trou : 0 échec
sh one.sh reasons_test reasons_duplicate
sh one.sh <cible> <mutation>        # mutations définies dans mutate.py
```
