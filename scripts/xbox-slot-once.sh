#!/usr/bin/env bash
# xbox-slot-once.sh — saisit UN créneau console déjà libre pour UNE session
# de la file, puis s'arrête (marqueur). Aucun retry, aucun override.
#
# Règles appliquées (fail-closed) :
#   - garde de tour `turn_guard_check gta --dry-run` doit dire OK (libre >= 300 s) ;
#     --dry-run : aucun journal écrit (pas de trace de refus à chaque passage) ;
#   - aucune session GTA ne doit tourner (campaign/fair-ab/session-detached/queue-runner) ;
#   - md5 du script de session de prod doit être celui attendu (ff4e9d51…) ;
#   - la DLL candidate doit être ARMABLE (xbox-nas-verify, borné à 180 s) ;
#   - une seule tentative par créneau : marqueur dans logs/ ; si la session
#     échoue, on ne relance pas (motif écrit dans le journal).
#
# Sérialisation (audit SLOT-ONCE-AUDIT) : un flock non bloquant sur
# logs/.slot-launch.lock (VERROU COMMUN avec xbox-slot-watcher.sh, voir
# SLOT-QUEUE-WIRING.md) est pris AVANT tout contrôle et gardé jusqu'à
# l'écriture du marqueur — deux invocations (automatisation toutes les
# 2 min, lancement manuel, ou les deux veilleurs dans la même seconde)
# ne peuvent pas passer les gardes en parallèle. --dry-run prend aussi
# le verrou commun : deux dry-runs simultanés, un seul annonce un
# lancement, l'autre SKIP (preuve du verrou commun, zéro effet).
# Le tour est revérifié juste avant le lancement (la vérification NAS peut
# durer : entre-temps une autre équipe a pu prendre la console).
# TOCTOU résiduel : entre la dernière vérification et la prise du flock par
# le script de campagne, une autre équipe peut encore prendre la console ;
# la campagne refuse alors proprement (garde de tour + flock -n) AVANT tout
# contact console — le marqueur est déjà écrit, aucune relance.
#
# Usage : xbox-slot-once.sh [--dry-run] [--force]
#   --dry-run : affiche la décision, ne lance rien, n'écrit aucun marqueur.
#   --force   : ignore le marqueur (usage manuel seulement, jamais en auto).
set -u
export LC_ALL=C

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="/root/Dev/ps3"
XP="$ROOT/xbox-proof"
LOG="$XP/logs/slot-once.log"
MARK="$XP/logs/.slot-once-$(date +%Y%m%d).done"
# Verrou COMMUN avec xbox-slot-watcher.sh (SLOT-QUEUE-WIRING.md) : même
# fichier, même flock -n, pris avant tout contrôle par les deux veilleurs.
# L'ancien .slot-once.lock n'est plus utilisé (conservé pour traçabilité).
LOCKFILE="${SLOT_LAUNCH_LOCK:-$XP/logs/.slot-launch.lock}"
PROD_FAIR_MD5="ff4e9d51c90b794c724d4def5c556d0e"
PROD_CAMP_MD5="2dd40e934520b6afee72c52791e5a0cf"
FAIR_SCRIPT="$ROOT/moteur/ps3base2/scripts/xbox-fair-ab-session.sh"
CAMPAIGN="$ROOT/moteur/ps3base2/scripts/xbox-pixel-campaign.sh"
CAND_ID="frustumcull-guards-0723"
CAND_MD5="74341685dc4152106e337a3716bcb62d"
CAND_SIZE="63597056"
DRY=0
FORCE=0
for a in "$@"; do
  case "$a" in
    --dry-run) DRY=1 ;;
    --force) FORCE=1 ;;
    *) echo "argument inconnu: $a" >&2; exit 2 ;;
  esac
done

log() { printf '%s %s\n' "$(date -Is)" "$*" | tee -a "$LOG" >/dev/null; printf '%s\n' "$*"; }

say_skip() { log "SKIP $*"; exit 0; }

mkdir -p -- "$(dirname -- "$LOG")" 2>/dev/null || exit 1

# Sérialisation : un seul passage à la fois (tous veilleurs confondus),
# verrou commun gardé jusqu'au marqueur. Inclut --dry-run : un second
# passage simultané SKIP proprement au lieu d'annoncer un doublon.
exec 200>>"$LOCKFILE"
if ! flock -n 200; then
  say_skip "verrou commun tenu — autre veilleur (slot-once ou slot-watcher) en cours (file $LOCKFILE)"
fi

[ "$FORCE" = 1 ] && [ "$DRY" = 0 ] && log "ATTENTION --force : marqueur ignoré (usage manuel)"

if [ "$DRY" = 0 ] && [ "$FORCE" = 0 ] && [ -e "$MARK" ]; then
  say_skip "déjà tenté aujourd'hui ($MARK) — pas de retry"
fi

# Contrôles instantanés (session en cours + tour libre) : rejoués avant le
# lancement, après la vérification NAS qui peut prendre du temps.
# Le pgrep exclut notre propre pid et toute ligne se référant à slot-once
# (auto-match de la ligne de commande de l'automatisation / du pipeline).
check_free() {
  local running guard_out
  running=$(pgrep -af 'xbox-pixel-campaign\.sh|xbox-fair-ab-session\.sh|xbox-session-detached\.sh|xbox-queue-runner\.sh' 2>/dev/null \
    | grep -v "^$$[[:space:]]" | grep -v 'xbox-slot-once' | grep -v 'xbox-slot-watcher' || true)
  if [ -n "$running" ]; then
    say_skip "une session GTA tourne déjà ($(printf '%s' "$running" | head -n 1))"
  fi
  guard_out=$(TURN_LOCK_FILE=/root/Dev/ps3/console.lock TURN_EVENTS_FILE=/root/Dev/ps3/console-events.log TURN_NOW_EPOCH= \
    timeout 10 bash -c "cd '$XP/scripts' && source ./xbox-turn-guard.sh && turn_guard_check gta --dry-run" 2>&1) \
    || say_skip "tour: $(printf '%s' "$guard_out" | tail -n 1) (refus, garde illisible ou timeout 10 s)"
  log "tour: $(printf '%s' "$guard_out" | tail -n 1)"
}

# 1. scripts de prod intacts
for pair in "$FAIR_SCRIPT:$PROD_FAIR_MD5" "$CAMPAIGN:$PROD_CAMP_MD5"; do
  f="${pair%:*}"; want="${pair##*:}"
  if [ ! -r "$f" ]; then say_skip "script de session illisible: $f"; fi
  got=$(md5sum "$f" | cut -d' ' -f1)
  if [ "$got" != "$want" ]; then say_skip "md5 $(basename "$f")=$got != $want (re-pin ou script édité)"; fi
done

# 2+3. aucune session en cours, garde de tour libre
check_free

# 4. candidate ARMABLE sur le NAS (bornée : un NAS lent ne bloque pas la boucle)
if ! timeout 180 python3 "$ROOT/moteur/ps3base2/scripts/xbox-nas-verify.py" "$CAND_ID" >>"$LOG" 2>&1; then
  say_skip "candidate $CAND_ID non ARMABLE (voir $LOG)"
fi

if [ "$DRY" = 1 ]; then
  if [ "$FORCE" = 0 ] && [ -e "$MARK" ]; then
    log "DRY-RUN: marqueur déjà présent ($MARK) — un run réel sauterait"
  fi
  log "DRY-RUN: lancerait $CAND_ID (md5=$CAND_MD5 size=$CAND_SIZE) en manche ON seule"
  exit 0
fi

# Revérification juste avant le lancement : la vérification NAS a pu durer,
# une autre équipe a pu prendre la console entre-temps.
check_free

# Marqueur AVANT le lancement (atomique via noclobber hors --force) : tout
# échec ensuite laisse le marqueur — aucune relance automatique aujourd'hui.
if [ "$FORCE" = 0 ]; then
  if ! ( set -C; : > "$MARK" ) 2>/dev/null; then
    say_skip "marqueur apparu entre-temps ($MARK) — pas de relance"
  fi
else
  : > "$MARK"
fi
# Le verrou COMMUN reste pris jusqu'au retour du lanceur : entre la
# libération et le spawn, l'autre veilleur pourrait passer ses gardes
# (session pas encore visible en pgrep/pidfile, console pas encore
# verrouillée) et lancer une seconde session. Le détaché revérifie
# tour + flock console à son démarrage ; le verrou n'est relâché qu'à
# l'écrit (fin de script), donc aucun entrelacement possible.
# (SLOT_LAUNCH_LOCK overridable pour les tests factices.)

# 5. lancement DÉTACHÉ, une manche ON seule, pas de retry
log "=== lancement $CAND_ID (ON seule) ==="
cd "$XP" || { log "cd $XP impossible — abandon (marqueur déjà écrit)"; exit 1; }
CAND_MD5="$CAND_MD5" CAND_SIZE="$CAND_SIZE" EXPECT_ID="$CAND_ID" \
  BUDGET=600 NAV_SECONDS=60 \
  timeout 120 ./scripts/xbox-session-detached.sh --owner gta --tag "$CAND_ID" \
  "$CAMPAIGN" --levier frustumcull --mode presence --only on \
  --count 200 --interval 0.2 \
  "smb:_candidates/gta/${CAND_ID}.dll" "$CAND_ID" >>"$LOG" 2>&1
rc=$?
log "=== session detached rc=$rc (aucune relance automatique) ==="
exit 0
