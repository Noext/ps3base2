# Decision -- services a interface systeme sans interface

Concerne : la liste de sauvegardes (`cellSaveDataListSave2`, `ListLoad2`,
`ListDelete`, `ListAutoSave`, `UserListSave/Load`, `FixedSave2`), les boites de
dialogue (`cellMsgDialog` OK / YES-NO), le clavier (`cellOskDialog`) et, plus
tard, les dialogues d'erreur et de progression.

Le probleme est le meme pour tous : la console attend un CHOIX d'un humain, et
un runtime sans fenetre n'en a pas. Trois familles de reponses sont possibles.

## Les options

### A. Repondre comme la console sans dialogue : `CELL_CANCEL`

C'est ce que fait la reference quand aucun dialogue n'est disponible
(`scan/savedata-list-flow.json` : selection `-2` -> `CELL_CANCEL` (1), aucun
`funcDone`, disque intact ; `scan/msgdialog-contract.json` : `ERROR_BUSY`
systematique).

- Avantage : aucune action non demandee ; c'est la reponse documentee.
- Inconvenient : un titre qui a besoin d'une sauvegarde pour demarrer (ecran
  « Continuer ») ne demarre pas. Le joueur voit un jeu qui revient au menu.

### B. Repondre comme un utilisateur qui valide l'option par defaut

- Liste de sauvegardes : l'entree **la plus recente** (mtime le plus grand,
  tie-break sur le nom) ; si la liste est vide, « **nouvelle sauvegarde** ».
- Confirmation OUI/NON : **OUI**.
- Clavier : le texte scripte (`PS3BASE_OSK_TEXT`) s'il existe, sinon la chaine
  initiale fournie par le titre.
- Chaque choix automatique est journalise avec le service, l'entree choisie et
  la raison (`newest`, `empty->new`, `confirm=yes`, `scripted`).

- Avantage : le titre progresse ; le journal dit exactement ce qui a ete
  decide, donc un ecart se diagnostique.
- Inconvenient : ce n'est pas ce que la console fait. Un jeu qui teste
  « l'utilisateur a-t-il annule ? » prendra une branche differente.

### C. Interface scriptee par variables d'environnement

`PS3BASE_SAVEDATA_PICK=<nom>` choisit une entree precise,
`PS3BASE_MSGDIALOG_BUTTON=yes|no`. Utile pour reproduire un scenario, trop
verbeux comme defaut.

### D. Un vrai menu (plus tard)

Hors perimetre : demande un rendu, une navigation et une entree clavier.

## Decision

**B par defaut**, derriere un reglage, avec A disponible et C pour les
scenarios. La valeur par defaut est celle que Maxime a demandee ; elle est
explicite, journalisee et desactivable.

| reglage | valeurs | defaut | effet |
| --- | --- | --- | --- |
| `PS3BASE_UI` | `default`, `cancel` | `default` | politique globale sans interface |
| `PS3BASE_SAVEDATA_PICK` | nom de dossier, ou vide | vide | force une entree precise (option C) |
| `PS3BASE_SAVEDATA_DELETE` | present / absent | absent | autorise la suppression reelle ; sans lui, une liste de suppression rend `CELL_CANCEL` et ne touche a rien |
| `PS3BASE_OSK_TEXT` | texte | vide | reponse du clavier (deja en place) |
| `PS3BASE_UI_LOG` | `1` | actif en `PS3BASE_UI=default` | journalise chaque choix |

Deux garde-fous qui ne dependent pas du reglage :

1. **Suppression** : le choix « OUI » ne s'applique jamais a une suppression
   sans `PS3BASE_SAVEDATA_DELETE`. Detruire une sauvegarde est irreversible et
   ne doit pas etre un effet de bord d'un defaut.
2. **Echec de lecture** : une entree dont le PARAM.SFO est illisible ou dont la
   taille ne peut pas etre mesuree n'est pas « la plus recente » ; le runtime
   choisit alors l'entree suivante et le journal dit laquelle a ete ecartee.

## Ce que ce n'est pas

Ce n'est pas une reecriture du service : `funcList`/`funcFixed` recoivent
toujours la liste reelle, `funcStat`/`funcFile` sont appeles dans l'ordre de la
console, et le code de retour reste celui de la console pour les cas ou aucune
interface n'existe (`CELL_CANCEL`) quand `PS3BASE_UI=cancel`.

## Ce que la revue a objecte (docs/conformite/audit/ui-policy-review.md)

1. La console n'a pas de mode « headless » ; le seul specimen (RPCS3 sans
   fenetre) REFUSE : `CELL_CANCEL` pour toute liste, `ERROR_BUSY` pour un
   dialogue. Notre option B n'est donc pas la console : c'est un mode de
   diagnostic. Il est conserve par decision de Maxime, mais il est nomme,
   journalise et desactivable (`PS3BASE_UI=cancel`).
2. `CELL_CANCEL` vaut 1, hors famille `0x8002b4xx` : un titre qui ne teste que
   les codes `CELL_SAVEDATA_*` le prend pour un succes. C'est deja le cas
   aujourd'hui.
3. Une confirmation OUI automatique sur une SUPPRESSION est fausse : la boucle
   de `ListDelete` reaffinche la liste apres chaque suppression, donc OUI
   automatique supprimerait toute la liste. La suppression exige desormais un
   nom explicite (`PS3BASE_SAVEDATA_DELETE_ONLY`), en plus de
   `PS3BASE_SAVEDATA_DELETE`.

## Ce qui reste a decider (pour Maxime)

- Faut-il un jour un vrai menu, ou B suffit-il pour tous les portages ?
- Pour les trophees et les dialogues d'erreur, la meme politique (valider) est
  probablement acceptable ; pour la SUPPRESSION, le defaut sur est de refuser.
  Si Maxime prefere « refuser par defaut » pour la suppression, seul le
  garde-fou 1 change : retirer l'effet de `PS3BASE_SAVEDATA_DELETE` et le
  remplacer par `PS3BASE_SAVEDATA_DELETE=confirm`.
