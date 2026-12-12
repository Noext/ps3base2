#!/usr/bin/env bash
# test_xbox_fair_ab_a_override.sh — override du bras A de
# xbox-fair-ab-session.sh (docs/perf/A-ARM-OVERRIDE.md). AUCUNE console,
# AUCUN SMB, AUCUN http.server, aucun fichier >50 Mo : uniquement
# `bash -n` + `--dry-run` + lectures statiques du script (restauration).
# Fichiers synthétiques sous /tmp/opencode/a-override-test-$$ (purgés).
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
SCRIPT="$HERE/xbox-fair-ab-session.sh"
TMPBASE="/tmp/opencode/a-override-test-$$"
mkdir -p "$TMPBASE"
cleanup_tmp() { rm -rf "$TMPBASE"; }
trap cleanup_tmp EXIT

FAILS=0; CASES=0
pass() { CASES=$((CASES+1)); printf 'ok %s - %s\n' "$CASES" "$1"; }
fail() { CASES=$((CASES+1)); FAILS=$((FAILS+1)); printf 'FAIL %s - %s\n' "$CASES" "$1" >&2; }
expect_rc() { if [ "$3" = "$2" ]; then pass "$1 (exit=$3)"; else fail "$1 (exit=$3 attendu=$2)"; fi; }
has() { case "$2" in *"$1"*) pass "$3" ;; *) fail "$3 — sortie: $2" ;; esac; }

# 1 — syntaxe
bash -n "$SCRIPT" 2>"$TMPBASE/bash-n.err"; expect_rc "bash -n" 0 "$?"
[ -s "$TMPBASE/bash-n.err" ] && cat "$TMPBASE/bash-n.err" >&2 || true

# B synthétique local (4 octets) : dry-run calcule son md5, aucun scellement.
printf 'stub' > "$TMPBASE/b.dll"

DRY() { env XBOX_IMMUT=0 OUT="$TMPBASE/out" "$@" bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" aoverride 2>&1; }

# 2 — sans override : comportement historique (A = c36ba73b, md5 figé)
out=$(DRY); rc=$?
expect_rc "dry-run sans override" 0 "$rc"
has "c36ba73beeb2ce327c031a3249c4a6ff" "$out" "sans override: A md5 figé c36ba73b"
has "build-id attendu 'unversioned'" "$out" "sans override: EXPECT_A_ID unversioned"

# 3 — avec override smb: (md5/taille scellés factices, dry-run ne touche rien)
FAKE_MD5=0123456789abcdef0123456789abcdef
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out" \
        A_SRC="smb:_candidates/gta/frames-hist-2155.dll" A_MD5="$FAKE_MD5" \
        A_SIZE=69000000 EXPECT_A_ID=frames-hist-2155 \
        bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" aoverride 2>&1); rc=$?
expect_rc "dry-run A_SRC=smb: + md5" 0 "$rc"
has "A (override)" "$out" "override smb: plan annonce A (override)"
has "smb:_candidates/gta/frames-hist-2155.dll" "$out" "override smb: source A dans le plan"
has "frames-hist-2155" "$out" "override smb: EXPECT_A_ID dans le plan"

# 4 — override local: (fichier synthétique scellé par son vrai md5)
printf 'hist-stub' > "$TMPBASE/a.dll"
A_MD5_LOCAL=$(md5sum "$TMPBASE/a.dll" | cut -d' ' -f1)
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out" \
        A_SRC="local:$TMPBASE/a.dll" A_MD5="$A_MD5_LOCAL" \
        A_SIZE=9 EXPECT_A_ID=hist-stub \
        bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" aoverride 2>&1); rc=$?
expect_rc "dry-run A_SRC=local: + md5" 0 "$rc"
has "A (override)" "$out" "override local: plan annonce A (override)"

# 5 — refus si md5 faux (local:) : exit 2 avant tout contact
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out" \
        A_SRC="local:$TMPBASE/a.dll" A_MD5=ffffffffffffffffffffffffffffffff \
        A_SIZE=9 EXPECT_A_ID=hist-stub \
        bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" aoverride 2>&1); rc=$?
expect_rc "refus md5 local faux" 2 "$rc"
has "md5=" "$out" "refus md5 faux: message citant le md5"

# 6 — refus A_SRC smb: sans A_SIZE / sans EXPECT_A_ID / incohérent ref
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out" \
        A_SRC="smb:_candidates/gta/frames-hist-2155.dll" A_MD5="$FAKE_MD5" \
        EXPECT_A_ID=frames-hist-2155 \
        bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" aoverride 2>&1); rc=$?
expect_rc "refus A smb: sans A_SIZE" 2 "$rc"
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out" \
        A_SRC="smb:_candidates/gta/frames-hist-2155.dll" A_MD5="$FAKE_MD5" \
        A_SIZE=69000000 \
        bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" aoverride 2>&1); rc=$?
expect_rc "refus A sans EXPECT_A_ID" 2 "$rc"
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out" \
        A_SRC="smb:_candidates/gta/frames-hist-2155.dll" \
        A_MD5=c36ba73beeb2ce327c031a3249c4a6ff A_SIZE=69076418 \
        EXPECT_A_ID=frames-hist-2155 \
        bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" aoverride 2>&1); rc=$?
expect_rc "refus override incohérent (md5 réf + autre id)" 2 "$rc"

# 7 — restauration : toujours la référence, jamais le bras A (statique)
grep -q 'put_share "\$REF_DLL"' "$SCRIPT" \
    && pass "restore_ref déploie \$REF_DLL (pas \$A_DLL)" \
    || fail "restore_ref ne cite pas \$REF_DLL"
grep -q 'SHARE_MD5" = "\$REF_MD5"' "$SCRIPT" \
    && pass "restore_ref prouve \$REF_MD5" \
    || fail "restore_ref ne prouve pas \$REF_MD5"
grep -q 'put_share "\$A_DLL"' "$SCRIPT" \
    && fail "une restauration déploie encore \$A_DLL" \
    || pass "aucune restauration sur \$A_DLL"
restore_body=$(sed -n '/^restore_ref() {/,/^}/p' "$SCRIPT")
case "$restore_body" in
    *A_DLL*|*A_MD5*|*A_SRC*) fail "restore_ref référence le bras A" ;;
    *) pass "restore_ref indépendant de A_DLL/A_MD5/A_SRC" ;;
esac
grep -q 'restore_ref || alarm' "$SCRIPT" \
    && pass "trap EXIT rejoue restore_ref" \
    || fail "trap EXIT sans restore_ref"

echo "--- $CASES cas, $FAILS échec(s)"
[ "$FAILS" = 0 ]
