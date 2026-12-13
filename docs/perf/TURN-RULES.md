# Règles de tour console

Bibliothèque `scripts/xbox-turn-guard.sh`, `turn_guard_check <lego|gta>`
avant verrou `flock -n` et contact console/SMB. Source : `/root/Dev/ps3/console.lock`.

## Trois états

- `tour: attente autre equipe` : refus définitif (exit 2).
- `tour: OK — autre equipe` : LEGO/forge (pour GTA) a pris la console et
  écrit `free` depuis la dernière session de mon équipe.
- `tour: OK — libre 5 min` : console libre ≥ 300 s depuis le dernier
  `free` (horodatage champ 2), aucune prise entre-temps.

## Règle

Après une session GTA, nouvelle session GTA seulement si (a) autre équipe
a rendu `free` depuis, ou (b) libre 5 min. Refus tracé dans
`console-events.log`. Dry-run : verdict sans rien prendre.

## Interdit

- Fichier `console-turn-override` : mécanisme supprimé, jamais lu ni
  consommé ; aucun bypass par variable d'environnement.
- Retry automatique de `flock`, boucle d'attente dans le lanceur, rafle
  du tour d'une autre équipe : verrou pris = arrêt propre.
