#!/usr/bin/env bash
# test_xbox_session_detached.sh — test factice du lanceur détaché.
# Lance un script qui dort 30 s via xbox-session-detached.sh --owner none
# (garde de tour sautée : aucune console), vérifie : main rendue tout de
# suite, survie à la mort du shell parent (setsid), log complet, suivi,
# refus de doublon. Aucune console, aucun SMB, aucun http.server.
# Travaille dans un répertoire durable purgé en trap EXIT.
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
DET="$HERE/xbox-session-detached.sh"
FOL="$HERE/xbox-session-follow.sh"
BASE="/root/Dev/ps3/xbox-proof/.detached-test-$$"
mkdir -p "$BASE/logs"
export XBOX_LOGDIR="$BASE/logs"
cleanup() {
    # Arrêt propre du groupe de session si le test échoue pendant le sleep.
    if [ -n "${DPID:-}" ] && kill -0 "$DPID" 2>/dev/null; then
        kill -TERM -- "-$DPID" 2>/dev/null || kill -TERM "$DPID" 2>/dev/null || true
    fi
    rm -rf "$BASE"
}
trap cleanup EXIT

FAILS=0; CASES=0
pass() { CASES=$((CASES+1)); printf 'ok %s - %s\n' "$CASES" "$1"; }
fail() { CASES=$((CASES+1)); FAILS=$((FAILS+1)); printf 'FAIL %s - %s\n' "$CASES" "$1" >&2; }
check() { # $1=description $2=commande (évaluée)
    if eval "$2" >/dev/null 2>&1; then pass "$1"; else fail "$1"; fi
}

# Script factice : marqueurs, dort 30 s, marqueur final, code 7.
FAKE="$BASE/fake-session.sh"
cat > "$FAKE" <<'EOF'
#!/usr/bin/env bash
echo "FAKE-DEBUT pid=$$ sid=$(ps -o sid= -p $$ | tr -d ' ')"
sleep 30 &
wait $!
echo "FAKE-FIN code=7"
exit 7
EOF
chmod +x "$FAKE"

# 1) Le wrapper rend la main immédiatement (< 5 s, le factice dort 30 s).
T0=$(date +%s)
OUT=$(bash "$DET" --owner none --tag testdet --logdir "$BASE/logs" "$FAKE" marker-arg1 2>&1) || OUT="ERREUR: $OUT"
T1=$(date +%s)
DPID=$(printf '%s\n' "$OUT" | sed -n 's/^DETACHED tag=testdet pid=\([0-9]*\).*/\1/p' | head -n 1)
case "$DPID" in ''|*[!0-9]*) fail "lancement détaché (sortie: $OUT)" ;; *) pass "lancement détaché, main rendue en $((T1-T0)) s (< 5 s)" ;; esac
[ $((T1-T0)) -lt 5 ] || fail "main rendue trop tard : $((T1-T0)) s"
LOG=$(printf '%s\n' "$OUT" | sed -n 's/^log: //p' | head -n 1)
check "pid vivant juste après lancement" 'kill -0 "$DPID" 2>/dev/null'
check "pidfile écrit avec ce pid" '[ "$(head -n 1 -- "$BASE"/logs/testdet-*.pid 2>/dev/null)" = "$DPID" ]'
check "meta écrit (script_md5 renseigné)" 'grep -q "^script_md5=[0-9a-f]" "$BASE"/logs/testdet-*.meta'
check "log créé en append (>0 octet après démarrage)" '[ -s "$LOG" ]'
check "leader de session (sid == pid, setsid)" '[ "$(ps -o sid= -p "$DPID" | tr -d " ")" = "$DPID" ]'
check "parent différent du shell appelant (détaché)" '[ "$(ps -o ppid= -p "$DPID" | tr -d " ")" != "$$" ]'

# 2) Survie à la mort du shell parent : tuer le groupe ne doit pas toucher
#    la session ; on tue seulement ce shell de test (sous-shell dédié).
check "follow(pid) pendant le run : running, rc 0" 'bash "$FOL" "$DPID" >/dev/null 2>&1'
check "follow(log) pendant le run : running" 'bash "$FOL" "$LOG" 2>/dev/null > "$BASE/.out"; grep -q "^etat: running" "$BASE/.out"'
check "follow montre le marqueur de début" 'bash "$FOL" --lines 5 "$DPID" 2>/dev/null > "$BASE/.out"; grep -q FAKE-DEBUT "$BASE/.out"'
( exec bash -c 'kill -TERM -$$ 2>/dev/null; true' ) >/dev/null 2>&1 || true
check "session toujours vivante après mort du parent" 'kill -0 "$DPID" 2>/dev/null'

# 3) Doublon même tag+HHMM refusé (exit 2) tant que le premier vit.
OUT2=$(bash "$DET" --owner none --tag testdet --logdir "$BASE/logs" "$FAKE" 2>&1); RC2=$?
if [ "$RC2" = 2 ]; then pass "doublon refusé exit 2"; else fail "doublon : exit=$RC2 (attendu 2) sortie: $OUT2"; fi

# 4) Attente bornée de la fin (polls courts, jamais de sleep long bloquant).
i=0
while [ "$i" -lt 80 ] && kill -0 "$DPID" 2>/dev/null; do sleep 0.5; i=$((i+1)); done
check "factice terminé (30 s écoulées)" '! kill -0 "$DPID" 2>/dev/null'
EF="$BASE"; EF=$(ls "$BASE"/logs/testdet-*.exit 2>/dev/null | head -n 1)
check "exitfile = 7 (code du factice préservé)" '[ "$(cat "$EF" 2>/dev/null)" = 7 ]'
check "log complet : FAKE-DEBUT + FAKE-FIN" 'grep -q FAKE-DEBUT "$LOG" && grep -q FAKE-FIN "$LOG"'
check "follow(pid) après fin : exit 7 signalé" 'bash "$FOL" "$DPID" 2>/dev/null > "$BASE/.out"; grep -q "^etat: exit 7" "$BASE/.out"'
FRC=0; bash "$FOL" "$DPID" >/dev/null 2>&1 || FRC=$?
if [ "$FRC" = 7 ]; then pass "follow(pid) renvoie le code 7"; else fail "follow(pid) rc=$FRC (attendu 7)"; fi
check "script factice intact (md5 = meta)" '[ "$(md5sum -- "$FAKE" | cut -d" " -f1)" = "$(grep "^script_md5=" "$BASE"/logs/testdet-*.meta | cut -d= -f2)" ]'

echo "---"
echo "résultat: $((CASES-FAILS))/$CASES cas OK"
[ "$FAILS" = 0 ] || exit 1
echo "TOUS LES CAS PASSENT"
