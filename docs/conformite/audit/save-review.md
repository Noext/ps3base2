# Revue : correction cellSaveData (3939a9c6)

Audit du code, pas du message de commit. Fichiers lus :
`runtime/src/hle/cellSaveData.cpp`, `runtime/src/hle/savedata_hle.h`,
`tests/savedata.cpp`, plus `docs/conformite/scan/save-cellsavedata.json`.

Etat audite : HEAD = `15f758b5` (`3939a9c6` + `89ad6f6e`, qui ajoute la
validation `is_valid_dir_name` dans ListDelete et 5 tests). Les numeros de
ligne sont ceux de l'arbre courant.

La fiche ne porte pas la disposition des structures ; les offsets ont ete
confrontes au header cite par la fiche elle-meme
(`refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSaveData.h`), conformement a
AGENTS.md ("ne jamais retranscrire une structure de memoire").

## Tableau

| # | Point | Verdict | Ligne | Correctif minimal |
|---|-------|---------|-------|-------------------|
| 1 | Offsets de `CellSaveDataDoneGet` : excResult 0, dirName 4, sizeKB 0x24, hddFreeSizeKB 0x28, total 0x6C | VERIFIE | `cellSaveData.cpp:53-57`, ecriture `339-343` | Aucun : 0 + 4 + 32 = 0x24, +4 = 0x28, +4 +64 = 0x6C, conforme au header (`cellSaveData.h:320-327`). |
| 2 | `sizeKB` reellement rempli a la suppression | FAUX | `cellSaveData.cpp:1174` puis `1177` -> `324-335` | `call_done` relit le repertoire **apres** `remove_all` : `had_dir` est faux, `done_of` rend NODATA sans taille, `override_exc` ne remet que `exc_result`. `sizeKB` vaut donc **0 pour toute suppression reussie**. Calculer les tailles avant le `remove_all` et les passer a `call_done`. |
| 3 | Ordre des arguments de funcDone (cbResult, doneGet) | VERIFIE | `cellSaveData.cpp:348` | Aucun : `call_guest(op.ctx, op.func_done, cb, dg)`, conforme a `CellSaveDataDoneCallback` (`cellSaveData.h:335`). |
| 4 | `cbResult` vide sauf userdata | VERIFIE (avec reserve) | `cellSaveData.cpp:344-345` | `userdata` est bien a +0x10 : `invalidMsg` occupe 0x0C (`cellSaveData.h:311-318`), donc 4+4+4+4. Le `fill(cb, 0, 0x20)` efface 0x14..0x1F, hors structure mais dans le scratch : sans effet. Ecrire `fill(cb, 0, 0x10)` pour dire exactement ce que fait RPCS3 (`memset(... offset32(&userdata))`). |
| 5 | funcDone delivre sur les chemins SAVE/LOAD | SANS EFFET (code mort) | `cellSaveData.cpp:391`, `398`, `515` | `func_done` n'est assigne qu'en `1176` (ListDelete) ; les quatre `Op` (`525`, `799`, `942`, `1175`) laissent le defaut 0. Les trois appels `call_done` de `run_op` sont inatteignables. Les retirer, ou documenter qu'ils ne servent pas : en l'etat le commit laisse croire que le chemin de sauvegarde delivre funcDone. |
| 6 | `stat_continues` : resultat 2 (OK_LAST_NOCONFIRM) | FAUX | `savedata_hle.h:233`, `cellSaveData.cpp:388-393` | RPCS3 n'accepte **que** OK_LAST pour funcStat ; le commentaire est explicite : "NOCONFIRM is not allowed" (`cellSaveData.cpp:1701-1707`). Ici 2 termine l'operation avec `CELL_OK`. Test a l'appui (`tests:253`), la regle fausse est figee. |
| 7 | `stat_continues` : resultat > 2 | FAUX | `cellSaveData.cpp:388-393` | 3, 4, ... ne sont ni `< 0` ni traites : `!stat_continues` les envoie dans la branche "ended the operation" et rend `CELL_OK`. RPCS3 rend `CELL_SAVEDATA_ERROR_CBRESULT` via `display_callback_result_error_message` (`:1697-1707`). Ecrire `if (result != OK_NEXT) return result == OK_LAST ? 0 : ERR_CBRESULT;` et supprimer `stat_continues`. |
| 8 | `stat_continues` : resultats negatifs | VERIFIE pour le code, FAUX pour l'effet | `cellSaveData.cpp:380-382` | Le code de retour est le bon, mais `report_cbresult(op, result)` n'est pas appele : `errDialog` est ignore pour funcStat alors qu'il l'est pour funcFile (`507-510`). Ajouter `report_cbresult`. |
| 9 | `fixedList` / `fixedListNum` aux bons offsets de `CellSaveDataListSet` | VERIFIE | lecture `1119` (+0x08), `1145` (+0x0C) | Aucun : focusPosition 0, focusDirName 4, fixedListNum 8, fixedList 0x0C (`cellSaveData.h:212-220`). |
| 10 | Taille d'une entree de `fixedList` | VERIFIE | `1160` (`* 48`), `savedata_hle.h:56` | Aucun : dirName 32 + listParam 8 + reserved 8 = 48 (`cellSaveData.h:197-202`, `SYSP_LPARAM_SIZE = 8`). |
| 11 | `dirName` vide dans `fixedList` | A VERIFIER / divergence | `cellSaveData.cpp:1161-1171` | Une entree invalide est `continue` sans erreur et **sans funcDone** : le nombre d'appels ne correspond plus a `fixedListNum`. RPCS3 accepte un nom vide mais ne supprime rien (il filtre la liste, puis le dialogue annule). Voir lignes 15-16. |
| 12 | `dirName` contenant `../` ou `/` | VERIFIE (securite) / FAUX (code) | `cellSaveData.cpp:1161-1171`, `savedata_hle.h:75-84` | Aucune traversee possible : `is_valid_dir_name` n'admet que A-Z, 0-9, `-`, `_`, 1..31 octets. Mais RPCS3 renvoie PARAM "40"/"41" pour un nom invalide (`cellSaveData.cpp:1005-1024`) ; ici on saute en silence et on rend `CELL_OK`. Retourner `ERR_PARAM`. |
| 13 | Suppression hors de la racine des sauvegardes (traversee) | VERIFIE | `cellSaveData.cpp:1161-1173` | Aucun : `root + "/" + dir_name` avec un nom valide ne peut pas sortir de `root`. |
| 14 | Confinement aux entrees listees (prefixe / title_id) | FAUX | `cellSaveData.cpp:1145-1173` | La suppression ne consulte ni `entries` ni `prefixes` : n'importe quel nom valide est supprime sous `root`, donc un titre peut supprimer la sauvegarde d'un **autre** jeu (meme racine `/dev_hdd0/home/00000001/savedata`). RPCS3 ne supprime que `at32(save_entries, selected)` (`cellSaveData.cpp:1206-1211`), donc uniquement une entree listee. Resoudre le nom via `entries` (dirName -> escaped) et refuser le reste. |
| 15 | Premisse de l'ecart 3 : "fixedList = entrees a supprimer" | FAUX | `savedata_hle.h:236-244`, `cellSaveData.cpp:1146` | La fiche dit : "la suppression n'a lieu qu'apres le choix dans la liste GUI ... sans dialogue, CELL_CANCEL". RPCS3 filtre `save_entries` avec `fixedList` (`:1005-1035`) puis **ouvre le dialogue et demande confirmation** (`:1277-1300`) ; sans dialogue `selected = -2` -> `CELL_CANCEL` (`:1283-1286`). `fixedList` est une preselection, pas une autorisation de supprimer. |
| 16 | Nombre d'appels a funcDone | FAUX | `cellSaveData.cpp:1159-1177` | RPCS3 appelle funcDone **une fois par confirmation utilisateur** (`:1206-1257`, `:1333-1335`), zero sans dialogue. Ici : un appel par entree valide, aucun pour une entree invalide, et N suppressions sans confirmation. Voir ligne 15. |
| 17 | `override_exc` masque une erreur reelle | FAUX | `cellSaveData.cpp:1174-1177`, retour `1182` | `present ? 0 : ERR_NODATA` ignore `dec` : un `remove_all` refuse (EACCES, EBUSY, chemin verrouille) est rapporte `excResult = CELL_OK`, et le retour global reste `CELL_OK` meme si toutes les suppressions ont echoue. Rendre `present ? (dec ? ERR_ACCESS : 0) : ERR_NODATA` et propager un code non nul. |
| 18 | Les tests testent-ils la regle ? | FAUX (fonction pure seulement) | `tests/savedata.cpp:251-270` | Aucun test n'exerce `cellSaveDataListDelete` ni `call_done` : ni offset de doneGet, ni `sizeKB` apres suppression, ni comptage de funcDone, ni `override_exc`, ni `../`. Les 12 nouveaux CHECK portent sur `stat_continues`, `delete_selection` et `is_valid_dir_name` (deja teste en `86-94`). |
| 19 | Le test du resultat 2 fige une regle fausse | FAUX | `tests/savedata.cpp:253-256` | `CHECK(!stat_continues(OK_LAST_NOCONFIRM))` transforme une divergence en attendu. Le test doit affirmer le code de retour de `run_op`, pas la valeur d'un predicat. |

## Les 3 risques les plus serieux

1. **Suppression sans confirmation, et hors du perimetre liste.** `fixedList`
   n'est qu'une preselection dans la reference : RPCS3 filtre la liste, ouvre
   le dialogue, demande confirmation, et rend `CELL_CANCEL` sans GUI
   (`cellSaveData.cpp:1005-1035`, `1277-1300`). Ici, N repertoires sont
   supprimes directement (`cellSaveData.cpp:1159-1181`), y compris des
   repertoires qui n'ont jamais ete listes (prefixe/title_id contournes, ligne
   14). Une erreur d'indexation du titre detruit la sauvegarde d'un autre jeu,
   sans dialogue ni retour arriere. C'est le seul point de cette revue qui
   detruit des donnees.

2. **Succes rapporte pour une suppression ratee, et metadonnees fausses.**
   `override_exc = present ? 0 : ERR_NODATA` ignore l'echec de `remove_all`
   (ligne 17), et `sizeKB` est mesure apres la suppression donc toujours 0
   (ligne 2). Le titre recoit `excResult = CELL_OK, sizeKB = 0` : il croit avoir
   supprime une sauvegarde de taille nulle alors que le repertoire est encore
   la. C'est exactement le "faux succes" que les regles du projet interdisent,
   et l'echec resurfacera loin de sa cause.

3. **Les codes de retour de funcStat sont elargis a tort.** `stat_continues`
   accepte 2 et tout valeur > 2 comme "operation terminee avec succes"
   (lignes 6-7), alors que la reference n'accepte que 1 et renvoie
   `CELL_SAVEDATA_ERROR_CBRESULT` sinon. Un titre qui ecrit 2 ou une valeur non
   prevue est informe que tout va bien, et `funcFile` n'est jamais appele : le
   meme symptome que l'ecart LEGO d'origine, inverse. Le test ajoute verrouille
   la regle fausse (ligne 19), donc la regression ne sera pas vue.

## Notes de methode

- Aucun build, aucun test lance ; lecture seule (`rg`, `sed`).
- Point 2 du commit ("funcDone n'etait jamais appele") est exact pour
  ListDelete, mais la correction ne touche pas FIXED_DELETE :
  `cellSaveDataUserFixedDelete` rend toujours `CELL_OK` sans rien supprimer ni
  appeler funcDone (`cellSaveData.cpp:894`, deja signale comme faux succes dans
  le commentaire). Hors perimetre du commit, mais a ne pas perdre.
- `DONE_GET = 0xC00` + `0x6C` tient dans `SCRATCH_SIZE = 0x1000` et ne
  chevauche ni `CB_RESULT` (0x00), ni `list_set` (0xA0), ni `STAT_GET` (0x100).
