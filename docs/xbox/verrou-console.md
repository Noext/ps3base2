# Verrou console : une seule application à la fois

La console `192.168.100.6` est partagée par tous les agents. **Un seul lancement à la fois** :
un second paquet tue le premier et invalide la mesure en cours. Verrou : `/root/Dev/ps3/console.lock`.

## Format

Une ligne, deux champs : `<agent> <heure>` -- ex. `unifie-rdr 2026-12-11T15:42+01:00`.
`agent` = nom du sous-agent, `heure` = ISO 8601 locale. Rien d'autre dans le fichier.

## Prendre, puis relâcher

Atomique, jamais `test -e` puis écriture (fenêtre de course). Forme retenue, `flock` :

```sh
exec 9>/root/Dev/ps3/console.lock
flock -n 9 || { echo "console prise : $(cat /root/Dev/ps3/console.lock)"; exit 1; }
echo "$AGENT $(date -Iseconds)" > /root/Dev/ps3/console.lock
```

Équivalents sans descripteur : `mkdir /root/Dev/ps3/console.lock` ou `ln entree /root/Dev/ps3/console.lock`
(les deux échouent si pris). **Relâcher toujours**, succès, échec ou `SIGINT` (`trap ... EXIT`) :
`flock -u 9`, `rm -f` ; un verrou oublié bloque tous les agents. Avant de conclure, `pgrep -f 'ps3base|Grove'`
doit être vide.

## Paquets interdits

- `local.privatelego.*` : aucune écriture, aucun lancement.
- `local.privategrove.shell` (0.8.282.0) : l'étalon ; aucune mise à jour, aucun `LocalState`, aucun
  lancement. Les essais se font sur `local.privategrove.unif` uniquement.

## Checklist de lancement

1. `flock -n 9` : verrou pris, `<agent> <heure>` écrit.
2. Lancer `local.privategrove.unif` (partage `\\192.168.100.100\xbox-dev\gta-unif`).
3. Attendre le chargement complet (log `runtime build`, première image stable).
4. Capturer la preuve demandée (log, FPS, capture, résultat de mesure).
5. Arrêter l'application proprement, vérifier qu'aucun processus ne reste.
6. Relâcher le verrou (`flock -u`, `rm -f`) même si une étape a échoué.
