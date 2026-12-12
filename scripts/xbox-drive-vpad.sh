#!/usr/bin/env bash
# Génère le vpad.txt de la phase conduite 60 s (docs/perf/DRIVE-PROTOCOL.md).
# NE modifie PAS xbox-fair-ab-session.sh : le fichier produit s'utilise via
# FAIR_VPAD_FILE= des scripts existants, ou vpad-push.sh en session manuelle.
#
# Usage :
#   xbox-drive-vpad.sh [--dry-run] [--walk-then-drive|--walk-only]
#                      [--extra '<entrées>'] [--out <fichier>]
#   --dry-run          affiche la séquence et les fenêtres, n'écrit rien
#   --walk-then-drive  60 s de marche puis 60 s de conduite, une manche
#   --walk-only        'ly-@0.20:62' historique (témoin de comparaison)
#   --extra '<entrées>' entrées supplémentaires figées au plan (ex. 'lx-@20.00:1.50')
#   --out <fichier>    fichier de sortie (défaut : ./vpad-drive.txt, ou
#                      $DRIVE_VPAD_OUT) ; ligne unique, sans newline final
# Plan conduit : triangle@0.20:0.60 (monter), r2@1.20:62 (accélération).
# Plan combiné : ly-@0.20:62, triangle@63.00:0.60, r2@64.50:62.
# Codes retour : 0 ok ; 2 usage/argument invalide (rien écrit).
set -uo pipefail
export LC_ALL=C

MODE=drive
DRY_RUN=0
EXTRA=""
OUT="${DRIVE_VPAD_OUT:-./vpad-drive.txt}"

while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        --walk-then-drive) MODE=walkdrive ;;
        --walk-only) MODE=walkonly ;;
        --extra) EXTRA="${2:?--extra attend une séquence '<bouton>@<t>:<durée>'[,…]}"; shift ;;
        --extra=*) EXTRA="${1#--extra=}" ;;
        --out) OUT="${2:?--out attend un chemin de fichier}"; shift ;;
        --out=*) OUT="${1#--out=}" ;;
        -h|--help) awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"; exit 0 ;;
        *) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
    esac
    shift
done

# Validation dans le shell principal (un exit dans $(…) serait perdu).
if [ -n "$EXTRA" ]; then
    printf '%s' "$EXTRA" | grep -qE '^[a-z0-9+-]+@[0-9]+(\.[0-9]+)?:[0-9]+(\.[0-9]+)?(,[a-z0-9+-]+@[0-9]+(\.[0-9]+)?:[0-9]+(\.[0-9]+)?)*$' \
        || { echo "--extra invalide: '$EXTRA' (format <bouton>@<t>:<durée>[,…])" >&2; exit 2; }
fi

add_extra() { # $1=séquence de base -> base + EXTRA (déjà validée ci-dessus)
    if [ -n "$EXTRA" ]; then printf '%s,%s' "$1" "$EXTRA"; else printf '%s' "$1"; fi
}

case "$MODE" in
    drive)
        PLAN=$(add_extra 'triangle@0.20:0.60,r2@1.20:62')
        WIN="conduite [t_inj+6.40 ; t_inj+63.20] (r2@1.20 + garde 5.20 s, hold 62 s)" ;;
    walkdrive)
        PLAN=$(add_extra 'ly-@0.20:62,triangle@63.00:0.60,r2@64.50:62')
        WIN="marche [t_inj+5.20 ; t_inj+62.20], conduite [t_inj+69.70 ; t_inj+126.50]" ;;
    walkonly)
        PLAN=$(add_extra 'ly-@0.20:62')
        WIN="marche [t_inj+5.20 ; t_inj+62.20] (historique)" ;;
    *) echo "mode invalide: $MODE" >&2; exit 2 ;;
esac

if [ "$DRY_RUN" = 1 ]; then
    echo "xbox-drive-vpad --dry-run : aucun fichier écrit, aucun contact console"
    echo "  mode    : $MODE"
    echo "  séquence: $PLAN"
    echo "  fenêtres: $WIN   (t_inj = ligne 'input: vpad file: …' du log)"
    echo "  sortie prévue : $OUT"
    exit 0
fi

# Fichier durable uniquement : jamais de /tmp (contrainte dépôt console).
case "$OUT" in
    /tmp/*|/tmp) echo "refus: --out sous /tmp interdit (durable uniquement): $OUT" >&2; exit 2 ;;
esac
mkdir -p "$(dirname "$OUT")" || exit 2
printf '%s' "$PLAN" > "$OUT" || exit 2
echo "vpad.txt généré: $OUT"
echo "  séquence: $PLAN"
echo "  fenêtres: $WIN"
