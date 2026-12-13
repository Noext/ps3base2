# Queue-runner v2 — file de sessions fair A/B enchaînables

Ne pas lancer sans feu vert explicite du superviseur.

`scripts/xbox-queue-runner.sh --queue FILE` enchaîne les entrées `tag|source|md5|size|order` sans intervention. Chaque entrée part détachée (`xbox-session-detached.sh --owner gta`) avec `--probe frames-hist` et `WALK_SCHED='ly-@0.20:25'` par défaut ; l'override A (`A_SRC`/`A_MD5`/`EXPECT_A_ID`) est hérité de l'appelant. Fin attendue par lectures courtes du `.exit` (poll 5 s) ; archive sous `sessions/`, puis `xbox-verdict-all.py` sur l'archive.

Porte de tour : garde en `--dry-run` (free d'une autre équipe, ou libre ≥300 s), flock libre, intégrité append-only ; sinon attente bornée (`--wait-max`). Refus du lanceur = arrêt, aucun override ni retry.

Avortement (bras incomplets) : archive `INEXPLOITABLE`, file poursuivie. `--max-sessions N` borne la file ; `--stop-on invalide[,rejete[,inexploitable]]` (défaut `none`) arrête sur les classes listées ; restauration KO (exit 3) arrête toujours. `--dry-run` : plan seul, zéro écriture. Tests : `test_xbox_queue_runner.sh` (28/28).
