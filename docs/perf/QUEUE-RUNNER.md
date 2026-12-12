# Queue-runner Xbox — file de sessions fair A/B

**Ne pas lancer sans feu vert explicite du superviseur** : ce script ne vaut pas autorisation.

`scripts/xbox-queue-runner.sh --queue FILE` exécute une liste `tag|source|md5|size|order` une par une (`xbox-fair-ab-session.sh --require-aa --match-draws 10`). Avant chaque session, il refuse et attend tant que `console.lock` porte une ligne active forge/lego, qu'aucune ligne `free` ne suit la session précédente, ou que le flock est tenu — jamais de prise sauvage. Le dossier `fair-session-<tag>` est archivé sous `sessions/` avant l'entrée suivante. `--stop-on invalide[,rejete]` (défaut `invalide`) arrête la file ; abort/restauration non prouvée arrêtent toujours. Journal : `queue-runner.log` ; 5 dernières lignes du verrou copiées dans `console-events.log`. `--dry-run` affiche le plan, zéro contact, zéro écriture.
