#!/usr/bin/env bash
# test_xbox_live_ab_session.sh — tests synthétiques du script live A/B.
# Aucune console, aucun SMB, aucun http.server. Fichiers synthétiques
# sous /root/Dev/ps3/xbox-proof/.live-ab-test-$$ (purgés en trap EXIT).
# Vérifie : bash -n, --dry-run sans contact (refus DLL sans `live:`),
# --validate-only (séquence live, rejet chauffe, distributions).
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
SCRIPT="$HERE/xbox-live-ab-session.sh"
TMPBASE="/root/Dev/ps3/xbox-proof/.live-ab-test-$$"
mkdir -p "$TMPBASE"
cleanup_tmp() { rm -rf "$TMPBASE"; }
trap cleanup_tmp EXIT

FAILS=0; CASES=0
pass() { CASES=$((CASES+1)); printf 'ok %s - %s\n' "$CASES" "$1"; }
fail() { CASES=$((CASES+1)); FAILS=$((FAILS+1)); printf 'FAIL %s - %s\n' "$CASES" "$1" >&2; }
expect_rc() { # $1=nom $2=attendu $3=obtenu
    if [ "$3" = "$2" ]; then pass "$1 (exit=$3)"; else fail "$1 (exit=$3 attendu=$2)"; fi
}

# 1 — syntaxe
bash -n "$SCRIPT" 2>"$TMPBASE/bash-n.err"; rc=$?
expect_rc "bash -n script live" 0 "$rc"
[ -s "$TMPBASE/bash-n.err" ] && cat "$TMPBASE/bash-n.err" >&2 || true

A_DLL="/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll"
OUT="$TMPBASE/out"
COMMON_ENV=(XBOX_IMMUT=0 OUT="$OUT" A_DLL="$A_DLL")

# DLL synthétique SANS chaîne live: (binaire minimal) : le dry-run doit
# refuser exit 2 sans aucun contact.
printf 'MZ\x90\x00\x03\x00\x00\x00fake-pe-no-live-string-here' > "$TMPBASE/no-live.dll"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run "$TMPBASE/no-live.dll" testnolive 2>&1); rc=$?
expect_rc "dry-run refuse DLL sans chaîne live:" 2 "$rc"
case "$out" in
    *"sans chaîne"*|*"live:"*) pass "message de refus cite la chaîne live:" ;;
    *) fail "message de refus sans mention live: — sortie: $out" ;;
esac
[ ! -e "$OUT" ] && pass "dry-run n'a créé aucun dossier de sortie" \
    || fail "dry-run a créé $OUT (contact ou écriture suspecte)"

# DLL synthétique AVEC chaîne live: (ASCII) : dry-run passe, plan affiché.
printf 'MZ\x90\x00\x03\x00\x00\x00texmemo live: mode=on stub\x00\x01\x02' > "$TMPBASE/with-live.dll"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run "$TMPBASE/with-live.dll" testlive 2>&1); rc=$?
expect_rc "dry-run accepte DLL avec chaîne live:" 0 "$rc"
case "$out" in
    *"DRY-RUN"*) pass "dry-run affiche le plan" ;;
    *) fail "dry-run sans plan — sortie: $out" ;;
esac
case "$out" in
    *"LocalState"*) pass "dry-run documente la sentinelle LocalState" ;;
    *) fail "dry-run sans mention LocalState" ;;
esac
[ ! -e "$OUT" ] || fail "dry-run (cas valide) a créé $OUT"

# --- fabrique de logs synthétiques (timestamps relatifs, compteurs) ---
# $1=dossier $2=espacement on (ms) $3=espacement off (ms) $4=flips/régime
make_log() {
    local dir="$1" on_ms="$2" off_ms="$3" per="$4"
    mkdir -p "$dir"
    printf '1712345678.500000\n' > "$dir/fixe-anchor.txt"
    printf 'texmemo_off\n' > "$dir/live-sentinel.txt"
    : > "$dir/ps3base.log"
    local f=0 t=1.0
    printf 'I %.3f [boot] build: id texmemo2-live-9999\n' "$t" >> "$dir/ps3base.log"
    # amorçage : premier live (off, état initial) puis flips off1
    t=$(python3 -c 'print(f"{1.0+60.0:.3f}")')
    printf 'I %.3f [wgpu] texmemo live: mode=off frame=60 saved=0 emitted=0\n' "$t" >> "$dir/ps3base.log"
    local i
    for i in $(seq 1 "$per"); do
        f=$((f + 1)); t=$(python3 -c "print(f'{$t + $off_ms / 1000.0:.3f}')")
        printf 'I %.3f [ %3d] rsx: flip %d (buffer 0) worst 0.0 ms, >50ms 0, >100ms 0\n' "$t" 136 "$f" >> "$dir/ps3base.log"
    done
    local t_on; t_on=$(python3 -c "print(f'{$t + 0.5:.3f}')")
    printf 'I %.3f [wgpu] texmemo live: mode=on frame=%d saved=1 emitted=2\n' "$t_on" "$((60 * ($per + 1)))" >> "$dir/ps3base.log"
    t=$t_on
    for i in $(seq 1 "$per"); do
        f=$((f + 1)); t=$(python3 -c "print(f'{$t + $on_ms / 1000.0:.3f}')")
        printf 'I %.3f [ %3d] rsx: flip %d (buffer 0) worst 0.0 ms, >50ms 0, >100ms 0\n' "$t" 136 "$f" >> "$dir/ps3base.log"
    done
    local t_off2; t_off2=$(python3 -c "print(f'{$t + 0.5:.3f}')")
    printf 'I %.3f [wgpu] texmemo live: mode=off frame=%d saved=3 emitted=4\n' "$t_off2" "$((60 * (2 * $per + 1)))" >> "$dir/ps3base.log"
    t=$t_off2
    for i in $(seq 1 "$per"); do
        f=$((f + 1)); t=$(python3 -c "print(f'{$t + $off_ms / 1000.0:.3f}')")
        printf 'I %.3f [ %3d] rsx: flip %d (buffer 0) worst 0.0 ms, >50ms 0, >100ms 0\n' "$t" 136 "$f" >> "$dir/ps3base.log"
    done
    printf 'I %.3f [ %3d] rsx: flip %d (buffer 0) worst 0.0 ms, >50ms 0, >100ms 0\n' "$(python3 -c "print(f'{$t + 0.4:.3f}')")" 136 "$((f + 1))" >> "$dir/ps3base.log"
    for cap in t0 t-off1 t-on t-off2; do printf 'png-stub' > "$dir/$cap.png"; done
}

validate_dir() { # $1=dossier -> code de retour de --validate-only
    local dir="$1" rc=0
    out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --validate-only "$dir" 2>&1) || rc=$?
    return "$rc"
}

# cas valide : on plus rapide (20 ms) que off (33 ms), 400 flips/régime
# sur des régimes de 60 s (2000 flips à 33 ms ≈ 66 s) : les bornes t_on±5
# et la durée REGIME=60 cadrent les fenêtres comme en session réelle.
D1="$TMPBASE/case-valid"; make_log "$D1" 20 33 2000
validate_dir "$D1"; rc=$?
expect_rc "validate-only cas valide (off,on,off)" 0 "$rc"
[ -s "$D1/live-report.md" ] && pass "live-report.md produit" || fail "live-report.md absent"
[ -s "$D1/off1.log" ] && [ -s "$D1/on.log" ] && [ -s "$D1/off2.log" ] \
    && pass "logs par régime produits" || fail "logs par régime incomplets"
grep -q 'validation: valide' "$D1/validation.txt" 2>/dev/null \
    && pass "validation valide journalisée" || fail "validation.txt sans « valide »"

# cas séquence invalide : on retiré du log -> code 4
D2="$TMPBASE/case-badseq"; make_log "$D2" 20 33 400
grep -v 'mode=on' "$D2/ps3base.log" > "$D2/tmp.log" && mv "$D2/tmp.log" "$D2/ps3base.log"
validate_dir "$D2"; rc=$?
expect_rc "validate-only séquence sans on refusée" 4 "$rc"

# cas chauffe : off1 lente (50 ms) puis on (20 ms), off2 rapide (20 ms)
# -> dérive off1/off2 >2 % : off1 rejetée, comparaison sur off2
D3="$TMPBASE/case-warmup"
mkdir -p "$D3"
printf '1712345678.500000\n' > "$D3/fixe-anchor.txt"
printf 'texmemo_off\n' > "$D3/live-sentinel.txt"
: > "$D3/ps3base.log"
python3 - "$D3/ps3base.log" <<'PY'
import sys
p = sys.argv[1] + ""
lines = []
t = 1.0; f = 0
lines.append(f"I {t:.3f} [boot] build: id texmemo2-live-9999")
t = 61.0
lines.append(f"I {t:.3f} [wgpu] texmemo live: mode=off frame=60 saved=0 emitted=0")
# régimes de 60 s : 1200 flips à 50 ms, 3000 à 20 ms
for _ in range(1200):
    f += 1; t += 0.050
    lines.append(f"I {t:.3f} [  136] rsx: flip {f} (buffer 0) worst 0.0 ms, >50ms 0, >100ms 0")
t += 0.5
lines.append(f"I {t:.3f} [wgpu] texmemo live: mode=on frame=9999 saved=1 emitted=2")
for _ in range(3000):
    f += 1; t += 0.020
    lines.append(f"I {t:.3f} [  136] rsx: flip {f} (buffer 0) worst 0.0 ms, >50ms 0, >100ms 0")
t += 0.5
lines.append(f"I {t:.3f} [wgpu] texmemo live: mode=off frame=19999 saved=3 emitted=4")
for _ in range(3000):
    f += 1; t += 0.020
    lines.append(f"I {t:.3f} [  136] rsx: flip {f} (buffer 0) worst 0.0 ms, >50ms 0, >100ms 0")
lines.append(f"I {t + 0.4:.3f} [  136] rsx: flip {f + 1} (buffer 0) worst 0.0 ms, >50ms 0, >100ms 0")
open(p, "w").write("\n".join(lines) + "\n")
PY
for cap in t0 t-off1 t-on t-off2; do printf 'png-stub' > "$D3/$cap.png"; done
validate_dir "$D3"; rc=$?
expect_rc "validate-only chauffe (off1 rejetée) reste valide" 0 "$rc"
grep -q 'off1.*rejet' "$D3/validation.txt" 2>/dev/null \
    && pass "rejet chauffe journalisé" || fail "rejet chauffe non journalisé"

# cas N insuffisant : 100 flips/régime < 300 -> code 4
D4="$TMPBASE/case-small"; make_log "$D4" 20 33 100
validate_dir "$D4"; rc=$?
expect_rc "validate-only régimes <300 images refusés" 4 "$rc"

printf 'tests live-ab: %s cas, %s échec(s)\n' "$CASES" "$FAILS"
[ "$FAILS" = 0 ]
