#!/usr/bin/env bash
# File d'attente de sessions Xbox fair A/B : exécute une liste de sessions
# une par une, dans l'ordre du fichier, sans jamais prendre la console à
# la sauvage. Avant chaque session, la porte exige : aucune ligne active
# forge/lego dans console.lock, une ligne `free` postérieure à la session
# précédente de ce runner (alternance : jamais deux prises de suite), et
# le flock du journal libre. Sinon refus journalisé et attente (poll).
# Chaque entrée part via xbox-fair-ab-session.sh --require-aa
# --match-draws 10 (B_MD5/B_SIZE/EXPECT_B_ID=<tag>) ; son dossier
# fair-session-<tag> est archivé (mv sous sessions/) AVANT l'entrée
# suivante — le script fair réécrit le sien. Arrêt anticipé si le verdict
# vaut invalide/rejete et figure dans --stop-on (défaut : invalide) ;
# arrêt toujours sur abort (exit 1) ou restauration non prouvée (exit 3).
#
# ★ NE LANCER QUE SUR AUTORISATION EXPLICITE DU SUPERVISEUR (« feu vert ») :
#   ce script ne vaut pas autorisation. --dry-run affiche le plan seul :
#   aucun contact console/SMB, aucun verrou pris, aucune écriture.
#
# Usage :
#   xbox-queue-runner.sh --queue FILE [--dry-run] [--stop-on invalide[,rejete]|none]
#                        [--poll SEC] [--wait-max SEC]
#   FILE : lignes `tag|source|md5|size|order` (# et lignes vides ignorés ;
#          tag unique, ≠ aa ; md5 32 hex ; size octets ou vide ; order
#          ABBA|ABA|AB|BA ou vide = ABBA). source : smb:... (NAS), lien
#          signé http(s), ou DLL locale durable.
# Options (variables d'environnement) :
#   PROOF_DIR=/root/Dev/ps3/xbox-proof (OUT=fair-session-<tag> dessous)
#   LOCK=/root/Dev/ps3/console.lock  LOCK_EVENTS=/root/Dev/ps3/console-events.log
#   QLOG=$PROOF_DIR/queue-runner.log  SESSIONS_DIR=$PROOF_DIR/sessions
#   FAIR_SESSION= (défaut : xbox-fair-ab-session.sh à côté de ce script,
#                sinon $PROOF_DIR/scripts/xbox-fair-ab-session.sh)
#   AA_NOISE_FILE=$PROOF_DIR/fair-session-aa/aa-noise.json (passé tel quel)
#   FAIR_VPAD_FILE= (défaut : $PROOF_DIR/vpad-frozen.txt si lisible)
#   POLL_SEC=30 WAIT_MAX=0 (0 = attente sans borne)
# Codes retour : 0 file terminée ; 2 usage/file illisible ou entrée(s)
#   refusée(s) au pré-contrôle ; 3 alarme intégrité console.lock,
#   archivage impossible ou restauration non prouvée ; 4 arrêt anticipé
#   (verdict --stop-on ou --wait-max) ; 1 session avortée.
# Journal : $QLOG (append) ; 5 dernières lignes de console.lock copiées
#   dans $LOCK_EVENTS à chaque transition (départ, porte, fin d'entrée).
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

DRY_RUN=0; QUEUE_FILE=""; STOP_ON_ARG="invalide"
POLL_SEC="${POLL_SEC:-30}"; WAIT_MAX="${WAIT_MAX:-0}"
while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        --queue)   QUEUE_FILE="${2:?--queue attend un fichier}"; shift ;;
        --queue=*) QUEUE_FILE="${1#--queue=}" ;;
        --stop-on) STOP_ON_ARG="${2:?--stop-on attend invalide[,rejete]|none}"; shift ;;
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
STOP_INV=0; STOP_REJ=0
if [ "$STOP_ON_ARG" != none ]; then
    IFS=',' read -r -a _stop_parts <<<"$STOP_ON_ARG"
    [ ${#_stop_parts[@]} -gt 0 ] || { echo "--stop-on vide" >&2; exit 2; }
    for _p in "${_stop_parts[@]}"; do
        case "$_p" in
            invalide) STOP_INV=1 ;;
            rejete)   STOP_REJ=1 ;;
            *) echo "--stop-on invalide: '$_p' (invalide, rejete ou none seul)" >&2; exit 2 ;;
        esac
    done
fi

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
FAIR_SESSION="${FAIR_SESSION:-}"
if [ -z "$FAIR_SESSION" ]; then
    for _cand in "$SCRIPT_DIR/xbox-fair-ab-session.sh" \
                 "$PROOF_DIR/scripts/xbox-fair-ab-session.sh"; do
        [ -r "$_cand" ] && { FAIR_SESSION="$_cand"; break; }
    done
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
CHILD_PID=""
on_signal() { # $1=numéro : transmet à la session en cours, puis sort proprement
    local sig="$1"
    qlog "signal $sig reçu — arrêt du queue-runner"
    if [ -n "$CHILD_PID" ]; then
        kill -TERM "$CHILD_PID" 2>/dev/null || true
        wait "$CHILD_PID" 2>/dev/null || true
        CHILD_PID=""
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

# ---- inspection console.lock (lecture seule) --------------------------------------
# kind = dernière action significative: free|forge|lego|fair|other|none ;
# foreign=1 si la dernière ligne forge/lego est postérieure au dernier free.
lock_scan() {
    awk '
        /^free[[:space:]]/       { free=NR; kind="free"; }
        /^forge[[:space:]]/      { forg=NR; kind="forge"; }
        /^lego[[:space:]]/       { lego=NR; kind="lego"; }
        /^fair-ab/               { kind="fair"; }
        END {
            fa = (forg > free || lego > free) ? 1 : 0
            k = (NR == 0) ? "none" : ((kind == "") ? "other" : kind)
            printf "%s %d\n", k, fa
        }' "$LOCK" 2>/dev/null || printf 'none 1\n'
}
free_after() { # $1=offset octets -> dernière ligne `free` strictement après, ou rien
    [ -r "$LOCK" ] || return 0
    tail -c "+$(( $1 + 1 ))" "$LOCK" 2>/dev/null | grep -a '^free[[:space:]]' | tail -n 1 || true
}
GATE_REASON=""; GATE_FREE_LINE=""
gate_check() { # $1=LAST_OFF (-1 = première session de ce runner) -> 0 porte ouverte
    local lk fa
    GATE_REASON=""; GATE_FREE_LINE=""
    read -r lk fa < <(lock_scan)
    if [ "$fa" = 1 ]; then
        GATE_REASON="ligne forge/lego active dans console.lock (dernière action: $lk) — on ne prend jamais la console"
        return 1
    fi
    if [ "$lk" = fair ]; then
        GATE_REASON="session fair-ab encore journalisée active (aucun free après sa prise)"
        return 1
    fi
    if [ "$lk" != free ]; then
        GATE_REASON="dernière ligne du journal: '${lk:-?}' (aucun free)"
        return 1
    fi
    if [ "$1" -ge 0 ]; then
        GATE_FREE_LINE=$(free_after "$1")
        [ -n "$GATE_FREE_LINE" ] || {
            GATE_REASON="aucun free postérieur à la session précédente (offset $1) — alternance, pas de prise sauvage"
            return 1; }
    else
        GATE_FREE_LINE=$(grep -a '^free[[:space:]]' "$LOCK" 2>/dev/null | tail -n 1 || true)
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
wait_gate() { # $1=tag $2=LAST_OFF -> 0 porte, 3 intégrité, 4 --wait-max atteint
    local tag="$1" waited=0 polls=0 reason=""
    while :; do
        if ! lock_integrity_ok; then
            qlog "ALARME intégrité console.lock (inode/taille/préfixe) avant $tag — arrêt du runner"
            mirror_lock "integrite-$tag"
            return 3
        fi
        if gate_check "$2"; then
            qlog "porte ouverte pour $tag: free « $GATE_FREE_LINE » ; aucun forge/lego actif ; flock libre"
            return 0
        fi
        polls=$((polls + 1))
        if [ "$GATE_REASON" != "$reason" ]; then
            reason="$GATE_REASON"; qlog "REFUS $tag: $reason — attente"
        fi
        [ $((polls % 20)) -eq 0 ] && qlog "attente $tag depuis ${waited}s: $reason"
        if [ "$WAIT_MAX" -gt 0 ] && [ "$waited" -ge "$WAIT_MAX" ]; then
            qlog "attente $tag: --wait-max ${WAIT_MAX}s atteint — entrée abandonnée, arrêt du runner"
            return 4
        fi
        nap "$POLL_SEC"; waited=$((waited + POLL_SEC))
    done
}

# ---- archivage ---------------------------------------------------------------------
archive_out() { # $1=tag $2=dossier -> 0 ok (ou absent), 1 échec mv
    local tag="$1" out="$2" stamp dest n
    [ -d "$out" ] || { qlog "aucun dossier $out à archiver (session refusée avant création)"; return 0; }
    mkdir -p "$SESSIONS_DIR" || return 1
    stamp=$(date +%Y%m%d-%H%M)
    dest="$SESSIONS_DIR/$stamp-$tag"; n=2
    while [ -e "$dest" ]; do dest="$SESSIONS_DIR/$stamp-$tag-$n"; n=$((n + 1)); done
    if mv "$out" "$dest"; then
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
run_fair() { # $1=index d'entrée -> code retour de la session fair
    local i="$1" tag="${E_TAG[$1]}"
    env B_MD5="${E_MD5[$i]}" B_SIZE="${E_SIZE[$i]}" EXPECT_B_ID="$tag" \
        AA_NOISE_FILE="$AA_NOISE_FILE" FAIR_VPAD_FILE="$FAIR_VPAD_FILE" \
        OUT="$PROOF_DIR/fair-session-$tag" \
        "$FAIR_SESSION" --require-aa --match-draws 10 \
        --order "${E_ORDER[$i]}" "${E_SRC[$i]}" "$tag" >>"$QLOG" 2>&1 &
    CHILD_PID=$!
    wait "$CHILD_PID"; local rc=$?
    CHILD_PID=""
    return "$rc"
}

# ---- dry-run : plan seul, zéro contact, zéro écriture -------------------------------
dry_run_plan() {
    parse_queue || return 2
    local lk="?" fa="?" i tag out fout frc
    printf 'DRY-RUN queue-runner — AUCUN contact console/SMB, aucun verrou pris, aucune écriture\n'
    printf '  file: %s (%s entrées) stop-on=%s poll=%ss wait-max=%ss\n' \
        "$QUEUE_FILE" "${#E_TAG[@]}" "$STOP_ON_ARG" "$POLL_SEC" "$WAIT_MAX"
    printf '  fair: %s\n' "${FAIR_SESSION:-INTROUVABLE (FAIR_SESSION= à poser)}"
    printf '  AA_NOISE_FILE=%s (%s)\n' "$AA_NOISE_FILE" \
        "$([ -r "$AA_NOISE_FILE" ] && echo présent || echo ABSENT — --require-aa refusera)"
    printf '  FAIR_VPAD_FILE=%s\n' "${FAIR_VPAD_FILE:-<vide → WALK_SCHED inline du script fair>}"
    if [ -r "$LOCK" ]; then
        read -r lk fa < <(lock_scan)
        local fact="non"; [ "$fa" = 1 ] && fact="oui"
        printf '  verrou (lecture seule): dernière action=%s forge/lego actif=%s | dernière ligne: %s\n' \
            "$lk" "$fact" "$(tail -n 1 "$LOCK" 2>/dev/null)"
        local gateinfo
        if [ "$fa" = 1 ]; then
            gateinfo="FERMÉE — ligne forge/lego active, le runner attendrait"
        elif [ "$lk" = free ]; then
            gateinfo="ouverte sur le journal (free en tête, aucun forge/lego actif)"
        else
            gateinfo="fermée — dernière action: $lk"
        fi
        printf '  porte (info, flock non testé en dry-run): %s\n' "$gateinfo"
    else
        printf '  verrou: ABSENT (%s) — le runner réel refuserait\n' "$LOCK"
    fi
    for i in "${!E_TAG[@]}"; do
        tag="${E_TAG[$i]}"; out="$PROOF_DIR/fair-session-$tag"
        printf '  [%s/%s] tag=%s order=%s source=%s\n' "$((i + 1))" "${#E_TAG[@]}" \
            "$tag" "${E_ORDER[$i]}" "${E_SRC[$i]}"
        printf '      B_MD5=%s B_SIZE=%s EXPECT_B_ID=%s OUT=%s\n' \
            "${E_MD5[$i]}" "${E_SIZE[$i]:-?}" "$tag" "$out"
        printf '      commande: B_MD5=… B_SIZE=… EXPECT_B_ID=%s AA_NOISE_FILE=… %s --require-aa --match-draws 10 --order %s %s %s\n' \
            "$tag" "${FAIR_SESSION:-<fair>}" "${E_ORDER[$i]}" "${E_SRC[$i]}" "$tag"
        printf '      porte: aucun forge/lego actif + free postérieur à la session précédente + flock libre ; archivage mv → %s/<AAAAMMJJ-HHMM>-%s avant la suivante\n' \
            "$SESSIONS_DIR" "$tag"
        if [ -n "$FAIR_SESSION" ] && [ -x "$FAIR_SESSION" ]; then
            printf '      pré-contrôle fair --dry-run (fichiers locaux seuls) :\n'
            fout=$(env B_MD5="${E_MD5[$i]}" B_SIZE="${E_SIZE[$i]}" EXPECT_B_ID="$tag" \
                AA_NOISE_FILE="$AA_NOISE_FILE" FAIR_VPAD_FILE="$FAIR_VPAD_FILE" OUT="$out" \
                "$FAIR_SESSION" --dry-run --require-aa --match-draws 10 \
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
    command -v flock >/dev/null || { echo "REFUS: flock absent du PATH" >&2; exit 2; }
    command -v python3 >/dev/null || { echo "REFUS: python3 absent du PATH" >&2; exit 2; }
    [ -r "$LOCK" ] || { qlog "REFUS: journal illisible: $LOCK"; exit 2; }
    mkdir -p "$(dirname "$QLOG")" "$(dirname "$RUNLOCK")" "$SESSIONS_DIR" \
        || { echo "REFUS: dossiers de journalisation illisibles (QLOG/RUNLOCK/SESSIONS)" >&2; exit 3; }
    exec 7>>"$RUNLOCK" || { qlog "REFUS: impossible d'ouvrir $RUNLOCK"; exit 2; }
    flock -n 7 || { qlog "REFUS: un autre queue-runner est actif ($RUNLOCK verrouillé) — une seule file à la fois"; exit 3; }
    snap_lock
    mirror_lock start
    qlog "START file=$QUEUE_FILE entrées=${#E_TAG[@]} stop-on=$STOP_ON_ARG poll=${POLL_SEC}s wait-max=${WAIT_MAX}s fair=$FAIR_SESSION"
    qlog "AA_NOISE_FILE=$AA_NOISE_FILE FAIR_VPAD_FILE=${FAIR_VPAD_FILE:-<inline>}"
    local LAST_OFF=-1 i tag out rc verdict class grc any_refused=0 done_n=0
    for i in "${!E_TAG[@]}"; do
        tag="${E_TAG[$i]}"; out="$PROOF_DIR/fair-session-$tag"
        if [ -d "$out" ]; then
            qlog "dossier résiduel $out présent avant $tag — archivage avant relance (le script fair le réécrirait)"
            archive_out "$tag" "$out" || exit 3
        fi
        wait_gate "$tag" "$LAST_OFF"; grc=$?
        [ "$grc" = 0 ] || { qlog "FIN anticipée à la porte de $tag (code $grc)"; exit "$grc"; }
        mirror_lock "avant-$tag"
        qlog "LANCEMENT $tag: source=${E_SRC[$i]} order=${E_ORDER[$i]} md5=${E_MD5[$i]} size=${E_SIZE[$i]:-?}"
        run_fair "$i"; rc=$?
        LAST_OFF=$(stat -c %s "$LOCK" 2>/dev/null || echo 0)
        mirror_lock "après-$tag"
        verdict=$(verdict_of "$out")
        case "$rc" in
            0) case "$verdict" in
                   rejete) class=rejete ;;
                   invalide) class=invalide ;;
                   *) class=ok ;;
               esac ;;
            4) class=invalide ;;
            2) class=refused ;;
            3) class=alarm ;;
            *) class=abort ;;
        esac
        qlog "RÉSULTAT $tag rc=$rc verdict=${verdict:-?} classe=$class"
        archive_out "$tag" "$out" || exit 3
        done_n=$((done_n + 1))
        case "$class" in
            alarm)   qlog "STOP: restauration non prouvée (session rc=3) — restaurer à la main, ne pas relancer"; exit 3 ;;
            abort)   qlog "STOP: session avortée (rc=$rc) — file interrompue"; exit 1 ;;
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
    done
    qlog "FIN file terminée: $done_n/${#E_TAG[@]} entrées exécutées"
    [ "$any_refused" = 1 ] && exit 2
    exit 0
}

if [ "$DRY_RUN" = 1 ]; then
    dry_run_plan; exit $?
fi
main
