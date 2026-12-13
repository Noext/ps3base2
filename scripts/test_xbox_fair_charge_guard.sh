#!/usr/bin/env bash
# test_xbox_fair_charge_guard.sh — fenêtre 20 s ly-@0.20:25 + garde-charge
# (docs/perf/CHARGE-GUARD.md). AUCUNE console, AUCUN SMB, AUCUN
# http.server, aucun fichier >50 Mo : `bash -n`, `--dry-run`, et
# simulation de deux manche-logs (~15 s de fenêtre) qui doit produire
# rejet + restauration (forme) pour le hors-bande, continuation sinon.
# Fichiers sous /tmp/opencode/charge-guard-test-$$.
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
SCRIPT="$HERE/xbox-fair-ab-session.sh"
TMPBASE="/tmp/opencode/charge-guard-test-$$"
mkdir -p "$TMPBASE"
cleanup_tmp() { rm -rf "$TMPBASE"; }
trap cleanup_tmp EXIT

FAILS=0; CASES=0
pass() { CASES=$((CASES+1)); printf 'ok %s - %s\n' "$CASES" "$1"; }
fail() { CASES=$((CASES+1)); FAILS=$((FAILS+1)); printf 'FAIL %s - %s\n' "$CASES" "$1" >&2; }
expect_rc() { if [ "$3" = "$2" ]; then pass "$1 (exit=$3)"; else fail "$1 (exit=$3 attendu=$2)"; fi; }
has() { case "$2" in *"$1"*) pass "$3" ;; *) fail "$3 — sortie: $2" ;; esac; }
hasnt() { case "$2" in *"$1"*) fail "$3 — sortie: $2" ;; *) pass "$3" ;; esac; }

# --- 1. syntaxe + fenêtre 20 s (statique) ---
bash -n "$SCRIPT" 2>"$TMPBASE/bash-n.err"; expect_rc "bash -n" 0 "$?"
[ -s "$TMPBASE/bash-n.err" ] && cat "$TMPBASE/bash-n.err" >&2 || true
grep -q "ly-@0.20:25" "$SCRIPT" && pass "défaut WALK_SCHED ly-@0.20:25" || fail "défaut ly-@0.20:25 absent"
grep -q "inj\[-1\] + 25.20" "$SCRIPT" && pass "extracteurs tronqués à +25,20" || fail "+25,20 absent"
hasnt "62.20" "$(cat "$SCRIPT")" "aucun résidu 62.20 (fenêtre 60 s)"
grep -q 'CHARGE_BAND' "$SCRIPT" && pass "CHARGE_BAND présent" || fail "CHARGE_BAND absent"
grep -q 'CHARGE HORS BANDE' "$SCRIPT" && pass "journal CHARGE HORS BANDE présent" || fail "journal CHARGE HORS BANDE absent"

# --- 2. dry-run : plan 20 s, bande 999 ±10 % par défaut ---
# B local factice (le pré-vol exige une source B lisible ; aucun contact).
printf 'charge-guard-b-stub' > "$TMPBASE/b.dll"
B_MD5_STUB=$(md5sum "$TMPBASE/b.dll" | cut -d' ' -f1)
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out" B_MD5="$B_MD5_STUB" bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" guard 2>&1); rc=$?
expect_rc "dry-run défaut" 0 "$rc"
has "ly-@0.20:25" "$out" "dry-run affiche ly-@0.20:25"
has "t_inj+5,20→t_inj+25,20" "$out" "dry-run affiche fenêtre +25,20"
has "CHARGE_BAND=999" "$out" "dry-run affiche CHARGE_BAND=999"
has "CHARGE HORS BANDE" "$out" "dry-run documente le rejet"

# --- 3. dry-run CHARGE_BAND=1150 : bande HAUT ---
out=$(env XBOX_IMMUT=0 CHARGE_BAND=1150 OUT="$TMPBASE/out" B_MD5="$B_MD5_STUB" bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" guard 2>&1); rc=$?
expect_rc "dry-run CHARGE_BAND=1150" 0 "$rc"
has "CHARGE_BAND=1150" "$out" "dry-run affiche CHARGE_BAND=1150"

# --- 4. CHARGE_BAND invalide : refus exit 2 ---
out=$(env XBOX_IMMUT=0 CHARGE_BAND=abc OUT="$TMPBASE/out" B_MD5="$B_MD5_STUB" bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" guard 2>&1); rc=$?
expect_rc "dry-run CHARGE_BAND invalide" 2 "$rc"
has "CHARGE_BAND invalide" "$out" "refus cite CHARGE_BAND invalide"

# --- 5. simulation garde-charge : deux logs synthétiques ---
# Extraction des fonctions _charge_guard_eval + charge_guard_check sur
# harness minimal (die reproduit la forme : exit 1 ; restore_ref/release_lock
# remplacés par des marqueurs — la preuve réelle c36ba73b+free est le
# trap EXIT du script complet, inchangé et vérifié statiquement ci-dessous).
sed -n '/^_charge_guard_eval() {/,/^charge_guard_check() {/p' "$SCRIPT" | sed '$d' > "$TMPBASE/eval.sh"
sed -n '/^charge_guard_check() {/,/^t_inj_of() {/p' "$SCRIPT" | sed '$d' > "$TMPBASE/check.sh"
[ -s "$TMPBASE/eval.sh" ] && [ -s "$TMPBASE/check.sh" ] && pass "fonctions garde-charge extraites" || fail "extraction garde-charge échouée"

# Log ~15 s de fenêtre : injection ly- à t=10 (fenêtre [15.2, 35] pour for=25),
# clears tous ~1,67 s (60 images) — draws/image = Δdraws/100 par intervalle.
make_log() { # $1=chemin $2=draws/image visé (entier)
    python3 - "$1" "$2" <<'PYEOF'
import sys
path, dpi = sys.argv[1], int(sys.argv[2])
lines = ["I  10.000000 [ 1] input: vpad file: ly- at 0.20s for 25.00s"]
draws, n = 100000, 1000
t = 16.0
for _ in range(9):  # 9 intervalles de 100 images ≈ 15 s de fenêtre
    lines.append("I  %.6f [ 1] wgpu: game clear #%d mask 0xf1 (draws %d) tgt 0x0" % (t, n, draws))
    t += 1.67; n += 100; draws += dpi * 100
open(path, "w").write("\n".join(lines) + "\n")
PYEOF
}
mkdir -p "$TMPBASE/ok" "$TMPBASE/bad"
make_log "$TMPBASE/ok/ps3base.log" 1000    # conforme BAS 999 ±10 % (+0,1 %)
make_log "$TMPBASE/bad/ps3base.log" 1400   # hors bande (+40,1 %)

run_guard() { # $1=rdir $2=band : imprime la sortie du harness, rc = die (1) ou 0
    bash -c '
        set -uo pipefail
        LOG="$1/session.log"; : > "$LOG"
        CHARGE_BAND="$2"; CHARGE_BAND_PCT=10; CHARGE_GUARD=1
        say() { printf "%s\n" "$*"; }
        die() { printf "ABORT: %s\n" "$*"; exit 1; }
        restore_ref() { printf "RESTORED c36ba73b (simulation)\n"; return 0; }
        release_lock() { printf "free (simulation)\n"; }
        trap '\''restore_ref; release_lock'\'' EXIT
        . "$3"; . "$4"
        charge_guard_check "$1" "$1/ps3base.log" "SIM"
    ' _ "$1" "$2" "$TMPBASE/eval.sh" "$TMPBASE/check.sh" 2>&1
}

# conforme : continuation, aucun rejet
out=$(run_guard "$TMPBASE/ok" 999); rc=$?
expect_rc "garde-charge conforme (1000 vs BAS 999)" 0 "$rc"
has "garde-charge manche SIM OK" "$out" "conforme journalisé OK"
hasnt "CHARGE HORS BANDE" "$out" "conforme: aucun rejet"
[ ! -s "$TMPBASE/ok/charge-reject.txt" ] && pass "conforme: pas de charge-reject.txt" || fail "conforme: charge-reject.txt présent"

# hors bande : rejet explicite + abort propre (restauration rejouée par trap)
out=$(run_guard "$TMPBASE/bad" 999); rc=$?
expect_rc "garde-charge hors bande (1400 vs BAS 999) abort" 1 "$rc"
has "CHARGE HORS BANDE (1400.0,+40.1%) — manche rejetée" "$out" "journal explicite CHARGE HORS BANDE (x,%)"
has "manche rejetée" "$out" "rejet explicité"
has "RESTORED c36ba73b" "$out" "restauration c36ba73b rejouée (trap simulation)"
has "free" "$out" "ligne free rendue (trap simulation)"
has "CHARGE HORS BANDE" "$(cat "$TMPBASE/bad/charge-reject.txt" 2>/dev/null)" "preuve durable charge-reject.txt"

# hors bande mais bande HAUT choisie : conforme à 1154 ±10 % (1400 = +21 % → toujours hors ;
# prendre 1150 ±10 % = [1035,1265] : 1400 hors aussi — d'où log à 1150 pour le cas HAUT)
make_log "$TMPBASE/bad/ps3base.log" 1150
out=$(run_guard "$TMPBASE/bad" 1150); rc=$?
expect_rc "garde-charge 1150 vs CHARGE_BAND=1150" 0 "$rc"
has "garde-charge manche SIM OK" "$out" "bande HAUT 1150: conforme"

# --- 6. formes inchangées (statique) ---
grep -q 'trap cleanup EXIT' "$SCRIPT" && pass "trap EXIT présent (restauration + free)" || fail "trap EXIT absent"
restore_body=$(sed -n '/^restore_ref() {/,/^}/p' "$SCRIPT")
case "$restore_body" in
    *'$REF_DLL'*'$REF_MD5'*) pass "restore_ref déploie \$REF_DLL et prouve \$REF_MD5" ;;
    *) fail "restore_ref modifié" ;;
esac
grep -q "printf 'free " "$SCRIPT" && pass "ligne free dans release_lock" || fail "ligne free absente"

echo "--- $CASES cas, $FAILS échec(s)"
[ "$FAILS" = 0 ]
