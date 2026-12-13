# SCRIPT-PROD — copie exécutée de `xbox-fair-ab-session.sh`

La copie exécutée est celle de `/root/Dev/ps3/xbox-proof/scripts/`
(repli de `xbox-queue-runner.sh` si aucun `FAIR_SESSION=`). Source de
vérité : `ps3base2/scripts/xbox-fair-ab-session.sh`, committée dans
`1076d8f9` (garde-charge 20 s, `ly-@0.20:25`, `CHARGE_BAND`).

Mise à jour : copier le fichier committé vers la copie durable
(`cp ps3base2/scripts/xbox-fair-ab-session.sh
xbox-proof/scripts/xbox-fair-ab-session.sh`), valider par `bash -n`,
relancer `test_xbox_fair_charge_guard.sh` et `test_xbox_*.sh` voisins.

Contrôle : `md5sum` des deux copies identique, et en tête de chaque
session la ligne `SCRIPT-IMMUTABLE … md5=…` doit égaler ce md5.
