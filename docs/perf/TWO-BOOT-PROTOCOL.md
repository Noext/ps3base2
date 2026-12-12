# Protocole deux-boots pipecache

Une DLL candidate, deux boots consécutifs, même verrou : purge prouvée, déploiement unique (md5 en flux), boot1 froid mesuré (nav ≤120 s, marche `ly-@0.20:62` 60 s), arrêt sans purge ni redéploiement, boot2 chaud mesuré, restauration `c36ba73b` prouvée. Pas d'A/B intercalé avec la référence.

Capteurs récupérés à chaque boot : `ps3base.log`, `frames.bin`, `frametimeline.csv` (`LocalState\session`). Avec `--probe frames-hist`, `sessionframes armed` est exigée par boot.

Preuve de survie : `pipecache: loaded=N`, N>0, dans le log boot2 ; absent ou zéro ⇒ invalide (code 4). Budget total ≤960 s. Sortie : `boot1/`, `boot2/`, `manifest.md`, puis `xbox-mechanism.py --compare boot1 boot2` si présent. Adaptation de `xbox-warmcache-ab-session.sh` (perf-final).
