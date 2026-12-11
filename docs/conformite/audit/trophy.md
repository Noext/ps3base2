# Audit de conformité — `sceNpTrophy` (trophées)

> **Mis a jour le 2026-12-11** : les deux jeux de handlers ne coexistent plus.
> `np.cpp` n'enregistre plus aucun `sceNpTrophy` (`grep -c` = 0) ; les 14 noms
> sont dans `sceNpTrophy.cpp`, tous avec un corps, y compris
> `GetTrophyUnlockState` (`:710`) et `GetGameProgress` (`:756`) qui lisent
> `TROPUSR.DAT`. Les comptes « 22 enregistrements pour 14 noms, 8 cles en
> double » et l'action « supprimer `np.cpp:997-1064` » decrivent l'arbre d'avant
> `f8eaf7be`/`845458ce`.
> Source : `runtime/src/hle/np.cpp`, `sceNpTrophy.cpp`.

Fiche de référence : `docs/conformite/scan/np.json`, clé `modules.sceNpTrophy` (l.49-53),
`extra.sceNpTrophy` (l.983-1052), `stubs` (l.602-645), `_registration` (l.1148).
Code audité : `runtime/src/hle/sceNpTrophy.cpp` (739 l.), `runtime/src/hle/np.cpp` (1087 l.,
bloc `sceNpTrophy` l.997-1064), `runtime/src/hle/nptrophy_hle.h` (1223 l.), `tests/nptrophy.cpp` (834 l.).
Méthode : `rg`/`sed` sur ces fichiers uniquement. Aucun build, aucun test lancé.
Aucune lecture de RPCS3 : la colonne « fiche » ne cite que `np.json`.

Deux jeux de handlers coexistent dans le tree pour le même module :

| fichier | handlers | état |
|---|---|---|
| `runtime/src/hle/sceNpTrophy.cpp` | 12 (l.265-737) | implémentation réelle, état dans `Manager` |
| `runtime/src/hle/np.cpp` | 10 (l.997-1064) | coquilles historiques, `Ctx` renvoyé sans lecture |

22 enregistrements `HLE_FUNC` pour **14 noms distincts** : 8 clés sont enregistrées deux fois
(`Init`, `Term`, `CreateContext`, `CreateHandle`, `RegisterContext`, `GetGameInfo`,
`GetRequiredDiskSpace`, `UnlockTrophy`), 4 noms n'existent que dans `sceNpTrophy.cpp`
(`DestroyHandle`, `AbortHandle`, `DestroyContext`, `GetTrophyInfo`) et 2 n'existent que dans
`np.cpp` (`GetTrophyUnlockState`, `GetGameProgress`). Le « 22 REG_FUNC » de la fiche (l.1148) et
le « 22 fonctions enregistrees » de l.51 comptent donc des enregistrements, pas des fonctions.

---

## A. Le doublon d'enregistrement — préalable à tout le reste

`hle::Reg` écrit dans une `std::map` sans contrôle d'unicité (`runtime/src/ppu_runtime.cpp:84-86` :
`registry()[module + "::" + name] = fn`), et `hle::find` lit la dernière valeur écrite (:88-92).
L'ordre des initialisations statiques suit l'ordre des objets dans la bibliothèque OBJECT
(`CMakeLists.txt:48`, GLOB trié → `np.cpp` avant `sceNpTrophy.cpp`), donc aujourd'hui
`sceNpTrophy.cpp` gagne probablement les 8 clés communes : ce n'est pas une garantie, c'est un
effet de bord du tri alphabétique. `np.cpp:1066-1077` documente exactement cette panne pour
`sceNpCommerce2` et explique qu'elle a déjà coûté un module.

| fonction | ligne | fiche | nous | classe | correctif |
|---|---|---|---|---|---|
| 8 clés `sceNpTrophy::*` | `np.cpp:997-1064` vs `sceNpTrophy.cpp:265-737` | Une fonction, un handler ; `_registration` compte 22 REG_FUNC (l.1148) | Deux `HLE_FUNC` par clé, le gagnant décidé par l'ordre de link ; aucun contrôle d'unicité dans `hle::Reg` | bloquant | Supprimer `np.cpp:997-1064` : les 8 handlers réels existent, et deux des dix coquilles n'ont pas d'équivalent réel |
| `sceNpTrophyInit` / `CreateHandle` | `np.cpp:997`, `:1003` | « ALREADY_INITIALIZED au second appel » (l.1000) ; « EXCEEDS_MAX si les slots sont epuises » (l.984) | `ret(ctx, 0)` sans toucher `Manager` : si cette version gagne, `Init` rend 0 puis `CreateHandle` (`sceNpTrophy.cpp:290`) rend `0x80022902` — le faux succès d'AGENTS.md, à l'échelle du module | bloquant | Idem : supprimer le bloc ; le test doit aussi vérifier l'unicité des clés |

---

## B. `RegisterContext` — installation, statut synchrone, ordre

Cœur de la fiche (l.986-989). L'implémentation réelle est en `sceNpTrophy.cpp:395-492` ; la
coquille est en `np.cpp:1007-1024`.

| fonction | ligne | fiche | nous | classe | correctif |
|---|---|---|---|---|---|
| `RegisterContext` (coquille) | `np.cpp:1007-1024` | Un appel synchrone `statusCb(ppu, context, trp_status, 0, 0, arg)` avec INSTALLED(3) ou NOT_INSTALLED(1), puis SETUP/PROGRESS/FINALIZE/COMPLETE par `cellSysutilCheckCallback`, après installation (l.986-988) | **Deux** appels synchrones, `status = 0` puis `status = 1` (`:1020-1021`), `completed = total = 0`, aucune installation, retour du callback jamais lu, `CELL_OK` | faux succès + codes faux | Supprimer : le titre reçoit UNKNOWN(0) puis NOT_INSTALLED(1) à chaque appel et peut boucler sur une installation qui n'aura jamais lieu |
| `RegisterContext` installation | `sceNpTrophy.cpp:462-470` | « installe le TRP dans `/dev_hdd0/home/<usr>/trophy/<COMMID_NN>` puis charge TROPUSR.DAT avec TROPCONF.SFM » (l.986) | `install_trp()` extrait chaque entrée dans un `.tmp`, reporte `TROPUSR.DAT`, remplace le répertoire seulement si tout est écrit (`:216-259`) ; `load_installed()` charge ou régénère `TROPUSR.DAT` depuis `TROPCONF.SFM` (`:157-176`) | conforme | — |
| `RegisterContext` statut synchrone | `sceNpTrophy.cpp:424-425`, `:428` | `INSTALLED(3)` si le répertoire existe déjà, sinon `NOT_INSTALLED(1)` ; retour négatif → `PROCESSING_ABORTED` (l.987) | `is_dir(trophy_dir)` → 3/1, `call_guest(ctx, status_cb, context, trp_status, 0, 0, arg)` puis `cb_rc < 0` → `0x8002290f` (`:429-436`) ; aucune installation si le callback refuse | conforme | — |
| `RegisterContext` ordre | `nptrophy_hle.h:1114-1126` | SETUP(5) 0..3, PROGRESS(6) 0..(n-1), FINALIZE(7) 0..max(n-1,9)-5, COMPLETE(8) 0, un par `cellSysutilCheckCallback` (l.988) | `register_statuses()` produit exactement ces quatre phases dans cet ordre (5 trophées → 15 livraisons), postées une par une via `sysutil_post` (`:481-489`) ; assertions `tests/nptrophy.cpp:513-534` | conforme | — |
| `RegisterContext` cadence | `sceNpTrophy.cpp:481-489` | « Duree minimale totale ~2 s » (l.988) | Aucun délai : les 15 statuts partent au premier `cellSysutilCheckCallback` | écart assumé (le commentaire `:392-394` le dit) | Reproduire l'espacement, ou retirer la mention de durée de la fiche |
| `RegisterContext` TROPDIR | `sceNpTrophy.cpp:150-152` | « ouvre TROPDIR/`<trp>`/TROPHY.TRP (repli `/dev_bdvd/PS3_GAME/TROPDIR` pour un disque) » (l.986) | Seul `/dev_bdvd/PS3_GAME/TROPDIR/<trp>/TROPHY.TRP` est lu ; le premier chemin de la fiche (répertoire du jeu) n'est jamais essayé | écart mineur (juste pour un boot disque, faux pour un patch/HDD) | Essayer le TROPDIR du répertoire de boot avant le repli `/dev_bdvd` |
| `RegisterContext` échec d'installation | `sceNpTrophy.cpp:449-470` | Codes nommés par la fiche : `CONF_DOES_NOT_EXIST` (l.986) et `INSUFFICIENT_DISK_SPACE` (l.1048) | `trp.load` invalide, `prepare_entries` en `NoConfig` et échec d'écriture rendent tous les trois `ILLEGAL_UPDATE` (`0x8002292a`) ; l'espace disque n'est jamais consulté | douteux | Distinguer le disque plein (`INSUFFICIENT_DISK_SPACE`) du pack corrompu (`ILLEGAL_UPDATE`) |
| `RegisterContext` hors ligne | `sceNpTrophy.cpp:395-492` | « aucun appel reseau sauf si psn_status == psn_rpcn … Hors ligne: installation locale et CELL_OK » (l.989) | Aucun appel réseau, aucune lecture de `psn_status` ; installation locale puis 0 | conforme hors ligne / divergence assumée pour RPCN | Documenter dans la fiche que RPCN n'existe pas ici (l'implémentation le dit `:52-55`) |
| `RegisterContext` après le callback | `sceNpTrophy.cpp:441-470` | Non traité par la fiche | Tout est revalidé sous verrou (initialisé, contexte, handle, `trp_name`) avant d'installer | conforme (rien à corriger) | — |

---

## C. Les deux handlers vivants de `np.cpp` — état et progression

Ce sont les seuls noms `sceNpTrophy` que `sceNpTrophy.cpp` n'implémente pas : ils ne sont donc
pas masqués par lui, et le titre les atteint toujours.

| fonction | ligne | fiche | nous | classe | correctif |
|---|---|---|---|---|---|
| `sceNpTrophyGetTrophyUnlockState` | `np.cpp:1056-1060` | « construit SceNpTrophyFlagArray … et le nombre debloque » (l.992) | Remplit 16 octets de zéros et écrit `0` dans `*count`, sans lire `TROPUSR.DAT` ; `UnlockTrophy` réel (`sceNpTrophy.cpp:641`) écrit pourtant le déblocage sur disque | faux succès (fonctionnel) | Déplacer dans `sceNpTrophy.cpp` et remplir depuis `c->tropusr` (bit `i` = `unlock_state(i)`, compte = nombre de bits) |
| `sceNpTrophyGetGameProgress` | `np.cpp:1061-1064` | « pourcentage arrondi des trophees debloques sur le total » (l.997) | Écrit `0` sans condition | faux succès | Calculer `round(100 * debloques / total)` depuis `c->tropusr` et `TROPCONF.SFM` |
| `SceNpTrophyFlagArray` | `np.cpp:1057` | « (128 x u32, 1 bit par trophee) » (l.992) — mais « 128 (bits), 4 mots de 32 bits » (l.1062) | 16 octets écrits, ce qui est la bonne taille (`nptrophy_hle.h:153-156`, `static_assert(sizeof(FlagArray) == 16)`) | fiche fausse (l.992 contredit l.1062 et le code) | Corriger l.992 en « 128 bits, 4 u32 » |

---

## D. `GetGameInfo` — le débordement de 24 octets

| fonction | ligne | fiche | nous | classe | correctif |
|---|---|---|---|---|---|
| `sceNpTrophyGetGameInfo` (coquille) | `np.cpp:1038-1045` | « agrege TROPCONF.SFM: nombre par grade, titre, description, compte debloque; CONF_DOES_NOT_EXIST si absent » (l.994) | `pgw::fill(details, 0, 1200)` : `SceNpTrophyGameDetails` fait **1176** octets (`nptrophy_hle.h:118`, `static_assert`), donc 24 octets écrits au-delà de la structure de l'appelant ; les compteurs restent à 0 et `CELL_OK` est rendu | bloquant (débordement mémoire invité) | Supprimer le bloc ; à défaut, `sizeof(GameDetails)` et non 1200 |
| `sceNpTrophyGetGameInfo` (réel) | `sceNpTrophy.cpp:545-602` | même (l.994) | `CONTEXT_NOT_REGISTERED` si non enregistré (:557), `CONF_DOES_NOT_EXIST` si `TROPCONF.SFM` manque (:570-576), zéros + `CELL_OK` si le XML ne parse pas (:582-588), sinon compteurs par grade et débloqués (1176 octets exactement, :178-195) | conforme | — |

---

## E. Codes `SCE_NP_TROPHY_*` — déclarés, rendus, absents

| fonction | ligne | fiche | nous | classe | correctif |
|---|---|---|---|---|---|
| table d'erreurs | `nptrophy_hle.h:52-70` | ~40 codes énumérés l.1010-1052 | 19 déclarés ; le commentaire `:47-50` affirme que « the rest stay in the header » alors qu'ils n'y sont pas : `UNKNOWN_FILE` (0x80022923), `INSUFFICIENT_DISK_SPACE` (0x80022928), `ALREADY_INSTALLED` (0x8002291d), `BROKEN_DATA` (0x8002291e), `SAVEDATA_USER_DOES_NOT_MATCH` (0x8002292b)… sont absents | cosmétique / documentaire | Recopier l'énumération complète de la fiche dans l'en-tête, ou supprimer la phrase qui la promet |
| `UnlockTrophy` | `sceNpTrophy.cpp:620-663`, `nptrophy_hle.h:1200-1218` | `INVALID_TROPHY_ID` (0x80022920), `CANNOT_UNLOCK_PLATINUM` (0x80022914), `ALREADY_UNLOCKED` (0x80022915), `CONTEXT_NOT_REGISTERED` (0x80022904) (l.990) | Les quatre sont rendus, dans l'ordre contexte → id invalide → grade platine → déjà débloqué, avec écriture du platine lié et sauvegarde `TROPUSR.DAT` après chaque déblocage | conforme | — |
| `UnlockTrophy` (coquille) | `np.cpp:1051-1055` | le déblocage écrit dans TROPUSR.DAT (l.990) | Journalise, écrit `0xFFFFFFFF` dans `*platinumId` et rend `CELL_OK` sans rien débloquer | faux succès | Supprimer avec le reste du bloc (`:997-1064`) |
| `Init` options | `sceNpTrophy.cpp:265-274`, `nptrophy_hle.h:962` | options > 0 → NOT_SUPPORTED ; 2e appel → ALREADY_INITIALIZED (l.1000) | idem, plus le contrôle de pointeur absent de la fiche | conforme | — |
| `GetTrophyIcon` / `GetGameIcon` | — | LOCKED (0x80022912), HIDDEN (0x80022913), UNKNOWN_FILE (0x80022923), taille dans `*size` (l.995-996) | **Aucun handler** : `rg` sur `runtime/` et `tests/` ne trouve ni `sceNpTrophyGetTrophyIcon` ni `sceNpTrophyGetGameIcon` ; `ERR_LOCKED` est déclaré mais jamais rendu | absence (pas un stub : non enregistré) | Déclarer `UNKNOWN_FILE` puis implémenter, ou déplacer ces deux entrées de la fiche vers « absent » |
| `GetTrophyInfo` | `sceNpTrophy.cpp:668-737`, `nptrophy_hle.h:1160-1180` | « lit TROPCONF.SFM … et TROPUSR.DAT (timestamp, unlocked); CONF_DOES_NOT_EXIST si le fichier manque » (l.993) | conforme, plus `HIDDEN` (0x80022913) sur trophée caché non débloqué (`:1171`) alors que la fiche ne mentionne HIDDEN que pour l'icône | fiche muette | Documenter HIDDEN dans la fiche (le comportement paraît correct) |

---

## F. Couverture — la fiche décrit un module qui n'est pas dans ce tree

| fonction | ligne | fiche | nous | classe | correctif |
|---|---|---|---|---|---|
| `modules.sceNpTrophy` | `np.json:49-53` | « state: implemented », « 22 fonctions », « 1 stub (SetSoundLevel) et 5 coquilles UNIMPLEMENTED_FUNC (GetGameDetails, GetTrophyDetails, GetLatestTrophies, GetUserInfo, NetworkSync) », « icones PNG », « progression et etat debloque » | 14 noms distincts ; `SetSoundLevel`, `GetGameDetails`, `GetTrophyDetails`, `GetLatestTrophies`, `GetUserInfo`, `NetworkSync` n'existent nulle part (`rg` → 0 fichier) ; les icônes ne sont pas servies ; `GetTrophyUnlockState`/`GetGameProgress` sont des coquilles zéro | fiche fausse (sur-déclaration) | Réécrire l'entrée : 14 noms enregistrés, 2 coquilles zéro, 8 fonctions absentes |
| `stubs` | `np.json:602-645` | Sept entrées « UNIMPLEMENTED_FUNC puis CELL_OK » / « todo » présentées comme présentes dans le code | Seul `AbortHandle` existe (`sceNpTrophy.cpp:318-327`, marque `aborted` sans interrompre, conforme à « partielle » l.51) ; les six autres n'ont pas de handler | fiche fausse | Redescendre les six entrées en « absent » |
| `GetRequiredDiskSpace` | `sceNpTrophy.cpp:496-541` | « lit l'entete TRP (GetRequiredSpace); renvoie 0 si le repertoire est deja installe; options > 0 donne NOT_SUPPORTED » (l.998) | idem, avec `CONF_DOES_NOT_EXIST` si le TRP manque et 0 si l'en-tête est invalide | conforme | — |

---

## G. Tests

| fonction | ligne | fiche | nous | classe | correctif |
|---|---|---|---|---|---|
| `tests/nptrophy.cpp` | `:45` | — | Inclut uniquement `../runtime/src/hle/sceNpTrophy.cpp` : les 8 doublons et les 2 coquilles de `np.cpp` sont **invisibles** au test ; aucun test n'exerce `GetTrophyUnlockState` ni `GetGameProgress` | douteux | Ajouter un test qui compte les clés `hle::Reg` distinctes (14) et un test déblocage → état → progression |
| `RegisterContext` couvert | `tests/nptrophy.cpp:492-560` | priorité : installation, statut, ordre, hors ligne | Statut synchrone NOT_INSTALLED puis INSTALLED après installation, 15 livraisons ordonnées, `TROPCONF.SFM` + `TROPUSR.DAT` présents sur le HDD, `TROP000.PNG` extrait, langues voisines supprimées | conforme | — |

---

## Points vérifiés conformes (à ne pas « corriger »)

- Statut synchrone 3/1 décidé par l'existence du répertoire, avant toute installation (l.987).
- `PROCESSING_ABORTED` sur retour négatif, sans installation, avec le contexte et l'`arg` réels.
- Séquence SETUP/PROGRESS/FINALIZE/COMPLETE : contenu, ordre et compteurs `completed/total`.
- Nom de contexte = 9 caractères utiles de `commId->data` + `_%02d`, troncature au NUL
  (`nptrophy_hle.h:1036-1043`) — la fiche dit « 9 premiers caracteres », le code fait mieux.
- `CreateContext` ne touche pas au disque et rend `INVALID_NP_COMM_ID` (magic, 6 zéros, version 0x100).
- `TROPUSR.DAT` régénéré depuis `TROPCONF.SFM` quand il manque, horodatage RTC, platine lié.
- Les quatre codes d'`UnlockTrophy` et l'ordre des contrôles.
- Sélection des entrées du TRP (TROP_XX → TROPCONF, sinon TROP.SFM, sinon refus).
- Recopie de `TROPUSR.DAT` lors d'une réinstallation, remplacement atomique du répertoire.

---

## À corriger d'abord

1. **Supprimer `np.cpp:997-1064`** : 8 clés `sceNpTrophy::*` y sont enregistrées une seconde fois,
   `hle::Reg` écrase sans avertir (`ppu_runtime.cpp:84-86`) et le gagnant dépend de l'ordre du GLOB.
2. **`GetGameInfo` :1041 écrit 1200 octets pour une structure de 1176** (`nptrophy_hle.h:118`) —
   24 octets au-delà du tampon de l'appelant, exactement la classe de faute qu'AGENTS.md décrit.
3. **`GetTrophyUnlockState`/`GetGameProgress` sont les seuls handlers vivants de `np.cpp`** et rendent
   des zéros alors que `UnlockTrophy` écrit `TROPUSR.DAT` : les sortir de `np.cpp` et les calculer
   depuis `c->tropusr`.
4. **Réécrire l'entrée `sceNpTrophy` de la fiche** : 14 noms distincts et non 22, six fonctions
   déclarées absentes du tree, et l.992 (« 128 x u32 ») contredit l.1062 et le code (16 octets).
5. **Compléter le test au niveau registre et au niveau état** : unicité des clés `hle::Reg` (14) et
   déblocage → `GetTrophyUnlockState`/`GetGameProgress`, puis distinguer `INSUFFICIENT_DISK_SPACE`
   de `ILLEGAL_UPDATE` dans `RegisterContext` (`sceNpTrophy.cpp:449-470`).

---

## Résumé

`RegisterContext` est, sur les quatre priorités de cet audit, fidèle à la fiche : installation réelle
du TRP dans `/dev_hdd0/home/00000001/trophy/<COMMID_NN>`, `TROPCONF.SFM` et `TROPUSR.DAT`
matérialisés, statut synchrone 3/1, `PROCESSING_ABORTED` sur refus du callback, séquence
5/6/7/8 dans l'ordre et au bon nombre, et `CELL_OK` hors ligne. Seuls manquent la cadence de ~2 s,
le premier chemin TROPDIR de la fiche et une distinction disque plein / pack corrompu.

Ce qui n'est pas conforme n'est pas dans ce fichier mais à côté : dix handlers historiques restent
enregistrés dans `np.cpp`, dont huit doublons que rien ne protège, un débordement de 24 octets, et
les deux seules fonctions d'état et de progression qui répondent zéro. Le test ne peut pas les voir :
il ne compile que `sceNpTrophy.cpp`. Et la fiche décrit vingt-deux fonctions dont six n'existent
nulle part dans le tree.
