#!/usr/bin/env bash
# test_xbox_fair_ab_same_id.sh — FAIR_ALLOW_SAME_ID=1 (MODE A/A même
# build-id autorisé, variance de boot ; docs/perf/AA-SAME-ID.md).
# AUCUNE console, AUCUN SMB, AUCUN http.server, aucun fichier >50 Mo :
# `bash -n` + `--dry-run` + extraction du bloc python annexe sur
# frames.bin synthétiques. Fichiers sous /tmp/opencode/same-id-test-$$.
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
SCRIPT="$HERE/xbox-fair-ab-session.sh"
TMPBASE="/tmp/opencode/same-id-test-$$"
mkdir -p "$TMPBASE"
cleanup_tmp() { rm -rf "$TMPBASE"; }
trap cleanup_tmp EXIT

FAILS=0; CASES=0
pass() { CASES=$((CASES+1)); printf 'ok %s - %s\n' "$CASES" "$1"; }
fail() { CASES=$((CASES+1)); FAILS=$((FAILS+1)); printf 'FAIL %s - %s\n' "$CASES" "$1" >&2; }
expect_rc() { if [ "$3" = "$2" ]; then pass "$1 (exit=$3)"; else fail "$1 (exit=$3 attendu=$2)"; fi; }
has() { case "$2" in *"$1"*) pass "$3" ;; *) fail "$3 — sortie: $2" ;; esac; }
hasnt() { case "$2" in *"$1"*) fail "$3 — sortie: $2" ;; *) pass "$3" ;; esac; }

# --- 1. syntaxe ---
bash -n "$SCRIPT" 2>"$TMPBASE/bash-n.err"; expect_rc "bash -n" 0 "$?"
[ -s "$TMPBASE/bash-n.err" ] && cat "$TMPBASE/bash-n.err" >&2 || true

# --- 2. dry-run même md5 SANS drapeau : refus inchangé (exit 2) ---
SAME_MD5=fbb1c43f067fded4ce823aa051a0584a
SAME_SIZE=63591936
out=$(env XBOX_IMMUT=0 FAIR_ALLOW_SAME_ID=0 OUT="$TMPBASE/out" \
        A_SRC="smb:_candidates/gta/frames-hist-2332.dll" A_MD5="$SAME_MD5" \
        A_SIZE="$SAME_SIZE" EXPECT_A_ID=frames-hist-2332 EXPECT_B_ID=frames-hist-2332 \
        B_MD5="$SAME_MD5" B_SIZE="$SAME_SIZE" \
        bash "$SCRIPT" --dry-run 'smb:_candidates/gta/frames-hist-2332.dll' sameid 2>&1); rc=$?
expect_rc "dry-run même md5 sans drapeau refusé" 2 "$rc"
has "ont le même md5" "$out" "refus pré-vol cite le même md5"
hasnt "variance de boot" "$out" "sans drapeau: aucun MODE A/A annoncé"

# --- 3. dry-run même md5 AVEC drapeau : accepté ---
out=$(env XBOX_IMMUT=0 FAIR_ALLOW_SAME_ID=1 OUT="$TMPBASE/out" \
        A_SRC="smb:_candidates/gta/frames-hist-2332.dll" A_MD5="$SAME_MD5" \
        A_SIZE="$SAME_SIZE" EXPECT_A_ID=frames-hist-2332 EXPECT_B_ID=frames-hist-2332 \
        B_MD5="$SAME_MD5" B_SIZE="$SAME_SIZE" \
        bash "$SCRIPT" --dry-run 'smb:_candidates/gta/frames-hist-2332.dll' sameid 2>&1); rc=$?
expect_rc "dry-run même md5 avec FAIR_ALLOW_SAME_ID=1 accepté" 0 "$rc"
has "MODE A/A (même build-id autorisé) — variance de boot" "$out" "journal explicite MODE A/A en tête du plan"

# --- 4. même fichier local des deux bras ---
printf 'same-dll-stub' > "$TMPBASE/same.dll"
printf 'sessionframes GOWA_FRAMES_HIST probe-stub' >> "$TMPBASE/same.dll"
SAME_LOCAL_MD5=$(md5sum "$TMPBASE/same.dll" | cut -d' ' -f1)
SAME_LOCAL_SIZE=$(stat -c %s "$TMPBASE/same.dll")
out=$(env XBOX_IMMUT=0 FAIR_ALLOW_SAME_ID=0 OUT="$TMPBASE/out" \
        A_SRC="local:$TMPBASE/same.dll" A_MD5="$SAME_LOCAL_MD5" \
        A_SIZE="$SAME_LOCAL_SIZE" EXPECT_A_ID=same-id EXPECT_B_ID=same-id \
        B_MD5="$SAME_LOCAL_MD5" B_SIZE="$SAME_LOCAL_SIZE" \
        bash "$SCRIPT" --dry-run "$TMPBASE/same.dll" sameid 2>&1); rc=$?
expect_rc "dry-run même fichier local sans drapeau refusé" 2 "$rc"
out=$(env XBOX_IMMUT=0 FAIR_ALLOW_SAME_ID=1 OUT="$TMPBASE/out" \
        A_SRC="local:$TMPBASE/same.dll" A_MD5="$SAME_LOCAL_MD5" \
        A_SIZE="$SAME_LOCAL_SIZE" EXPECT_A_ID=same-id EXPECT_B_ID=same-id \
        B_MD5="$SAME_LOCAL_MD5" B_SIZE="$SAME_LOCAL_SIZE" \
        bash "$SCRIPT" --dry-run "$TMPBASE/same.dll" sameid 2>&1); rc=$?
expect_rc "dry-run même fichier local avec drapeau accepté" 0 "$rc"
has "MODE A/A (même build-id autorisé) — variance de boot" "$out" "MODE A/A annoncé (local)"

# --- 5. gardes inchangées hors les trois levées (statique) ---
# (a) manche B : EXPECT_B_ID explicite testé AVANT le drapeau ;
#     le drapeau n'ouvre que la branche « EXPECT_B_ID vide ».
cb=$(sed -n '/^check_build_id() {/,/^}/p' "$SCRIPT")
exp_line=$(printf '%s\n' "$cb" | grep -n 'if \[ -n "\$exp" \]')
flag_line=$(printf '%s\n' "$cb" | grep -n 'FAIR_ALLOW_SAME_ID')
if [ -n "$exp_line" ] && [ -n "$flag_line" ] \
   && [ "$(printf '%s' "$exp_line" | cut -d: -f1)" -lt "$(printf '%s' "$flag_line" | cut -d: -f1)" ]; then
    pass "check_build_id: EXPECT_B_ID explicite exigé avant le drapeau"
else
    fail "check_build_id: ordre des gardes modifié (exp=$exp_line flag=$flag_line)"
fi
# (b) verdict exit 4 levé uniquement sous drapeau.
grep -q '\[ "\$id_a" = "\$id_b" \] && \[ "\$FAIR_ALLOW_SAME_ID" != 1 \]' "$SCRIPT" \
    && pass "verdict: refus build-id identiques conditionné au drapeau" \
    || fail "verdict: garde build-id identiques modifiée"
grep -q 'MODE A/A (même build-id autorisé) — variance de boot : build-id A/B identiques' "$SCRIPT" \
    && pass "verdict: journal MODE A/A explicite" \
    || fail "verdict: journal MODE A/A absent"
# (c) restauration toujours c36ba73b, garde de tour présente (inchangés).
restore_body=$(sed -n '/^restore_ref() {/,/^}/p' "$SCRIPT")
case "$restore_body" in
    *'$REF_DLL'*'$REF_MD5'*) pass "restore_ref déploie \$REF_DLL et prouve \$REF_MD5" ;;
    *) fail "restore_ref modifié" ;;
esac
grep -q 'turn_guard_check gta' "$SCRIPT" \
    && pass "garde de tour présente" || fail "garde de tour absente"

# --- 6. annexe variance : cas divergent |A1-A2| > 5 pts => INVALIDE ---
# Extraction du bloc python embarqué (celui qui écrit aa-same-id.json).
python3 - "$SCRIPT" "$TMPBASE/annex.py" <<'PYEOF'
import sys
src = open(sys.argv[1], encoding="utf-8").read()
idx = src.index("aa-same-id.json")
start = src.rfind("<<'PYEOF'", 0, idx)
body = src.index("\n", start) + 1
end = src.index("\nPYEOF", body)
open(sys.argv[2], "w", encoding="utf-8").write(src[body:end])
PYEOF
[ -s "$TMPBASE/annex.py" ] && pass "bloc python annexe extrait" || fail "bloc python annexe introuvable"

make_frames() { # $1=chemin $2=n_vb1 $3=n_vb5
    python3 - "$1" "$2" "$3" <<'PYEOF'
import struct, sys
path, n1, n5 = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
rec = struct.Struct("<d12f6I")
out = b"GFRM1\x00\x00\x00"
t = 10.0
for gap, n in ((16.7, n1), (80.0, n5)):
    for _ in range(n):
        out += rec.pack(t, gap, *([0.0] * 11), *([0] * 6))
        t += 0.05
open(path, "wb").write(out)
PYEOF
}
CASE="$TMPBASE/case-divergent"; mkdir -p "$CASE"/A1 "$CASE"/A2 "$CASE"/B1 "$CASE"/B2
make_frames "$CASE/A1/frames.bin" 100 0     # ≥3 vb 0 %
make_frames "$CASE/A2/frames.bin" 90 10     # ≥3 vb 10 % -> écart 10 pts > 5
make_frames "$CASE/B1/frames.bin" 100 0
make_frames "$CASE/B2/frames.bin" 100 0
printf '{"verdict":"neutre"}\n' > "$CASE/verdict.json"
python3 "$TMPBASE/annex.py" "$CASE" > "$TMPBASE/annex-out.txt" 2>&1; rc=$?
expect_rc "annexe python cas divergent" 0 "$rc"
has "INVALIDE" "$(cat "$TMPBASE/annex-out.txt")" "annexe signale INVALIDE (|A1-A2|=10 pts > 5)"
python3 - "$CASE/aa-same-id.json" <<'PYEOF'
import json, sys
d = json.load(open(sys.argv[1]))
assert d["verdict_annexe"] == "INVALIDE", d
assert abs(d["drift_ge3_pts"] - 10.0) < 1e-6, d["drift_ge3_pts"]
assert d["A1_vs_A2"]["ge3_pct_a"] == 0.0 and d["A1_vs_A2"]["ge3_pct_b"] == 10.0, d["A1_vs_A2"]
assert d["pool"]["ge3_pct"]["A"] == 5.0 and d["pool"]["ge3_pct"]["B"] == 0.0, d["pool"]
assert d["B1_vs_B2"]["ge3_delta_pts"] == 0.0, d["B1_vs_B2"]
assert d["legs"]["A1"]["gap_mean_ms"] is not None
v = json.load(open(sys.argv[1].replace("aa-same-id.json", "verdict.json")))
assert v["aa_same_id"]["verdict_annexe"] == "INVALIDE", v
print("json annexe convergent (INVALIDE, poolé, verdict.json fusionné)")
PYEOF
[ "$?" = 0 ] && pass "aa-same-id.json divergent: INVALIDE + valeurs poolées" || fail "aa-same-id.json divergent incorrect"

# --- 7. annexe : cas comparable (écart ≤ 5 pts) => comparable ---
CASE2="$TMPBASE/case-ok"; mkdir -p "$CASE2"/A1 "$CASE2"/A2 "$CASE2"/B1 "$CASE2"/B2
make_frames "$CASE2/A1/frames.bin" 100 0
make_frames "$CASE2/A2/frames.bin" 99 1      # ≥3 vb 1 % -> écart 1 pt ≤ 5
make_frames "$CASE2/B1/frames.bin" 100 0
make_frames "$CASE2/B2/frames.bin" 100 0
printf '{"verdict":"neutre"}\n' > "$CASE2/verdict.json"
python3 "$TMPBASE/annex.py" "$CASE2" > "$TMPBASE/annex-out2.txt" 2>&1; rc=$?
expect_rc "annexe python cas comparable" 0 "$rc"
python3 - "$CASE2/aa-same-id.json" <<'PYEOF'
import json, sys
d = json.load(open(sys.argv[1]))
assert d["verdict_annexe"] == "comparable", d
assert abs(d["drift_ge3_pts"] - 1.0) < 1e-6, d["drift_ge3_pts"]
print("json annexe comparable")
PYEOF
[ "$?" = 0 ] && pass "aa-same-id.json comparable: pas d'INVALIDE" || fail "aa-same-id.json comparable incorrect"

echo "--- $CASES cas, $FAILS échec(s)"
[ "$FAILS" = 0 ]
