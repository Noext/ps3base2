# Audit — politique UI par défaut sans interface système

> **Mis a jour le 2026-12-11** : D1 et D5 sont perimes. `LIST_SAVE` et
> `LIST_LOAD` ont un handler : `cellSaveDataListSave2` (`cellSaveData.cpp:1540`)
> et `cellSaveDataListLoad2` (`:1558`), plus `UserListSave` (`:1571`) et
> `UserListLoad` (`:1593`) ; `ListLoad2` ne rend plus `NODATA` en stub, il passe
> par `list_save_load_op` (choix par defaut, `CELL_CANCEL` si rien). D2-D4
> (semantique du delete) restent ouverts.
> Source : `runtime/src/hle/cellSaveData.cpp:1306-1600`.

**Rôle** : auditeur, aucun code modifié. **Date** : 2026-12-11.

**Décision auditée** : sans interface système, le runtime répond comme un utilisateur qui prend
l'option par défaut — liste de sauvegardes : la plus récente (ou « nouvelle sauvegarde » si la
liste est vide) ; confirmation : OUI — en journalisant chaque choix.

**Fiches lues** (aucune lecture directe de RPCS3 nécessaire, les quatre couvrent la question) :

- `scan/savedata-list-flow.json` — `cellSaveDataListDelete`, boucle + confirmation, `extra.headless` (:50)
- `scan/savedata-listsave.json` — `LIST_SAVE`, `extra.headless` (:76)
- `scan/save-cellsavedata.json` — vue d'ensemble des 40 entrées, `extra.faits` (:111-121)
- `scan/msgdialog-contract.json` — contrat `cellMsgDialogOpen2`, `extra.headless` (:73)

---

## 1. Tableau — question | réponse | source

| Question | Réponse | Source |
| --- | --- | --- |
| La console a-t-elle un mode « sans dialogue » ? | **Non.** Le msgdialog et le sélecteur de sauvegardes sont du firmware : sur console il y a toujours un humain devant. Le seul « sans dialogue » qui existe est le headless de RPCS3, et il **refuse**, il ne choisit pas. Un « dialogue auto-répondu » n'existe pas chez RPCS3. | `msgdialog-contract.json:extra.headless` (:73) ; `save-cellsavedata.json:extra.faits` (:115) |
| Headless, liste de sauvegardes (`ListSave`/`ListLoad`/`ListDelete`) | `funcList` est **appelé** et voit `dirNum`, puis la sélection vaut **-2** et l'appel rend **`CELL_CANCEL` (1)**. Aucun `funcStat`, aucun `funcFile`, aucun commit, disque **intact**, `funcDone` jamais appelé. | `savedata-list-flow.json:extra.headless` (:50) ; `savedata-listsave.json:extra.headless` (:76) ; `savedata-list-flow.json` §14 (:46) |
| Headless, confirmation (msgdialog) | L'ouverture rend **`CELL_SYSUTIL_ERROR_BUSY` 0x8002b105**, jamais `CELL_OK`, et **aucun callback n'arrive** : le titre doit traiter BUSY, pas supposer un refus. | `msgdialog-contract.json:extra.headless` (:73) |
| Liste affichable mais dialogue de message indisponible | **`CELL_SAVEDATA_ERROR_INTERNAL` 0x8002b403**, rien n'est supprimé. Ne pas confondre avec l'absence de sélecteur, qui donne CANCEL. | `savedata-list-flow.json` §9 (:41) ; `savedata-listsave.json` §10 (:51) |
| `CELL_CANCEL` = 1 est-il un « échec » lisible ? | Non — 1 est **positif**, hors de la famille `CELL_SAVEDATA_ERROR_*` (0x8002b4xx). Un titre qui ne teste que les codes `CELL_SAVEDATA_*` **prend 1 pour un succès** et croit avoir sauvegardé. | `savedata-listsave.json:extra.headless` (:76) ; `save-cellsavedata.json:extra.faits` (:120) |
| La liste vide mène-t-elle à « nouvelle sauvegarde » ? | Seulement si le jeu a fourni `listSet->newData` **et** que l'opération est un **save** : l'index **-1** désigne cette entrée, `funcStat` reçoit `isNewData=1` et doit écrire `statSet->setParam` (sinon erreur PARAM n°50). En **delete**, `newData` est **interdit** (PARAM). | `savedata-listsave.json` §6, §8, §11 (:47-52) ; `savedata-listsave.json:stat_get` (:60) |
| Le curseur par défaut d'une confirmation YESNO est-il OUI ? | **Oui, sur console** : `DEFAULT_CURSOR_YES` vaut `0x00000000` et `DEFAULT_CURSOR_NO` vaut `0x00000100` ; la confirmation de `cellSaveData` envoie `0x11` (NORMAL\|YESNO) sans bit de curseur → OUI par défaut. Cela vaut pour **un humain qui appuie sur ✕** ; il n'y a pas d'humain dans le runtime. | `msgdialog-contract.json:extra.button_types`/`type_flags` (:30-51) ; `savedata-listsave.json` §10 (:51) |
| Une suppression est-elle confirmée headless ? | **Non, jamais** : « Aucun chemin headless ne confirme implicitement une suppression. » De plus la boucle de `ListDelete` réaffiche la liste après chaque suppression confirmée et **ne s'arrête que sur annulation** → un OUI automatique supprime **toute la liste**, pas une entrée. | `savedata-list-flow.json:extra.headless` (:50) ; `savedata-list-flow.json` §12 (:44) |

**Conclusion de la section** : la politique « défaut utilisateur » **n'est pas** cohérente avec la
console ni avec RPCS3. Ce n'est pas une implémentation de la console, c'est un **mode de
diagnostic** qui doit donc être opt-in, nommé, et journalisé — un défaut qui choisit est une
divergence assumée, pas une conformité.

---

## 2. Ce que « la plus récente » casse, et comment rester diagnostiquable

### 2.1 Jeux à risque

| Cas | Ce qui casse | Pourquoi |
| --- | --- | --- |
| `ListSave` en fin de partie / auto-save | écriture réelle d'une sauvegarde que le jeu croyait refusée ; **écrasement** de l'entrée la plus récente | le titre traite CANCEL comme « l'utilisateur a dit non » et enchaîne ; ici il entre dans `funcFile` + commit |
| `ListLoad` au boot | le jeu **reprend** une sauvegarde au lieu de sa branche « pas de données » (nouvelle partie, tutoriel, réinit.) | le chemin CANCEL est celui sur lequel beaucoup de titres basent leur état initial |
| Titres qui ne testent que `CELL_SAVEDATA_*` | croient déjà avoir sauvegardé sur CANCEL ; avec `latest` ils sauvegardent **vraiment**, donc l'écart devient un effet de bord réel | `CELL_CANCEL` est positif (:76, :120) |
| Titres qui attendent un retour immédiat | les callbacks `funcStat`/`funcFile` s'exécutent dans un appel qu'ils pensaient non bloquant → gel si le titre tient un verrou ou attend une frame | `funcStat`/`funcFile` ne sont jamais atteints sur CANCEL |
| `ListDelete` | suppression de masse (voir §4) | boucle jusqu'à annulation (:44) |
| `funcList` retournant `OK_LAST`/`OK_LAST_NOCONFIRM` | **piège** : le jeu a déjà dit « saute l'opération » ; ces codes rendent `CELL_OK` sans rien écrire **quel que soit le mode d'affichage**, donc la politique ne doit pas s'appliquer avant ce test | `savedata-listsave.json` §7 (:48) ; `savedata-list-flow.json` §6 (:38) |

### 2.2 Diagnostiquabilité

- **Une ligne inconditionnelle par décision** (`LOG_INFO`, jamais optionnelle — une politique
  audible seulement quand on l'active n'est pas auditable) :

  ```
  savedata/headless: op=LIST_SAVE policy=latest dirNum=4 chosen=BLES01234-SAVE2 idx=0 mtime=1733700000
                     reason=newest dropped=0 -> proceed
  savedata/headless: op=LIST_DELETE policy=default dirNum=3 chosen=-2 reason=no_ui_destructive
                     -> CELL_CANCEL (1)
  ```

  Champs obligatoires : `op`, `policy` (valeur effective **et** sa provenance : env ou défaut),
  `dirNum`, `chosen` (`-2` = rien, `-1` = newData, sinon `dirName`), `reason`, `dropped`
  (répertoires écartés par l'énumération), code de retour.
- **`PS3BASE_SAVEDATA_HEADLESS_DRYRUN=1`** : calcule et journalise la décision, **répond
  `CELL_CANCEL`**. Permet d'auditer la politique sur un vrai titre sans écrire un octet.
- **`PS3BASE_SAVEDATA_TRACE`** (existant, `cellSaveData.cpp:428`) pour le détail par entrée.
- Ne jamais mettre le `dirName` choisi dans un message d'erreur sans aussi journaliser le
  `dirNum` : « choisi X » sans « parmi N » ne distingue pas une liste de 1 d'une liste de 40.

---

## 3. Où « la plus récente » est franchement fausse

| Cas | Réponse correcte | Justification |
| --- | --- | --- |
| `dirNum == 0`, pas de `newData`, ou opération **delete** | **`CELL_CANCEL`** — ne jamais inventer un `dirName` | `newData` interdit en delete (PARAM) ; une liste vide « ne renvoie aucune sélection valide, ce qui vaut annulation » (:46) |
| `dirNum == 0` **avec** `newData` et opération **save** | `-1` → nouvelle sauvegarde : c'est le seul cas où le défaut décrit est légitime ; `funcStat` doit recevoir `isNewData=1` et le jeu doit écrire `setParam` (sinon PARAM n°50, pas de repli) | `savedata-listsave.json` §6, §8 ; `stat_get` (:60) |
| **Tous** les répertoires écartés par l'énumération (PARAM.SFO illisible, `dirName` invalide) | **`CELL_CANCEL`** + log `dropped=N`. Le disque contient des sauvegardes, `dirNum` vaut 0 : choisir un répertoire non listé serait fabriquer une entrée que `funcList` n'a jamais vue | « chaque candidat doit avoir un PARAM.SFO lisible […] sinon l'entrée est ignorée » (`savedata-list-flow.json` §2 :34 ; `savedata-listsave.json` §3 :44) |
| SFO **lisible mais vide** (TITLE/SUB_TITLE/DETAIL absents) | listable, mais **jamais** cible d'une suppression ; en load, journaliser la substitution | `funcStat` remplit `getParam` depuis le SFO ; le titre affiche/valide sur ces champs |
| **Ex æquo de mtime** (répertoires copiés, backups restaurés) | départage **déterministe** `mtime desc` puis `dirName asc`, et **journaliser le tie** | le tri RPCS3 est `MODIFIEDTIME`/`DESCENT` (`savedata-list-flow.json` §2 :34) : sans second critère le résultat dépend de l'ordre du `readdir` |
| **`ListDelete` / `FixedDelete` (option NONE)** | **refus** — voir §4 | :50 |
| `FixedSave`/`FixedLoad` | la politique ne s'applique **pas** : le répertoire est imposé par le jeu, il n'y a pas de liste à défaut | `save-cellsavedata.json:extra.comportements` `cellSaveDataFixedSave` (:54) |

Distinction à ne pas perdre : **`CELL_CANCEL` n'est jamais `NODATA`.** `NODATA` (0x8002b40b)
signifie « il n'y a pas de données à lire » ; le fiche est explicite : « La réponse honnête pour un
runtime sans UI est donc `CELL_CANCEL`, jamais `CELL_OK` ni `NODATA` » (`savedata-listsave.json:extra.headless` :76).

---

## 4. Confirmation OUI pour une SUPPRESSION : non

Trois raisons indépendantes, toutes issues des fiches :

1. **La console ne confirme pas sans humain.** « Aucun chemin headless ne confirme implicitement
   une suppression » (`savedata-list-flow.json:extra.headless` :50). Le curseur par défaut est OUI,
   mais il suppose un doigt sur ✕.
2. **La boucle amplifie.** Après une suppression confirmée, l'entrée est retirée, le curseur passe
   à l'index supprimé, **la liste est réaffichée**, et la boucle dure jusqu'à annulation
   (:44). Un OUI automatique ne supprime donc pas « une » sauvegarde : il vide la liste du titre.
3. **Le garde-fou existe déjà et il est déjà trop large.** `PS3BASE_SAVEDATA_DELETE`
   (`cellSaveData.cpp:1181`) supprime **chaque** entrée de `fixedList`, sans confirmation par
   entrée, puis rend `CELL_OK` (`cellSaveData.cpp:1190-1244`). C'est déjà l'auto-OUI — et c'est
   une divergence, parce que sur console `fixedListNum > 0` est un **filtre d'affichage**, pas un
   ordre de suppression : le texte d'implémentation le dit lui-même
   (`cellSaveData.cpp:1172-1180`, « fixedList is a PRESELECTION, not a deletion order »), et
   `savedata_hle.h:254` (`delete_selection`) fait pourtant l'équation inverse.

Donc : **OUI par défaut sur une suppression = non.** La suppression reste derrière un réglage
explicite, et ce réglage doit être **plus étroit** qu'un booléen : nommer les `dirName` à
supprimer plutôt que déduire la cible du `fixedList` du jeu.

---

## 5. Réglages à exposer

| Variable | Valeurs | Défaut | Effet | Journal |
| --- | --- | --- | --- | --- |
| `PS3BASE_SAVEDATA_HEADLESS` | `cancel` \| `latest` \| `newdata` | **`cancel`** | choix quand aucun sélecteur de liste. `latest` = entrée de `dirList` la plus récente ; `newdata` = `-1` (n'a de sens qu'en `LIST_SAVE`, refusé sinon) | 1 ligne/décision |
| `PS3BASE_SAVEDATA_HEADLESS_CONFIRM` | `no` \| `yes` | **`no`** | confirmation des opérations **non destructives** seulement (écrasement d'une sauvegarde, `newData`). **Ne s'applique jamais à une suppression** — refus si la valeur est posée sur un chemin delete | 1 ligne/décision |
| `PS3BASE_SAVEDATA_DELETE` | absent \| `1` | **absent** | existant (`cellSaveData.cpp:1181`) : porte globale de la suppression | déjà journalisé |
| `PS3BASE_SAVEDATA_DELETE_ONLY` | absent \| `DIRNAME[,DIRNAME…]` | **absent** | restriction : seules ces entrées peuvent être supprimées. Une entrée de `fixedList` absente de l'allowlist est **ignorée, non supprimée, `funcDone` non appelé**, et le refus est nommé | obligatoire |
| `PS3BASE_SAVEDATA_HEADLESS_DRYRUN` | absent \| `1` | **absent** | calcule + journalise la décision, répond `CELL_CANCEL` | oui |
| `PS3BASE_SAVEDATA_TRACE` | absent \| `1` | absent | existant (`cellSaveData.cpp:428`) : détail par entrée | verbeux |

**Pas de variable pour le log** : la décision est journalisée inconditionnellement. Un réglage
`LOG=0` rendrait la politique inaudible, donc non auditable.

**Pas de variable pour le départage des ex æquo** : règle fixe (`mtime desc`, puis `dirName asc`),
journalisée. Une variable de plus serait un axe de configuration sans cas d'usage.

**Composition** : `PS3BASE_SAVEDATA_HEADLESS` ne s'applique qu'après (a) les tests `OK_LAST` /
`OK_LAST_NOCONFIRM`, (b) la validation `funcList`, (c) le filtrage `fixedList`. L'ordre des tests
dans la fiche est la spécification (`savedata-listsave.json` §7 :48), pas un détail.

---

## 6. Divergences constatées dans le runtime actuel (constat, pas correctif)

| # | Constat | Source | Portée |
| --- | --- | --- | --- |
| D1 | `cellSaveDataListLoad2` rend `0x8002b40b` **NODATA** sans appeler `funcList` : une réponse de politique là où la fiche demande `CELL_CANCEL` et où NODATA veut dire « rien à lire » | `cellSysutil.cpp:586-588` ; `savedata-listsave.json:extra.headless` :76 | à corriger quand `LIST_LOAD` sera implémenté |
| D2 | `fixedListNum > 0` est traité comme le consentement à supprimer (`delete_selection`), alors que c'est un **filtre d'affichage** ; sur console la suppression exige une sélection utilisateur **dans la liste filtrée** | `savedata_hle.h:252-256` ; `cellSaveData.cpp:1152-1188` ; `savedata-list-flow.json` §7 :39 | sémantique du delete |
| D3 | Sous `PS3BASE_SAVEDATA_DELETE=1`, toutes les entrées de `fixedList` sont supprimées d'un coup puis `CELL_OK` ; RPCS3 rend `CELL_CANCEL` à la sortie de boucle et ne supprime qu'après confirmation unitaire | `cellSaveData.cpp:1190-1244` ; `savedata-list-flow.json` §12-14 :44-46 | équivaut à l'auto-OUI déjà présent |
| D4 | Suppression par `remove_all` direct, au lieu de `rename → .backup_<dir>` puis nettoyage | `cellSaveData.cpp:1228` ; `savedata-list-flow.json` §10 :42 | un arrêt en cours de suppression laisse une sauvegarde à moitié détruite ; pas de retour arrière |
| D5 | `LIST_SAVE` et `LIST_LOAD` n'ont aucun handler ; seuls `ListDelete` (et `ListLoad2` en stub) existent | `savedata_hle.h:200` ; `cellSysutil.cpp:586` | la politique doit être écrite **une fois** à la couture, avant les trois opérations |

---

## 7. Recommandation (5 lignes)

1. **Garder `CELL_CANCEL` par défaut**, parce que c'est la seule réponse que la console et RPCS3
   produisent sans humain (`savedata-listsave.json:extra.headless`), et parce que tout défaut qui
   choisit est une divergence qui doit être demandée, jamais subie.
2. **`latest` et `newdata` restent opt-in**, via `PS3BASE_SAVEDATA_HEADLESS`, avec un
   `DRYRUN` qui journalise la décision sans effet — c'est ce qui rend la politique mesurable.
3. **Jamais de OUI par défaut sur une suppression** : la boucle de `ListDelete` transforme un OUI
   automatique en suppression de toute la liste (`savedata-list-flow.json` §12), et le chemin
   existant supprime déjà chaque entrée de `fixedList` sans confirmation.
4. **Remplacer le consentement déduit** : `fixedList` est un filtre, donc la cible d'une
   suppression doit venir d'une allowlist explicite (`PS3BASE_SAVEDATA_DELETE_ONLY`), et
   `fixedListNum > 0` ne doit plus valoir consentement (`savedata_hle.h:254`).
5. **Journaliser chaque décision inconditionnellement** avec `op`, `policy` + provenance,
   `dirNum`, `chosen`, `reason`, `dropped`, et corriger `cellSaveDataListLoad2` de NODATA vers
   CANCEL quand `LIST_LOAD` sera écrit.
