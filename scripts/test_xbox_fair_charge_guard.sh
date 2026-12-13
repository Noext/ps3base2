#!/usr/bin/env bash
# test_xbox_fair_charge_guard.sh — fenêtre 20 s ly-@0.20:25 + garde-charge
# draws/flip aligné à ~10 s (docs/perf/CHARGE-GUARD.md, CHARGE-GUARD-FIX.md).
# AUCUNE console, AUCUN SMB, AUCUN http.server, aucun fichier >50 Mo :
# `bash -n`, `--dry-run`, et simulation d'un log PARTIEL à 10 s (fenêtre
# [t_inj+5,20 ; +6,5] — compteurs `counters: draws` × flips `rsx: flip`)
# qui doit produire rejet + restauration (forme) hors bande, continuation
# sinon ; + contrôle post-manche (draws/flip plein + draws/image tardif).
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
grep -q 'CHARGE_BAND' "$SCRIPT" && pass "CHARGE_BAND présent (post-manche)" || fail "CHARGE_BAND absent"
grep -q 'CHARGE_DPF' "$SCRIPT" && pass "CHARGE_DPF présent (garde 10 s)" || fail "CHARGE_DPF absent"
grep -q 'CHARGE HORS BANDE' "$SCRIPT" && pass "journal CHARGE HORS BANDE présent" || fail "journal CHARGE HORS BANDE absent"
grep -q 'counters/flip' "$SCRIPT" && pass "source counters/flip présente" || fail "source counters/flip absente"
hasnt "span < 10.0" "$(cat "$SCRIPT")" "ancien garde-fou span>=10 s retiré (muet à 10 s)"

# --- 2. dry-run : plan 20 s, garde draws/flip 1083 ±15 % par défaut ---
# B local factice (le pré-vol exige une source B lisible ; aucun contact).
printf 'charge-guard-b-stub' > "$TMPBASE/b.dll"
B_MD5_STUB=$(md5sum "$TMPBASE/b.dll" | cut -d' ' -f1)
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out" B_MD5="$B_MD5_STUB" bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" guard 2>&1); rc=$?
expect_rc "dry-run défaut" 0 "$rc"
has "ly-@0.20:25" "$out" "dry-run affiche ly-@0.20:25"
has "t_inj+5,20→t_inj+25,20" "$out" "dry-run affiche fenêtre +25,20"
has "CHARGE_DPF=1083" "$out" "dry-run affiche CHARGE_DPF=1083"
has "draws/flip" "$out" "dry-run affiche la garde draws/flip"
has "CHARGE HORS BANDE" "$out" "dry-run documente le rejet"

# --- 3. dry-run CHARGE_BAND=1150 : bande tardive HAUT (post-manche) ---
out=$(env XBOX_IMMUT=0 CHARGE_BAND=1150 OUT="$TMPBASE/out" B_MD5="$B_MD5_STUB" bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" guard 2>&1); rc=$?
expect_rc "dry-run CHARGE_BAND=1150" 0 "$rc"
has "CHARGE_BAND=1150" "$out" "dry-run affiche CHARGE_BAND=1150"

# --- 4. CHARGE_DPF/BAND invalides : refus exit 2 ---
out=$(env XBOX_IMMUT=0 CHARGE_DPF=abc OUT="$TMPBASE/out" B_MD5="$B_MD5_STUB" bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" guard 2>&1); rc=$?
expect_rc "dry-run CHARGE_DPF invalide" 2 "$rc"
has "CHARGE_DPF invalide" "$out" "refus cite CHARGE_DPF invalide"
out=$(env XBOX_IMMUT=0 CHARGE_BAND=abc OUT="$TMPBASE/out" B_MD5="$B_MD5_STUB" bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" guard 2>&1); rc=$?
expect_rc "dry-run CHARGE_BAND invalide" 2 "$rc"
has "CHARGE_BAND invalide" "$out" "refus cite CHARGE_BAND invalide"

# --- 5. simulation garde-charge : log PARTIEL à 10 s ---
# Extraction des fonctions _charge_guard_eval + charge_guard_check + charge_post_check
# sur harness minimal (die reproduit la forme : exit 1 ; restore_ref/release_lock
# remplacés par des marqueurs — la preuve réelle c36ba73b+free est le
# trap EXIT du script complet, inchangé et vérifié statiquement ci-dessous).
# Log partiel réaliste (calibré sur les manches archivées) : injection ly- à
# t=10 (fenêtre [15.20, ...]), compteurs `counters: draws` toutes les ~0,2 s,
# flips `rsx: flip` toutes les 60 images (~2,9 s) : à 10 s de fetch
# (t≈20,7), seuls 2-3 flips sont dans [15,20 ; 21,70] — l'ancien seuil
# span>=10 s sur `game clear` ne pouvait jamais passer (5,8 s max).
# draws/flip aligné visé : $2 (compteur incrémenté de draws/flip × 60/flip-line).
make_log() { # $1=chemin $2=draws/flip aligné visé (entier)
    python3 - "$1" "$2" <<'PYEOF'
import sys
path, dpf = sys.argv[1], int(sys.argv[2])
lines = ["I  10.000000 [ 1] input: vpad file: ly- at 0.20s for 25.00s"]
draws = 1000000
# compteurs avant fenêtre (base d'interpolation alignée)
t = 12.0
for _ in range(16):  # ~0,2 s pas jusqu'à ~15,2
    lines.append("I  %.6f [ 1] wgpu: counters: draws %d textures 1 views 1 pipelines 1 (created 1) frame 1 | per draw: bind_for 0 us" % (t, draws))
    t += 0.2; draws += 5000
# flips dans la fenêtre [15.20, 21.70] : 2 flips à 17,0 et 19,9 (+60 chacun)
# compteurs alignés : draws aux temps de flip incrémentés de dpf*60 par intervalle
flip_times = [17.0, 19.9]
lines.append("I  17.000000 [ 1] rsx: flip 2981 (buffer 0) worst 33.0 ms, >50ms 0, >100ms 0")
d0 = draws
lines.append("I  19.900000 [ 1] rsx: flip 3041 (buffer 0) worst 34.0 ms, >50ms 0, >100ms 0")
d1 = d0 + dpf * 60
# compteurs dans la fenêtre (interpolation : valeur avant chaque flip + après)
lines.append("I  16.900000 [ 1] wgpu: counters: draws %d textures 1 views 1 pipelines 1 (created 1) frame 1 | per draw: bind_for 0 us" % d0)
lines.append("I  19.800000 [ 1] wgpu: counters: draws %d textures 1 views 1 pipelines 1 (created 1) frame 1 | per draw: bind_for 0 us" % d1)
lines.append("I  21.000000 [ 1] wgpu: counters: draws %d textures 1 views 1 pipelines 1 (created 1) frame 1 | per draw: bind_for 0 us" % (d1 + 5000))
open(path, "w").write("\n".join(lines) + "\n")
PYEOF
}
# Log COMPLET pour le contrôle post-manche : même injection, fenêtre pleine
# 20 s (flips toutes les ~2,9 s jusqu'à 35,20), draws/image tardif via clears
# (Δdraws/ΔN = draws/flip ici : N incrémente de 60/flip, draws de dpf*60).
make_full_log() { # $1=chemin $2=draws/flip (entier)
    python3 - "$1" "$2" <<'PYEOF'
import sys
path, dpf = sys.argv[1], int(sys.argv[2])
lines = ["I  10.000000 [ 1] input: vpad file: ly- at 0.20s for 25.00s"]
draws, n = 1000000, 1000
t = 12.0
for _ in range(16):
    lines.append("I  %.6f [ 1] wgpu: counters: draws %d textures 1 views 1 pipelines 1 (created 1) frame 1 | per draw: bind_for 0 us" % (t, draws))
    t += 0.2; draws += 5000
ft = 17.0
for k in range(7):  # flips 17,0 .. ~34,4 (fenêtre pleine [15,20 ; 35,20])
    lines.append("I  %.6f [ 1] rsx: flip %d (buffer 0) worst 33.0 ms, >50ms 0, >100ms 0" % (ft, 2981 + 60 * k))
    lines.append("I  %.6f [ 1] wgpu: counters: draws %d textures 1 views 1 pipelines 1 (created 1) frame 1 | per draw: bind_for 0 us" % (ft - 0.1, draws))
    lines.append("I  %.6f [ 1] wgpu: game clear #%d mask 0xf1 (draws %d) tgt 0x0" % (ft + 0.1, n, draws))
    ft += 2.9; n += 60; draws += dpf * 60
open(path, "w").write("\n".join(lines) + "\n")
PYEOF
}
mkdir -p "$TMPBASE/ok" "$TMPBASE/bad" "$TMPBASE/fullok" "$TMPBASE/fullbad"
make_log "$TMPBASE/ok/ps3base.log" 1083      # conforme centre 1083 ±15 % (0 %)
make_log "$TMPBASE/bad/ps3base.log" 1400     # hors bande (+29,3 %)
make_full_log "$TMPBASE/fullok/ps3base.log" 1000   # post : dpf aligné plein + dpi tardif vs 999
make_full_log "$TMPBASE/fullbad/ps3base.log" 1400  # post : hors bande des deux métriques

extract_guard() {
    # Extraction par bornes de FONCTION (awk) : sed '/^charge_post_check() {/'
    # attraperait l'en-tête de la ligne de commentaire de charge_guard_check
    # (« # charge_post_check ... » ne s'y prête pas, mais les fonctions
    # imbriquées de post_check referment les blocs plus tôt) — awk suit
    # les accolades au niveau 0, sûr pour les 3 fonctions.
    awk '
        /^_charge_guard_eval\(\) \{/ {w=1}
        w {print}
        w && /^\}/ {exit}
    ' "$SCRIPT" > "$TMPBASE/eval.sh"
    awk '
        /^charge_guard_check\(\) \{/ {w=1}
        w {print}
        w && /^\}/ {exit}
    ' "$SCRIPT" > "$TMPBASE/check.sh"
    ( awk '
        /^charge_post_check\(\) \{/ {w=1}
        w {print}
        w && /^\}/ {exit}
      ' "$SCRIPT" ) > "$TMPBASE/post.sh"
}
extract_guard
[ -s "$TMPBASE/eval.sh" ] && [ -s "$TMPBASE/check.sh" ] && [ -s "$TMPBASE/post.sh" ] && pass "fonctions garde-charge extraites (eval+check+post)" || fail "extraction garde-charge échouée"

run_guard() { # $1=rdir $2=log $3=dpf $4=pct : rc = die (1) ou 0
    bash -c '
        set -uo pipefail
        LOG="$1/session.log"; : > "$LOG"
        CHARGE_DPF="$3"; CHARGE_BAND=999; CHARGE_BAND_PCT="$4"; CHARGE_GUARD=1
        say() { printf "%s\n" "$*"; }
        alarm() { printf "ALARME: %s\n" "$*" >&2; }
        die() { printf "ABORT: %s\n" "$*"; exit 1; }
        restore_ref() { printf "RESTORED c36ba73b (simulation)\n"; return 0; }
        release_lock() { printf "free (simulation)\n"; }
        trap '\''restore_ref; release_lock'\'' EXIT
        . "$5"; . "$6"
        charge_guard_check "$1" "$2" "SIM"
    ' _ "$1" "$2" "$3" "$4" "$TMPBASE/eval.sh" "$TMPBASE/check.sh" 2>&1
}
run_post() { # $1=rdir : rc de charge_post_check (0 conforme, 2 hors bande)
    bash -c '
        set -uo pipefail
        LOG="$1/session.log"; : > "$LOG"
        CHARGE_DPF=1083; CHARGE_BAND="${2:-999}"; CHARGE_BAND_PCT=15; CHARGE_GUARD=1
        say() { printf "%s\n" "$*"; }
        alarm() { printf "ALARME: %s\n" "$*" >&2; }
        . "$3"; . "$4"
        if [ -n "${5:-}" ]; then . "$5"; fi
        charge_post_check "$1" "SIM"
    ' _ "$1" "${2:-999}" "$TMPBASE/eval.sh" "$TMPBASE/post.sh" "$TMPBASE/check.sh" 2>&1
}

# conforme à 10 s : continuation, aucun rejet
out=$(run_guard "$TMPBASE/ok" "$TMPBASE/ok/ps3base.log" 1083 15); rc=$?
expect_rc "garde-charge conforme (1083 vs centre 1083)" 0 "$rc"
has "garde-charge manche SIM OK" "$out" "conforme journalisé OK (draws/flip)"
hasnt "CHARGE HORS BANDE" "$out" "conforme: aucun rejet"
[ ! -s "$TMPBASE/ok/charge-reject.txt" ] && pass "conforme: pas de charge-reject.txt" || fail "conforme: charge-reject.txt présent"

# hors bande à 10 s : rejet explicite + abort propre (restauration rejouée par trap)
out=$(run_guard "$TMPBASE/bad" "$TMPBASE/bad/ps3base.log" 1083 15); rc=$?
expect_rc "garde-charge hors bande (1400 vs 1083) abort" 1 "$rc"
has "CHARGE HORS BANDE (draws/flip 1400.0,+29.3%) — manche rejetée" "$out" "journal explicite CHARGE HORS BANDE (draws/flip x,%)"
has "manche rejetée" "$out" "rejet explicité"
has "RESTORED c36ba73b" "$out" "restauration c36ba73b rejouée (trap simulation)"
has "free" "$out" "ligne free rendue (trap simulation)"
has "CHARGE HORS BANDE" "$(cat "$TMPBASE/bad/charge-reject.txt" 2>/dev/null)" "preuve durable charge-reject.txt"

# bande relevée vers HAUT (centre 1150 ±15 % = [978,1323]) : 1400 toujours hors ;
# log à 1150 doit passer avec centre 1150.
make_log "$TMPBASE/bad/ps3base.log" 1150
out=$(run_guard "$TMPBASE/bad" "$TMPBASE/bad/ps3base.log" 1150 15); rc=$?
expect_rc "garde-charge 1150 vs CHARGE_DPF=1150" 0 "$rc"
has "garde-charge manche SIM OK" "$out" "centre relevé 1150: conforme"

# source absente à 10 s (log sans counters/flip) : pas de rejet, continuation
: > "$TMPBASE/ok/empty.log"
out=$(run_guard "$TMPBASE/ok" "$TMPBASE/ok/empty.log" 1083 15); rc=$?
expect_rc "garde-charge source absente: continuation" 0 "$rc"
has "pas de rejet" "$out" "source absente journalisée sans rejet"

# --- 6. contrôle post-manche (log complet) ---
out=$(run_post "$TMPBASE/fullok"); rc=$?
expect_rc "post-manche conforme (1000 vs 1083/999)" 0 "$rc"
has "charge post-manche SIM OK" "$out" "post-manche conforme journalisé"
[ ! -s "$TMPBASE/fullok/charge-post-reject.txt" ] && pass "post conforme: pas de charge-post-reject.txt" || fail "post conforme: charge-post-reject.txt présent"

out=$(run_post "$TMPBASE/fullbad"); rc=$?
expect_rc "post-manche hors bande (1400) invalide" 2 "$rc"
has "CHARGE POST-MANCHE HORS BANDE" "$out" "post-manche hors bande journalisé"
has "CHARGE POST-MANCHE HORS BANDE" "$(cat "$TMPBASE/fullbad/charge-post-reject.txt" 2>/dev/null)" "preuve durable charge-post-reject.txt"

# --- 7. formes inchangées (statique) ---
grep -q 'trap cleanup EXIT' "$SCRIPT" && pass "trap EXIT présent (restauration + free)" || fail "trap EXIT absent"
restore_body=$(sed -n '/^restore_ref() {/,/^}/p' "$SCRIPT")
case "$restore_body" in
    *'$REF_DLL'*'$REF_MD5'*) pass "restore_ref déploie \$REF_DLL et prouve \$REF_MD5" ;;
    *) fail "restore_ref modifié" ;;
esac
grep -q "printf 'free " "$SCRIPT" && pass "ligne free dans release_lock" || fail "ligne free absente"
grep -q 'charge-post-reject.txt' "$SCRIPT" && pass "verdict équité lit charge-post-reject.txt" || fail "invalidation post-manche absente du verdict"
grep -q 'sleep 10' "$SCRIPT" && pass "délai garde 10 s (≥2 flips dans win+6.5)" || fail "délai garde absent"

echo "--- $CASES cas, $FAILS échec(s)"
[ "$FAILS" = 0 ]
