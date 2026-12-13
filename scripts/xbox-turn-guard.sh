#!/usr/bin/env bash
# xbox-turn-guard.sh — garde d'alternance des tours console (bibliothèque à sourcer).
# Règles de tour : voir docs/perf/TURN-RULES.md.
#   - tour OK UNIQUEMENT si la console est libre depuis >= 300 s (5 min)
#     après le dernier « free » de console.lock, quel que soit son
#     détenteur (lego, forge ou gta) : toujours laisser une autre équipe
#     prendre la console pendant ces 5 min (ex. après un free LEGO,
#     le créneau suivant revient à forge ; mirror-lite seulement si
#     forge n'a pas pris dans les 5 min). L'ancienne règle « autre
#     équipe a pris puis rendu free ⇒ OK immédiat » est SUPPRIMÉE ;
#   - sinon refus définitif (exit 2), avant verrou et contact console/SMB.
# Aucun override : le fichier console-turn-override n'est ni lu ni consommé
# (mécanisme supprimé, un refus de tour est définitif). Aucune variable
# d'environnement ne contourne la garde. À sourcer par les scripts de
# session AVANT toute prise de verrou et avant tout contact console/SMB.
# Si le verrou (flock -n) est pris malgré tout, le script de session
# s'arrête proprement : aucun retry, aucune rafle du tour d'un autre.
#
# API :
#   turn_guard_check <owner>     # owner = lego|gta ; exit 2 si refus (appelé en tête)
#   turn_guard_check gta --dry-run   # affiche le tour calculé, ne prend rien
#   TURN_DRY=1 turn_guard_check gta  # idem (--dry-run ⇔ TURN_DRY=1)
#
# Env de test uniquement :
#   TURN_LOCK_FILE   (défaut /root/Dev/ps3/console.lock)
#   TURN_EVENTS_FILE (défaut /root/Dev/ps3/console-events.log)
#   TURN_NOW_EPOCH   horloge figée pour les tests

: "${TURN_LOCK_FILE:=/root/Dev/ps3/console.lock}"
: "${TURN_EVENTS_FILE:=/root/Dev/ps3/console-events.log}"

# Attente minimale de console libre après TOUT free (secondes), quel
# que soit le détenteur qui a rendu la console.
# Fixée ici au sourçage : aucun réglage par l'environnement.
TURN_FREE_WAIT_SECS=300

turn_guard_now() {
    if [ -n "${TURN_NOW_EPOCH:-}" ]; then
        printf '%s' "$TURN_NOW_EPOCH"
    else
        date +%s
    fi
}

# Dernière ligne non vide et non commentée du journal (vide si aucune).
turn_guard_last_content_line() {
    local f="$1" line last=''
    [ -r "$f" ] || return 0
    while IFS= read -r line || [ -n "$line" ]; do
        case "$line" in
            ''|'#'*) continue ;;
            *[![:space:]]) last="$line" ;;
        esac
    done < "$f"
    printf '%s' "$last"
}

# Dernier détenteur calculé : PRÉFÉRENCE stricte à la parenthèse
# « (lego|forge|gta …) » du dernier « free » ; repli sur la dernière ligne
# lego|forge|gta avant ce free seulement si la parenthèse est absente.
# Vide si inconnu.
turn_guard_last_holder() {
    local f="$1" line holder='' seg_holder='' word paren='' inner=''
    [ -r "$f" ] || return 0
    while IFS= read -r line || [ -n "$line" ]; do
        case "$line" in
            ''|'#'*) continue ;;
        esac
        case "$line" in
            free\ *|free)
                paren=''
                case "$line" in
                    *\(*\))
                        inner="${line#*\(}"; inner="${inner%%\)*}"
                        paren="${inner%% *}"
                        case "$paren" in lego|forge|gta) ;; *) paren='' ;; esac
                        ;;
                esac
                if [ -n "$paren" ]; then holder="$paren"; else holder="$seg_holder"; fi
                seg_holder=''
                ;;
            lego*|forge*|gta*)
                word="${line%% *}"
                case "$word" in lego|forge|gta) seg_holder="$word" ;; esac
                ;;
        esac
    done < "$f"
    printf '%s' "$holder"
}

# Epoch du champ 2 (horodatage ISO) d'une ligne « free ... » ; vide si illisible.
turn_guard_free_epoch() { # $1=ligne free
    local ts ep
    ts=$(printf '%s' "$1" | awk '{print $2}')
    [ -n "$ts" ] || return 0
    ep=$(date -d "$ts" +%s 2>/dev/null) || return 0
    case "$ep" in ''|*[!0-9-]*) ;; *) printf '%s' "$ep" ;; esac
}

# Trace un refus dans le journal d'événements (jamais dans console.lock).
turn_guard_trace_refusal() { # $1=owner $2=dernier_détenteur $3=motif
    local ts
    ts=$(date -Is)
    printf '[%s] tour-refus owner=%s dernier_detenteur=%s motif=%s\n' \
        "$ts" "${1:-?}" "${2:-inconnu}" "$3" >> "$TURN_EVENTS_FILE" 2>/dev/null || true
}

# Garde principal. Appelé avant toute prise de verrou / contact console.
#   turn_guard_check <lego|gta> [--dry-run]
# Exit 2 (via exit, pas return : les scripts appelants sont en set -e/pipefail
# et le refus doit être fatal, sans déclencher de restauration) si refus.
# Aucun override ne lève un refus : libre >= 300 s depuis le dernier free.
# En --dry-run / TURN_DRY=1 : affiche le tour calculé et le verdict,
# ne prend rien, ne contacte rien, exit 0 si le tour serait échu,
# return 2 sinon (sans exit du script appelant : voir note).
turn_guard_check() {
    local owner="${1:?turn_guard_check: owner requis (lego|gta)}" dry=0
    [ "${2:-}" = "--dry-run" ] && dry=1
    [ "${TURN_DRY:-0}" = 1 ] && dry=1
    local last_line last_holder allowed=0 motif="" detail="" free_epoch="" free_ago=""
    local now diff=0

    last_line=$(turn_guard_last_content_line "$TURN_LOCK_FILE")
    last_holder=$(turn_guard_last_holder "$TURN_LOCK_FILE")
    now=$(turn_guard_now)

    # owner invalide : refus fail-closed, définitif.
    case "$owner" in
        lego|gta) ;;
        *)
            motif="owner invalide: $owner (lego|gta attendu)"
            if [ "$dry" = 1 ]; then
                printf 'tour dry-run owner=%s dernier_detenteur=%s verdict=REFUS tour: console non rendue motif=%s\n' \
                    "$owner" "${last_holder:-inconnu}" "$motif"
                return 2
            fi
            turn_guard_trace_refusal "$owner" "$last_holder" "$motif"
            printf 'REFUS tour: owner=%s — tour: console non rendue (dernier_detenteur=%s ; %s)\n' \
                "$owner" "${last_holder:-inconnu}" "$motif" >&2
            exit 2
            ;;
    esac

    # (2) dernière ligne non commentée = « free … » exigée : console rendue.
    case "$last_line" in
        free\ *|free) ;;
        *)
            if [ "$dry" = 1 ]; then
                printf 'tour dry-run owner=%s dernier_detenteur=%s verdict=REFUS tour: console non rendue (%s)\n' \
                    "$owner" "${last_holder:-inconnu}" "${last_line:-<journal vide/illisible>}"
                return 2
            fi
            turn_guard_trace_refusal "$owner" "$last_holder" "console non rendue (dernière ligne non-free)"
            printf 'REFUS tour: owner=%s — tour: console non rendue (dernier_detenteur=%s ; dernière ligne : %s)\n' \
                "$owner" "${last_holder:-inconnu}" "${last_line:-<journal vide/illisible>}" >&2
            exit 2
            ;;
    esac

    # (3) horodatage du free (champ 2) : âge de la console libre.
    free_epoch=$(turn_guard_free_epoch "$last_line")
    case "$free_epoch" in
        ''|*[!0-9-]*) free_ago="" ;;
        *) free_ago=$(( now - free_epoch )) ;;
    esac

    # (4) règle de tour : console libre >= TURN_FREE_WAIT_SECS depuis le
    # dernier free, QUEL QUE SOIT le détenteur (lego, forge ou gta).
    # L'ancien cas « autre équipe a pris puis rendu free ⇒ OK immédiat »
    # est supprimé : les 5 min laissent une autre équipe prendre.
    if [ -n "$last_holder" ] && [ -n "$free_ago" ] && [ "$free_ago" -ge "$TURN_FREE_WAIT_SECS" ]; then
        allowed=1
        detail="tour: OK (>=${TURN_FREE_WAIT_SECS} s) — console libre depuis ${free_ago} s (>= ${TURN_FREE_WAIT_SECS} s) après free ${last_holder}"
    elif [ -n "$free_ago" ]; then
        detail="tour: libre depuis ${free_ago}s (<${TURN_FREE_WAIT_SECS})"
    fi

    if [ "$allowed" = 1 ]; then
        if [ "$dry" = 1 ]; then
            printf 'tour dry-run owner=%s dernier_detenteur=%s verdict=OK %s\n' \
                "$owner" "${last_holder:-inconnu}" "$detail"
        else
            printf 'tour: OK owner=%s dernier_detenteur=%s — %s\n' \
                "$owner" "${last_holder:-inconnu}" "$detail"
        fi
        return 0
    fi

    # Refus définitif : libre < 300 s depuis le dernier free (quel que
    # soit le détenteur), horodatage illisible, ou détenteur inconnu.
    if [ -z "$last_holder" ]; then
        motif="aucun détenteur antérieur lisible dans console.lock ; ${detail:-tour: libre depuis ?s (<${TURN_FREE_WAIT_SECS})}"
    elif [ -n "$free_ago" ]; then
        motif="apres free ${last_holder} il y a ${free_ago} s (< ${TURN_FREE_WAIT_SECS} s) — ${detail}"
    else
        motif="apres free ${last_holder} : horodatage illisible, libre ${TURN_FREE_WAIT_SECS} s non prouvee"
    fi
    if [ "$dry" = 1 ]; then
        printf 'tour dry-run owner=%s dernier_detenteur=%s verdict=REFUS %s motif=%s\n' \
            "$owner" "${last_holder:-inconnu}" "${detail:-tour: libre depuis ?s (<${TURN_FREE_WAIT_SECS})}" "$motif"
        return 2
    fi
    turn_guard_trace_refusal "$owner" "$last_holder" "$motif"
    printf 'REFUS tour: owner=%s — %s (dernier_detenteur=%s ; %s)\n' \
        "$owner" "${detail:-tour: libre depuis ?s (<${TURN_FREE_WAIT_SECS})}" "${last_holder:-inconnu}" "$motif" >&2
    exit 2
}
