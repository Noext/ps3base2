# Sessions détachées (>10 min)

Incident 13/12 04:08 : ABBA tuée par le daemon du shell avant A2. Toute
session >10 min part via `scripts/xbox-session-detached.sh --owner
gta|lego [--tag NOM] <script> [args]` : `setsid nohup`, log
`logs/<tag>-<HHMM>.log` (append-only), `.pid`/`.exit`/`.meta`, main rendue
dès le démarrage confirmé. Suivi court sans blocage :
`xbox-session-follow.sh <pid|log>` (dernieres lignes + `running`/`exit N`).
Arret : `kill -TERM -<pid>`.

Gardes : tour (`xbox-turn-guard.sh`, refus exit 2 avant lancement),
append-only, restauration `c36ba73b` inchangée dans le script de session
— le lanceur ne touche ni au script (md5 en `.meta`) ni à `console.lock`.
Verif : `test_xbox_session_detached.sh` (factice 30 s, 18/18).
