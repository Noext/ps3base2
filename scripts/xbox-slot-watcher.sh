#!/usr/bin/env bash
# xbox-slot-watcher.sh — veilleur de créneau console Xbox (OUTILLAGE).
# Toutes les 120 s : garde de tour `turn_guard_check gta --dry-run` ;
# si console libre >=300 s depuis le dernier `free` ET aucune session
# GTA en cours (flock console.lock libre + aucun pidfile vivant), lance
# la prochaine entrée de docs/perf/SLOT-QUEUE.txt (une ligne = une
# commande complète, lancée détachée via setsid nohup bash -c).
# LEGO tient la console par cycles ~30 min : ce veilleur saisit un
# créneau déjà libre sans attente humaine. Il ne remplace PAS le
# superviseur : autorisation « feu vert » préalable toujours requise,
# file vérifiée à la main avant armement.
#
# Garde-fous (fail-closed, journal append-only logs/slot-watcher.log) :
#   - VERROU COMMUN .slot-launch.lock (déf. SLOT_LAUNCH_LOCK) partagé
#     avec xbox-slot-once.sh : pris en flock -n avant TOUT contrôle
#     (y compris --dry-run) et gardé jusqu'à consommation+spawn (tour
#     non-dry) / fin de course (dry). Les deux veilleurs dans la même
#     seconde : un seul passe, l'autre REFUS (journalisé) ou SKIP (once).
#   - tour refusé (<300 s après free, console non rendue, garde absente)
#     -> refus journalisé, entrée NON consommée ;
#   - session en cours (flock tenu ou pidfile vivant) -> refus idem ;
#   - md5 du script de prod != attendu -> refus idem ;
#   - DLL de l'entrée non ARMABLE (xbox-nas-verify, exit !=0) ou aucune
#     DLL identifiable -> entrée SAUTÉE (consommée, motif journalisé),
#     entrée suivante évaluée dans le même tour ;
#   - UNE seule tentative par `free` : l'entrée est consommée AVANT le
#     lancement, l'identité du free est mémorisée (état persistant) —
#     aucun retry, même après échec du lanceur ;
#   - file vide -> arrêt propre (exit 0), journalisé.
#
# Usage : xbox-slot-watcher.sh [--once] [--dry-run] [--queue FILE]
#                               [--interval SEC] [--max-rounds N]
#   --once        un seul tour puis sortie (0 lancé/file vide, 2 refus)
#   --dry-run     verdict seul : ne lance jamais, ne consomme jamais,
#                 jamais de verify NAS, zéro écriture (stdout seul)
#   --max-rounds  borne les tours en boucle (0 = sans borne)
# Env (tests surtout) : SLOTW_QUEUE, SLOTW_LOG, SLOTW_STATE,
#   SLOTW_LOCKFILE (déf. /root/Dev/ps3/console.lock),
#   SLOT_LAUNCH_LOCK (déf. xbox-proof/logs/.slot-launch.lock, VERROU
#   COMMUN avec xbox-slot-once.sh),
#   SLOTW_PROD_SCRIPT (déf. xbox-proof/scripts/xbox-fair-ab-session.sh),
#   SLOTW_PROD_MD5 (déf. ff4e9d51c90b794c724d4def5c556d0e),
#   SLOTW_TURN_GUARD, SLOTW_NAS_VERIFY, SLOTW_PID_DIRS (":"),
#   SLOTW_INTERVAL, SLOTW_VERIFY_TIMEOUT (déf. 600), SLOTW_LAUNCH_LOG.
# Codes : 0 lancé/file vide/max-rounds/dry-ok ; 2 refus (--once, dont
#   verrou commun tenu) ou usage ; 3 IO fatal (journal, file).
# Copie durable : ps3base2/scripts/ + xbox-proof/scripts/ (même fichier).
set -uo pipefail
export LC_ALL=C

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
REPO_DIR=$(cd "$SCRIPT_DIR/.." && pwd)
QUEUE="${SLOTW_QUEUE:-$REPO_DIR/docs/perf/SLOT-QUEUE.txt}"
LOGFILE="${SLOTW_LOG:-$REPO_DIR/logs/slot-watcher.log}"
LAUNCHLOG="${SLOTW_LAUNCH_LOG:-$REPO_DIR/logs/slot-watcher-launch.log}"
STATE="${SLOTW_STATE:-$REPO_DIR/logs/slot-watcher.state}"
# Verrou COMMUN avec xbox-slot-once.sh (SLOT-QUEUE-WIRING.md) : même
# fichier, même flock -n, pris avant tout contrôle par les deux
# veilleurs. L'ancien slot-watcher.lock (auto-sérialisation interne)
# est remplacé : le verrou commun fait les deux (déf. SLOT_LAUNCH_LOCK).
LLOCK="${SLOT_LAUNCH_LOCK:-/root/Dev/ps3/xbox-proof/logs/.slot-launch.lock}"
LOCKFILE="${SLOTW_LOCKFILE:-/root/Dev/ps3/console.lock}"
PROD_SCRIPT="${SLOTW_PROD_SCRIPT:-/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh}"
PROD_MD5="${SLOTW_PROD_MD5:-ff4e9d51c90b794c724d4def5c556d0e}"
PID_DIRS="${SLOTW_PID_DIRS:-/root/Dev/ps3/xbox-proof/logs:$REPO_DIR/logs}"
INTERVAL="${SLOTW_INTERVAL:-120}"
VERIFY_TIMEOUT="${SLOTW_VERIFY_TIMEOUT:-600}"
ONCE=0; DRY_RUN=0; MAX_ROUNDS=0

usage() {
    awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0" >&2
}
while [ $# -gt 0 ]; do
    case "$1" in
        --once) ONCE=1 ;;
        --dry-run) DRY_RUN=1 ;;
        --queue) QUEUE="${2:?--queue attend un fichier}"; shift ;;
        --queue=*) QUEUE="${1#--queue=}" ;;
        --interval) INTERVAL="${2:?--interval attend des secondes}"; shift ;;
        --interval=*) INTERVAL="${1#--interval=}" ;;
        --max-rounds) MAX_ROUNDS="${2:?--max-rounds attend un entier >= 0}"; shift ;;
        --max-rounds=*) MAX_ROUNDS="${1#--max-rounds=}" ;;
        -h|--help) usage; exit 0 ;;
        *) printf 'option inconnue : %s\n' "$1" >&2; usage; exit 2 ;;
    esac
    shift
done
case "$INTERVAL" in ''|*[!0-9]*|0) echo "INTERVAL invalide: '$INTERVAL' (entier > 0)" >&2; exit 2 ;; esac
case "$MAX_ROUNDS" in ''|*[!0-9]*) echo "--max-rounds invalide: '$MAX_ROUNDS'" >&2; exit 2 ;; esac
case "$VERIFY_TIMEOUT" in ''|*[!0-9]*|0) echo "VERIFY_TIMEOUT invalide: '$VERIFY_TIMEOUT'" >&2; exit 2 ;; esac
[ "$DRY_RUN" = 1 ] && ONCE=1

pick_tool() { # $1=env choisi $2=nom -> chemin (même dossier, ps3base2, xbox-proof)
    local chosen="$1" name="$2" cand
    if [ -n "$chosen" ]; then printf '%s' "$chosen"; return 0; fi
    for cand in "$SCRIPT_DIR/$name" \
                "/root/Dev/ps3/moteur/ps3base2/scripts/$name" \
                "/root/Dev/ps3/xbox-proof/scripts/$name"; do
        [ -r "$cand" ] && { printf '%s' "$cand"; return 0; }
    done
    printf ''
}
TURN_GUARD=$(pick_tool "${SLOTW_TURN_GUARD:-}" xbox-turn-guard.sh)
NAS_VERIFY=$(pick_tool "${SLOTW_NAS_VERIFY:-}" xbox-nas-verify.py)
export TURN_LOCK_FILE="$LOCKFILE"

log() { # $* -> stdout + journal append-only (stdout seul en --dry-run)
    if [ "$DRY_RUN" = 1 ]; then
        printf '[%s] %s\n' "$(date -Iseconds)" "$*"
    else
        printf '[%s] %s\n' "$(date -Iseconds)" "$*" | tee -a "$LOGFILE" || true
    fi
}
stop_watcher() { # $1=signal
    log "arrêt signal=$1 (session lancée éventuelle NON tuée : détachée setsid, suivi via son pidfile)"
    exit $((128 + $1))
}
trap 'stop_watcher 2' INT
trap 'stop_watcher 15' TERM
trap 'stop_watcher 1' HUP
nap() { sleep "$INTERVAL" & wait $! 2>/dev/null || true; }

trim() { local s="$1"; s="${s#"${s%%[![:space:]]*}"}"; s="${s%"${s##*[![:space:]]}"}"; printf '%s' "$s"; }
peek_first() { # -> 1ère ligne non vide/non commentée ; rc 1 si file vide
    local line t
    [ -r "$QUEUE" ] || return 1
    while IFS= read -r line || [ -n "$line" ]; do
        t=$(trim "$line")
        case "$t" in ''|'#'*) continue ;; esac
        printf '%s' "$line"; return 0
    done < "$QUEUE"
    return 1
}
consume_first() { # retire la 1ère entrée (consomme AVANT lancement)
    local tmp line t removed=0
    tmp="$(dirname "$QUEUE")/.slot-queue.tmp.$$"
    : > "$tmp" || return 1
    while IFS= read -r line || [ -n "$line" ]; do
        t=$(trim "$line")
        if [ "$removed" = 0 ]; then
            case "$t" in
                ''|'#'*) printf '%s\n' "$line" >> "$tmp" ;;
                *) removed=1 ;;
            esac
        else
            printf '%s\n' "$line" >> "$tmp"
        fi
    done < "$QUEUE"
    [ "$removed" = 1 ] || { rm -f "$tmp"; return 1; }
    cat "$tmp" > "$QUEUE" && rm -f "$tmp"
}
last_content_line() { # $1=fichier -> dernière ligne non vide/non commentée
    local line last=''
    [ -r "$1" ] || { printf ''; return 0; }
    while IFS= read -r line || [ -n "$line" ]; do
        case "$(trim "$line")" in ''|'#'*) continue ;; esac
        last="$line"
    done < "$1"
    printf '%s' "$last"
}
extract_ids() { # $1=commande -> build-ids des *.dll cités (un par ligne)
    printf '%s' "$1" | grep -oE '[A-Za-z0-9][A-Za-z0-9._-]*\.dll' \
        | sed 's/\.dll$//' | sort -u || true
}
SESSION_REASON=""
session_running() { # -> 0 si session en cours (SESSION_REASON posé), 1 sinon
    local d f pid base
    if [ ! -f "$LOCKFILE" ]; then
        SESSION_REASON="console.lock absent ($LOCKFILE) — fail-closed"; return 0
    fi
    if ! flock -n "$LOCKFILE" true >/dev/null 2>&1; then
        SESSION_REASON="flock $LOCKFILE tenu (session GTA en cours ailleurs)"; return 0
    fi
    # L'autre veilleur (once) a déjà spawned une session invisible ici
    # (sa marque le prouve) : le verrou commun ne suffit pas après coup,
    # ce marqueur disjoint ferme la fenêtre « spawn non encore visible ».
    if [ -n "${SLOT_ONCE_MARK:-}" ] && [ -e "$SLOT_ONCE_MARK" ]; then
        SESSION_REASON="marqueur slot-once present ($SLOT_ONCE_MARK) — session deja lancee par l autre veilleur"; return 0
    fi
    while IFS= read -r d; do
        [ -n "$d" ] && [ -d "$d" ] || continue
        for f in "$d"/*.pid; do
            [ -e "$f" ] || continue
            base=$(basename -- "$f")
            [ "$base" = "slot-watcher-last.pid" ] && continue
            pid=$(head -n 1 -- "$f" 2>/dev/null || true)
            case "$pid" in ''|*[!0-9]*) continue ;; esac
            if kill -0 "$pid" 2>/dev/null; then
                SESSION_REASON="pidfile vivant $f pid=$pid"; return 0
            fi
        done
    done < <(printf '%s\n' "$PID_DIRS" | tr ':' '\n')
    return 1
}
verify_id() { # $1=build-id -> rc du verify (0 = ARMABLE) ; VERIFY_OUT posé
    local out rc
    if [ -x "$NAS_VERIFY" ]; then
        out=$(timeout "$VERIFY_TIMEOUT" "$NAS_VERIFY" "$1" 2>&1); rc=$?
    else
        out=$(timeout "$VERIFY_TIMEOUT" python3 "$NAS_VERIFY" "$1" 2>&1); rc=$?
    fi
    VERIFY_OUT=$out
    return "$rc"
}

HAS_GUARD=0
if [ -n "$TURN_GUARD" ] && [ -r "$TURN_GUARD" ]; then
    if . "$TURN_GUARD" 2>/dev/null && declare -F turn_guard_check >/dev/null 2>&1; then
        HAS_GUARD=1
    fi
fi
ATTEMPTED_FREE=""
[ -r "$STATE" ] && ATTEMPTED_FREE=$(head -n 1 -- "$STATE" 2>/dev/null || true)

ROUND_RC=2; ROUND_EMPTY=0
do_round() { # un tour complet ; pose ROUND_RC / ROUND_EMPTY
    local entry ids id bad vrc tour_out tour_rc free_line got_md5
    ROUND_RC=2; ROUND_EMPTY=0
    entry=$(peek_first) || { ROUND_EMPTY=1; ROUND_RC=0; return 0; }

    # md5 du script de prod (fail-closed, entrée non consommée).
    if [ ! -r "$PROD_SCRIPT" ]; then
        log "tour REFUS md5-prod: script illisible $PROD_SCRIPT — entrée non consommée: $entry"
        return 0
    fi
    got_md5=$(md5sum -- "$PROD_SCRIPT" 2>/dev/null | cut -d' ' -f1)
    if [ "$got_md5" != "$PROD_MD5" ]; then
        log "tour REFUS md5-prod: lu=${got_md5:-?} attendu=$PROD_MD5 ($PROD_SCRIPT) — entrée non consommée: $entry"
        return 0
    fi

    # Tour : garde en --dry-run (jamais la forme qui exit le script).
    if [ "$HAS_GUARD" != 1 ]; then
        log "tour REFUS garde de tour introuvable ($TURN_GUARD) — fail-closed, entrée non consommée: $entry"
        return 0
    fi
    tour_out=$(turn_guard_check gta --dry-run 2>&1); tour_rc=$?
    if [ "$tour_rc" != 0 ]; then
        log "tour REFUS tour: $tour_out — entrée non consommée: $entry"
        return 0
    fi

    # Une seule tentative par free (identité = dernière ligne du journal).
    free_line=$(last_content_line "$LOCKFILE")
    if [ -n "$free_line" ] && [ "$free_line" = "$ATTEMPTED_FREE" ]; then
        log "tour REFUS créneau déjà tenté (free inchangé, aucune relance): $free_line — entrée non consommée: $entry"
        return 0
    fi

    # Aucune session GTA en cours (flock + pidfiles).
    if session_running; then
        log "tour REFUS session-en-cours: $SESSION_REASON — entrée non consommée: $entry"
        return 0
    fi
    log "tour OK: $tour_out ; flock libre ; aucun pidfile vivant ; md5-prod OK ($got_md5)"

    ids=$(extract_ids "$entry")
    if [ "$DRY_RUN" = 1 ]; then
        log "DRY-RUN lancerait (ARMABLE non vérifié en dry-run) dlls=[$(printf '%s' "$ids" | tr '\n' ' ')] cmd: $entry"
        ROUND_RC=0; return 0
    fi

    # Sauts fail-closed puis lancement unique de la 1ère entrée armable.
    while :; do
        entry=$(peek_first) || { ROUND_EMPTY=1; ROUND_RC=0; return 0; }
        ids=$(extract_ids "$entry")
        if [ -z "$ids" ]; then
            consume_first || { log "ALARME consommation impossible (entrée sans DLL) — tour avorté, aucune relance: $entry"; return 0; }
            log "SAUTÉE fail-closed motif=aucune-DLL-identifiable cmd: $entry"
            continue
        fi
        bad=""
        for id in $ids; do
            verify_id "$id"; vrc=$?
            if [ "$vrc" != 0 ]; then bad="$id (verify rc=$vrc)"; break; fi
        done
        if [ -n "$bad" ]; then
            consume_first || { log "ALARME consommation impossible (entrée non armable) — tour avorté, aucune relance: $entry"; return 0; }
            log "SAUTÉE non-ARMABLE dll=$bad motif=verify-NAS-refus cmd: $entry"
            continue
        fi
        consume_first || { log "ALARME consommation impossible avant lancement — rien lancé, aucune relance: $entry"; return 0; }
        ATTEMPTED_FREE="$free_line"
        [ -n "$free_line" ] && printf '%s\n' "$free_line" > "$STATE" 2>/dev/null || true
        setsid nohup bash -c "$entry" >>"$LAUNCHLOG" 2>&1 </dev/null &
        local lpid=$!
        printf '%s\n' "$lpid" > "$(dirname "$LAUNCHLOG")/slot-watcher-last.pid" 2>/dev/null || true
        log "LANCEMENT pid=$lpid cmd: $entry"
        ROUND_RC=0; return 0
    done
}

# ---- démarrage -------------------------------------------------------------------
# Verrou COMMUN (fd 8) pris AVANT tout contrôle, y compris en --dry-run :
# deux veilleurs dans la même seconde -> un seul passe, l'autre REFUS
# (rc 2, journalisé si non-dry). Gardé jusqu'à consommation+spawn ou
# fin de course dry. Une attente « session » : il ne remplace pas
# xbox-slot-once.sh, il partage sa sérialisation (SLOT-QUEUE-WIRING.md).
mkdir -p -- "$(dirname "$LLOCK")" 2>/dev/null || { echo "REFUS: dossier du verrou commun incréable ($(dirname "$LLOCK"))" >&2; exit 3; }
exec 8>>"$LLOCK" || { echo "REFUS: impossible d'ouvrir $LLOCK" >&2; exit 3; }
if ! flock -n 8; then
    if [ "$DRY_RUN" = 1 ]; then
        printf '[%s] DRY-RUN REFUS verrou-commun tenu (%s) — un autre veilleur tient la file\n' "$(date -Iseconds)" "$LLOCK"
    else
        printf '[%s] REFUS verrou-commun tenu (%s) — un autre veilleur tient la file\n' "$(date -Iseconds)" "$LLOCK" >> "$LOGFILE" 2>/dev/null || true
        printf '[%s] REFUS verrou-commun tenu (%s)\n' "$(date -Iseconds)" "$LLOCK"
    fi
    exit 2
fi
if [ "$DRY_RUN" != 1 ]; then
    mkdir -p -- "$(dirname "$LOGFILE")" "$(dirname "$LAUNCHLOG")" "$(dirname "$STATE")" \
        || { echo "REFUS: dossiers de journalisation incréables" >&2; exit 3; }
    [ -r "$QUEUE" ] || { echo "REFUS: file illisible: $QUEUE" >&2; exit 3; }
    : >> "$LOGFILE" 2>/dev/null || { echo "REFUS: journal inculable: $LOGFILE" >&2; exit 3; }
fi
log "START watcher pid=$$ queue=$QUEUE log=$LAUNCHLOG interval=${INTERVAL}s once=$ONCE dry=$DRY_RUN max-rounds=$MAX_ROUNDS"
log "outils: garde=${TURN_GUARD:-INTROUVABLE} verify=${NAS_VERIFY:-INTROUVABLE} prod=$PROD_SCRIPT md5-attendu=$PROD_MD5 pid-dirs=$PID_DIRS lock=$LOCKFILE verrou-commun=$LLOCK (fd8 tenu)"

ROUNDS=0
while :; do
    ROUNDS=$((ROUNDS + 1))
    do_round
    if [ "$ROUND_EMPTY" = 1 ]; then
        log "file vide ($QUEUE) — arrêt propre après $ROUNDS tour(s)"
        exit 0
    fi
    [ "$ONCE" = 1 ] && exit "$ROUND_RC"
    if [ "$MAX_ROUNDS" -gt 0 ] && [ "$ROUNDS" -ge "$MAX_ROUNDS" ]; then
        log "max-rounds=$MAX_ROUNDS atteint — arrêt (file toujours armée)"
        exit 0
    fi
    nap
done
