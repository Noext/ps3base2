# Garde de tour console

Bibliothèque `scripts/xbox-turn-guard.sh`, sourcée par les scripts de session
Xbox (fair, warmcache, frametimeline, precreate, boot-smoke, bindlayout)
avant verrou et contact console/SMB : `turn_guard_check <lego|gta>`.
Règles détaillées : `docs/perf/TURN-RULES.md`.

Règles : lit `/root/Dev/ps3/console.lock` (append-only, vides et `#` ignorés).
Refus exit 2 si la dernière ligne non commentée n'est pas `free …`
(`tour: console non rendue`). Dernier détenteur : parenthèse
`(lego|forge|gta …)` du dernier `free` en priorité stricte ; repli sur
la dernière ligne `lego|forge|gta` avant ce `free` seulement si absente.
Tour OK UNIQUEMENT si la console est libre ≥ 300 s depuis le dernier
`free` (horodatage champ 2), quel que soit le détenteur — l'ancien cas
« autre équipe ⇒ OK immédiat » est supprimé. États affichés :
`tour: libre depuis Ns (<300)` / `tour: OK (>=300 s)` /
`tour: console non rendue`.
Rendu : `free <ISO> (gta <agent> pid=<pid>)`. Aucun bypass env, aucun
override : refus définitif, tracé dans `/root/Dev/ps3/console-events.log`.
`--dry-run`/`TURN_DRY=1` affiche tour et verdict sans rien prendre. Tests :
`scripts/test_xbox_turn_guard.sh`. `xbox-session-verdict.sh` lecture seule.
