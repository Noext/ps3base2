# Slot-watcher — saisir un créneau déjà libre (≤150 mots)

`scripts/xbox-slot-watcher.sh` (copies `ps3base2/scripts/`, `xbox-proof/scripts/`).
Toutes les 120 s : `turn_guard_check gta --dry-run` ; si console libre ≥300 s
après `free`, aucune session (flock + pidfiles), md5 prod conforme et DLL
ARMABLE (`xbox-nas-verify`, exit 0), lance la 1re ligne de `SLOT-QUEUE.txt`
(commande complète, détachée `setsid`). Une seule tentative par `free`
(entrée consommée avant lancement, état persistant) ; non-ARMABLE sautée
avec motif ; refus journalisés append-only `logs/slot-watcher.log` ;
file vide = arrêt propre.

**Armer** : file vérifiée, superviseur « feu vert », puis
`setsid nohup bash scripts/xbox-slot-watcher.sh >>logs/slot-watcher.out 2>&1 &`
(`--once`/`--dry-run` pour un tour). **Stopper** : `kill -TERM -<pid>`
(pidfile/journal) ; jamais le balancer sans journal.

**Règle** : il ne remplace pas le superviseur — il ne fait que saisir un
créneau déjà libre. Aucun run, aucune console dans les tests factices.
