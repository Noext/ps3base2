# Règles de tour console

Bibliothèque `scripts/xbox-turn-guard.sh`, `turn_guard_check <lego|gta>`
avant verrou `flock -n` et contact console/SMB. Source : `/root/Dev/ps3/console.lock`.

## États affichés

- `tour: libre depuis Ns (<300)` : refus définitif (exit 2) — console
  libre depuis moins de 300 s après le dernier `free`.
- `tour: OK (>=300 s)` : console libre depuis ≥ 300 s après le dernier
  `free` (horodatage champ 2) — session autorisée.
- `tour: console non rendue` : refus définitif (exit 2) — la dernière
  ligne non commentée du journal n'est pas `free …` (ou journal
  vide/illisible).

## Règle

Une session n'est autorisée que si la console est libre **depuis
≥ 300 s après le dernier `free`, quel que soit le détenteur** (lego,
forge ou gta). Toujours attendre 5 min après un `free`, pour laisser
une autre équipe prendre la console : par exemple, quand LEGO rend la
console, le créneau suivant revient à forge (run 7) — attendre 5 min
après le `free` de LEGO ; si forge n'a pas pris la console d'ici là,
mirror-lite peut passer.

**Supprimé** : l'ancien cas « autre équipe a pris la console puis
rendu `free` ⇒ OK immédiat » (il permettait de prendre dans les
secondes qui suivent un `free` d'une autre équipe). Il n'existe plus
aucune prise immédiate après un `free`.

Refus tracé dans `console-events.log`. Dry-run : verdict sans rien
prendre.

## Interdit

- Fichier `console-turn-override` : mécanisme supprimé, jamais lu ni
  consommé ; aucun bypass par variable d'environnement.
- Retry automatique de `flock`, boucle d'attente dans le lanceur, rafle
  du tour d'une autre équipe : verrou pris = arrêt propre.
