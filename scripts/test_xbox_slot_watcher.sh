#!/usr/bin/env bash
# test_xbox_slot_watcher.sh — test factice du veilleur de créneau.
# Faux turn_guard (libre/occupée via $FAKE_TOUR), faux verify NAS
# ($FAKE_ARM), file factice unique : LANCEMENT = écriture d'un marqueur.
# Aucune console, aucun SMB réel, aucun http.server, aucun run.
# Répertoire durable purgé en trap EXIT.
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
WATCH="$HERE/xbox-slot-watcher.sh"
BASE="/root/Dev/ps3/xbox-proof/.slotwatcher-test-$$"
FAILS=0; CASES=0
pass() { CASES=$((CASES+1)); printf 'ok %s - %s\n' "$CASES" "$1"; }
fail() { CASES=$((CASES+1)); FAILS=$((FAILS+1)); printf 'FAIL %s - %s\n' "$CASES" "$1" >&2; }
cleanup() { rm -rf "$BASE"; }
trap cleanup EXIT
mkdir -p "$BASE/logs" "$BASE/pids"

# --- faux outils ---------------------------------------------------------------
cat > "$BASE/fake-guard.sh" <<'EOF'
#!/usr/bin/env bash
# FAKE_TOUR=free -> tour OK (rc 0) ; sinon refus (rc 2). --dry-run seulement.
turn_guard_check() {
    if [ "${FAKE_TOUR:-}" = free ]; then
        printf 'tour dry-run owner=%s verdict=OK console libre depuis 600 s\n' "$1"
        return 0
    fi
    printf 'tour dry-run owner=%s verdict=REFUS libre 42s (<300)\n' "$1" >&2
    return 2
}
EOF
cat > "$BASE/fake-verify.py" <<'EOF'
#!/usr/bin/env python3
import os, sys
for a in sys.argv[1:]:
    if a == "bad-9999":
        print("NON-ARMABLE %s" % a); raise SystemExit(2)
print("ARMABLE")
EOF
chmod +x "$BASE/fake-guard.sh" "$BASE/fake-verify.py"

# Script de prod factice : md5 attendu = celui réellement calculé.
PROD="$BASE/prod.sh"
printf '#!/usr/bin/env bash\necho prod-factice\n' > "$PROD"
PROD_MD5=$(md5sum -- "$PROD" | cut -d' ' -f1)

# File factice : une entrée qui marque le lancement dans $MARKER.
MARKER="$BASE/lancee.txt"
ENTRY_CMD="touch $MARKER"
QUEUE="$BASE/queue.txt"
cat > "$QUEUE" <<EOF
# file factice (une ligne=une commande qui écrit un marqueur)
touch $MARKER
EOF
# Entrée avec DLL pour les cas fail-closed / ARMABLE.
ENTRY_DLL="touch $MARKER # smb:_candidates/gta/good-1111.dll"
ENTRY_BAD="touch $MARKER # smb:_candidates/gta/bad-9999.dll"

run_w() { # $1=tour $2=prod-md5 $3=file ; stdout+rc -> OUT/RC
    OUT=$(FAKE_TOUR="$1" SLOTW_PROD_MD5="$2" SLOTW_QUEUE="$3" \
        SLOTW_LOG="$BASE/logs/slot-watcher.log" SLOTW_LAUNCH_LOG="$BASE/logs/launch.log" \
        SLOTW_STATE="$BASE/logs/state.txt" SLOT_LAUNCH_LOCK="$BASE/logs/.slot-launch.lock" \
        SLOTW_LOCKFILE="$BASE/console.lock" SLOTW_PROD_SCRIPT="$PROD" \
        SLOTW_TURN_GUARD="$BASE/fake-guard.sh" SLOTW_NAS_VERIFY="$BASE/fake-verify.py" \
        SLOT_ONCE_MARK="$BASE/logs/.slot-once-absent.done" \
        SLOTW_PID_DIRS="$BASE/pids" PATH="$PATH" \
        bash "$WATCH" --once 2>&1)
    RC=$?
}
OUT=""; RC=99

# Journal console factice : last line free stable (anti-retry).
free_line="free 2026-12-13T00:00:00+01:00 (factice)"
printf 'lego 2026-12-13T00:00:00+01:00\n%s\n' "$free_line" > "$BASE/console.lock"
rm -f "$MARKER"

# 1) Console occupée (<300 s) : refus, entrée intacte, rien lancé.
printf '%s\n' "$ENTRY_CMD" > "$QUEUE"
run_w occupee "$PROD_MD5" "$QUEUE"
[ "$RC" = 2 ] && [ ! -e "$MARKER" ] && grep -q "tour REFUS" <<<"$OUT" \
    && pass "occupée : refus tour, rc=2, entrée non consommée, rien lancé" \
    || fail "occupée : rc=$RC out=$OUT"

# 2) Console libre + md5 prod faux : refus, entrée intacte.
run_w free deadbeefdeadbeefdeadbeefdeadbeef "$QUEUE"
[ "$RC" = 2 ] && [ ! -e "$MARKER" ] && grep -q "REFUS md5-prod" <<<"$OUT" \
    && pass "md5 prod faux : refus fail-closed, entrée intacte" \
    || fail "md5 prod faux : rc=$RC out=$OUT"

# 3) Session en cours : pidfile vivant -> refus, entrée intacte.
sleep 30 & SLPID=$!
printf '%s\n' "$SLPID" > "$BASE/pids/fake-session.pid"
run_w free "$PROD_MD5" "$QUEUE"
kill "$SLPID" 2>/dev/null; wait "$SLPID" 2>/dev/null || true
rm -f "$BASE/pids/fake-session.pid"
[ "$RC" = 2 ] && [ ! -e "$MARKER" ] && grep -q "session-en-cours" <<<"$OUT" \
    && pass "session en cours (pidfile vivant) : refus" \
    || fail "session en cours : rc=$RC out=$OUT"

# 4) --dry-run : verdict seul, jamais d'exécution ni de consommation.
printf '%s\n' "$ENTRY_CMD" > "$QUEUE"
rm -f "$BASE/logs/state.txt"
OUT=$(FAKE_TOUR=free SLOTW_PROD_MD5="$PROD_MD5" SLOTW_QUEUE="$QUEUE" SLOTW_LOG="$BASE/logs/slot-watcher.log" SLOTW_LAUNCH_LOG="$BASE/logs/launch.log" SLOTW_STATE="$BASE/logs/state.txt" SLOT_LAUNCH_LOCK="$BASE/logs/.slot-launch.lock" SLOTW_LOCKFILE="$BASE/console.lock" SLOTW_PROD_SCRIPT="$PROD" SLOTW_TURN_GUARD="$BASE/fake-guard.sh" SLOTW_NAS_VERIFY="$BASE/fake-verify.py" SLOT_ONCE_MARK="$BASE/logs/.slot-once-absent.done" SLOTW_PID_DIRS="$BASE/pids" bash "$WATCH" --dry-run 2>&1)
RC=$?
[ "$RC" = 0 ] && [ ! -e "$MARKER" ] && grep -q "^touch" "$QUEUE" \
    && pass "--dry-run : rc=0, marqueur absent, entrée conservée" \
    || fail "--dry-run : rc=$RC out=$OUT marker-exists=$([ -e "$MARKER" ] && echo oui || echo non)"

# 5) Entrée sans DLL : sautée+consommée, motif journalisé ; file vide -> arrêt propre.
run_w free "$PROD_MD5" "$QUEUE"
[ "$RC" = 0 ] && [ ! -e "$MARKER" ] && ! grep -q "^touch" "$QUEUE" \
    && grep -q "SAUTÉE fail-closed motif=aucune-DLL" <<<"$OUT" \
    && grep -q "file vide" <<<"$OUT" \
    && pass "sans DLL : sautée+consommée (motif), file vide arrêt propre rc=0" \
    || fail "sans DLL : rc=$RC out=$OUT"

# 6) DLL non ARMABLE : sautée+consommée, motif journalisé, rien lancé.
printf '%s\n' "$ENTRY_BAD" > "$QUEUE"
run_w free "$PROD_MD5" "$QUEUE"
[ "$RC" = 0 ] && [ ! -e "$MARKER" ] && ! grep -q "bad-9999" "$QUEUE" \
    && grep -q "SAUTÉE non-ARMABLE dll=bad-9999" <<<"$OUT" \
    && pass "non-ARMABLE : sautée+consommée (motif), rien lancé" \
    || fail "non-ARMABLE : rc=$RC out=$OUT"

# 7) Libre + ARMABLE : lancement unique (marqueur écrit), entrée consommée.
printf '%s\n' "$ENTRY_DLL" > "$QUEUE"
run_w free "$PROD_MD5" "$QUEUE"
for _i in 1 2 3 4 5 6 7 8 9 10; do [ -e "$MARKER" ] && break; sleep 0.3; done
[ "$RC" = 0 ] && [ -e "$MARKER" ] && ! grep -q "good-1111" "$QUEUE" \
    && grep -q "LANCEMENT" <<<"$OUT" \
    && pass "libre+ARMABLE : lancé une fois, entrée consommée" \
    || fail "libre+ARMABLE : rc=$RC marker=$([ -e "$MARKER" ] && echo oui || echo non) out=$OUT"

# 8) Même free : seconde tentative refusée (état persistant, aucun retry).
rm -f "$MARKER"
printf '%s\n' "$ENTRY_DLL" > "$QUEUE"
run_w free "$PROD_MD5" "$QUEUE"
[ "$RC" = 2 ] && [ ! -e "$MARKER" ] && grep -q "déjà tenté" <<<"$OUT" \
    && pass "même free : refus anti-retry, rien lancé" \
    || fail "même free : rc=$RC out=$OUT"

# 9) Nouveau free : nouveau créneau -> lancé.
printf 'lego 2026-12-13T00:30:00+01:00\nfree 2026-12-13T00:35:00+01:00 (factice-2)\n' > "$BASE/console.lock"
run_w free "$PROD_MD5" "$QUEUE"
for _i in 1 2 3 4 5 6 7 8 9 10; do [ -e "$MARKER" ] && break; sleep 0.3; done
[ "$RC" = 0 ] && [ -e "$MARKER" ] \
    && pass "nouveau free : nouveau créneau lancé" \
    || fail "nouveau free : rc=$RC out=$OUT"

# 10) Verrou commun tenu (par slot-once, même fichier) : REFUS rc=2,
#     rien lancé, entrée intacte — anti-double-lancement (WIRING.md).
rm -f "$MARKER"; rm -f "$BASE/logs/state.txt"
printf '%s\n' "$ENTRY_DLL" > "$QUEUE"
exec 7>>"$BASE/logs/.slot-launch.lock"
flock -n 7 || fail "setup verrou commun"
OUT=$(FAKE_TOUR=free SLOTW_PROD_MD5="$PROD_MD5" SLOTW_QUEUE="$QUEUE" \
    SLOTW_LOG="$BASE/logs/slot-watcher.log" SLOTW_LAUNCH_LOG="$BASE/logs/launch.log" \
    SLOTW_STATE="$BASE/logs/state.txt" SLOT_LAUNCH_LOCK="$BASE/logs/.slot-launch.lock" \
    SLOTW_LOCKFILE="$BASE/console.lock" SLOTW_PROD_SCRIPT="$PROD" \
    SLOTW_TURN_GUARD="$BASE/fake-guard.sh" SLOTW_NAS_VERIFY="$BASE/fake-verify.py" \
    SLOT_ONCE_MARK="$BASE/logs/.slot-once-absent.done" \
    SLOTW_PID_DIRS="$BASE/pids" bash "$WATCH" --once 2>&1)
RC=$?
exec 7>&-
[ "$RC" = 2 ] && [ ! -e "$MARKER" ] && grep -q "verrou-commun tenu" <<<"$OUT" && grep -q "good-1111" "$QUEUE" \
    && pass "verrou commun tenu : REFUS rc=2, rien lancé, entrée intacte" \
    || fail "verrou commun tenu : rc=$RC out=$OUT"

echo "---"
echo "résultat: $((CASES-FAILS))/$CASES cas OK"
[ "$FAILS" = 0 ] || exit 1
echo "TOUS LES CAS PASSENT"
