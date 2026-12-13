#!/usr/bin/env bash
# test_xbox_nav_robust.sh — navigation robuste (docs/perf/NAV-ROBUST.md).
# AUCUNE console, AUCUN SMB, AUCUN http.server, aucun fichier >50 Mo :
# bash -n + --dry-run (stub local) + simulation hors-ligne du bloc nav
# réel sur un log factice figé (draws=20000 flips=1561) : doit déclencher
# nav retry 1: extra cross puis nav retry 2: restart app (1 seul stop),
# puis ABORT: monde non atteint propre (exit 1). Stubs locaux uniquement.
set -uo pipefail
export LC_ALL=C
HERE=$(cd "$(dirname "$0")" && pwd)
FAIR="$HERE/xbox-fair-ab-session.sh"
LIVE="$HERE/xbox-live-ab-session.sh"
TMPBASE="/tmp/opencode/navrobust-test-$$"
mkdir -p "$TMPBASE/out" "$TMPBASE/rdir"
cleanup_tmp() { rm -rf "$TMPBASE"; }
trap cleanup_tmp EXIT
FAILS=0; CASES=0
pass() { CASES=$((CASES+1)); printf 'ok %s - %s\n' "$CASES" "$1"; }
fail() { CASES=$((CASES+1)); FAILS=$((FAILS+1)); printf 'FAIL %s - %s\n' "$CASES" "$1" >&2; }
expect_rc() { if [ "$3" = "$2" ]; then pass "$1 (exit=$3)"; else fail "$1 (exit=$3 attendu=$2)"; fi; }
has() { case "$2" in *"$1"*) pass "$3" ;; *) fail "$3 — sortie: $2" ;; esac; }
bash -n "$FAIR" 2>"$TMPBASE/e1"; expect_rc "bash -n fair" 0 "$?"
bash -n "$LIVE" 2>"$TMPBASE/e2"; expect_rc "bash -n live" 0 "$?"
[ -s "$TMPBASE/e1" ] && cat "$TMPBASE/e1" >&2 || true
[ -s "$TMPBASE/e2" ] && cat "$TMPBASE/e2" >&2 || true
printf 'stub' > "$TMPBASE/b.dll"
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out" bash "$FAIR" --dry-run "$TMPBASE/b.dll" navrob 2>&1); rc=$?
expect_rc "dry-run fair" 0 "$rc"
has "NAV ROBUSTE" "$out" "dry-run fair documente la nav robuste"
has "nav retry 1: extra cross" "$out" "dry-run fair cite nav retry 1"
has "nav retry 2: restart app" "$out" "dry-run fair cite nav retry 2"
printf 'MZ\x90\x00\x03\x00\x00\x00texmemo_off texmemo live: mode=on stub\x00\x01\x02' > "$TMPBASE/with-live.dll"
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out" bash "$LIVE" --dry-run "$TMPBASE/with-live.dll" navrob 2>&1); rc=$?
expect_rc "dry-run live" 0 "$rc"
has "NAV ROBUSTE" "$out" "dry-run live documente la nav robuste"
has "nav retry 1: extra cross" "$out" "dry-run live cite nav retry 1"
has "nav retry 2: restart app" "$out" "dry-run live cite nav retry 2"
for f in "$FAIR" "$LIVE"; do
    grep -q 'cross@1:0.8,cross@2:0.8,start@3:0.8' "$f" && pass "$(basename "$f") : séquence déblocage présente" || fail "$(basename "$f") : séquence déblocage absente"
    grep -q 'nav retry 1: extra cross' "$f" && pass "$(basename "$f") : journal retry 1" || fail "$(basename "$f") : journal retry 1 absent"
    grep -q 'nav retry 2: restart app' "$f" && pass "$(basename "$f") : journal retry 2" || fail "$(basename "$f") : journal retry 2 absent"
    grep -q 'ABORT: monde non atteint\|monde non atteint' "$f" && pass "$(basename "$f") : abandon monde non atteint" || fail "$(basename "$f") : abandon absent"
done

# --- cas simulé : bloc nav réel extrait, log factice figé -------------------
run_sim() { # $1=script $2=mode -> appelle le corps de simulation ci-dessous
    SCRIPT_PATH="$1" SIM_MODE="$2" bash "$0" --sim-inner "$1" "$2" 2>&1
}
# (le corps --sim-inner est exécuté en sous-processus : voir fin de fichier)
if [ "${1:-}" = "--sim-inner" ]; then
    SCRIPT="${2:?chemin du script à simuler}"; MODE="${3:?fair|live}"
    TMPBASE="/tmp/opencode/navsim-$$-$MODE"
    mkdir -p "$TMPBASE/rdir" "$TMPBASE/out"
    trap 'rm -rf "$TMPBASE"' EXIT
    LOG="$TMPBASE/session.log"; : > "$LOG"
    say() { printf '%s\n' "$*" | tee -a "$LOG"; }
    die() { say "ABORT: $*"; exit 1; }
    NAV_STEP_SLEEP=0; NAV_SECONDS=5
    FAKE_LOG="$TMPBASE/fake-ps3base.log"
    cat > "$FAKE_LOG" <<'LOG'
I 1.000 [boot] build: id unversioned
I 2.000 [   136] counters: draws 20000 flips 1561
I 3.000 [   136] counters: draws 20000 flips 1561
I 4.000 [   136] rsx: flip 1561 (buffer 0) worst 16.0 ms
LOG
    put_file() { echo 200; }
    get_file() { cp "$FAKE_LOG" "$2"; }
    build_id_of() { grep -a -oE 'build:[[:space:]]*id[[:space:]]+[^[:space:]]+' "$1" 2>/dev/null | head -n1 | awk '{print $NF}'; }
    max_counter() { grep -oE "$2" "$1" 2>/dev/null | grep -oE '[0-9]+$' | sort -n | tail -1; }
    check_build_id() { [ -n "${3:-}" ] && [ "${3:-}" = "${2:-}" ]; }
    ours_pid() { echo 4242; }
    stop_ours() { echo "STOPPED:$1" >> "$TMPBASE/stops.txt"; APP_PID=""; return 0; }
    grove_rows() { printf '4242\t%s\trunning\n' "${PFN:-local.privategrove.unif}"; }
    share_md5() { SHARE_MD5="0123456789abcdef0123456789abcdef"; return 0; }
    curl() { echo 200; }
    PFN="local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe"
    AUMID="local.privategrove.unif_6w2t429x7kbpe!App"
    APP_PID=4242; LAUNCHED=1; TOK=stub; JAR="$TMPBASE/jar"; BASE="https://stub.invalid"
    OUT="$TMPBASE/out"; rdir="$TMPBASE/rdir"
    PHASE_TOTAL=180; EXPECT_ID="unversioned"; LIVE_MD5="0123456789abcdef0123456789abcdef"
    budget_left() { echo 800; }
    sed -n "/nav_deadline=/,/^    say \"monde atteint manche/p" "$SCRIPT" > "$TMPBASE/block_fair.sh"
    sed -n "/nav_deadline=/,/^say \"monde atteint:/p" "$SCRIPT" > "$TMPBASE/block_live.sh"
    if [ -s "$TMPBASE/block_fair.sh" ]; then
        sed -i '$d' "$TMPBASE/block_fair.sh"
        sed -i 's/^    local nav_deadline=/nav_deadline=/' "$TMPBASE/block_fair.sh"
        sed -i 's/^    local _prevD=/_prevD=/' "$TMPBASE/block_fair.sh"
        sed -i 's/^nav_deadline=\(.*\) WORLD=no step=0 S D F seen_id=""/nav_deadline=\1; WORLD=no; step=0; S=""; D=""; F=""; seen_id=""/' "$TMPBASE/block_fair.sh"
        sed -i 's/^_prevD="" _prevF="" _seenDF=0 _stall=0/_prevD=""; _prevF=""; _seenDF=0; _stall=0/' "$TMPBASE/block_fair.sh"
        cp "$TMPBASE/block_fair.sh" "$TMPBASE/block.sh"
    elif [ -s "$TMPBASE/block_live.sh" ]; then
        sed -i '$d' "$TMPBASE/block_live.sh"; cp "$TMPBASE/block_live.sh" "$TMPBASE/block.sh"
    else
        echo "FAIL extraction bloc nav depuis $SCRIPT" >&2; exit 1
    fi
    grep -q 'nav retry 1: extra cross' "$TMPBASE/block.sh" || { echo "FAIL retry1 absent" >&2; exit 1; }
    grep -q 'nav retry 2: restart app' "$TMPBASE/block.sh" || { echo "FAIL retry2 absent" >&2; exit 1; }
    grep -q 'cross@1:0.8,cross@2:0.8,start@3:0.8' "$TMPBASE/block.sh" || { echo "FAIL séquence déblocage absente" >&2; exit 1; }
    bash -n "$TMPBASE/block.sh" || { echo "FAIL bash -n bloc" >&2; exit 1; }
    ( if [ "$MODE" = fair ]; then label=A1; expect=unversioned; reserve=40; NAV_RESTART_MD5="0123456789abcdef0123456789abcdef"; . "$TMPBASE/block.sh"; say "monde atteint manche A1: $WORLD (draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?})"; [ "$WORLD" = yes ] || die "monde non atteint manche A1 (draws<=1M ou flips<=2000)"; else . "$TMPBASE/block.sh"; say "monde atteint: $WORLD (draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?})"; [ "$WORLD" = yes ] || die "monde non atteint (draws<=1M ou flips<=2000)"; fi ) 2>&1
    rc=$?
    echo "--- sortie simulation ($MODE, rc=$rc) ---"
    cat "$LOG"
    ok=1
    [ "$rc" = 1 ] || ok=0
    grep -q 'nav retry 1: extra cross' "$LOG" || ok=0
    grep -q 'nav retry 2: restart app' "$LOG" || ok=0
    grep -q 'ABORT: monde non atteint' "$LOG" || ok=0
    grep -q 'draws=20000' "$LOG" || ok=0
    nstop=$(grep -c 'STOPPED' "$TMPBASE/stops.txt" 2>/dev/null || echo 0)
    [ "$nstop" = 1 ] || ok=0
    grep -q 'schedule=cross@1:0.8,cross@2:0.8,start@3:0.8' "$LOG" || ok=0
    if [ "$ok" = 1 ]; then echo "SIM OK $MODE rc=$rc stops=$nstop"; exit 0; fi
    echo "SIM FAIL $MODE rc=$rc stops=$nstop" >&2; exit 1
fi
out=$(run_sim "$FAIR" fair); rc=$?
expect_rc "simulation fair (log figé => 2 retries puis ABORT)" 0 "$rc"
has "SIM OK fair" "$out" "simulation fair : retries + abandon propre"
has "nav retry 1: extra cross" "$out" "simulation fair : retry 1 journalisé"
has "nav retry 2: restart app" "$out" "simulation fair : retry 2 journalisé"
out=$(run_sim "$LIVE" live); rc=$?
expect_rc "simulation live (log figé => 2 retries puis ABORT)" 0 "$rc"
has "SIM OK live" "$out" "simulation live : retries + abandon propre"
has "nav retry 1: extra cross" "$out" "simulation live : retry 1 journalisé"
has "nav retry 2: restart app" "$out" "simulation live : retry 2 journalisé"
echo "--- $CASES cas, $FAILS échec(s)"
[ "$FAILS" = 0 ]
