# CAMPAIGN-SELFPROTECT — ne jamais éditer un script de session en cours d'exécution

Bash lit un script octet par octet, au fil de l'exécution : éditer le fichier pendant qu'il tourne fait exécuter du code différent de celui qui a démarré (session 07:12 : `put_share` pris alors que `CAND_KIND=smb` devait appeler `put_share_smb`).

Le garde (`xbox-pixel-campaign.sh`) :

1. Au démarrage (hors `--dry-run`/`--help`), copie la source dans `$OUT/_script-<md5>.sh` et se relance depuis cette copie immuable (`exec bash`, garde `PS3BASE_SELFCOPY=1` anti-boucle). L'original n'est plus lu.
2. Avertit si la source a été modifiée depuis moins de 120 s (`PS3BASE_SELFPROTECT_QUIET_S`) : édition en cours probable — attendre.
3. En fin de session, compare le md5 de la source au départ et à l'arrivée ; s'ils diffèrent : `SCRIPT-CHANGED-DURING-RUN` dans `session.log` + code **5** (session invalide, jamais silencieuse).

Règle : un script de session ne s'édite jamais pendant son exécution. On attend la fin, on modifie, on relance.
