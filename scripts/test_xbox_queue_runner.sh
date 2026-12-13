#!/usr/bin/env bash
# test_xbox_queue_runner.sh — file factice de deux entrées, première avortée.
# Aucune console, aucun SMB, aucun http.server : la session fair est un
# script factice qui écrit les dossiers de manches sous $OUT (comme le vrai
# fair) ; le lanceur détaché, la garde de tour et verdict-all sont les vrais
# (ce dernier sur dossier incomplet/vide rend rc 3, toléré et journalisé).
# Vérifie : 1re entrée INEXPLOITABLE archivée sans bloquer la file, 2e
# entrée complète traitée, verdict-all produit, --max-sessions, refus de
# tour à la porte (wait-max) — et zéro écriture en --dry-run.
# Travaille dans un répertoire durable purgé en trap EXIT.
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
RUNNER="$HERE/xbox-queue-runner.sh"
BASE="/root/Dev/ps3/xbox-proof/.queue-runner-test-$$"
mkdir -p "$BASE"
cleanup() { rm -rf "$BASE"; }
trap cleanup EXIT

FAILS=0; CASES=0
pass() { CASES=$((CASES+1)); printf 'ok %s - %s\n' "$CASES" "$1"; }
fail() { CASES=$((CASES+1)); FAILS=$((FAILS+1)); printf 'FAIL %s - %s\n' "$CASES" "$1" >&2; }
check() { if eval "$2" >/dev/null 2>&1; then pass "$1"; else fail "$1"; fi; }

# ---- session fair factice -------------------------------------------------------
# Comportement selon le tag (dernier argument) :
#   abort1  : crée A1 seul, exit 1 (avortement, bras incomplets)
#   full2   : crée A1 B1 B2 A2 complets, verdict.json adopte, exit 0
#   alarm3  : crée A1 B1 B2 A2 mais exit 3 (restauration KO -> arrêt file)
FAKE_FAIR="$BASE/fake-fair.sh"
cat > "$FAKE_FAIR" <<'EOF'
#!/usr/bin/env bash
set -uo pipefail
TAG="${@: -1}"
# --dry-run : aucun effet de bord (comme le vrai fair)
for a in "$@"; do if [ "$a" = "--dry-run" ]; then echo "FAKE-DRYRUN $TAG"; exit 0; fi; done
ORDER=ABBA
for a in "$@"; do case "$a" in --order) ;; esac; done
prev=""
for a in "$@"; do [ "$prev" = "--order" ] && ORDER="$a"; prev="$a"; done
case "$ORDER" in
    ABBA) labels="A1 B1 B2 A2" ;;
    ABA)  labels="A1 B A2" ;;
    AB|BA) labels="A B" ;;
    *) labels="A1 B1 B2 A2" ;;
esac
first="${labels%% *}"
case "$TAG" in
    abort1)
        mkdir -p "$OUT/$first"
        printf 'log %s\n' "$first" > "$OUT/$first/ps3base.log"
        printf '{"verdict":"invalide"}\n' > "$OUT/verdict.json"
        echo "FAKE-ABORT A1 seul puis exit 1"
        exit 1 ;;
    full2)
        for lab in $labels; do
            mkdir -p "$OUT/$lab"
            printf 'log %s\n' "$lab" > "$OUT/$lab/ps3base.log"
        done
        printf '{"verdict":"adopte"}\n' > "$OUT/verdict.json"
        echo "FAKE-FULL complet, exit 0"
        exit 0 ;;
    alarm3)
        for lab in $labels; do
            mkdir -p "$OUT/$lab"
            printf 'log %s\n' "$lab" > "$OUT/$lab/ps3base.log"
        done
        echo "FAKE-ALARM restauration KO, exit 3"
        exit 3 ;;
    *)
        echo "FAKE tag inconnu: $TAG" >&2; exit 2 ;;
esac
EOF
chmod +x "$FAKE_FAIR"

# ---- environnement de test ----------------------------------------------------
export FAIR_SESSION="$FAKE_FAIR"
export DETACHED_SESSION="$HERE/xbox-session-detached.sh"
export VERDICT_ALL="${VERDICT_ALL:-$HERE/xbox-verdict-all.py}"
export TURN_GUARD="$HERE/xbox-turn-guard.sh"
MD5_ZERO="00000000000000000000000000000000"
MD5_ONE="11111111111111111111111111111111"
MD5_TWO="22222222222222222222222222222222"

setup_env() { # $1=sous-dossier $2=journal console.lock de départ
    local sub="$1" journal="$2"
    export PROOF_DIR="$BASE/$sub"
    export LOCK="$BASE/$sub.lock"
    export LOCK_EVENTS="$BASE/$sub-events.log"
    export QLOG="$BASE/$sub.queue-runner.log"
    export SESSIONS_DIR="$BASE/$sub/sessions"
    export RUNLOCK="$BASE/$sub.queue.lock"
    export DETACHED_LOGDIR="$BASE/$sub/logs"
    unset TURN_LOCK_FILE TURN_EVENTS_FILE TURN_NOW_EPOCH WALK_SCHED A_SRC A_MD5 A_SIZE EXPECT_A_ID
    cp -- "$journal" "$LOCK"
    : > "$LOCK_EVENTS"; : > "$QLOG"
    mkdir -p "$PROOF_DIR" "$SESSIONS_DIR" "$DETACHED_LOGDIR"
    # horloge figée pour la garde (voir TURN_NOW_EPOCH du garde)
    export TURN_NOW_EPOCH=$(date -d "2026-12-13T00:30:00+01:00" +%s)
}

# Journal : free(gta) frais + free(lego) 100 s avant NOW => owner gta OK
# (autre équipe a rendu free). Pour la 2e entrée du même runner, le garde
# lira le même journal (la session factice n'écrit pas console.lock) :
# toujours OK, la file enchaîne sans intervention.
cat > "$BASE/journal-ok" <<EOF
gta 2026-12-13T00:10:00+01:00
free 2026-12-13T00:11:00+01:00 (gta 2026-12-13T00:10:00+01:00)
lego 2026-12-13T00:20:00+01:00
free 2026-12-13T00:28:20+01:00 (lego 2026-12-13T00:20:00+01:00)
EOF
# Journal : free(gta) frais seul => owner gta refusé (même équipe, < 300 s).
cat > "$BASE/journal-refuse" <<EOF
gta 2026-12-13T00:25:00+01:00
free 2026-12-13T00:29:30+01:00 (gta 2026-12-13T00:25:00+01:00)
EOF

cat > "$BASE/queue2.txt" <<EOF
abort1|smb:_candidates/gta/fake-abort1.dll|$MD5_ONE|1000|ABBA
full2|smb:_candidates/gta/fake-full2.dll|$MD5_TWO|1000|ABBA
EOF
cat > "$BASE/queue-alarm.txt" <<EOF
alarm3|smb:_candidates/gta/fake-alarm3.dll|$MD5_ZERO|1000|ABBA
full2|smb:_candidates/gta/fake-full2.dll|$MD5_TWO|1000|ABBA
EOF

# ---- cas 1 : file factice, 1re avorte ------------------------------------------
setup_env cas1 "$BASE/journal-ok"
bash -n "$RUNNER" && pass "bash -n runner"
RC=0; bash "$RUNNER" --queue "$BASE/queue2.txt" --poll 1 > "$BASE/cas1.out" 2>&1 || RC=$?
if [ "$RC" = 1 ]; then pass "cas1 exit 1 (file terminée avec INEXPLOITABLE)"; else fail "cas1 exit=$RC (attendu 1) — voir $BASE/cas1.out"; fi
check "cas1 : abort1 archivé" 'ls "$SESSIONS_DIR"/*abort1 >/dev/null 2>&1'
check "cas1 : abort1 marqué INEXPLOITABLE" 'grep -rq "^INEXPLOITABLE$" "$SESSIONS_DIR"/*abort1/queue-verdict.txt 2>/dev/null'
check "cas1 : abort1 verdict-all.txt produit" 'ls "$SESSIONS_DIR"/*abort1/verdict-all.txt >/dev/null 2>&1'
check "cas1 : full2 archivé complet (A1 B1 B2 A2)" 'for l in A1 B1 B2 A2; do [ -s "$SESSIONS_DIR"/*full2/$l/ps3base.log ] || exit 1; done'
check "cas1 : full2 queue-verdict classe=ok" 'grep -rq "^classe=ok$" "$SESSIONS_DIR"/*full2/queue-verdict.txt 2>/dev/null'
check "cas1 : full2 verdict-all.txt produit" 'ls "$SESSIONS_DIR"/*full2/verdict-all.txt >/dev/null 2>&1'
check "cas1 : lancement détaché prouvé (.meta/.pid)" 'ls "$DETACHED_LOGDIR"/abort1-*.meta "$DETACHED_LOGDIR"/full2-*.meta >/dev/null 2>&1'
check "cas1 : journal mentionne les deux entrées" 'grep -q "LANCEMENT détaché abort1" "$QLOG" && grep -q "LANCEMENT détaché full2" "$QLOG"'
check "cas1 : avortement non bloquant (entrée suivante lancée)" 'grep -q "INEXPLOITABLE archivée, entrée suivante" "$QLOG"'

# ---- cas 2 : --max-sessions 1 ----------------------------------------------------
setup_env cas2 "$BASE/journal-ok"
RC=0; bash "$RUNNER" --queue "$BASE/queue2.txt" --poll 1 --max-sessions 1 > "$BASE/cas2.out" 2>&1 || RC=$?
if [ "$RC" = 1 ]; then pass "cas2 exit 1 (1 traitée, INEXPLOITABLE)"; else fail "cas2 exit=$RC (attendu 1)"; fi
check "cas2 : abort1 traité" 'ls "$SESSIONS_DIR"/*abort1 >/dev/null 2>&1'
check "cas2 : full2 NON lancé (max-sessions)" '! ls "$SESSIONS_DIR"/*full2 >/dev/null 2>&1 && ! grep -q "LANCEMENT détaché full2" "$QLOG"'
check "cas2 : journal max-sessions atteint" 'grep -q "max-sessions=1 atteint" "$QLOG"'

# ---- cas 3 : --stop-on inexploitable ----------------------------------------------
setup_env cas3 "$BASE/journal-ok"
RC=0; bash "$RUNNER" --queue "$BASE/queue2.txt" --poll 1 --stop-on inexploitable > "$BASE/cas3.out" 2>&1 || RC=$?
if [ "$RC" = 4 ]; then pass "cas3 exit 4 (arrêt --stop-on inexploitable)"; else fail "cas3 exit=$RC (attendu 4)"; fi
check "cas3 : full2 NON lancé après stop-on" '! grep -q "LANCEMENT détaché full2" "$QLOG"'

# ---- cas 4 : refus de tour à la porte (--wait-max) --------------------------------
setup_env cas4 "$BASE/journal-refuse"
RC=0; bash "$RUNNER" --queue "$BASE/queue2.txt" --poll 1 --wait-max 2 > "$BASE/cas4.out" 2>&1 || RC=$?
if [ "$RC" = 4 ]; then pass "cas4 exit 4 (--wait-max atteint, porte refusée)"; else fail "cas4 exit=$RC (attendu 4)"; fi
check "cas4 : aucun lancement (tour refusé < 300 s)" '! grep -q "LANCEMENT détaché" "$QLOG"'
check "cas4 : motif tour journalisé" 'grep -q "tour refusé" "$QLOG"'
check "cas4 : aucune archive créée" '[ -z "$(ls -A "$SESSIONS_DIR" 2>/dev/null)" ]'

# ---- cas 5 : restauration KO (exit 3) arrête toujours ------------------------------
setup_env cas5 "$BASE/journal-ok"
RC=0; bash "$RUNNER" --queue "$BASE/queue-alarm.txt" --poll 1 > "$BASE/cas5.out" 2>&1 || RC=$?
if [ "$RC" = 3 ]; then pass "cas5 exit 3 (restauration KO, arrêt immédiat)"; else fail "cas5 exit=$RC (attendu 3)"; fi
check "cas5 : alarm3 archivé et marqué" 'grep -rq "^classe=alarm$" "$SESSIONS_DIR"/*alarm3/queue-verdict.txt 2>/dev/null'
check "cas5 : full2 NON lancé après alarm" '! grep -q "LANCEMENT détaché full2" "$QLOG"'

# ---- cas 6 : --dry-run zéro écriture ----------------------------------------------
setup_env cas6 "$BASE/journal-ok"
BEFORE=$(find "$BASE/cas6" "$QLOG" "$LOCK_EVENTS" "$LOCK" -type f -printf '%p %s %T@\n' 2>/dev/null | sort)
RC=0; bash "$RUNNER" --queue "$BASE/queue2.txt" --dry-run > "$BASE/cas6.out" 2>&1 || RC=$?
if [ "$RC" = 0 ]; then pass "cas6 dry-run exit 0"; else fail "cas6 dry-run exit=$RC (attendu 0)"; fi
AFTER=$(find "$BASE/cas6" "$QLOG" "$LOCK_EVENTS" "$LOCK" -type f -printf '%p %s %T@\n' 2>/dev/null | sort)
check "cas6 : dry-run a le plan (WALK_SCHED + détaché + probe)" 'grep -q "WALK_SCHED=ly-@0.20:25" "$BASE/cas6.out" && grep -q -- "--probe frames-hist" "$BASE/cas6.out" && grep -q "tor gta\|owner gta" "$BASE/cas6.out"'
if [ "$BEFORE" = "$AFTER" ]; then pass "cas6 : dry-run zéro écriture/journal inchangé"; else fail "cas6 : dry-run a écrit ($BEFORE != $AFTER)"; fi
check "cas6 : plan détaché affiché" 'grep -q "commande détachée" "$BASE/cas6.out"'

echo "---"
echo "résultat: $((CASES-FAILS))/$CASES cas OK"
[ "$FAILS" = 0 ] || exit 1
echo "TOUS LES CAS PASSENT"
