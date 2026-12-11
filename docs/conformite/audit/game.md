# Audit de conformité — `boot/cellGame`

> **Mis a jour le 2026-12-11** : les trois entrees marquees « manquant » dans la
> table — `cellGameGetParamInt`, `cellGameGetSizeKB`, `cellGameDeleteGameData` —
> existent aujourd'hui ; `cellGame.cpp` porte **12 handlers** et les **12/12**
> imports `cellGame` des quatre jeux sont servis. `GetParamInt` suit la fiche
> (ids 102/103/104, `0x8002cb25` sinon), `GetSizeKB` a son contrat mesure
> (`sizekb-review.md`), `DeleteGameData` est un refus nomme (`0x80010003`) la ou
> la console supprime. Les autres lignes « absent » de la table
> (`cellGameDataCheckCreate2`, `cellGameThemeInstall`, ...) restent ouvertes.
> Source : `runtime/src/hle/cellGame.cpp`, `console-map.json` (cellGame 12/12).

Fiche : `docs/conformite/scan/boot-cellgame.json`
Nous : `runtime/src/hle/cellGame.cpp`, `cellGameExec.cpp`, `cellgame_hle.h`,
`cellSysutil.cpp:486-537`, `sysutil_hle.h:255-275,780-840`
Tests : `tests/cellgame.cpp`, `tests/cellgameexec.cpp`, `tests/sysutil*.cpp`

Périmètre : 8 `HLE_FUNC` cellGame + 1 cellGameExec + 2 cellSysCache contre ~45
entrées de la fiche. Aucun code modifié, aucun build lancé (rôle auditeur).

## Couverture en un coup d'œil

| Module | Fiche | Nous | Manquants |
|---|---|---|---|
| cellGame | ~30 | 8 | 22 (dont 5 du chemin de boot) |
| cellGameExec | 10 | 1 | 9 |
| cellSysCache | 2 | 2 | 0 (mais 2 écarts de fond) |
| cellStorage | 3 | 0 | 3 |

Les 8 cellGame présents : BootCheck, PatchCheck, DataCheck, ContentPermit,
CreateGameData, GetParamString, SetParamString, ContentErrorDialog.

## Écarts

| # | Fonction | Nous (ligne) | Fiche | Écart | Classe | Correctif |
|---|---|---|---|---|---|---|
| 1 | `cellGameDataCheckCreate2` | — (absent) | L59 | Fiche : valide version/dirName, remplit `get` (isNewData, contentInfoPath, gameDataPath, getParam du SFO), appelle `funcStat`, crée USRDIR, écrit PARAM.SFO, mappe les CBRESULT sur `CELL_GAMEDATA_ERROR_CBRESULT`. Nous : rien, l'import reste non résolu. | manquant | Implémenter la fonction entière : c'est le seul chemin par lequel un titre crée son game data. |
| 2 | `cellGameDataCheckCreate` | — (absent) | L60 | Alias de CheckCreate2 chez RPCS3. Nous : rien. | manquant | Même corps que #1, seule la journalisation diffère. |
| 3 | `cellHddGameCheck` | — (absent) | L47 | Fiche : remplit `get` (hddFreeSizeKB, isNewData EXIST/NODIR/YES, contentInfoPath, gameDataPath, sizeKB=-1, temps à 0), `set->setParam`, appelle `funcStat` après 5 s, CBRESULT → OK/PARAM/CBRESULT. Nous : rien. | manquant | Implémenter ; sans elle un titre installé sur HDD ne peut pas s'initialiser. |
| 4 | `cellHddGameCheck2` | — (absent) | L48 | Alias exact. Nous : rien. | manquant | Alias de #3. |
| 5 | `cellGameDataCheck` — mode | cellGame.cpp:204 | L57 + L64 | Fiche : le mode de permission suit le type (hdd_game / disc_game / game_data). Nous : `p.mode = CheckMode::GameData` pour les trois types. | incorrect | Choisir `HddGame` pour type 2, `DiscGame` pour type 1, `GameData` pour type 3. |
| 6 | `cellGameDataCheck` — verrou | cellGame.cpp:173-216 | L57 | Fiche : verrou de content_permission déjà pris → `CELL_GAME_ERROR_BUSY` (0x8002cb23) ; sinon posé. Nous : aucun verrou, 0x8002cb23 absent de `cellgame_hle.h`. | manquant | Ajouter `ERR_BUSY` et le test ; sinon un second Check écrase silencieusement l'état du premier. |
| 7 | `cellGameDataCheck` — attente | cellGame.cpp:200 | L57 | Fiche : dort 120 000 µs (HDD/GAMEDATA) / 300 000 µs (DISC). Nous : aucun sommeil. | écart assumé | Ne rien changer ; documenter que le délai est une émulation de latence, pas un contrat. |
| 8 | `cellGamePatchCheck` — condition | cellGame.cpp:155 | L56 | Fiche : « si la **catégorie du boot** n'est pas GD → NOTPATCH ». Nous : on teste `vfs::patch_sfo().str("CATEGORY")`, c.-à-d. le SFO du patch monté. | incorrect | Tester le mode de boot (catégorie du SFO de boot), pas le SFO du patch : un disc game patché passe aujourd'hui pour un patch. |
| 9 | `cellGamePatchCheck` — attente | cellGame.cpp:153-169 | L56 | Fiche : dort 5 s avant de répondre. Nous : immédiat. | écart assumé | Laisser ; consigner. |
| 10 | `cellGamePatchCheck` — verrou | cellGame.cpp:160-166 | L56 | Fiche : BUSY si verrou pris. Nous : aucun verrou. | manquant | Même correctif que #6. |
| 11 | `cellGameContentPermit` — code d'erreur | cellGame.cpp:264 | L58 | Fiche : renommage raté → RPCS3 journalise et renvoie `CELL_OK`. Nous : renvoyons `ERR_ACCESS` (commentaire lignes 36-40, 222-226). | déviation volontaire, contraire à AGENTS.md | Trancher explicitement : la règle « un syscall implémenté répond ce que la console répond » impose `CELL_OK` + log ; sinon inscrire la déviation dans `01-ecarts.md` avec sa preuve. |
| 12 | `cellGameContentPermit` — verrou | cellGame.cpp:232 | L58 | Fiche : verrou indisponible → `CELL_GAME_ERROR_FAILURE` (0x8002cb22) avant toute écriture. Nous : pas de verrou, donc jamais FAILURE. | manquant | Ajouter la prise/relâche du verrou autour de la matérialisation. |
| 13 | `cellGameContentPermit` — échec SFO silencieux | cellGame.cpp:270-273 | L58 | Fiche : si `can_create`, réécrit PARAM.SFO (échec non traité). Nous : idem, `LOG_WARN` puis `CELL_OK` et chemins écrits. | fake-success mineur | Soit renvoyer l'erreur, soit garantir que le SFO existe avant d'écrire les chemins. |
| 14 | `cellGameGetParamInt` | — (absent) | L63 | Fiche : ids 102/103/104 seulement, autre id → INVALID_ID (0x8002cb25), clé absente → 0 + OK, NULL → PARAM, verrou → FAILURE. Nous : rien. | manquant | Implémenter ; le test `tests/cellgame.cpp:100` affirme déjà que 102 n'est pas un id *string*, l'implémentation manque. |
| 15 | `cellGameGetSizeKB` | — (absent) | L66 | Fiche : `*size=0` d'entrée, mesure `perm.temp` ou `<dir>`, dossier absent → OK+0, échec de mesure → ACCESS_ERROR. Nous : rien. | manquant | Implémenter ; `*size` doit être écrit avant toute sortie d'erreur. |
| 16 | `cellGameDataGetSizeKB` / `cellHddGameGetSizeKB` | — (absent) | L51, L49 | Même contrat, codes 0x8002b604 / 0x8002ba0x. Nous : rien. | manquant | Implémenter après #15 (même helper de mesure). |
| 17 | `cellGameDeleteGameData` | — (absent) | L62 | Fiche : PARAM sur nom invalide, NOTSUPPORTED si CATEGORY ≠ GD, NOTFOUND sans SFO (0x8002cb04), refuse le dossier de boot et un game data en création, ACCESS_ERROR sur échec fs. Nous : rien. | manquant | Implémenter après #1 (le refus « en cours de création » dépend de l'état de CheckCreate). |
| 18 | `cellGameDataSetSystemVer` / `cellHddGameSetSystemVer` | — (absent) | L52, L50 | Fiche : exactement 7 caractères au format `NN.NNNN`, sinon PARAM. Nous : rien. | manquant | Implémenter, validation en une fonction pure testable dans `cellgame_hle.h`. |
| 19 | `cellGameDataExitBroken` / `cellHddGameExitBroken` | — (absent) | L54, L53 | Ouvre un dialogue de sortie localisé et retourne son code. Nous : rien. | manquant | Implémenter par `msgdialog::open`, comme ContentErrorDialog. |
| 20 | `cellGameBootCheck` — choix du SFO | cellGame.cpp:123-126 | L55 | Fiche : le type vient de la CATEGORY du boot ; un boot patché porte `ATTRIBUTE_PATCH`. Nous : `disc_cat == "DG"` force le SFO du disque, donc un disc game patché est rapporté attrs 0 / mode DiscGame. | à vérifier (suspect) | Prouver l'ordre attendu sur un boot patché (patch monté ⇒ SFO du patch) ; si confirmé, ne court-circuiter que lorsque aucun patch n'est monté. |
| 21 | `cellGameBootCheck` — verrou | cellGame.cpp:117 | L55 | Fiche : BUSY si verrou déjà pris ; ici on `reset_perm()` sans condition. | manquant | Même verrou que #6 ; `reset_perm()` doit être conditionné. |
| 22 | `cellGameCreateGameData` — nom temporaire | cellGame.cpp:301-304 | L61 | Fiche : `/dev_hdd0/game/_GDATA_<horloge>`. Nous : `_GDATA_<compteur><ms>`. | cosmétique | Laisser ; le nom n'est pas observable après renommage. |
| 23 | `cellGameContentErrorDialog` — types > 2 | cellGame.cpp:421-429 | L67 | Fiche : les types > 2 ouvrent un dialogue **de sortie** (terminaison) ; les autres un dialogue continuable. Nous : même `msgdialog::open` pour tous, la terminaison est seulement journalisée. | limitation | Assumé (ce runtime ne termine pas un guest sur un dialogue) ; à inscrire dans `01-ecarts.md`. |
| 24 | `cellGameGetDiscContentInfoUpdatePath` | — (absent) | L30 | Fiche : stub RPCS3 (todo + OK, chemin non écrit). Nous : non résolu. | manquant, faible | Implémenter en refus explicite ou en miroir de RPCS3 ; ne pas écrire OK sur une sortie non initialisée. |
| 25 | `cellGameGetLocalWebContentPath` | — (absent) | L31 | Idem. | manquant, faible | Idem. |
| 26 | `cellDiscGameGetBootDiscInfo` | — (absent) | L70 | Fiche : zéro sur le 1er mot de titleId, `/dev_bdvd/PS3_GAME` absent → NOT_DISCBOOT, sinon parentalLevel + titleId du SFO. Nous : rien. | manquant, hors priorité | À planifier avec `cellDiscGame*`. |
| 27 | `cellGameThemeInstall` / `…FromBuffer` | — (absent) | L68-69 | Signature P3TF, sha256, NOSPACE/INVALID_THEME_FILE. Nous : rien. | manquant, hors priorité | Hors périmètre boot. |
| 28 | `cellDiscGameRegister/Unregister…` (×4) | — (absent) | L71-74 | Enregistrement de callbacks de changement de disque. Nous : rien. | manquant, hors priorité | Hors périmètre boot. |
| 29 | `cellGameGetBootGameInfo` | — (absent) | L78 | Fiche : seule fonction **réelle** de cellGameExec ; type 1/2, execdata optionnel, dirName pour HDD seulement, ≥32 → 0x8002ba03. Nous : rien. | manquant | Implémenter en premier de la famille Exec : c'est la seule dont la sortie est un contrat. |
| 30 | `cellGameSetExitParam` | — (absent) | L77 | Fiche : stocke execdata dans un état global jamais consommé, CELL_OK. Nous : rien. | manquant, faible | Stocker + OK ; sans consommateur l'effet est local, comme chez RPCS3. |
| 31 | `cellGameExecGame` / `DeleteGame` / `GetExitGameInfo` / `GetList` | — (absent) | L83-86 | Fiche : log todo + CELL_OK **sans rien écrire**. Nous : non résolu (erreur explicite + nom journalisé). | manquant | Voir la section « Que répondre » : miroir de RPCS3 mais sorties mises à zéro d'abord. |
| 32 | `cellGameGetHomePath` | — (absent) | L80 | Fiche : CELL_OK **sans écrire** homePath (succès trompeur assumé par RPCS3). Nous : non résolu. | manquant | Répondre OK en écrivant une chaîne vide : même code, sortie définie. |
| 33 | `cellGameGetHomeDataImportPath` / `GetHomeLaunchOptionPath` | — (absent) | L81-82 | Fiche : NOAPP sans écrire. Nous : rien ; `GetHomeDataExportPath` est déjà traité ainsi (cellGameExec.cpp:39-50). | manquant | Recopier le corps de ExportPath avec les bons offsets. |
| 34 | `cellSysCacheMount` — NUL du cacheId | cellSysutil.cpp:507 | L89 | Fiche : cacheId non terminé → PARAM. Nous : `gstr(param, 32)` s'arrête au premier octet non mappé **ou** NUL et ne distingue pas les deux (common.h:19-32), donc un id de 32 octets non terminé est accepté. | incorrect | Ajouter un `has_nul(param, 32)` (le helper existe déjà dans cellGame.cpp:77) avant `gstr`. |
| 35 | `cellSysCacheMount` — vidage de l'ancien cache | sysutil_hle.h:822-833 | L89 | Fiche : cacheId différent ⇒ **vide l'ancien cache** puis CLEARED. Nous : on remplace `s.cache_id` sans toucher au disque. | manquant | Supprimer l'arbre de l'ancien `caches/<title>_<id>` avant de basculer. |
| 36 | `cellSysCacheMount` — marqueur de corruption | cellSysutil.cpp:518-522 | L89 | Fiche : crée le dossier **et le marqueur de corruption**. Nous : dossier seulement. | manquant, faible | Écrire le marqueur attendu par le firmware dans le dossier du cache. |
| 37 | `cellSysCacheMount` — montage réel | cellSysutil.cpp:484-528 | L89 | Fiche : monte `/dev_hdd1` sur `caches/<TITLEID>_<id>`. Nous : pas de montage (VFS à mapping fixe), le dossier est créé dans l'arbre partagé et le log le dit. | limitation documentée | Assumé ; à inscrire dans `01-ecarts.md` comme limitation VFS. |
| 38 | `cellSysCacheClear` | cellSysutil.cpp:532-537, sysutil_hle.h:836-840 | L90 | Fiche : vide le contenu du cache courant sans démonter `/dev_hdd1`. Nous : retourne CLEARED **sans supprimer un seul fichier**. | fake-success | Supprimer le contenu du dossier mémorisé avant de rendre CLEARED ; sinon un titre réutilise un cache qu'il croit vide. |
| 39 | `cellStorageDataImport` / `ImportMove` / `Export` | — (absent) | L93-96 | Fiche : stubs symétriques RPCS3 (callback `funcFinish(CELL_OK, userdata)` sans copie). Nous : rien. | manquant, faible | Le non-résolu explicite est plus honnête que le stub RPCS3 ; laisser et documenter. |

## Que répondre pour cellGameExec (10 fonctions, 9 stubs chez RPCS3)

La règle du dépôt est en deux temps : ce qui n'est pas implémenté **refuse et
nomme** ; ce qui est implémenté répond **comme la console**. Les neuf stubs
RPCS3 sont du second cas — ils existent sur la console et RPCS3 choisit une
réponse. Ne pas les résoudre du tout est le troisième cas, celui qui produit un
`-1` générique sans nom. Réponse proposée, fonction par fonction :

- `GetBootGameInfo` — **réelle**, à implémenter (type 1/2, dirName pour HDD, 0x8002ba03 si ≥32). C'est la seule dont une sortie est un contrat.
- `GetHomeDataExportPath` — déjà fait, NOAPP sans écrire. Modèle pour les deux suivantes.
- `GetHomeDataImportPath`, `GetHomeLaunchOptionPath` — NOAPP sans écrire, comme RPCS3 et comme notre ExportPath.
- `GetHomePath` — RPCS3 renvoie OK sans écrire : succès trompeur. Répondre OK **en écrivant ""** (même code, sortie définie) ; déviation à consigner.
- `SetExitParam` — stocker + OK. Sans consommateur, l'effet reste local : c'est exactement ce que fait RPCS3.
- `ExecGame`, `DeleteGame` — ne pas répondre OK sans agir (ce serait un changement d'application annoncé et non fait) : **refus explicite nommé**. C'est la seule divergence que je recommande et elle est dans l'esprit de « never a fake success ».
- `GetExitGameInfo`, `GetList` — miroir de RPCS3 (OK) **après avoir mis la structure de sortie à zéro**, sinon le titre lit la pile. Zéro + OK est défendable ; OK sur une structure intacte ne l'est pas.

## À corriger d'abord

1. **#1/#2 `cellGameDataCheckCreate(2)` absents** — tout le chemin de création de game data est mort ; c'est le plus gros trou de la famille.
2. **#8 `cellGamePatchCheck` teste le SFO du patch au lieu de la catégorie de boot** — un disc game patché obtient `RET_OK` de PatchCheck alors que la fiche impose `NOTPATCH`.
3. **#5 `cellGameDataCheck` pose `GameData` pour les trois types** — un HDD/disc game obtient les droits de lecture/écriture des clés game-data, donc `SetParamString` accepte ce qu'il devrait refuser.
4. **#38 `cellSysCacheClear` rend CLEARED sans vider le cache** — fake-success franc, contraire à la règle du dépôt, et il fait réutiliser un cache sale.
5. **#34 `cellSysCacheMount` n'exige pas le NUL du cacheId** — `gstr` ne distingue pas « id court » de « 32 octets non terminés », donc une entrée invalide est acceptée là où la fiche impose `PARAM`.

## Résumé

1. La moitié du contrat cellGame est présente et globalement fidèle (BootCheck, DataCheck, ContentPermit, ContentErrorDialog, Get/SetParamString, codes et table de clés exacts) ; l'autre moitié — CheckCreate2, HddGameCheck, GetParamInt, GetSizeKB, DeleteGameData — est absente alors qu'elle porte le boot des titres installés sur HDD.
2. Trois écarts ne sont pas des oublis mais des réponses fausses au sens de la règle du dépôt : `cellSysCacheClear` (CLEARED sans vidage), `cellGamePatchCheck` (mauvais SFO testé) et `cellGameContentPermit` (ACCESS_ERROR là où la console renvoie OK) — les deux premiers se corrigent, le troisième demande une décision explicite.
3. Les neuf stubs cellGameExec ne doivent pas rester non résolus : `GetBootGameInfo` est à implémenter pour de vrai, les Home* en NOAPP, `ExecGame`/`DeleteGame` en refus nommé, et `GetExitGameInfo`/`GetList` en OK après mise à zéro de la sortie.
