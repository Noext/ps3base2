# Décision — `cellStorage` (`DataImport`, `DataImportMove`, `DataExport`)

> **Mis a jour le 2026-12-11** : le compte « 48 importees, 39 chez nous » est
> perime : `console-map.json` donne `cellSysutil` 48 importees et **48 servies**
> (dont les 3 `cellStorageData*`, inchangees). Le reste de la decision — aucun
> des quatre titres n'importe `cellStorage`, 0 ligne sur 975 — n'a pas bouge.
> Source : `console-map.json` (`modules.cellSysutil`), `games`.

Rôle : auditeur. Aucun code modifié, aucun build, aucun test lancé.
Sources lues : `docs/conformite/scan/storage.json`, `docs/conformite/data/console-map.json`,
`runtime/src/hle/cellGame.cpp`, `runtime/src/hle/cellSysutil.cpp`, `runtime/include/runtime/sysutil_events.h`,
`runtime/src/hle/support.cpp`, `runtime/src/ppu_runtime.cpp`, et `refs/rpcs3/Emu/Cell/Modules/cellStorage.{cpp,h}`
via `/root/Dev/ps3/refs/rpcs3` (le symlink `refs/` est absent de ce worktree).

## 1. Nos jeux importent-ils `cellStorage` ? Non.

- `console-map.json` n'a **pas** de clé `modules.cellStorage`. Les trois fonctions sont rangées sous
  `modules.cellSysutil`, ce qui est exact : RPCS3 les enregistre par
  `REG_FUNC(cellSysutil, …)` depuis `cellSysutil_Storage_init()` (cellStorage.cpp:82-86), donc il n'existe
  aucun PRX `cellStorage` à importer.
  NIDs : `cellStorageDataImportMove` `27AC51E4`, `cellStorageDataImport` `918288FB`,
  `cellStorageDataExport` `ABC3CD2C`, `rpcs3_state: "partial"`.
- `modules.cellSysutil.games` = `gta, ssx, lego, rc2` (220 fns RPCS3, 48 importées, 39 chez nous).
- Balayage des quatre `games.*.rows` (242 + 336 + 281 + 116 = 975 imports) sur les trois NIDs et sur
  `/Storage/` : **0 occurrence des trois NIDs**. Le seul hit est
  `lego → sceNp::sceNpLookupTitleSmallStorage` (`CA39C4B2`), qui n'a aucun rapport.

Conclusion : la famille est morte chez nous. Elle sert au transfert de données PS1/PS2/PSP vers ou depuis
un support externe ; aucun de nos quatre titres (tous disc game) ne l'importe.

## 2. Si un titre l'appelait aujourd'hui

Aucun handler n'existe (`rg -n "cellStorage|StorageData" runtime/` → rien hors docs). L'import tombe donc
dans la branche non résolue de `runtime/src/ppu_runtime.cpp:941-945` :

```cpp
if (!slot.warned.exchange(true)) {
    LOG_WARN("import", "unimplemented %s::%s (0x%08x) r3=0x%llx r4=0x%llx", …);
}
ctx.gpr[3] = 0;
```

Le titre reçoit donc **r3 = 0 = `CELL_OK`**, une seule ligne de log par slot d'import (les appels suivants
sont muets), et rien d'autre : `param` jamais lu, aucune structure écrite, **aucun callback armé**, r4..r9
intacts. Ce n'est pas une erreur explicite : c'est un code de succès sans le callback qui va avec.

## 3. Décision : (a) — reproduire RPCS3 (`CELL_OK` + `funcFinish` différé)

| | r3 | `funcFinish` | ce que fait le jeu |
|---|---|---|---|
| **(a) RPCS3** | `0` | appelé une fois au prochain `cellSysutilCheckCallback`, avec `(0, userdata)` | sa machine à états avance, affiche « terminé », puis échoue **plus loin** en ouvrant un fichier absent |
| **(b) non résolu (aujourd'hui)** | `0` | **jamais** | teste le retour → croit l'export accepté ; ou attend le callback → boucle pour toujours. Ni console ni RPCS3 |
| **(c) erreur explicite** | `0x8002be0x` | jamais (ou avec le code d'erreur) | prend sa branche d'échec et affiche « import impossible », alors que la console réussit |

**Pourquoi (a).** La règle du dépôt est en deux temps : ce qui n'est pas implémenté refuse **et nomme** ;
ce qui est implémenté répond **comme la console**, ce qui « en pratique veut dire RPCS3 » (AGENTS.md,
« An implemented syscall answers what the console answers »). Les trois fonctions existent sur la console,
RPCS3 en donne la réponse : `CELL_OK` immédiat et un `funcFinish(CELL_OK, userdata)` différé. C'est donc du
second cas, et la réponse est un succès légitime.

**(b) est le pire choix, pas le choix neutre.** « Laisser non résolu » ne produit pas un refus : la branche
non résolue répond déjà `0`. On a donc un faux succès *et* aucun callback — la seule combinaison qu'aucune
des deux implémentations de référence ne produit. C'est exactement ce que « never a fake success » interdit,
et c'est aggravé par le log unique : le premier appel est nommé, les suivants ne le sont plus.

**(c) est interdit par la règle.** Refuser ce que la console accepte est la faute qui a coûté une session
entière : `sys_fs_chmod` et `sys_net_*` rendaient des erreurs que RPCS3 ne rend pas, libnet s'est arrêté de
s'initialiser et le titre est passé de 7081 frame flips à zéro. Un titre qui teste `if (r3) goto fail` sur
un export de sauvegarde prendrait sa branche d'échec pour une raison que la console ne produit jamais.
Les codes `CELL_STORAGEDATA_ERROR_*` existent, mais RPCS3 n'en atteint aucun : les inventer, c'est écrire
depuis la mémoire plutôt que depuis `cellStorage.h`.

**Réserve à inscrire noir sur blanc.** (a) n'est pas le comportement *complet* de la console : la console
copie réellement (`IMPORT.BIN` / `EXPORT.BIN`) et affiche son utilitaire de sélection de support. Ce
comportement n'est documenté nulle part dans RPCS3, et le deviner serait précisément le « transcribe from
memory » que le dépôt interdit après trois sessions perdues. La copie réelle est donc un milestone séparé,
à écrire contre un titre qui l'exerce — aucun des nôtres ne le fait. D'ici là, la déviation est : succès
annoncé, aucun fichier produit. Elle n'est observable que par un titre qui ouvrirait ensuite ce qu'il a
exporté.

Quand un titre apparaîtra avec cet import, `PS3BASE_RESOLVE_LOG=1` et `cbwatch::note_import` donneront le
compte d'appels : c'est la mesure qui déclenche le travail, pas la présence de la fonction dans la liste.

## 4. Éléments exacts à écrire pour (a)

1. **Fichier et enregistrement.** `runtime/src/hle/cellStorage.cpp` (le glob de `CMakeLists.txt:48`
   ramasse `runtime/src/hle/*.cpp`, `CONFIGURE_DEPENDS`, aucune ligne CMake à ajouter). Le module passé à
   `HLE_FUNC` doit être **`cellSysutil`** : `hle::find(imp.module, imp.name)` compare la chaîne lue dans
   l'ELF, et les trois imports sont dans `cellSysutil`. Un `HLE_FUNC(cellStorage, …)` ne serait jamais trouvé.
   Donc `HLE_FUNC(cellSysutil, cellStorageDataImport)`, `…ImportMove`, `…Export`.
2. **Constantes**, dans un `storage_hle.h` (ou `sysutil_hle.h`), recopiées de `cellStorage.h:4-19` — pas de
   mémoire : `CELL_STORAGEDATA_ERROR_BUSY` `0x8002be01`, `INTERNAL` `0x8002be02`, `PARAM` `0x8002be03`,
   `ACCESS_ERROR` `0x8002be04`, `FAILURE` `0x8002be05`, `VERSION_CURRENT` `0`, `VERSION_DST_FILENAME` `1`.
   Seul `PARAM` sera effectivement rendu (cf. 3), les quatre autres restent déclarés pour la fiche.
3. **Signatures et relevé des arguments** (7 arguments, ABI r3..r9) :
   - `DataImport` / `DataImportMove` : `(u32 version, char* srcMediaFile, char* dstHddDir,
     CellStorageDataSetParam* param, CellStorageDataFinishCallback funcFinish, u32 container, void* userdata)`
   - `DataExport` : mêmes positions, `srcHddFile` / `dstMediaDir`.
   Mapping : `version = a32(ctx,0)`, `src = a32(ctx,1)`, `dst = a32(ctx,2)`, `param = a32(ctx,3)`,
   `funcFinish = a32(ctx,4)` (gpr7), `container = a32(ctx,5)` (gpr8), `userdata = a32(ctx,6)` (gpr9).
   `funcFinish` est un pointeur de fonction PPU, donc une **adresse de descripteur `.opd`**, pas une adresse
   de code : c'est ce que `call_guest(ctx, opd, …)` attend déjà (`support.cpp:27-41`). Ne jamais la comparer
   à une borne de texte.
4. **Validation.** RPCS3 n'en fait aucune sur les sept arguments. Nous : une seule, et c'est une déviation
   assumée et commentée — `funcFinish == 0 || !vm::range_mapped(funcFinish, 8)` →
   `LOG_WARN` nommant la fonction puis `ret(ctx, CELL_STORAGEDATA_ERROR_PARAM)`, **aucun callback armé**.
   Rationale identique au helper `mapped()` de `cellSysutil.cpp:44-50` : RPCS3 déréférence et faute au
   dispatch ; ce runtime ne peut pas laisser un pointeur invité tuer un thread hôte, et `PARAM` est le code
   que cette famille définit pour un argument invalide. Rien d'autre : `version` 0 et 1 acceptés,
   `container` ignoré, `param` **jamais** déréférencé (le faire serait une écriture et une source de faute
   que RPCS3 n'a pas).
5. **Log.** Un `LOG_INFO` par appel avec `version`, les deux chemins via `gstr()`, `container`, `userdata`
   (RPCS3 logue les sept) **plus une phrase explicite « no file copied »**, pour que le log ne raconte pas
   un transfert qui n'a pas eu lieu. C'est la seule partie honnête d'un handler qui répond OK sans I/O.
6. **Événement sysutil.** Une entrée, forme de `msgdialog.cpp:91-99` :

   ```cpp
   sysutil_post([fn, ud](ppu::Context& c) { call_guest(c, fn, 0 /* CELL_OK */, ud); });
   ```

   `CellStorageDataFinishCallback` = `void(s32 result, void* userdata)` : r3 = résultat, r4 = userdata.
   Un seul callback, **pas de `funcStat`** : le couple LIST-LOAD-SAVE appartient à `cellSaveData`, pas ici.
   Aucun enregistrement de slot `cellSysutilRegisterCallback` : c'est un pointeur direct, l'événement est
   drainé par `cellSysutilCheckCallback` (`cellSysutil.cpp:106-118`).
7. **Ordre.** Armer l'entrée **avant** de rendre, la délivrer seulement au prochain
   `cellSysutilCheckCallback`, jamais pendant l'appel : c'est le contrat, et c'est la raison d'être de la
   file. Concrètement : construire le lambda, `sysutil_post`, puis `ret(ctx, 0)`. Un seul callback par
   appel, quelle que soit la branche.
8. **Test** `tests/cellstorage.cpp` + deux blocs CMake (~14 lignes), sur le patron de
   `tests/sysutil_handlers.cpp` : `#include "runtime/src/hle/cellStorage.cpp"`, `hle::sysutil_post` remplacé
   par un capteur de lambda, `hle::call_guest` remplacé par un enregistreur `(opd, a0, a1)`. Vérifie :
   (i) `r3 == 0` pour les trois handlers ; (ii) exactement **une** entrée en file ; (iii) l'entrée arrive à
   `(funcFinish, 0, userdata)` dans cet ordre ; (iv) `funcFinish` nul → `0x8002be03` et zéro entrée.
   Comparer via `low32(...)` comme le fait le test existant.
9. **Docs.** Une ligne dans `docs/conformite/01-ecarts.md` §2, en remplacement de la ligne
   « bloquant probable » : `verifie`, correction = « OK + callback différé, aucune copie ; la copie console
   est hors spec RPCS3 », classe `déviation assumée`. Et `docs/conformite/audit/game.md:65` passe de
   « laisser et documenter » à « implémenté (a) » — cette recommandation antérieure supposait que
   « non résolu » produisait un refus, alors que `ppu_runtime.cpp:945` répond `0`.

À ne pas écrire : `funcStat`, dialogue de sélection de support, écriture dans `param`, création de
`dstHddDir` / `dstMediaDir`, lecture du support.
