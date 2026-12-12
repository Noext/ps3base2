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

# DLL synthétique AVEC chaînes sentinel + live: (ASCII) : dry-run passe.
printf 'MZ\x90\x00\x03\x00\x00\x00texmemo_off texmemo live: mode=on stub\x00\x01\x02' > "$TMPBASE/with-live.dll"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run "$TMPBASE/with-live.dll" testlive 2>&1); rc=$?
expect_rc "dry-run accepte DLL avec chaînes sentinel+live:" 0 "$rc"
case "$out" in
    *"DRY-RUN"*) pass "dry-run affiche le plan" ;;
    *) fail "dry-run sans plan — sortie: $out" ;;
esac
case "$out" in
    *"LocalState"*) pass "dry-run documente la sentinelle LocalState" ;;
    *) fail "dry-run sans mention LocalState" ;;
esac
[ ! -e "$OUT" ] || fail "dry-run (cas valide) a créé $OUT"

# --- 5 sentinelles : dry-run déduit du build-id + --sentinel forcé ----------
for spec in \
    "texmemo2-live-1000.dll texmemo_off" \
    "ringbatch-live-1000.dll ringbatch_off" \
    "pollless-live-1000.dll pollchunk_off" \
    "unifone-live-1000.dll unifone_off" \
    "putspin-live-1000.dll putspin_off"; do
    set -- $spec
    _dll="$TMPBASE/$1"; _sent="$2"
    printf 'MZ\x90\x00\x03\x00\x00\x00%s live: mode=on stub\x00' "$_sent" > "$_dll"
    out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run "$_dll" "test-$_sent" 2>&1); rc=$?
    expect_rc "dry-run déduit $_sent depuis $1" 0 "$rc"
    case "$out" in
        *"$ _sent"*|*"$_sent"*) pass "dry-run affiche $ _sent" ;;
        *) fail "dry-run $1 sans sentinelle $_sent — sortie: $out" ;;
    esac
done
# --sentinel forcé sur une DLL au nom générique
printf 'MZ\x90\x00\x03\x00\x00\x00unifone_off live: mode=on stub\x00' > "$TMPBASE/generic-live.dll"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run --sentinel unifone_off "$TMPBASE/generic-live.dll" testforced 2>&1); rc=$?
expect_rc "dry-run --sentinel unifone_off forcé" 0 "$rc"

# --- refus : DLL sans le BON nom de sentinelle (mauvais nom) ----------
printf 'MZ\x90\x00\x03\x00\x00\x00ringbatch_off live: mode=on stub\x00' > "$TMPBASE/wrong-name.dll"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run --sentinel texmemo_off "$TMPBASE/wrong-name.dll" testwrong 2>&1); rc=$?
expect_rc "dry-run refuse mauvais nom de sentinelle" 2 "$rc"
case "$out" in
    *"sentinelle"*) pass "refus sentinelle journalisé" ;;
    *) fail "refus sans mention sentinelle — sortie: $out" ;;
esac
printf 'MZ\x90\x00\x03\x00\x00\x00texmemo_off stub sans live\x00' > "$TMPBASE/no-live2.dll"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run "$TMPBASE/no-live2.dll" testnolive2 2>&1); rc=$?
expect_rc "dry-run refuse DLL sans chaîne live:" 2 "$rc"

# --- phases invalides (exit 2 avant contact) --------------------------
printf 'MZ\x90\x00\x03\x00\x00\x00texmemo_off live: mode=on stub\x00' > "$TMPBASE/ok-live.dll"
for bad in "off:60,off:60" "off:5,on:60,off:60" "on:60" "xx:60,on:60,off:60" "off:abc,on:60,off:60" "off:60,on:60,"; do
    out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run --phases "$bad" "$TMPBASE/ok-live.dll" testbad 2>&1); rc=$?
    expect_rc "dry-run refuse phases invalides: $bad" 2 "$rc"
done
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run --phases "off:60,on:60,off:60,on:60" "$TMPBASE/ok-live.dll" testabab 2>&1); rc=$?
expect_rc "dry-run accepte phases ABAB" 0 "$rc"
case "$out" in
    *"off:60,on:60,off:60,on:60"*) pass "dry-run affiche les phases ABAB" ;;
    *) fail "dry-run ABAB sans liste de phases — sortie: $out" ;;
esac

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
    for cap in t0 t-phase-1-off t-phase-2-on t-phase-3-off; do printf 'png-stub' > "$dir/$cap.png"; done
}

validate_dir() { # $1=dossier -> code de retour de --validate-only
    local dir="$1" rc=0
    out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --validate-only "$dir" 2>&1) || rc=$?
    return "$rc"
}

# cas valide : on plus rapide (20 ms) que off (33 ms), régimes de 60 s
# (2000 flips à 33 ms ≈ 66 s) : les bascules ±5 s cadrent les phases.
D1="$TMPBASE/case-valid"; make_log "$D1" 20 33 2000
validate_dir "$D1"; rc=$?
expect_rc "validate-only cas valide (ABA défaut)" 0 "$rc"
[ -s "$D1/live-report.md" ] && pass "live-report.md produit" || fail "live-report.md absent"
[ -s "$D1/phase-1-off.log" ] && [ -s "$D1/phase-2-on.log" ] && [ -s "$D1/phase-3-off.log" ] \
    && pass "logs par phase produits" || fail "logs par phase incomplets"
grep -q 'validation: valide' "$D1/validation.txt" 2>/dev/null \
    && pass "validation valide journalisée" || fail "validation.txt sans « valide »"
grep -q 'phase-1-off' "$D1/live-report.md" 2>/dev/null \
    && pass "tableau par phase dans live-report.md" || fail "tableau par phase absent du rapport"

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
for cap in t0 t-phase-1-off t-phase-2-on t-phase-3-off; do printf 'png-stub' > "$D3/$cap.png"; done
validate_dir "$D3"; rc=$?
expect_rc "validate-only chauffe (phase off rejetée) reste valide" 0 "$rc"
grep -qi 'rejet' "$D3/validation.txt" 2>/dev/null \
    && pass "rejet chauffe journalisé" || fail "rejet chauffe non journalisé"

# cas N insuffisant : 100 flips/régime < 300 -> code 4
D4="$TMPBASE/case-small"; make_log "$D4" 20 33 100
validate_dir "$D4"; rc=$?
expect_rc "validate-only phases <300 images refusées" 4 "$rc"

# cas ABAB + compteurs par blocs ≥50 ms (somme, jamais cumulatif)
# phases: off 60 s (33 ms), on 60 s (20 ms), off 60 s (33 ms), on 60 s (20 ms)
# blocs : 1 ligne sur 60 porte >50ms=2 >100ms=1 (somme ~ N/60*2).
D5="$TMPBASE/case-abab"
mkdir -p "$D5"
printf '1712345678.500000\n' > "$D5/fixe-anchor.txt"
printf 'pollchunk_off\n' > "$D5/live-sentinel.txt"
printf 'off:60,on:60,off:60,on:60\n' > "$D5/live-phases.txt"
for cap in t0 t-phase-1-off t-phase-2-on t-phase-3-off t-phase-4-on; do printf 'png-stub' > "$D5/$cap.png"; done
python3 - "$D5/ps3base.log" <<'PY'
import sys
p = sys.argv[1]
lines = []
t = 1.0; f = 0
def flips(n, ms, ge50_every):
    global t, f
    for i in range(n):
        f += 1; t += ms / 1000.0
        g50 = 2 if (ge50_every and f % 60 == 0) else 0
        g100 = 1 if (ge50_every and f % 60 == 0) else 0
        lines.append(f"I {t:.3f} [  136] rsx: flip {f} (buffer 0) worst 20.0 ms, >50ms {g50}, >100ms {g100}")
def live(mode, frame):
    global t
    t += 0.5
    lines.append(f"I {t:.3f} [wgpu] pollchunk live: mode={mode} frame={frame} saved={frame} emitted={frame*2}")
lines.append(f"I {t:.3f} [boot] build: id pollless-live-7777")
t = 61.0
live("off", 60)          # amorçage
flips(2000, 33, True)    # phase 1 off (66 s)
live("on", 9999)         # phase 2 on
flips(3000, 20, False)   # on propre (60 s, aucun ≥50)
live("off", 19999)       # phase 3 off
flips(2000, 33, True)
live("on", 29999)        # phase 4 on
flips(3000, 20, False)
lines.append(f"I {t + 0.4:.3f} [  136] rsx: flip {f + 1} (buffer 0) worst 1.0 ms, >50ms 0, >100ms 0")
open(p, "w").write("\n".join(lines) + "\n")
PY
validate_dir "$D5"; rc=$?
expect_rc "validate-only ABAB (pollchunk) valide" 0 "$rc"
for ph in phase-1-off phase-2-on phase-3-off phase-4-on; do
    [ -s "$D5/$ph.log" ] && pass "log $ph produit" || fail "log $ph absent"
done
python3 - "$D5/segments.json" <<'PY'
import json, sys
d = json.load(open(sys.argv[1]))
per = d["per_regime"]
ok_on = (per["phase-2-on"]["ge50_count"] == 0)
ok_off = (per["phase-1-off"]["ge50_count"] or 0) > 0
comp = d["comparison"]
ok_delta = (comp["delta_on_vs_off_pct"] is not None and comp["delta_on_vs_off_pct"] < 0)
ok_p50 = all(per[k].get("p50_ms") is not None for k in per)
print("ABABCHECK ge50_on0=%s ge50_off>0=%s delta<0=%s p50=%s" % (ok_on, ok_off, ok_delta, ok_p50))
sys.exit(0 if (ok_on and ok_off and ok_delta and ok_p50) else 1)
PY
[ $? = 0 ] && pass "ABAB blocs ≥50/p50/delta cohérents" || fail "ABAB blocs ≥50/p50/delta incohérents"
grep -q 'phase-4-on' "$D5/live-report.md" 2>/dev/null \
    && pass "rapport ABAB liste 4 phases" || fail "rapport ABAB tronqué"

printf 'tests live-ab: %s cas, %s échec(s)\n' "$CASES" "$FAILS"
[ "$FAILS" = 0 ]
