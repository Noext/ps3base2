#!/usr/bin/env bash
# File d'attente de sessions Xbox fair A/B (v2, protocole SESSION-PROTOCOL-V2) :
# exécute une liste de sessions une par une, dans l'ordre du fichier, sans
# jamais prendre la console à la sauvage, pour pouvoir enchaîner sans
# intervention. Chaque entrée part DÉTACHÉE via xbox-session-detached.sh
# (--probe frames-hist, WALK_SCHED='ly-@0.20:25' par défaut) ; le runner
# attend la fin par lectures courtes et répétées du fichier .exit du
# lanceur (jamais de tail -f, jamais de sleep long bloquant), archive le
# dossier fair-session-<tag> sous sessions/ AVANT l'entrée suivante, puis
# rend le verdict consolidé via xbox-verdict-all.py sur l'archive.
#
# Règle de tour (xbox-turn-guard.sh, aucun override, aucun retry) : avant
# chaque lancement, la porte exige la garde en --dry-run — autre équipe a
# rendu free depuis, ou console libre >= 300 s — plus flock console.lock
# libre et intégrité append-only du journal. Sinon refus journalisé et
# attente (poll court, bornée par --wait-max). Un refus du lanceur détaché
# lui-même (exit 2, tour/doublon au moment du lancement) arrête la file :
# aucun relancement automatique.
#
# Avortement (session sans ses deux bras complets pour l'ordre demandé) :
# dossier archivé et marqué INEXPLOITABLE (queue-verdict.txt dans
# l'archive), puis entrée suivante — la file n'est pas bloquée (sauf
# --stop-on inexploitable). Restauration non prouvée (session exit 3) :
# arrêt immédiat toujours, quel que soit --stop-on.
#
# ★ NE LANCER QUE SUR AUTORISATION EXPLICITE DU SUPERVISEUR (« feu vert ») :
#   ce script ne vaut pas autorisation. --dry-run affiche le plan seul :
#   aucun contact console/SMB, aucun verrou pris, aucune écriture.
#
# Usage :
#   xbox-queue-runner.sh --queue FILE [--dry-run] [--max-sessions N]
#                        [--stop-on invalide[,rejete[,inexploitable]]|none]
#                        [--poll SEC] [--wait-max SEC]
#   FILE : lignes `tag|source|md5|size|order` (# et lignes vides ignorés ;
#          tag unique, ≠ aa ; md5 32 hex ; size octets ou vide ; order
#          ABBA|ABA|AB|BA ou vide = ABBA). source : smb:... (NAS), lien
#          signé http(s), ou DLL locale durable.
#   --max-sessions N : arrête la file après N entrées traitées (0 = toutes).
#   --stop-on : verdicts qui arrêtent la file (défaut none = continuer sur
#          invalide/rejete/inexploitable ; restauration KO code 3 arrête
#          toujours, hors --stop-on).
# Options (variables d'environnement) :
#   PROOF_DIR=/root/Dev/ps3/xbox-proof (OUT=fair-session-<tag> dessous,
#          logs détachés sous $PROOF_DIR/logs)
#   LOCK=/root/Dev/ps3/console.lock  LOCK_EVENTS=/root/Dev/ps3/console-events.log
#   QLOG=$PROOF_DIR/queue-runner.log  SESSIONS_DIR=$PROOF_DIR/sessions
#   FAIR_SESSION= (défaut : xbox-fair-ab-session.sh à côté de ce script,
#                sinon $PROOF_DIR/scripts/xbox-fair-ab-session.sh)
#   DETACHED_SESSION= (idem pour xbox-session-detached.sh)
#   DETACHED_LOGDIR=$PROOF_DIR/logs  VERDICT_ALL= (xbox-verdict-all.py, idem)
#   TURN_GUARD= (xbox-turn-guard.sh, idem ; TURN_LOCK_FILE suit $LOCK)
#   AA_NOISE_FILE=$PROOF_DIR/fair-session-aa/aa-noise.json (passé tel quel)
#   FAIR_VPAD_FILE= (défaut : $PROOF_DIR/vpad-frozen.txt si lisible)
#   WALK_SCHED='ly-@0.20:25' (fenêtre 20 s ; transmis à la session)
#   A_SRC/A_MD5/A_SIZE/EXPECT_A_ID : override bras A hérité de l'appelant
#          (requis avec --probe frames-hist, ex. frames-hist-2332) — le
#          runner ne les fabrique ni ne les efface.
#   POLL_SEC=10 WAIT_MAX=0 (0 = attente de porte sans borne)
#   FOLLOW_POLL_SEC=5 (intervalle des lectures courtes de fin de session)
# Codes retour : 0 file terminée (ou --max-sessions atteint) ; 1 file
#   terminée avec au moins une session INEXPLOITABLE (archivée, file
#   poursuivie) ; 2 usage/file illisible, entrée(s) refusée(s) au
#   pré-contrôle, ou refus de tour au lancement détaché (arrêt) ;
#   3 alarme intégrité console.lock, archivage impossible ou restauration
#   non prouvée (session exit 3, arrêt immédiat) ; 4 arrêt anticipé
#   (verdict --stop-on ou --wait-max atteint).
# Journal : $QLOG (append) ; 5 dernières lignes de console.lock copiées
#   dans $LOCK_EVENTS à chaque transition (départ, porte, fin d'entrée).
#   Le runner ne tue jamais une session détachée en cours : un signal
#   l'arrête lui seul, la session continue sous setsid (suivi indiqué).
set -uo pipefail
export LC_ALL=C

PROOF_DIR="${PROOF_DIR:-/root/Dev/ps3/xbox-proof}"
LOCK="${LOCK:-/root/Dev/ps3/console.lock}"
LOCK_EVENTS="${LOCK_EVENTS:-/root/Dev/ps3/console-events.log}"
QLOG="${QLOG:-$PROOF_DIR/queue-runner.log}"
SESSIONS_DIR="${SESSIONS_DIR:-$PROOF_DIR/sessions}"
RUNLOCK="${RUNLOCK:-$PROOF_DIR/queue-runner.lock}"
AA_NOISE_FILE="${AA_NOISE_FILE:-$PROOF_DIR/fair-session-aa/aa-noise.json}"
if [ -z "${FAIR_VPAD_FILE:-}" ]; then
    FAIR_VPAD_FILE="$PROOF_DIR/vpad-frozen.txt"
    [ -r "$FAIR_VPAD_FILE" ] || FAIR_VPAD_FILE=""
fi
# Protocole v2 : fenêtre 20 s par défaut, transmise à chaque session.
WALK_SCHED="${WALK_SCHED:-ly-@0.20:25}"; export WALK_SCHED
DETACHED_LOGDIR="${DETACHED_LOGDIR:-$PROOF_DIR/logs}"
# Le journal lu par la garde de tour est celui du runner (tests inclus).
if [ -z "${TURN_LOCK_FILE:-}" ]; then TURN_LOCK_FILE="$LOCK"; export TURN_LOCK_FILE; fi

DRY_RUN=0; QUEUE_FILE=""; STOP_ON_ARG="none"; MAX_SESSIONS=0
POLL_SEC="${POLL_SEC:-10}"; WAIT_MAX="${WAIT_MAX:-0}"; FOLLOW_POLL_SEC="${FOLLOW_POLL_SEC:-5}"
while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        --queue)   QUEUE_FILE="${2:?--queue attend un fichier}"; shift ;;
        --queue=*) QUEUE_FILE="${1#--queue=}" ;;
        --max-sessions)   MAX_SESSIONS="${2:?--max-sessions attend un entier >= 0}"; shift ;;
        --max-sessions=*) MAX_SESSIONS="${1#--max-sessions=}" ;;
        --stop-on) STOP_ON_ARG="${2:?--stop-on attend invalide[,rejete[,inexploitable]]|none}"; shift ;;
        --stop-on=*) STOP_ON_ARG="${1#--stop-on=}" ;;
        --poll)    POLL_SEC="${2:?--poll attend des secondes}"; shift ;;
        --poll=*)  POLL_SEC="${1#--poll=}" ;;
        --wait-max)    WAIT_MAX="${2:?--wait-max attend des secondes (0 = sans borne)}"; shift ;;
        --wait-max=*)  WAIT_MAX="${1#--wait-max=}" ;;
        -h|--help)
            awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"; exit 0 ;;
        --*) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
        *)
            [ -z "$QUEUE_FILE" ] || { echo "arguments en trop: $1" >&2; exit 2; }
            QUEUE_FILE="$1" ;;
    esac
    shift
done
[ -n "$QUEUE_FILE" ] || { echo "fichier de file requis (--queue FILE, voir --help)" >&2; exit 2; }
case "$POLL_SEC" in ''|*[!0-9]*|0) echo "POLL invalide: '$POLL_SEC' (entier > 0)" >&2; exit 2 ;; esac
case "$WAIT_MAX" in ''|*[!0-9]*) echo "WAIT_MAX invalide: '$WAIT_MAX' (entier >= 0)" >&2; exit 2 ;; esac
case "$FOLLOW_POLL_SEC" in ''|*[!0-9]*|0) echo "FOLLOW_POLL invalide: '$FOLLOW_POLL_SEC' (entier > 0)" >&2; exit 2 ;; esac
case "$MAX_SESSIONS" in ''|*[!0-9]*) echo "--max-sessions invalide: '$MAX_SESSIONS' (entier >= 0)" >&2; exit 2 ;; esac
STOP_INV=0; STOP_REJ=0; STOP_INEX=0
if [ "$STOP_ON_ARG" != none ]; then
    IFS=',' read -r -a _stop_parts <<<"$STOP_ON_ARG"
    [ ${#_stop_parts[@]} -gt 0 ] || { echo "--stop-on vide" >&2; exit 2; }
    for _p in "${_stop_parts[@]}"; do
        case "$_p" in
            invalide) STOP_INV=1 ;;
            rejete)   STOP_REJ=1 ;;
            inexploitable) STOP_INEX=1 ;;
            *) echo "--stop-on invalide: '$_p' (invalide, rejete, inexploitable ou none seul)" >&2; exit 2 ;;
        esac
    done
fi

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
pick_tool() { # $1=env choisi $2=nom de fichier -> chemin ou vide
    local chosen="$1" name="$2" cand
    [ -n "$chosen" ] && { printf '%s' "$chosen"; return 0; }
    for cand in "$SCRIPT_DIR/$name" "$PROOF_DIR/scripts/$name"; do
        [ -r "$cand" ] && { printf '%s' "$cand"; return 0; }
    done
    printf ''
}
FAIR_SESSION=$(pick_tool "${FAIR_SESSION:-}" xbox-fair-ab-session.sh)
DETACHED_SESSION=$(pick_tool "${DETACHED_SESSION:-}" xbox-session-detached.sh)
VERDICT_ALL=$(pick_tool "${VERDICT_ALL:-}" xbox-verdict-all.py)
TURN_GUARD=$(pick_tool "${TURN_GUARD:-}" xbox-turn-guard.sh)
HAS_TURN_GUARD=0
if [ -n "$TURN_GUARD" ] && [ -r "$TURN_GUARD" ]; then
    # shellcheck disable=SC1090
    . "$TURN_GUARD" && HAS_TURN_GUARD=1
fi

# ---- journal -------------------------------------------------------------------
qlog() { # $* -> stdout + $QLOG (append) ; stdout seul en --dry-run (zéro écriture)
    if [ "$DRY_RUN" = 1 ]; then
        printf '[%s] %s\n' "$(date -Iseconds)" "$*"
    else
        printf '[%s] %s\n' "$(date -Iseconds)" "$*" | tee -a "$QLOG"
    fi
}
mirror_lock() { # $1=phase : 5 dernières lignes de console.lock dans $LOCK_EVENTS
    [ "$DRY_RUN" = 1 ] && return 0
    { printf '[%s] queue-runner %s pid=%s — 5 dernières lignes de console.lock:\n' \
        "$(date -Is)" "${1:-check}" "$$";
      tail -n 5 "$LOCK" 2>/dev/null | sed 's/^/  lock| /';
    } >> "$LOCK_EVENTS" 2>/dev/null || true
    return 0
}
DET_PID=""
on_signal() { # $1=numéro : le runner s'arrête ; la session détachée continue
    local sig="$1"
    if [ -n "$DET_PID" ]; then
        qlog "signal $sig reçu — arrêt du queue-runner ; session détachée pid=$DET_PID NON tuée (suivi : xbox-session-follow.sh $DET_PID)"
    else
        qlog "signal $sig reçu — arrêt du queue-runner"
    fi
    exit $((128 + sig))
}
trap 'on_signal 2' INT
trap 'on_signal 15' TERM
trap 'on_signal 1' HUP

# ---- file d'attente --------------------------------------------------------------
E_TAG=(); E_SRC=(); E_MD5=(); E_SIZE=(); E_ORDER=()
trim() { local s="$1"; s="${s#"${s%%[![:space:]]*}"}"; s="${s%"${s##*[![:space:]]}"}"; printf '%s' "$s"; }
qerr() { echo "REFUS ligne $1: $2" >&2; }
parse_queue() {
    local n=0 tag src md5 size order extra
    [ -r "$QUEUE_FILE" ] || { echo "REFUS: file illisible: $QUEUE_FILE" >&2; return 2; }
    while IFS='|' read -r tag src md5 size order extra || [ -n "${tag:-}${src:-}" ]; do
        n=$((n + 1))
        tag=$(trim "${tag:-}"); src=$(trim "${src:-}"); md5=$(trim "${md5:-}")
        size=$(trim "${size:-}"); order=$(trim "${order:-}"); extra=$(trim "${extra:-}")
        case "$tag" in ''|'#'*) continue ;; esac
        [ -z "$extra" ] || { qerr "$n" "champ en trop (format tag|source|md5|size|order)"; return 2; }
        case "$tag" in *[!A-Za-z0-9._-]*)
            qerr "$n" "tag invalide: '$tag' (A-Za-z0-9._- attendu)"; return 2 ;; esac
        [ "$tag" != aa ] || { qerr "$n" "tag 'aa' réservé (session témoin A/A, manuelle)"; return 2; }
        local t
        for t in "${E_TAG[@]}"; do
            [ "$t" != "$tag" ] || { qerr "$n" "tag en double: '$tag'"; return 2; }
        done
        [ -n "$src" ] || { qerr "$n" "source vide (tag $tag)"; return 2; }
        case "$src" in *' '*|*'	'*)
            qerr "$n" "source avec espace: '$src'"; return 2 ;; esac
        case "$md5" in *[!0-9a-f]*|'')
            qerr "$n" "md5 malformé: '$md5' (32 hex attendus, tag $tag)"; return 2 ;; esac
        [ "${#md5}" -eq 32 ] || { qerr "$n" "md5 != 32 hex: '$md5' (tag $tag)"; return 2; }
        case "$size" in ''|*[!0-9]*)
            [ -n "$size" ] && { qerr "$n" "size non numérique: '$size' (tag $tag)"; return 2; } ;; esac
        case "$order" in
            '') order=ABBA ;;
            ABBA|ABA|AB|BA) ;;
            *) qerr "$n" "order invalide: '$order' (ABBA|ABA|AB|BA, tag $tag)"; return 2 ;;
        esac
        E_TAG+=("$tag"); E_SRC+=("$src"); E_MD5+=("$md5"); E_SIZE+=("$size"); E_ORDER+=("$order")
    done < "$QUEUE_FILE"
    [ ${#E_TAG[@]} -gt 0 ] || { echo "REFUS: file vide (aucune entrée valide)" >&2; return 2; }
    return 0
}

# ---- porte de tour (garde en --dry-run, lecture seule) -----------------------------
# Tour OK ssi : autre équipe a rendu free depuis la dernière session GTA,
# ou console libre >= 300 s (règle xbox-turn-guard.sh / TURN-RULES.md) —
# plus flock console.lock libre. Aucun override, aucun retry de lancement :
# la porte attend (poll), le lanceur détaché revérifie à son lancement.
GATE_REASON=""; GATE_TOUR_OUT=""
gate_check() { # -> 0 porte ouverte
    local tour_rc=0
    GATE_REASON=""; GATE_TOUR_OUT=""
    if [ "$HAS_TURN_GUARD" != 1 ] || ! declare -F turn_guard_check >/dev/null 2>&1; then
        GATE_REASON="garde de tour xbox-turn-guard.sh introuvable (fail-closed)"
        return 1
    fi
    GATE_TOUR_OUT=$(turn_guard_check gta --dry-run 2>&1) || tour_rc=$?
    if [ "$tour_rc" != 0 ]; then
        GATE_REASON="tour refusé (dernier détenteur ≠ autre équipe et libre < 300 s, ou console non rendue) : $GATE_TOUR_OUT"
        return 1
    fi
    flock -n "$LOCK" true >/dev/null 2>&1 || {
        GATE_REASON="console.lock tenu par un flock (session en cours ailleurs)"
        return 1; }
    return 0
}
# intégrité append-only (même garde que xbox-fair-ab-session.sh)
SNAP_INODE=""; SNAP_SIZE=0; SNAP_MD5=""
snap_lock() {
    SNAP_INODE=$(stat -c %i "$LOCK" 2>/dev/null || echo '')
    SNAP_SIZE=$(stat -c %s "$LOCK" 2>/dev/null || echo 0)
    SNAP_MD5=$(md5sum "$LOCK" 2>/dev/null | cut -d' ' -f1 || true)
}
lock_integrity_ok() {
    local ci cs pm
    [ -r "$LOCK" ] || return 1
    ci=$(stat -c %i "$LOCK" 2>/dev/null || echo '')
    cs=$(stat -c %s "$LOCK" 2>/dev/null || echo 0)
    [ "$ci" = "$SNAP_INODE" ] || return 1
    [ "$cs" -ge "$SNAP_SIZE" ] 2>/dev/null || return 1
    if [ "$SNAP_SIZE" -gt 0 ] 2>/dev/null; then
        pm=$(head -c "$SNAP_SIZE" "$LOCK" 2>/dev/null | md5sum | cut -d' ' -f1 || true)
        [ "$pm" = "$SNAP_MD5" ] || return 1
    fi
    return 0
}
nap() { sleep "$1" & wait $! 2>/dev/null || true; }
wait_gate() { # $1=tag -> 0 porte, 3 intégrité, 4 --wait-max atteint
    local tag="$1" waited=0 polls=0 reason=""
    while :; do
        if ! lock_integrity_ok; then
            qlog "ALARME intégrité console.lock (inode/taille/préfixe) avant $tag — arrêt du runner"
            mirror_lock "integrite-$tag"
            return 3
        fi
        if gate_check; then
            qlog "porte ouverte pour $tag: $GATE_TOUR_OUT ; flock libre ; intégrité OK"
            return 0
        fi
        polls=$((polls + 1))
        if [ "$GATE_REASON" != "$reason" ]; then
            reason="$GATE_REASON"; qlog "REFUS $tag: $reason — attente"
        fi
        [ $((polls % 6)) -eq 0 ] && qlog "attente $tag depuis ${waited}s: $reason"
        if [ "$WAIT_MAX" -gt 0 ] && [ "$waited" -ge "$WAIT_MAX" ]; then
            qlog "attente $tag: --wait-max ${WAIT_MAX}s atteint — entrée abandonnée, arrêt du runner"
            return 4
        fi
        nap "$POLL_SEC"; waited=$((waited + POLL_SEC))
    done
}

# ---- archivage ---------------------------------------------------------------------
ARCH_PATH=""
archive_out() { # $1=tag $2=dossier -> 0 ok (ou absent), 1 échec mv ; pose ARCH_PATH
    local tag="$1" out="$2" stamp dest n
    ARCH_PATH=""
    [ -d "$out" ] || { qlog "aucun dossier $out à archiver (session refusée avant création)"; return 0; }
    mkdir -p "$SESSIONS_DIR" || return 1
    stamp=$(date +%Y%m%d-%H%M)
    dest="$SESSIONS_DIR/$stamp-$tag"; n=2
    while [ -e "$dest" ]; do dest="$SESSIONS_DIR/$stamp-$tag-$n"; n=$((n + 1)); done
    if mv "$out" "$dest"; then
        ARCH_PATH="$dest"
        qlog "archivé: $out -> $dest"
        return 0
    fi
    qlog "ALARME: archivage impossible ($out -> $dest) — le dossier reste en place, arrêt"
    return 1
}

# ---- verdict / classe --------------------------------------------------------------
verdict_of() { # $1=OUT -> champ verdict de verdict.json (vide si illisible)
    python3 - "$1" <<'PY' 2>/dev/null || true
import json, sys
try:
    print(json.load(open(sys.argv[1] + "/verdict.json", encoding="utf-8-sig")).get("verdict", ""))
except Exception:
    print("")
PY
}
expected_labels() { # $1=order -> labels de manches attendus (deux bras complets)
    case "$1" in
        ABBA) printf 'A1 B1 B2 A2' ;;
        ABA)  printf 'A1 B A2' ;;
        AB)   printf 'A B' ;;
        BA)   printf 'B A' ;;
        *)    printf '' ;;
    esac
}
arms_complete() { # $1=OUT $2=order -> 0 ssi chaque manche a son ps3base.log non vide
    local out="$1" lab
    for lab in $(expected_labels "$2"); do
        [ -s "$out/$lab/ps3base.log" ] || return 1
    done
    return 0
}
run_verdict_all() { # $1=archive -> VA_RC ; sortie texte dans $1/verdict-all.txt
    VA_RC=1
    python3 "$VERDICT_ALL" "$1" --reference-load 1000 > "$1/verdict-all.txt" 2>&1
    VA_RC=$?
    return 0
}

# ---- lancement détaché + attente de fin (lectures courtes) ---------------------------
DET_LOG=""; DET_PIDFILE=""; DET_EXITFILE=""; DET_META=""
launch_detached() { # $1=index d'entrée -> code du lanceur détaché (0 lancé, 2 refus tour/doublon, 3 démarrage KO)
    local i="$1" tag="${E_TAG[$1]}" out="$PROOF_DIR/fair-session-$tag" lout lrc
    DET_PID=""; DET_LOG=""; DET_PIDFILE=""; DET_EXITFILE=""; DET_META=""
    lout=$(env B_MD5="${E_MD5[$i]}" B_SIZE="${E_SIZE[$i]}" EXPECT_B_ID="$tag" \
        WALK_SCHED="$WALK_SCHED" \
        AA_NOISE_FILE="$AA_NOISE_FILE" FAIR_VPAD_FILE="$FAIR_VPAD_FILE" \
        OUT="$out" \
        "$DETACHED_SESSION" --owner gta --tag "$tag" --logdir "$DETACHED_LOGDIR" \
        "$FAIR_SESSION" --probe frames-hist --require-aa --match-draws 10 \
        --order "${E_ORDER[$i]}" "${E_SRC[$i]}" "$tag" 2>&1)
    lrc=$?
    printf '%s\n' "$lout" | sed 's/^/  det| /' >> "$QLOG"
    DET_LOG=$(printf '%s\n' "$lout" | sed -n 's/^log: //p' | head -n 1)
    DET_PIDFILE=$(printf '%s\n' "$lout" | sed -n 's/^pidfile: //p' | head -n 1)
    DET_EXITFILE=$(printf '%s\n' "$lout" | sed -n 's/^pidfile: //p' | head -n 1 | sed 's/\.pid$/.exit/')
    DET_META=$(printf '%s\n' "$lout" | sed -n 's/^meta: //p' | head -n 1)
    DET_PID=$(printf '%s\n' "$lout" | sed -n 's/^DETACHED .* pid=\([0-9][0-9]*\).*/\1/p' | head -n 1)
    return "$lrc"
}
SES_RC=""
wait_detached_end() { # $1=tag -> 0 code lu dans .exit (SES_RC), 1 pid mort sans .exit (SES_RC=1)
    local tag="$1" waited=0 polls=0 dead=0 v
    SES_RC=""
    while :; do
        if [ -n "$DET_EXITFILE" ] && [ -s "$DET_EXITFILE" ]; then
            v=$(head -n 1 -- "$DET_EXITFILE" 2>/dev/null || true)
            case "$v" in
                ''|*[!0-9]*) ;;
                *) SES_RC="$v"; DET_PID=""; return 0 ;;
            esac
        fi
        if [ -n "$DET_PID" ] && ! kill -0 "$DET_PID" 2>/dev/null; then
            dead=$((dead + 1))
            if [ "$dead" -ge 7 ]; then
                qlog "session $tag : pid $DET_PID terminé sans fichier .exit après $(($dead * FOLLOW_POLL_SEC)) s de grâce — abort présumé"
                SES_RC=1; DET_PID=""; return 1
            fi
        else
            dead=0
        fi
        polls=$((polls + 1))
        if [ $((polls % 12)) -eq 0 ]; then
            qlog "session $tag en cours depuis ${waited}s (pid=${DET_PID:-?}, log=${DET_LOG:-?})"
        fi
        nap "$FOLLOW_POLL_SEC"; waited=$((waited + FOLLOW_POLL_SEC))
    done
}

# ---- dry-run : plan seul, zéro contact, zéro écriture -------------------------------
dry_run_plan() {
    parse_queue || return 2
    local i tag out fout frc tour_out=""
    printf 'DRY-RUN queue-runner v2 — AUCUN contact console/SMB, aucun verrou pris, aucune écriture\n'
    printf '  file: %s (%s entrées) stop-on=%s max-sessions=%s poll=%ss wait-max=%ss follow-poll=%ss\n' \
        "$QUEUE_FILE" "${#E_TAG[@]}" "$STOP_ON_ARG" "$MAX_SESSIONS" "$POLL_SEC" "$WAIT_MAX" "$FOLLOW_POLL_SEC"
    printf '  fair: %s\n' "${FAIR_SESSION:-INTROUVABLE (FAIR_SESSION= à poser)}"
    printf '  détaché: %s (logdir %s) ; verdict-all: %s\n' \
        "${DETACHED_SESSION:-INTROUVABLE (DETACHED_SESSION= à poser)}" \
        "$DETACHED_LOGDIR" "${VERDICT_ALL:-INTROUVABLE (VERDICT_ALL= à poser)}"
    printf '  WALK_SCHED=%s (fenêtre 20 s) ; sonde: --probe frames-hist ; tour: owner gta via %s\n' \
        "$WALK_SCHED" "${TURN_GUARD:-INTROUVABLE (fail-closed en réel)}"
    printf '  AA_NOISE_FILE=%s (%s)\n' "$AA_NOISE_FILE" \
        "$([ -r "$AA_NOISE_FILE" ] && echo présent || echo ABSENT — --require-aa refusera)"
    printf '  FAIR_VPAD_FILE=%s\n' "${FAIR_VPAD_FILE:-<vide → WALK_SCHED ci-dessus>}"
    printf '  bras A (override hérité, requis avec --probe): A_SRC=%s EXPECT_A_ID=%s\n' \
        "${A_SRC:-<absent — la session refusera>}" "${EXPECT_A_ID:-<absent>}"
    if [ -r "$LOCK" ]; then
        printf '  verrou (lecture seule): dernière ligne: %s\n' "$(tail -n 1 "$LOCK" 2>/dev/null)"
        if declare -F turn_guard_check >/dev/null 2>&1; then
            tour_out=$(turn_guard_check gta --dry-run 2>&1) || true
            printf '  tour (dry-run, info): %s\n' "$tour_out"
        else
            printf '  tour: garde introuvable — le runner réel refuserait (fail-closed)\n'
        fi
    else
        printf '  verrou: ABSENT (%s) — le runner réel refuserait\n' "$LOCK"
    fi
    for i in "${!E_TAG[@]}"; do
        tag="${E_TAG[$i]}"; out="$PROOF_DIR/fair-session-$tag"
        printf '  [%s/%s] tag=%s order=%s source=%s\n' "$((i + 1))" "${#E_TAG[@]}" \
            "$tag" "${E_ORDER[$i]}" "${E_SRC[$i]}"
        printf '      B_MD5=%s B_SIZE=%s EXPECT_B_ID=%s OUT=%s\n' \
            "${E_MD5[$i]}" "${E_SIZE[$i]:-?}" "$tag" "$out"
        printf '      commande détachée: B_MD5=… B_SIZE=… EXPECT_B_ID=%s WALK_SCHED=%s %s --owner gta --tag %s --logdir %s %s --probe frames-hist --require-aa --match-draws 10 --order %s %s %s\n' \
            "$tag" "$WALK_SCHED" "${DETACHED_SESSION:-<détaché>}" "$tag" "$DETACHED_LOGDIR" \
            "${FAIR_SESSION:-<fair>}" "${E_ORDER[$i]}" "${E_SRC[$i]}" "$tag"
        printf '      fin: lectures courtes du .exit (%ss) ; archivage mv → %s/<AAAAMMJJ-HHMM>-%s ; verdict-all sur l'\''archive ; abort (bras incomplets) = INEXPLOITABLE, file poursuivie\n' \
            "$FOLLOW_POLL_SEC" "$SESSIONS_DIR" "$tag"
        if [ -n "$FAIR_SESSION" ] && [ -x "$FAIR_SESSION" ]; then
            printf '      pré-contrôle fair --dry-run (fichiers locaux seuls) :\n'
            fout=$(env B_MD5="${E_MD5[$i]}" B_SIZE="${E_SIZE[$i]}" EXPECT_B_ID="$tag" \
                WALK_SCHED="$WALK_SCHED" \
                AA_NOISE_FILE="$AA_NOISE_FILE" FAIR_VPAD_FILE="$FAIR_VPAD_FILE" OUT="$out" \
                "$FAIR_SESSION" --dry-run --probe frames-hist --require-aa --match-draws 10 \
                --order "${E_ORDER[$i]}" "${E_SRC[$i]}" "$tag" 2>&1)
            frc=$?
            printf '%s\n' "$fout" | sed 's/^/      | /'
            local fstatus
            if [ "$frc" = 0 ]; then fstatus="OK"; else fstatus="REFUSÉE au pré-contrôle — entrée refusée en réel"; fi
            printf '      → fair dry-run rc=%s (%s)\n' "$frc" "$fstatus"
        fi
    done
    printf 'DRY-RUN termine: plan ci-dessus, RIEN lancé, RIEN écrit (queue-runner.log intact).\n'
    return 0
}

# ---- réel ----------------------------------------------------------------------------
main() {
    parse_queue || exit 2
    [ -n "$FAIR_SESSION" ] && [ -x "$FAIR_SESSION" ] || {
        echo "REFUS: xbox-fair-ab-session.sh introuvable/non exécutable (FAIR_SESSION=)" >&2; exit 2; }
    [ -n "$DETACHED_SESSION" ] && [ -x "$DETACHED_SESSION" ] || {
        echo "REFUS: xbox-session-detached.sh introuvable/non exécutable (DETACHED_SESSION=)" >&2; exit 2; }
    [ -n "$VERDICT_ALL" ] && [ -r "$VERDICT_ALL" ] || {
        echo "REFUS: xbox-verdict-all.py introuvable/illisible (VERDICT_ALL=)" >&2; exit 2; }
    [ "$HAS_TURN_GUARD" = 1 ] || {
        echo "REFUS: garde de tour xbox-turn-guard.sh introuvable (TURN_GUARD=) — fail-closed" >&2; exit 2; }
    command -v flock >/dev/null || { echo "REFUS: flock absent du PATH" >&2; exit 2; }
    command -v python3 >/dev/null || { echo "REFUS: python3 absent du PATH" >&2; exit 2; }
    [ -r "$LOCK" ] || { qlog "REFUS: journal illisible: $LOCK"; exit 2; }
    mkdir -p "$(dirname "$QLOG")" "$(dirname "$RUNLOCK")" "$SESSIONS_DIR" \
        || { echo "REFUS: dossiers de journalisation illisibles (QLOG/RUNLOCK/SESSIONS)" >&2; exit 3; }
    exec 7>>"$RUNLOCK" || { qlog "REFUS: impossible d'ouvrir $RUNLOCK"; exit 2; }
    flock -n 7 || { qlog "REFUS: un autre queue-runner est actif ($RUNLOCK verrouillé) — une seule file à la fois"; exit 3; }
    snap_lock
    mirror_lock start
    qlog "START file=$QUEUE_FILE entrées=${#E_TAG[@]} stop-on=$STOP_ON_ARG max-sessions=$MAX_SESSIONS poll=${POLL_SEC}s wait-max=${WAIT_MAX}s follow-poll=${FOLLOW_POLL_SEC}s"
    qlog "fair=$FAIR_SESSION détaché=$DETACHED_SESSION logdir=$DETACHED_LOGDIR verdict-all=$VERDICT_ALL garde=$TURN_GUARD"
    qlog "WALK_SCHED=$WALK_SCHED probe=frames-hist AA_NOISE_FILE=$AA_NOISE_FILE FAIR_VPAD_FILE=${FAIR_VPAD_FILE:-<inline>}"
    local i tag out rc verdict class grc lrc complete any_refused=0 any_inex=0 done_n=0 launched_n=0 max_hit=0
    for i in "${!E_TAG[@]}"; do
        tag="${E_TAG[$i]}"; out="$PROOF_DIR/fair-session-$tag"
        if [ -d "$out" ]; then
            qlog "dossier résiduel $out présent avant $tag — archivage avant relance (le script fair le réécrirait)"
            archive_out "$tag" "$out" || exit 3
        fi
        wait_gate "$tag"; grc=$?
        [ "$grc" = 0 ] || { qlog "FIN anticipée à la porte de $tag (code $grc)"; exit "$grc"; }
        mirror_lock "avant-$tag"
        qlog "LANCEMENT détaché $tag: source=${E_SRC[$i]} order=${E_ORDER[$i]} md5=${E_MD5[$i]} size=${E_SIZE[$i]:-?} walk=$WALK_SCHED"
        launch_detached "$i"; lrc=$?
        if [ "$lrc" = 2 ]; then
            qlog "REFUS tour/doublon au lancement détaché de $tag (lanceur exit 2) — arrêt du runner, aucun retry (voir $DETACHED_LOGDIR)"
            mirror_lock "refus-lancement-$tag"
            exit 2
        fi
        if [ "$lrc" = 0 ]; then
            launched_n=$((launched_n + 1))
            wait_detached_end "$tag" || true
            rc="$SES_RC"
            qlog "session $tag terminée rc=$rc (log détaché: ${DET_LOG:-?})"
        else
            rc=""
            qlog "démarrage détaché KO pour $tag (lanceur exit $lrc) — entrée marquée INEXPLOITABLE, suite de la file"
        fi
        mirror_lock "après-$tag"
        verdict=$(verdict_of "$out")
        complete=0; arms_complete "$out" "${E_ORDER[$i]}" && complete=1
        if [ "$lrc" != 0 ]; then
            class=inexploitable
        elif [ "$rc" = 3 ]; then
            class=alarm
        elif [ "$rc" = 2 ]; then
            class=refused
        elif [ "$complete" != 1 ]; then
            class=inexploitable
        elif [ "$rc" = 4 ]; then
            class=invalide
        elif [ "$verdict" = rejete ]; then
            class=rejete
        elif [ "$verdict" = invalide ]; then
            class=invalide
        else
            class=ok
        fi
        qlog "RÉSULTAT $tag rc=${rc:-lanceur-$lrc} verdict_fair=${verdict:-?} bras_complets=$complete classe=$class"
        archive_out "$tag" "$out" || exit 3
        if [ -n "$ARCH_PATH" ]; then
            run_verdict_all "$ARCH_PATH"
            qlog "verdict-all $tag: rc=$VA_RC -> $ARCH_PATH/verdict-all.txt"
            {
                [ "$class" = inexploitable ] && printf 'INEXPLOITABLE\n'
                printf 'tag=%s\nclasse=%s\nrc_session=%s\nverdict_fair=%s\nbras_complets=%s\nordre=%s\nverdict_all_rc=%s\ndate=%s\n' \
                    "$tag" "$class" "${rc:-lanceur-$lrc}" "${verdict:-inconnu}" \
                    "$complete" "${E_ORDER[$i]}" "$VA_RC" "$(date -Is)"
            } >> "$ARCH_PATH/queue-verdict.txt" 2>/dev/null || true
        fi
        done_n=$((done_n + 1))
        case "$class" in
            alarm)   qlog "STOP: restauration non prouvée (session rc=3) après $tag — restaurer à la main, ne pas relancer"; exit 3 ;;
            inexploitable)
                any_inex=1
                qlog "session $tag avortée/incomplète — INEXPLOITABLE archivée, entrée suivante"
                if [ "$STOP_INEX" = 1 ]; then
                    qlog "STOP sur inexploitable (--stop-on) après $tag — entrées restantes non lancées"
                    exit 4
                fi ;;
            invalide)
                if [ "$STOP_INV" = 1 ]; then
                    qlog "STOP sur verdict invalide (--stop-on) après $tag — entrées restantes non lancées"
                    exit 4
                fi ;;
            rejete)
                if [ "$STOP_REJ" = 1 ]; then
                    qlog "STOP sur verdict rejete (--stop-on) après $tag — entrées restantes non lancées"
                    exit 4
                fi ;;
            refused) any_refused=1; qlog "entrée $tag refusée au pré-contrôle (rien touché) — entrée suivante" ;;
        esac
        if [ "$MAX_SESSIONS" -gt 0 ] && [ "$done_n" -ge "$MAX_SESSIONS" ] && [ "$((i + 1))" -lt "${#E_TAG[@]}" ]; then
            max_hit=1
            qlog "max-sessions=$MAX_SESSIONS atteint après $tag ($done_n entrées traitées) — arrêt de la file"
            break
        fi
    done
    qlog "FIN file: traitées=$done_n/${#E_TAG[@]} lancées=$launched_n inexploitable=$any_inex refusées=$any_refused max_hit=$max_hit"
    [ "$any_refused" = 1 ] && exit 2
    [ "$any_inex" = 1 ] && exit 1
    exit 0
}

if [ "$DRY_RUN" = 1 ]; then
    dry_run_plan; exit $?
fi
main
