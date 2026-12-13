#!/usr/bin/env bash
# xbox-session-detached.sh — lance un script de session Xbox DÉTACHÉ.
# Incident du 13/12 04:08 : session ABBA (16 min) lancée au premier plan,
# tuée par le daemon de l'outil qui gérait le shell, juste avant la manche
# A2. Règle superviseur : toute session >10 min part détachée.
#
# Le script de session tourne sous `setsid nohup` : nouvelle session,
# plus de terminal de contrôle — la mort du shell parent (daemon de
# l'outil inclus) ne l'atteint pas. Le lanceur rend la main dès le
# démarrage confirmé, sans attendre la fin.
#
# Usage :
#   xbox-session-detached.sh [--owner lego|gta|none] [--tag NOM]
#                            [--logdir DIR] <script> [args du script...]
#   --owner   équipe pour la garde de tour (défaut : $XBOX_DETACHED_OWNER
#             sinon gta ; `none` = garde explicitement sautée, journalisé)
#   --tag     préfixe des fichiers de suivi (défaut : dérivé du nom du
#             script, xbox-<tag>-session.sh -> <tag>)
#   --logdir  défaut $XBOX_LOGDIR sinon <racine du dépôt>/logs
#
# Fichiers (dans le logdir, horodatés HHMM du lancement) :
#   <tag>-<HHMM>.log   stdout+stderr de la session, ouvert en >> toujours
#   <tag>-<HHMM>.pid   pid du leader de session (écrit par l'intérieur)
#   <tag>-<HHMM>.exit  code de sortie final (écrit par la trap EXIT interne)
#   <tag>-<HHMM>.meta  pid=/log=/script=/script_md5=/owner=/started=
# Suivi : scripts/xbox-session-follow.sh <pid|log>.
# Arrêt : kill -TERM -<pid> (groupe de la session, restauration comprise).
#
# Gardes intégrées (aucune ne remplace celles du script de session) :
#   - tour : turn_guard_check AVANT tout lancement (refus = exit 2, rien
#     n'est lancé) ; la session revérifie ensuite elle-même ;
#   - append-only : le .log n'est jamais tronqué (>> partout), le wrapper
#     n'écrit jamais dans console.lock ;
#   - restauration : inchangée, dans le script de session (trap) — le
#     wrapper détaché ne la court-circuite pas, il la survit ;
#   - script intact : le wrapper ne modifie jamais le script de session
#     (md5 relevé au lancement dans le .meta ; la copie immutable de
#     xbox-immutable.sh protège pendant le run).
# Refus double lancement : même tag+HHMM avec pid vivant -> exit 2.
# Codes : 0 lancé, 2 usage/refus (tour, doublon), 3 démarrage détaché KO.
# Voir docs/perf/DETACHED-SESSIONS.md.

# --- mode intérieur : ce processus EST le leader de la session détachée ---
if [ "${XBOX_DETACHED_INNER:-0}" = 1 ]; then
    printf '%s\n' "$$" > "${XBOX_DETACHED_PIDFILE:?pidfile absent}"
    printf '[%s] DETACHED pid=%s script=%s\n' "$(date -Iseconds)" "$$" \
        "${XBOX_DETACHED_SCRIPT:-?}" >> "${XBOX_DETACHED_LOG:?log absent}"
    trap 'printf "%s\n" "$?" > "${XBOX_DETACHED_EXITFILE:?exitfile absent}"' EXIT
    if [ -x "${XBOX_DETACHED_SCRIPT:-}" ]; then
        "${XBOX_DETACHED_SCRIPT}" "$@"
    else
        bash "${XBOX_DETACHED_SCRIPT}" "$@"
    fi
    exit $?
fi

set -uo pipefail
export LC_ALL=C

usage() {
    printf 'Usage : %s [--owner lego|gta|none] [--tag NOM] [--logdir DIR] <script> [args...]\n' "$0" >&2
}

OWNER="${XBOX_DETACHED_OWNER:-}"
TAG=""
LOGDIR="${XBOX_LOGDIR:-}"
while [ $# -gt 0 ]; do
    case "$1" in
        --owner)   [ $# -ge 2 ] || { usage; exit 2; }; OWNER="$2"; shift 2 ;;
        --owner=*) OWNER="${1#*=}"; shift ;;
        --tag)     [ $# -ge 2 ] || { usage; exit 2; }; TAG="$2"; shift 2 ;;
        --tag=*)   TAG="${1#*=}"; shift ;;
        --logdir)  [ $# -ge 2 ] || { usage; exit 2; }; LOGDIR="$2"; shift 2 ;;
        --logdir=*) LOGDIR="${1#*=}"; shift ;;
        -h|--help) usage; exit 0 ;;
        --) shift; break ;;
        -*) printf 'option inconnue : %s\n' "$1" >&2; usage; exit 2 ;;
        *) break ;;
    esac
done
[ $# -ge 1 ] || { usage; exit 2; }
SCRIPT="$1"; shift
[ -n "$OWNER" ] || OWNER=gta

# Chemin absolu du lanceur et du script de session (jamais modifié).
SELF="$(readlink -f -- "$0" 2>/dev/null || printf '%s' "$0")"
SELF_DIR="$(cd -- "$(dirname -- "$SELF")" && pwd)"
SCRIPT_DIR="$(cd -- "$(dirname -- "$SCRIPT")" 2>/dev/null && pwd)" \
    || { printf 'script illisible : %s\n' "$SCRIPT" >&2; exit 2; }
SCRIPT_ABS="$SCRIPT_DIR/$(basename -- "$SCRIPT")"
[ -r "$SCRIPT_ABS" ] || { printf 'script illisible : %s\n' "$SCRIPT_ABS" >&2; exit 2; }

# Tag par défaut dérivé du nom : xbox-fair-ab-session.sh -> fair-ab.
if [ -z "$TAG" ]; then
    TAG="$(basename -- "$SCRIPT_ABS" .sh)"
    TAG="${TAG#xbox-}"; TAG="${TAG%-session}"
    TAG="$(printf '%s' "$TAG" | tr -c 'A-Za-z0-9._-' '-')"
fi
[ -n "$LOGDIR" ] || LOGDIR="$SELF_DIR/../logs"
LOGDIR="$(cd -- "$(dirname -- "$LOGDIR")" 2>/dev/null && pwd)/$(basename -- "$LOGDIR")" \
    || LOGDIR="$SELF_DIR/../logs"

HHMM="$(date +%H%M)"
BASE="$TAG-$HHMM"
LOG="$LOGDIR/$BASE.log"
PIDFILE="$LOGDIR/$BASE.pid"
EXITFILE="$LOGDIR/$BASE.exit"
META="$LOGDIR/$BASE.meta"

# Doublon : même tag+HHMM déjà en vie -> refus (ne pas écraser son pidfile).
if [ -r "$PIDFILE" ]; then
    _old="$(head -n 1 -- "$PIDFILE" 2>/dev/null || true)"
    case "$_old" in ''|*[!0-9]*) _old="" ;; esac
    if [ -n "$_old" ] && kill -0 "$_old" 2>/dev/null; then
        printf 'REFUS lancement : %s déjà en cours (pid=%s, tag=%s) — suivi : %s %s\n' \
            "$BASE" "$_old" "$TAG" "$SELF_DIR/xbox-session-follow.sh" "$_old" >&2
        exit 2
    fi
fi

# Garde de tour AVANT tout lancement détaché (refus définitif exit 2 via
# la garde ; rien n'est lancé, aucun log créé). Cherchée d'abord à côté du
# script de session, sinon à côté de ce lanceur.
if [ "$OWNER" != none ]; then
    GUARD=""
    for _cand in "$SCRIPT_DIR/xbox-turn-guard.sh" "$SELF_DIR/xbox-turn-guard.sh"; do
        if [ -r "$_cand" ]; then GUARD="$_cand"; break; fi
    done
    if [ -n "$GUARD" ]; then
        # shellcheck disable=SC1090
        . "$GUARD"
        turn_guard_check "$OWNER"
    else
        printf 'AVERTISSEMENT garde de tour introuvable (owner=%s) : garde non appliquée par le lanceur (la session revérifie si elle la source)\n' \
            "$OWNER" >&2
    fi
else
    printf 'AVERTISSEMENT --owner none : garde de tour non appliquée par le lanceur\n' >&2
fi

mkdir -p -- "$LOGDIR" || { printf 'logdir inculable : %s\n' "$LOGDIR" >&2; exit 3; }
SCRIPT_MD5="$(md5sum -- "$SCRIPT_ABS" 2>/dev/null | cut -d' ' -f1)"

# Append-only : création du log en >> (jamais de troncature).
: >> "$LOG" || { printf 'log inculable : %s\n' "$LOG" >&2; exit 3; }

export XBOX_DETACHED_INNER=1
export XBOX_DETACHED_PIDFILE="$PIDFILE"
export XBOX_DETACHED_EXITFILE="$EXITFILE"
export XBOX_DETACHED_LOG="$LOG"
export XBOX_DETACHED_SCRIPT="$SCRIPT_ABS"

# setsid : nouvelle session, plus de controlling tty -> survit à la mort
# du shell parent. nohup : SIGHUP ignoré en plus. stdin fermé (/dev/null).
setsid nohup bash "$SELF" "$@" >>"$LOG" 2>&1 </dev/null &

# Attente bornée du pidfile écrit par l'intérieur (cas normal : immédiat).
_i=0
while [ ! -s "$PIDFILE" ] && [ "$_i" -lt 50 ]; do sleep 0.1; _i=$((_i + 1)); done
PID="$(head -n 1 -- "$PIDFILE" 2>/dev/null || true)"
case "$PID" in ''|*[!0-9]*)
    printf 'échec démarrage détaché : pidfile absent/vide — voir %s\n' "$LOG" >&2
    exit 3 ;;
esac

{
    printf 'pid=%s\n' "$PID"
    printf 'log=%s\n' "$LOG"
    printf 'pidfile=%s\n' "$PIDFILE"
    printf 'exitfile=%s\n' "$EXITFILE"
    printf 'tag=%s\n' "$TAG"
    printf 'script=%s\n' "$SCRIPT_ABS"
    printf 'script_md5=%s\n' "${SCRIPT_MD5:-inconnu}"
    printf 'owner=%s\n' "$OWNER"
    printf 'started=%s\n' "$(date -Iseconds)"
} > "$META"

printf 'DETACHED tag=%s pid=%s\n' "$TAG" "$PID"
printf 'log: %s\n' "$LOG"
printf 'pidfile: %s\n' "$PIDFILE"
printf 'meta: %s\n' "$META"
printf 'session: %s\n' "$SCRIPT_ABS"
printf 'follow: %s %s\n' "$SELF_DIR/xbox-session-follow.sh" "$PID"
exit 0
