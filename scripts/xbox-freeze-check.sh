#!/usr/bin/env bash
# xbox-freeze-check.sh — gel des scripts de session (OUTILLAGE/GOUVERNANCE).
# Parade INCIDENT-0712 : un script édité pendant son exécution a perdu un
# créneau. Ce contrôle vérifie, pour chaque script de session connu et
# chaque copie existante, que le fichier est stable depuis N secondes,
# que son md5 est celui attendu et que `bash -n` passe.
#
#   exit 0 = gelé        (stable, md5 attendu, syntaxe OK)
#   exit 2 = modifié/mouvant/absent/syntaxe invalide (motif sur stdout)
#   exit 3 = md5 inattendu (prime sur 2)
#   exit 1 = --watch-until : modification détectée pendant la fenêtre
#
# --watch-until HH:MM[:SS] : garde-fou PASSIF. Boucle légère qui journalise
# une ALERTE si un script change avant l'heure donnée (fenêtre visée
# 10:00–11:10, sessions 10:05→10:21 et 10:50→11:06). Il ne bloque personne,
# ne verrouille rien : c'est une alerte, pas un verrou.
#
# Usage : xbox-freeze-check.sh [--stable SEC] [--watch-until HH:MM[:SS]]
#                               [--poll SEC] [--log FILE]
#   --stable SEC   ancienneté minimale du mtime (déf. 300 ; 0 = md5 seul)
#   --poll SEC     pas de boucle --watch-until (déf. 5)
#   --log FILE     journal du watch (déf. $FREEZE_LOG ou
#                  /root/Dev/ps3/xbox-proof/logs/freeze-watch.log)
# Env : FREEZE_FAIR_SRC / FREEZE_PIXEL_SRC (chemins, tests),
#       FREEZE_FAIR_MD5 / FREEZE_PIXEL_MD5 (md5 attendus, re-gel),
#       FREEZE_LOG.
# Copies cherchées (toutes les existantes, doublons dédupliqués) :
#   $FREEZE_*_SRC, dossier du script, xbox-proof/scripts (prod),
#   moteur/ps3base2/scripts, moteur/scripts.
set -uo pipefail
export LC_ALL=C

FAIR_NAME=xbox-fair-ab-session.sh
PIXEL_NAME=xbox-pixel-campaign.sh
FAIR_MD5_EXP=${FREEZE_FAIR_MD5:-ff4e9d51c90b794c724d4def5c556d0e}
PIXEL_MD5_EXP=${FREEZE_PIXEL_MD5:-2dd40e934520b6afee72c52791e5a0cf}
HERE=$(cd "$(dirname "$0")" && pwd)
STABLE=300; WATCH_UNTIL=""; POLL=5
LOG=${FREEZE_LOG:-/root/Dev/ps3/xbox-proof/logs/freeze-watch.log}

usage() {
    sed -n '2,30p' "$0" | sed 's/^# \{0,1\}//'
}

while [ $# -gt 0 ]; do
    case $1 in
        --stable)      [ $# -ge 2 ] || { echo "ERREUR: --stable sans valeur" >&2; exit 2; }
                       STABLE=$2; shift 2 ;;
        --watch-until) [ $# -ge 2 ] || { echo "ERREUR: --watch-until sans valeur" >&2; exit 2; }
                       WATCH_UNTIL=$2; shift 2 ;;
        --poll)        [ $# -ge 2 ] || { echo "ERREUR: --poll sans valeur" >&2; exit 2; }
                       POLL=$2; shift 2 ;;
        --log)         [ $# -ge 2 ] || { echo "ERREUR: --log sans valeur" >&2; exit 2; }
                       LOG=$2; shift 2 ;;
        -h|--help)     usage; exit 0 ;;
        *)             echo "ERREUR: argument inconnu: $1" >&2; usage >&2; exit 2 ;;
    esac
done
case $STABLE in (*[!0-9]*|'') echo "ERREUR: --stable non numérique: $STABLE" >&2; exit 2;; esac
case $POLL in (*[!0-9]*|'') echo "ERREUR: --poll non numérique: $POLL" >&2; exit 2;; esac
[ "$POLL" -ge 1 ] || POLL=1

# --- résolution des copies ----------------------------------------------------
# Affiche les chemins existants (dédup. canonique) pour un nom donné ;
# $1 = nom, $2 = override éventuel (vide = aucun).
resolve() {
    local name=$1 ovr=${2:-} p canon seen=""
    local cands=()
    if [ -n "${FREEZE_FAIR_SRC:-}${FREEZE_PIXEL_SRC:-}" ]; then
        [ -n "$ovr" ] && [ -f "$ovr" ] && printf '%s\n' "$(readlink -f -- "$ovr" 2>/dev/null || echo "$ovr")"
        return 0
    fi
    [ -n "$ovr" ] && cands+=("$ovr")
    cands+=("$HERE/$name"
        "/root/Dev/ps3/xbox-proof/scripts/$name"
        "/root/Dev/ps3/moteur/ps3base2/scripts/$name"
        "/root/Dev/ps3/moteur/scripts/$name")
    for p in "${cands[@]}"; do
        [ -f "$p" ] || continue
        canon=$(readlink -f -- "$p" 2>/dev/null || echo "$p")
        case " $seen " in (*" $canon "*) continue;; esac
        seen="$seen $canon"
        printf '%s\n' "$canon"
    done
}

md5_of() { md5sum -- "$1" 2>/dev/null | cut -d' ' -f1; }

# En test (FREEZE_*_SRC défini) : seule la copie désignée est contrôlée.
test_mode() { [ -n "${FREEZE_FAIR_SRC:-}${FREEZE_PIXEL_SRC:-}" ]; }

# --- contrôle d'un fichier : 0 OK, 2 mouvant/absent/syntaxe, 3 md5 ------------
check_file() {
    local path=$1 exp=$2 now mt age got rc
    now=$(date +%s); mt=$(stat -c %Y -- "$path" 2>/dev/null) || mt=""
    if [ -z "$mt" ]; then
        printf 'KO absent/illisible: %s\n' "$path"; return 2
    fi
    age=$((now - mt))
    got=$(md5_of "$path")
    if [ "$got" != "$exp" ]; then
        printf 'KO md5 inattendu: %s md5=%s attendu=%s (modifié il y a %ss)\n' \
            "$path" "${got:-?}" "$exp" "$age"
        return 3
    fi
    if [ "$age" -lt "$STABLE" ]; then
        printf 'KO mouvant: %s modifié il y a %ss (< stable %ss)\n' "$path" "$age" "$STABLE"
        return 2
    fi
    if ! bash -n "$path" 2>/dev/null; then
        printf 'KO syntaxe: %s bash -n échoue (md5 pourtant = %s)\n' "$path" "$exp"
        return 2
    fi
    printf 'OK gelé: %s (inchangé depuis %ss, md5=%s)\n' "$path" "$age" "$got"
    return 0
}

check_all() {
    local worst=0 rc f n=0
    while IFS= read -r f; do
        [ -n "$f" ] || continue; n=$((n+1))
        check_file "$f" "$FAIR_MD5_EXP"; rc=$?
        [ $rc -gt $worst ] && worst=$rc
    done < <(resolve "$FAIR_NAME" "${FREEZE_FAIR_SRC:-}")
    if [ -n "${FREEZE_FAIR_SRC:-}" ] && [ ! -f "$FREEZE_FAIR_SRC" ]; then
        printf 'KO absent: %s (FREEZE_FAIR_SRC)\n' "$FREEZE_FAIR_SRC"; worst=2; n=$((n+1))
    fi
    while IFS= read -r f; do
        [ -n "$f" ] || continue; n=$((n+1))
        check_file "$f" "$PIXEL_MD5_EXP"; rc=$?
        [ $rc -gt $worst ] && worst=$rc
    done < <(resolve "$PIXEL_NAME" "${FREEZE_PIXEL_SRC:-}")
    if [ -n "${FREEZE_PIXEL_SRC:-}" ] && [ ! -f "$FREEZE_PIXEL_SRC" ]; then
        printf 'KO absent: %s (FREEZE_PIXEL_SRC)\n' "$FREEZE_PIXEL_SRC"; worst=2; n=$((n+1))
    fi
    if [ "$n" -eq 0 ]; then
        printf 'KO absent: aucun script de session trouvé\n'; return 2
    fi
    case $worst in
        0) printf 'FREEZE OK: %s copie(s), stable >= %ss, md5 attendus\n' "$n" "$STABLE" ;;
        3) printf 'FREEZE KO (exit 3): md5 inattendu — voir motifs ci-dessus\n' ;;
        *) printf 'FREEZE KO (exit 2): fichier(s) mouvant(s)/absent(s)/syntaxe — voir motifs\n' ;;
    esac
    return $worst
}

# --- watch passif ---------------------------------------------------------------
jlog() {
    local line; line="[$(date '+%F %T')] $*"
    mkdir -p "$(dirname -- "$LOG")" 2>/dev/null
    printf '%s\n' "$line" >> "$LOG" 2>/dev/null
    printf '%s\n' "$line"
}

watch() {
    local until=$WATCH_UNTIL target now
    case $until in
        ([0-9][0-9]:[0-9][0-9]|[0-9][0-9]:[0-9][0-9]:[0-9][0-9]) ;;
        (*) echo "ERREUR: --watch-until attend HH:MM[:SS], reçu: $until" >&2; return 2 ;;
    esac
    now=$(date +%s)
    target=$(date -d "today $until" +%s 2>/dev/null) || target=""
    if [ -z "$target" ] || [ "$target" -le "$now" ]; then
        echo "ERREUR: --watch-until $until déjà passé aujourd'hui" >&2; return 2
    fi
    # Base de référence : md5+mtime de chaque copie existante.
    declare -A base=()
    local f snap
    while IFS= read -r f; do
        [ -n "$f" ] || continue
        snap="$(md5_of "$f")/$(stat -c %Y -- "$f" 2>/dev/null)"
        base["$f"]=$snap
    done < <({ resolve "$FAIR_NAME" "${FREEZE_FAIR_SRC:-}"; resolve "$PIXEL_NAME" "${FREEZE_PIXEL_SRC:-}"; })
    if [ "${#base[@]}" -eq 0 ]; then
        jlog "FREEZE-WATCH ERREUR aucun script trouvé (watch-until=$until)"
        return 2
    fi
    jlog "FREEZE-WATCH START until=$until (${#base[@]} copie(s), poll=${POLL}s, stable=$STABLE) — garde-fou passif, aucun blocage"
    while :; do
        now=$(date +%s)
        if [ "$now" -ge "$target" ]; then
            jlog "FREEZE-WATCH END propre until=$until — aucun changement détecté"
            return 0
        fi
        for f in "${!base[@]}"; do
            if [ ! -f "$f" ]; then
                jlog "ALERTE FREEZE: $f SUPPRIMÉ/absent pendant la fenêtre (until=$until)"
                return 1
            fi
            snap="$(md5_of "$f")/$(stat -c %Y -- "$f" 2>/dev/null)"
            if [ "$snap" != "${base[$f]}" ]; then
                jlog "ALERTE FREEZE: $f MODIFIÉ pendant la fenêtre (avant: ${base[$f]} après: $snap) until=$until"
                return 1
            fi
        done
        sleep "$POLL"
    done
}

if [ -n "$WATCH_UNTIL" ]; then
    watch; exit $?
fi
check_all; exit $?
