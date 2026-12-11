# spu91b — intégration de `respu91` sur HEAD 3d13dd2a

Lot : écart 9.1 (compteur de refus de canal SPU, `PS3BASE_SPU_STRICT_CHANNELS`,
test `spu91_test` 75 checks).
Livrables : `/tmp/opencode/work/spu91b/spu91b.patch`, ce rapport,
`/tmp/opencode/work/spu91b/verify.sh` + `verify.log`.

HEAD intégré : `3d13dd2a8b3d59e0b41f82fab29f9063abe6340c`
(`.agents/worktrees/hle-conformite`, jamais modifié — seuls `git archive` et des
`read` y ont été faits ; tout le travail est dans `/tmp/opencode/work/spu91b`).

## 1. Pourquoi `respu91.patch` ne s'appliquait plus

`git apply --3way` sur une copie de HEAD :

```
Applied patch to 'runtime/include/spu/channel_state.h' cleanly.
error: patch failed: runtime/src/spu/thread.cpp:1444
Applied patch to 'runtime/src/spu/thread.h' cleanly.
```

Un seul hunk est en cause, le 7e de `thread.cpp` : l'insertion de
`SpuThread::note_channel_fault`. Son contexte de fin était

```
     }
 }
 
 void SpuThread::dma(uint32_t cmd, uint32_t lsa, uint32_t ea, uint32_t size, uint32_t list_element, uint32_t list_pos) {
     if (!size) return;
```

Or HEAD a, entre `note_dma_refusal` (fin ligne 1446) et `dma()` (ligne 1475),
l'instrumentation SSX du round 60 qu'il n'avait pas :

* `namespace {` — HEAD 1447
* `queue_read_check()` — HEAD 1448-1452 (commentaire) / 1453
* `queue_line()` — HEAD 1468
* `}  // namespace` — HEAD 1472

Les trois lignes de contexte de fin du hunk existent donc 29 lignes plus bas, et
`git apply` refuse. (`patch -p1` acceptait, mais avec « fuzz 2 », c'est-à-dire en
jetant deux des trois lignes de contexte : placement non déterministe. Refusé.)

## 2. Méthode d'intégration

1. Patch découpé par fichier ; `thread.cpp` privé du seul hunk 7 (script Python,
   `/tmp/opencode/work/spu91b/thread_noh7.patch`).
2. Les 10 hunks restants de `thread.cpp` appliqués par `git apply` sur un dépôt
   local dont le commit de base **est** HEAD :

```
Hunk #7 succeeded at 1981 (offset 55 lines).
Applied patch runtime/src/spu/thread.cpp cleanly.
```

   (le « hunk #7 » affiché est l'ancien hunk 8, le `default` de `process_mfc` ;
   l'offset 55 = les 41 lignes déjà insérées par les hunks précédents + 14.)
   `channel_state.h` et `thread.h` : `Applied cleanly`.
3. Le hunk 7 (34 lignes ajoutées : 33 de code + 1 blanc) inséré **à la main,
   verbatim**, entre le `}` de `note_dma_refusal` + sa ligne blanche et le
   `namespace {` de SSX. Contrôle d'identité fait après coup :

```
$ diff want.txt ins.txt        # +lines du hunk 7  vs  bloc inséré
IDENTICAL
```

4. `git diff` du dépôt local = le patch final ; 413 lignes, comme l'original.

## 3. Ce qui est conservé de HEAD, ligne par ligne

Aucune ligne de HEAD n'est supprimée en dehors des 7 lignes que le patch
remplace lui-même (§4). En particulier :

| HEAD | contenu | état dans le résultat |
|---|---|---|
| 1447 | `namespace {` (bloc SSX) | intact, nouveau 1532 |
| 1448-1452 | commentaire « Measurement only (SSX round 60) » | intact, 1533-1537 |
| 1453-1467 | `queue_read_check()` (accès `PS3BASE_QUEUE_READ_CHECK`, 24 lignes de log max, comparaison `memcmp` LS/mémoire) | intact, 1538-1552 |
| 1468-1471 | `queue_line()` (`0x41dfe600/680/800/880`) | intact, 1553-1556 |
| 1472 | `}  // namespace` | intact, 1557 |
| 1473-1474 | lignes blanches | intactes, 1558-1559 |
| 1594 | `if (size == 128 && queue_line(ea) && logging::uptime() > 25.0) queue_read_check(...)` | intact, nouveau 1679 |
| 1898 | `PS3BASE_PUTLLC_LINE` / `atomline` sur GETLLAR | intact |
| 1910-1952 | `PS3BASE_PUTLLC_DUMP` : snapshot/payload/guest-after, `putllcdump` | intact |
| 1953-1966 | `g_putllc_ok/fail`, `spuput` | intact |
| 1968-2004 | `PS3BASE_PUTLLC_LINE` par ligne, `GOWA_PUTLLC_TRACE`, `atomline` PUTLLUC/PUTQLLUC | intact |
| 1815 | `queue_read_check(... ls + (lsa & 0x3FF80))` sur GET de liste | intact, nouveau 1900 |
| 1565 | `LOG_INFO("dmaw", ...)` | intact |

Preuve mécanique, et non pas à l'œil :

```
$ git diff -U0 runtime/src/spu/thread.cpp | grep '^@@'
@@ -339 +339,8 @@     @@ -694  +715,15 @@    @@ -1446,0 +1498,34 @@
@@ -355 +362 @@     @@ -746  +781,5  @@    @@ -1933 +2018,7 @@
@@ -507,0 +515,14 @@ @@ -849  +888,6 @@
                    @@ -853,0 +898,5 @@
                    @@ -856,0 +906,2 @@
                    @@ -859  +910 @@
```

Aucun hunk entre `-1446` et `-1933` : toute la zone `dma()` → `process_mfc()`
(lignes HEAD 1475-1932), qui contient l'instrumentation SSX **et** les dumps
PUTLLC, est byte-identique. Vérifié aussi par extraction :

```
$ diff <bloc SSX extrait de HEAD> <bloc SSX extrait du résultat>
SSX BLOCK IDENTICAL            (29 lignes, `namespace {` → `void SpuThread::dma`)
```

## 4. Ce qui est inséré / remplacé

Les 7 lignes de HEAD remplacées (toutes des lignes que le patch remplace
lui-même, aucune n'appartient à SSX) :

```
HEAD 339 :     case 9: return 0;                                    (switch avant verrou)
HEAD 355 :     case 9: return 0;                                    (switch après verrou)
HEAD 694 :     case 23: tag.write_update(value); return;            (chemin rapide sans verrou)
HEAD 746 :     case 23: tag.write_update(value); return;            (chemin verrouillé)
HEAD 849 :             LOG_ERROR(... unknown WrOutIntrMbox code ...);
HEAD 859 :         LOG_ERROR(... write 0x%x to unknown channel ...);
HEAD 1933:         LOG_ERROR(... unknown MFC command ...);
```

Insertions, par position dans le fichier résultat :

| résultat | lignes | contenu |
|---|---|---|
| `thread.cpp` 339-346 | +8 | `channel_count_impl` pré-verrou : `case 9:` → `note_channel_fault(CHANNEL_FAULT_RCHCNT_UNKNOWN, ch, 0, 0xFF, ctx.pc); return 0;` |
| `thread.cpp` 362 | ±1 | second `case 9: return 0;` = même ligne + commentaire « unreachable » |
| `thread.cpp` 515-528 | +14 | `dump_channel_table` : total des refus + une ligne par motif (via `channel_fault_line`) |
| `thread.cpp` 715-729 | +15 | chemin rapide : `case 23` avec `if (!tag.write_update(value)) note_channel_fault(...)` **et** `case 9:` → `CHANNEL_FAULT_WRCH_MSSYNC` |
| `thread.cpp` 781-785 | +5 | chemin verrouillé : `case 23` même règle |
| `thread.cpp` 888-893 | +6 | `WrOutIntrMbox` code inconnu → `CHANNEL_FAULT_OUTINTR_UNKNOWN` |
| `thread.cpp` 898-902 | +5 | chemin verrouillé `case 9:` → `CHANNEL_FAULT_WRCH_MSSYNC` |
| `thread.cpp` 906-907 | +2 | commentaire sur 69/70/71 (no-op de référence) |
| `thread.cpp` 910 | ±1 | `default` → `CHANNEL_FAULT_WRCH_UNKNOWN` |
| `thread.cpp` 1498-1531 | +34 | `g_strict_channels` (env `PS3BASE_SPU_STRICT_CHANNELS`) + `SpuThread::note_channel_fault` |
| `thread.cpp` 2018-2024 | +7 | `process_mfc` `default` → `CHANNEL_FAULT_MFC_UNKNOWN` |
| `thread.h` 207-215 | +9 | membre `ChannelFaults channel_faults{}` + déclaration `note_channel_fault` |
| `channel_state.h` 3,5 | +2 | `#include <cstddef>`, `#include <cstdio>` |
| `channel_state.h` 116-124 | +9/-5 | `write_update` passe de `void` à `bool` (commentaire réécrit, `return false` hors barème) |
| `channel_state.h` 138 | +1 | `return true;` en fin de `write_update` |
| `channel_state.h` 181-350 | +170 | `enum ChannelFault` (223), `ChannelFaultInfo`, `ChannelFaults` (259), `channel_fault_line` (292), `channel_fault_fatal` (339), `wrch_ignored`, `wrch_is_mssync` |

Total : 3 fichiers, +289 / −12 (dont les 7 de `thread.cpp` ci-dessus et 5 dans
`write_update`).

`note_channel_fault` : une seule définition (thread.cpp:1511), 8 appels, aucun
autre TU ne le définit → pas de doublon à l'édition de liens. Les miroirs jobsys
appellent `t.tag.write_update(v)` sans lire le `bool` : c'est légal et compilé
(0 erreur) ; ils ne sont pas touchés, le patch ne les touche pas.

## 5. Vérification (`/tmp/opencode/work/spu91b/verify.sh`)

```
=== 1. thread.cpp parses            exit=0
=== 2. spu91_test                    75 checks, 0 failures      exit=0
=== 3. spu_channel_conformance     104 checks, 0 failures      exit=0
=== 4. jobsys mirrors (fsyntax-only)
exec exit=0 errors=0
edge_exec exit=0 errors=0
shadow exit=0 errors=0
verify exit=0 errors=0
=== RESULT  ALL GREEN
```

Le patch final est revalidé sur une **archive neuve de HEAD**, pas sur l'arbre
de travail :

```
$ git archive HEAD | tar -x -C /tmp/opencode/work/spu91b/fresh
$ cd fresh && git apply --check -p1 .../spu91b.patch   → exit 0
$ patch -p1 --dry-run < .../spu91b.patch               → 3 fichiers, aucun fuzz
$ git apply -p1 .../spu91b.patch
$ diff -ru tree/runtime fresh/runtime  → vide (identique au résultat testé)
$ spu91_test (arbre fraîchement patché)            → 75 checks, 0 failures
$ spu_channel_conformance (idem)                   → 104 checks, 0 failures
```

## 6. Différence avec `respu91.patch`

Identique au caractère près, sauf trois choses attendues :

* les hashes `index` (7 chiffres au lieu de 8, config de l'arbre local) ;
* le contexte de fin du hunk d'insertion : HEAD 1447-1449 (bloc SSX) au lieu de
  la signature de `dma()` — 3 lignes, c'est ce qui fait que le patch s'applique
  sur HEAD 3d13dd2a sans fuzz ;
* l'en-tête de l'ancien hunk 8 : `@@ -1933 +2018,7 @@` au lieu de
  `@@ -1841 +1926,13 @@` (décalage dû à l'instrumentation SSX de HEAD).
