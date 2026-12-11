# cellSync — `cellSyncMutexInitialize` (HLE)

Date: 2026-12-11. Périmètre: `/tmp/opencode/work/sync/`, lecture seule sur
`/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`.

## 1. Le NID et l'état du module

`docs/conformite/data/console-map.json`, `modules.cellSync` :

| champ | valeur |
|---|---|
| `fns` | 42 (exports libsre) |
| `stubs` | 6 (les `_cellSyncLFQueue*`, `todo()` + `CELL_OK` chez RPCS3) |
| `imported` | 1 |
| `ours` | 1 (résolu par **LLE**, `where: "image liftée"`) |
| `games` | `ssx` |

La seule ligne de `games.ssx.rows` de ce module :

```
{ "module": "cellSync", "name": "cellSyncMutexInitialize",
  "nid": "A9072DEE", "ours": "LLE", "where": "image liftée" }
```

NID confirmé **A9072DEE**. `docs/conformite/00-inventaire.md:914` et
`docs/conformite/audit/couverture-finale.md:212` disent la même chose, et
`docs/conformite/scan/lle-path.md:95` rappelle que `cellSync` fait partie des 42
exports de **libsre** déjà liftés (`cellSpurs` 149 + `cellDaisy` 52 +
`cellSync` 42 + `cellSheap` 18 + `cellOvis` 4 + `cellSpudll` 2).

Conséquence à ne pas perdre de vue : chez `ppu_runtime.cpp:187-205`, `resolve()`
balaye d'abord les exports liftés (`for (uint32_t i = 0; i < image::export_count; ...)`,
lignes 192-196) **avant** `hle::find` (195-199). Pour ssx, l'init est donc servie
par l'image Sony liftée ; ce handler est le corps de repli, et c'est ce repli qui
doit dire la vérité sur la structure.

## 2. Spécification (RPCS3 = le comportement console)

`refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSync.cpp:41-58` :

```cpp
error_code cellSyncMutexInitialize(vm::ptr<CellSyncMutex> mutex)
{
    if (!mutex) return CELL_SYNC_ERROR_NULL_POINTER;        // :45-48
    if (!mutex.aligned()) return CELL_SYNC_ERROR_ALIGN;     // :50-53
    mutex->ctrl.exchange({0, 0});                           // :55
    return CELL_OK;                                         // :57
}
```

- **Signature** : `error_code cellSyncMutexInitialize(vm::ptr<CellSyncMutex>)`,
  un seul argument, donc `r3` seul. Rien d'autre n'est lu ni écrit.
- **Alignement** : `vm::ptr::aligned()` (`Emu/Memory/vm_ptr.h:110-113`) vaut
  `(addr & (alignof(T) - 1)) == 0` ; `alignof(CellSyncMutex)` = 4 par
  `CHECK_SIZE_ALIGN(CellSyncMutex, 4, 4)` (`cellSync.h:71`). Donc **4 octets**,
  pas 16 ni 128.
- **Structure** (`cellSync.h:39-71`) :

```cpp
struct CellSyncMutex {
    struct Counter { be_t<u16> rel; be_t<u16> acq; /* :46-65 lock_begin/try_lock/unlock */ };
    atomic_t<Counter> ctrl;
};
CHECK_SIZE_ALIGN(CellSyncMutex, 4, 4);
```

  4 octets, deux demi-mots **big-endian** : `rel` = compteur relâché, `acq` =
  compteur acquis. `ctrl.exchange({0,0})` est donc l'écriture d'un mot de 32 bits
  à zéro, et non deux `u16` séparés. Le format importe : sous LLE ce sont les
  `cellSyncMutexLock`/`Unlock` liftés qui manipulent ce mot
  (`cellSync.cpp:74-84` : `lock_begin` incrémente `acq` et rend l'ancienne
  valeur, puis on attend `rel == ordre` ; `unlock` incrémente `rel`).
- **Codes rendus** (`cellSync.h:12-31`) : `CELL_SYNC_ERROR_NULL_POINTER`
  `0x80410111` (:27), `CELL_SYNC_ERROR_ALIGN` `0x80410110` (:26). Les deux sont
  des erreurs (bit 31), pas des `not_an_error`. `CELL_SYNC_ERROR_FAULT`
  `0x8041010D` (:23) existe dans la même énumération.
- **Ordre des contrôles** : nul, puis alignement, puis écriture. Un pointeur
  non aligné **et** non mappé rend donc ALIGN.
- **Enregistrement** : `DECLARE(ppu_module_manager::cellSync)("cellSync", ...)`
  `cellSync.cpp:1656-1660` — le module est `cellSync`, exactement le nom que
  porte l'import de ssx.

## 3. Ce qui a été écrit

`/tmp/opencode/work/sync/cellSync.cpp` — un seul `HLE_FUNC(cellSync,
cellSyncMutexInitialize)` :

| entrée | rendu | écriture |
|---|---|---|
| `mutex == 0` | `0x80410111` | aucune |
| `mutex % 4 != 0` | `0x80410110` | aucune |
| mappé, aligné | `0` | `vm::write32(mutex, 0)` (les 4 octets de `ctrl`) |
| aligné, **non mappé** | `0x8041010d` + `LOG_WARN` | aucune |

Le `vm::write32` passe par le funnel `pgw` (en-tête `runtime/pgwrite.h`), donc la
réservation `lwarx/stwcx` de la ligne est invalidée et les watches voient
l'écriture — un `memcpy` aurait laissé un thread invité committer sur une valeur
qu'il n'a pas observée. Taille et alignement sont des constantes nommées
(`MUTEX_SIZE = 4`, `MUTEX_ALIGN = 4`), citées à `cellSync.h:71`.

**Écart nommé, un seul** : RPCS3 ne vérifie pas que la destination est mappée et
faultrait dans l'émulateur (`cellSync.cpp:55`). Ici une destination non mappée
rend `CELL_SYNC_ERROR_FAULT` — le code errno de l'énumération du module
(`cellSync.h:23`) — et le log nomme l'adresse. C'est une erreur, jamais
`CELL_OK` : rien n'a été initialisé. Même choix que `cellStorage.cpp:24-31`.

## 4. Autres exports du module

**Aucun autre export de `cellSync` n'est importé par un jeu de la machine.**
`modules.cellSync.imported = 1`, et `games.ssx` n'a qu'une ligne pour ce module.
Donc rien d'autre n'a été écrit, et c'est volontaire : sans import, il n'y a pas
de contrat, et un corps deviné serait exactement le faux succès que AGENTS.md
interdit.

Ce qui existe chez RPCS3 et resterait absent si un titre l'importait un jour :

- `cellSyncMutexLock` `1BB675C2`, `cellSyncMutexTryLock` `D06918C4`,
  `cellSyncMutexUnlock` `91F2B7B0` — implémentés sérieusement chez RPCS3
  (`cellSync.cpp:60-129`), sur le **même** mot `ctrl` que celui initialisé ici.
  Le format écrit par ce handler est donc déjà le bon si on les ajoute.
- `cellSyncBarrier*` (5), `cellSyncRwm*` (5), `cellSyncQueue*` (10),
  `cellSyncLFQueue*` (14) — voir `cellSync.h:73-361` pour les structures ; les
  six `_cellSyncLFQueue*` sont des `todo()→CELL_OK` même chez RPCS3
  (`console-map.json: modules.cellSync.stubs = 6`).

Risque résiduel, nommé pour l'opérateur : si l'image liftée de libsre venait à
ne pas charger, ssx résoudrait `MutexInitialize` en HLE et le reste du module
nulle part. Ce n'est pas un scénario de ssx (il n'importe que l'init), mais un
module à moitié HLE à moitié LLE est un état à connaître.

## 5. Preuve de compilation et d'exécution

Sources de la recette : `CMakeLists.txt:755-759` (le binaire `sync2_deadlk`
linke `memory/regions/mem/reservation/codewatch/backtrace_port/host/log`).

```
g++ -std=c++20 -O1 -march=x86-64-v3 -ffp-contract=off -fno-strict-aliasing \
  -I runtime/include -I runtime/src -I runtime/src/hle \
  /tmp/opencode/work/sync/applytest/tests/sync_handlers.cpp \
  runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp \
  runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/backtrace_port.cpp \
  runtime/src/host.cpp runtime/src/log.cpp \
  -o /tmp/opencode/work/sync/sync_handlers_intree -lpthread -ldl
```

Sortie, **compte exact : 17 vérifications, 0 échec** :

```
I   0.000111 [2435191] vm: guest base 0x722673600000 (backing: os)
W   0.000603 [2435191] cellSync: cellSyncMutexInitialize(0xd0010000): not mapped, 4 bytes needed
sync_handlers: 17 checks, 0 failures
exit=0
```

Les 17 `CHECK` de `/tmp/opencode/work/sync/sync_handlers.cpp`, dans l'ordre du
fichier :

1. `hle::find("cellSync", "cellSyncMutexInitialize")` non nul — c'est la **clé
   de registre** que `ppu_runtime.cpp:88-91` cherche, pas seulement le corps ;
2. `hle::find("cellSync2", "cellSyncMutexInitialize")` nul (module distinct, pas
   d'alias) ;
3. `hle::find("cellSync", "cellSyncMutexLock")` nul (aucun corps deviné) ;
4. l'allocation invitée a réussi ;
5. `mutex == 0` → `0x80410111` ;
6. `mutex+1` → `0x80410110` ;
7. `mutex+2` → `0x80410110` ;
8. pointeur non mappé **et** non aligné → `0x80410110` (l'ordre des contrôles est
   celui de la référence) ;
9. mot pré-rempli à `0xdeadbeef` puis init → `CELL_OK` ;
10. `ctrl` vaut `0` après l'init (`rel = 0`, `acq = 0`) ;
11. `ctrl-4` et `ctrl+4` intacts (`0x11111111`, `0x22222222`) : exactement 4
    octets écrits ;
12. ré-initialisation d'un mutex déjà utilisé → `CELL_OK` (c'est un store, pas un
    `BUSY`) ;
13. et le mot est bien remis à zéro ;
14. allocation d'une seconde page pour le cas non mappé ;
15. `vm::dealloc` réussit ;
16. la plage est effectivement non mappée ;
17. destination non mappée → `0x8041010d`, jamais `CELL_OK`.

Le fichier compile aussi **seul** en unité de traduction (`g++ -c`, `-Wall
-Wextra` : seuls les `unused parameter base` habituels de tous les `HLE_FUNC`),
et aucun symbole défini n'entre en collision avec `cellSync2.o` :

```
$ nm --defined-only -g cellSync.o | comm -12 - <(nm --defined-only -g cellSync2.o)
_ZGVN3pgw6detail7t_stageE ... (weak, inline par pgwrite.h, pas un duplicate)
```

## 6. Couverture vue par l'outil de conformité

`tools/conformite_map.py:261-278` classe un handler `stub` si son corps est
exactement `{ ret(ctx, ...); }`, `implemented` sinon. Sur une arborescence
factice contenant le fichier livré :

```
('cellSync', 'cellSyncMutexInitialize') {'state': 'implemented',
                                         'file': 'runtime/src/hle/cellSync.cpp'}
```

Le module `cellSync` passe donc de « 1 import, 0 handler HLE » à « 1 import,
1 handler HLE implémenté » (le chemin LLE reste prioritaire pour ssx).

## 7. Livrables

| fichier | quoi |
|---|---|
| `/tmp/opencode/work/sync/cellSync.cpp` | le handler (3 761 o) |
| `/tmp/opencode/work/sync/sync_handlers.cpp` | le test (5 863 o), 17 checks |
| `/tmp/opencode/work/sync/sync.patch` | `-p1`, 3 fichiers, appliqué et vérifié (dry-run puis apply, contenu octet pour octet identique) |
| `/tmp/opencode/work/sync/sync_handlers` | binaire compilé et lancé |

Le patch ajoute `runtime/src/hle/cellSync.cpp`, `tests/sync_handlers.cpp` et la
stanza CMake `sync_handlers` après `sync2_deadlk` (`CMakeLists.txt:757-759`).
Rien n'a été écrit dans l'arbre de travail.

Ce qui resterait à faire côté opérateur, hors de mon périmètre :
régénérer `docs/conformite/data/console-map.json` et `00-inventaire.md` avec
`tools/conformite_map.py`, puis mettre à jour la ligne `cellSync` de
`audit/couverture-finale.md:210-212` (« module LLE : servis par l'image liftée »),
qui reste vraie pour ssx mais ne dit plus que le module n'a aucun corps chez nous.
