#!/usr/bin/env bash
# pre-session-smoke.sh — lanceur unique pré-session (docs/perf/SMOKE.md).
# En une commande : (a) bash -n des .sh modifiés (git), (b) tests garde de
# tour + garde-charge, (c) xbox-hist-verify ARMABLE sur --dll (flux),
# (d) xbox-share-audit exit 0, (e) md5 du script de prod, (f) console libre
# >=300 s (journal seul, xbox-turn-guard.sh en --dry-run). Aucun run, aucun
# contact console au-delà de la lecture du journal et du partage.
# Sortie : OK/KO par contrôle, GO (exit 0) / NO-GO (exit 1).
#
# Usage : pre-session-smoke.sh --dll <smb:_candidates/gta/<nom>.dll|chemin>
#                             [--owner gta|lego] [--dry]
#   --dry : plan seul, aucun contrôle exécuté, aucun réseau (exit 0).
# Env : SMOKE_PROD_SCRIPT, SMOKE_PROD_MD5 (tests) ; SMB_AUTH suit share-audit.
set -uo pipefail
export LC_ALL=C

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
PROD_SCRIPT="${SMOKE_PROD_SCRIPT:-/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh}"
PROD_MD5="${SMOKE_PROD_MD5:-c79ef84f6fb1ba984d6c8dfd96104e18}"

usage() {
    cat <<'EOF'
Usage : pre-session-smoke.sh --dll <DLL> [--owner gta|lego] [--dry]
  --dll <v>   DLL ciblée : smb:_candidates/gta/<nom>.dll, nom nu, chemin local ou -
  --owner <o> propriétaire du tour pour (f) : gta (défaut) ou lego
  --dry       plan seul : aucun contrôle exécuté, aucun contact réseau/console
Contrôles : a bash -n (.sh modifiés) · b test_xbox_turn_guard +
test_xbox_fair_charge_guard · c xbox-hist-verify ARMABLE · d xbox-share-audit
(exit 0) · e md5 script de prod · f console libre >=300 s (journal seul).
GO = exit 0, NO-GO = exit 1, usage = exit 2.
EOF
}

DLL=""; DRY=0; OWNER=gta
while [ $# -gt 0 ]; do
    case "$1" in
        --dll) shift; [ $# -gt 0 ] || { echo "--dll: valeur manquante" >&2; exit 2; }; DLL="$1" ;;
        --dll=*) DLL="${1#--dll=}" ;;
        --owner) shift; [ $# -gt 0 ] || { echo "--owner: valeur manquante" >&2; exit 2; }; OWNER="$1" ;;
        --owner=*) OWNER="${1#--owner=}" ;;
        --dry) DRY=1 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "option inconnue: $1" >&2; usage >&2; exit 2 ;;
    esac
    shift
done
case "$OWNER" in gta|lego) ;; *)
    echo "--owner invalide: $OWNER (gta|lego)" >&2; exit 2 ;;
esac

find_tool() { # $1=nom -> chemin ou rc 1 (fail-closed)
    local n="$1" d
    for d in "$SCRIPT_DIR" "/root/Dev/ps3/moteur/ps3base2/scripts" "/root/Dev/ps3/xbox-proof/scripts"; do
        if [ -f "$d/$n" ]; then printf '%s\n' "$d/$n"; return 0; fi
    done
    return 1
}

FAILS=0
report() { # $1=libellé $2=OK|KO $3=détail
    if [ "$2" = OK ]; then printf 'OK  %-46s %s\n' "$1" "${3:-}"
    else printf 'KO  %-46s %s\n' "$1" "${3:-}"; FAILS=$((FAILS+1)); fi
}
tail_out() { printf '%s\n' "$1" | tail -n 15 >&2; }

# (a) liste des .sh modifiés (git, local) — réutilisée par --dry.
REPO=$(git -C "$SCRIPT_DIR" rev-parse --show-toplevel 2>/dev/null || true)
MOD_SH=""
if [ -n "$REPO" ]; then
    MOD_SH=$( { git -C "$REPO" diff --name-only HEAD; git -C "$REPO" ls-files -m -o --exclude-standard; } 2>/dev/null | grep '\.sh$' | sort -u || true )
fi

if [ "$DRY" = 1 ]; then
    echo "DRY-RUN — plan (aucun contrôle exécuté, aucun contact réseau/console) :"
    if [ -n "$MOD_SH" ]; then printf '%s\n' "$MOD_SH" | sed 's/^/DRY (a) bash -n /'
    else echo "DRY (a) bash -n <aucun .sh modifié détecté>"; fi
    echo "DRY (b) bash test_xbox_turn_guard.sh ; bash test_xbox_fair_charge_guard.sh"
    echo "DRY (c) python3 xbox-hist-verify.py ${DLL:-<--dll requis>}"
    echo "DRY (d) bash xbox-share-audit.sh"
    echo "DRY (e) md5sum $PROD_SCRIPT == ${PROD_MD5:0:8}…"
    echo "DRY (f) turn_guard_check $OWNER --dry-run (journal console.lock seul)"
    echo "DRY-RUN terminé — GO fictif (exit 0), rien n'a été vérifié."
    exit 0
fi

echo "pre-session-smoke — DLL=${DLL:-<aucune>} owner=$OWNER (aucun run)"

# (a) bash -n sur les scripts de session modifiés.
if [ -z "$REPO" ]; then
    report "(a) bash -n scripts modifiés" KO "dépôt git introuvable depuis $SCRIPT_DIR"
elif [ -z "$MOD_SH" ]; then
    report "(a) bash -n scripts modifiés" OK "aucun .sh modifié"
else
    n=0; bad=0; first=""
    while IFS= read -r f; do
        [ -n "$f" ] || continue
        n=$((n+1))
        if ! err=$(bash -n "$REPO/$f" 2>&1); then
            bad=$((bad+1)); [ -n "$first" ] || first="$f: $err"
        fi
    done <<< "$MOD_SH"
    if [ "$bad" = 0 ]; then report "(a) bash -n scripts modifiés" OK "$n fichier(s)"
    else report "(a) bash -n scripts modifiés" KO "$bad/$n en échec — premier: $first"; fi
fi

# (b) gardes de tour et de charge (tests synthétiques, locaux).
for t in test_xbox_turn_guard.sh test_xbox_fair_charge_guard.sh; do
    if ! TP=$(find_tool "$t"); then
        report "(b) $t" KO "introuvable (fail-closed)"; continue
    fi
    out=$(timeout 180 bash "$TP" 2>&1); rc=$?
    if [ "$rc" = 0 ]; then
        nc=$(printf '%s\n' "$out" | grep -c '^ok ' || true)
        report "(b) $t" OK "${nc:-?} cas, exit 0"
    else
        report "(b) $t" KO "exit=$rc"; tail_out "$out"
    fi
done

# (c) sonde armable dans la DLL ciblée (flux, exit 0 = ARMABLE).
if [ -z "$DLL" ]; then
    report "(c) xbox-hist-verify ARMABLE" KO "--dll requis (smb:_candidates/gta/<nom>.dll)"
elif ! HV=$(find_tool xbox-hist-verify.py); then
    report "(c) xbox-hist-verify ARMABLE" KO "xbox-hist-verify.py introuvable"
else
    out=$(timeout 600 python3 "$HV" "$DLL" 2>&1); rc=$?
    verdict=$(printf '%s\n' "$out" | sed -n 's/^Verdict : \([A-Z]*\).*/\1/p' | tail -n 1)
    if [ "$rc" = 0 ]; then report "(c) xbox-hist-verify ARMABLE" OK "${verdict:-ARMABLE} — $DLL"
    else report "(c) xbox-hist-verify ARMABLE" KO "exit=$rc verdict=${verdict:-?}"; tail_out "$out"; fi
fi

# (d) partage conforme (audit lecture seule, exit 0 exigé).
if ! SA=$(find_tool xbox-share-audit.sh); then
    report "(d) xbox-share-audit exit 0" KO "introuvable (fail-closed)"
else
    out=$(timeout 900 bash "$SA" 2>&1); rc=$?
    if [ "$rc" = 0 ]; then
        conf=$(printf '%s\n' "$out" | grep 'CONFORME' | tail -n 1)
        report "(d) xbox-share-audit exit 0" OK "${conf:-exit 0}"
    else
        report "(d) xbox-share-audit exit 0" KO "exit=$rc"; tail_out "$out"
    fi
fi

# (e) script de prod (copie exécutée durable) : md5 figé.
if [ ! -r "$PROD_SCRIPT" ]; then
    report "(e) md5 script de prod" KO "illisible: $PROD_SCRIPT"
else
    got=$(md5sum "$PROD_SCRIPT" 2>/dev/null | awk '{print $1}')
    if [ "$got" = "$PROD_MD5" ]; then report "(e) md5 script de prod" OK "md5=$got"
    else report "(e) md5 script de prod" KO "md5=${got:-?} (attendu $PROD_MD5)"; fi
fi

# (f) console libre >=300 s : journal seul, garde en --dry-run (aucun verrou).
if ! G=$(find_tool xbox-turn-guard.sh); then
    report "(f) console libre >=300 s" KO "xbox-turn-guard.sh introuvable"
else
    out=$(bash -c '. "$1"; shift; turn_guard_check "$@"' _ "$G" "$OWNER" --dry-run 2>&1); rc=$?
    if [ "$rc" = 0 ]; then report "(f) console libre >=300 s" OK "$out"
    else report "(f) console libre >=300 s" KO "$out"; fi
fi

if [ "$FAILS" = 0 ]; then echo "GO — tous les contrôles OK (session autorisée)"; exit 0; fi
echo "NO-GO — $FAILS contrôle(s) KO (session refusée)"; exit 1
