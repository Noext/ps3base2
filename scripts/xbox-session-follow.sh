#!/usr/bin/env bash
# xbox-session-follow.sh — suivi court d'une session détachée.
# Lectures bornées uniquement : aucune boucle, aucun sleep long, aucun
# `tail -f` — le lanceur rend la main et le suivi ne bloque jamais.
# Usage :
#   xbox-session-follow.sh <pid|log|pidfile|meta>
#   xbox-session-follow.sh --lines N <pid|log>
#   xbox-session-follow.sh --help
# Env : XBOX_LOGDIR (défaut <racine>/logs), XBOX_FOLLOW_LINES (défaut 20).
# Affiche : état (running|exit N|inconnu), le .meta s'il existe, puis les
# N dernières lignes du log. Sortie 0 si running, code de la session sinon
# (3 si introuvable). Voir docs/perf/DETACHED-SESSIONS.md.

set -uo pipefail
export LC_ALL=C
trap '' PIPE

usage() {
    printf 'Usage : %s [--lines N] <pid|log|pidfile|meta>\n' "$0" >&2
}

LINES="${XBOX_FOLLOW_LINES:-20}"
while [ $# -gt 0 ]; do
    case "$1" in
        --lines)   [ $# -ge 2 ] || { usage; exit 2; }; LINES="$2"; shift 2 ;;
        --lines=*) LINES="${1#*=}"; shift ;;
        -h|--help) usage; exit 0 ;;
        *) break ;;
    esac
done
case "$LINES" in ''|*[!0-9]*) LINES=20 ;; esac
[ $# -eq 1 ] || { usage; exit 2; }
ARG="$1"

SELF="$(readlink -f -- "$0" 2>/dev/null || printf '%s' "$0")"
SELF_DIR="$(cd -- "$(dirname -- "$SELF")" && pwd)"
LOGDIR="${XBOX_LOGDIR:-$SELF_DIR/../logs}"

PID=""; LOG=""; PIDFILE=""; META=""; EXITFILE=""
if [ -f "$ARG" ]; then
    case "$ARG" in
        *.pid)  PIDFILE="$ARG"; LOG="${ARG%.pid}.log"; EXITFILE="${ARG%.pid}.exit"
                META="${ARG%.pid}.meta" ;;
        *.exit) EXITFILE="$ARG"; LOG="${ARG%.exit}.log"; PIDFILE="${ARG%.exit}.pid"
                META="${ARG%.exit}.meta" ;;
        *.meta) META="$ARG"; LOG="${ARG%.meta}.log"; PIDFILE="${ARG%.meta}.pid"
                EXITFILE="${ARG%.meta}.exit" ;;
        *)      LOG="$ARG" ;;
    esac
    # Résolu depuis le log : pidfile/meta/exit voisins s'ils existent.
    for _suf in pid exit meta; do
        _v="${LOG%.log}.$_suf"
        [ -r "$_v" ] || continue
        case "$_suf" in
            pid)  [ -z "$PIDFILE" ] && PIDFILE="$_v" ;;
            exit) [ -z "$EXITFILE" ] && EXITFILE="$_v" ;;
            meta) [ -z "$META" ] && META="$_v" ;;
        esac
    done
else
    case "$ARG" in
        ''|*[!0-9]*)
            printf 'introuvable : %s (ni pid numérique ni fichier)\n' "$ARG" >&2; exit 3 ;;
        *)
            PID="$ARG"
            # Log/meta cherchés par pid dans le logdir (meta puis pidfiles).
            for _m in "$LOGDIR"/*.meta; do
                [ -r "$_m" ] || continue
                if grep -qx "pid=$PID" -- "$_m" 2>/dev/null; then
                    META="$_m"; LOG="${_m%.meta}.log"
                    PIDFILE="${_m%.meta}.pid"; EXITFILE="${_m%.meta}.exit"
                    break
                fi
            done
            if [ -z "$LOG" ] && [ -d "$LOGDIR" ]; then
                for _p in "$LOGDIR"/*.pid; do
                    [ -r "$_p" ] || continue
                    if [ "$(head -n 1 -- "$_p" 2>/dev/null)" = "$PID" ]; then
                        PIDFILE="$_p"; LOG="${_p%.pid}.log"
                        EXITFILE="${_p%.pid}.exit"; META="${_p%.pid}.meta"
                        break
                    fi
                done
            fi
            ;;
    esac
fi
[ -n "$PID" ] || PID="$(head -n 1 -- "$PIDFILE" 2>/dev/null || true)"
case "$PID" in ''|*[!0-9]*) PID="" ;; esac

STATE="inconnu"; RC=3
if [ -n "$PID" ] && kill -0 "$PID" 2>/dev/null; then
    STATE="running"; RC=0
elif [ -n "$EXITFILE" ] && [ -r "$EXITFILE" ]; then
    RC="$(head -n 1 -- "$EXITFILE" 2>/dev/null || true)"
    case "$RC" in ''|*[!0-9-]*) RC=3 ;; esac
    STATE="exit $RC"
elif [ -n "$PID" ]; then
    STATE="exit ? (pid terminé, code inconnu)"; RC=3
fi
[ -n "$LOG" ] || LOG="(log inconnu)"

printf 'etat: %s\n' "$STATE"
[ -n "$PID" ] && printf 'pid: %s\n' "$PID"
printf 'log: %s\n' "$LOG"
[ -n "$META" ] && [ -r "$META" ] && { printf -- '--- meta ---\n'; cat -- "$META"; }
if [ -f "$LOG" ]; then
    printf -- '--- %s dernières lignes (%s) ---\n' "$LINES" "$LOG"
    tail -n "$LINES" -- "$LOG"
else
    printf -- '--- log absent : %s ---\n' "$LOG"
fi
exit "$RC"
