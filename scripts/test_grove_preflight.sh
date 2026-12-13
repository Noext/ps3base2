#!/usr/bin/env bash
# test_grove_preflight.sh — préflight Grove.exe (gta-unif uniquement).
# AUCUNE console, AUCUN SMB, AUCUN http.server, aucun fichier >50 Mo :
# bash -n + --dry-run des 4 sessions + cas simulé local (GROVE_LOCAL_DIR).
# Fichiers synthétiques sous /tmp/opencode/grove-preflight-test-$$ (purgés).
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
FAIR="$HERE/xbox-fair-ab-session.sh"
LIVE="$HERE/xbox-live-ab-session.sh"
TWO="$HERE/xbox-two-boot-session.sh"
WARM="/root/Dev/ps3/xbox-proof/scripts/xbox-warmcache-ab-session.sh"
HELPER="$HERE/xbox-grove-preflight.sh"
REF_DLL="/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll"
TMPBASE="/tmp/opencode/grove-preflight-test-$$"
mkdir -p "$TMPBASE"
cleanup_tmp() { rm -rf "$TMPBASE"; }
trap cleanup_tmp EXIT

FAILS=0; CASES=0
pass() { CASES=$((CASES+1)); printf 'ok %s - %s\n' "$CASES" "$1"; }
fail() { CASES=$((CASES+1)); FAILS=$((FAILS+1)); printf 'FAIL %s - %s\n' "$CASES" "$1" >&2; }
expect_rc() { if [ "$3" = "$2" ]; then pass "$1 (exit=$3)"; else fail "$1 (exit=$3 attendu=$2)"; fi; }
has() { case "$2" in *"$1"*) pass "$3" ;; *) fail "$3 — sortie: $2" ;; esac; }

# 1 — syntaxe sur les 5 scripts
for s in "$FAIR" "$LIVE" "$TWO" "$WARM" "$HELPER"; do
    bash -n "$s" 2>"$TMPBASE/bash-n.err"; expect_rc "bash -n $(basename "$s")" 0 "$?"
done

# DLL synthétiques (dry-run seulement)
printf 'stub-b' > "$TMPBASE/b.dll"
printf 'MZ\x90\x00\x03\x00\x00\x00texmemo_off texmemo live: stub\x00\x01\x02' > "$TMPBASE/live.dll"
printf 'MZ\x90sessionframes pipecache: loaded= profond stub-cand\x01\x02' > "$TMPBASE/cand.dll"

# 2 — dry-run sans presentmode : inertie + mention du préflight Grove
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out-fair" bash "$FAIR" --dry-run "$TMPBASE/b.dll" grovetest 2>&1); rc=$?
expect_rc "fair dry-run" 0 "$rc"
has "Grove.exe: préflight" "$out" "fair: plan mentionne le préflight Grove.exe"
has "presentmode=non" "$out" "fair: presentmode désactivé par défaut"
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out-live" bash "$LIVE" --dry-run "$TMPBASE/live.dll" grovetest 2>&1); rc=$?
expect_rc "live dry-run" 0 "$rc"
has "Grove.exe: préflight" "$out" "live: plan mentionne le préflight Grove.exe"
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out-two" bash "$TWO" --dry-run "$TMPBASE/cand.dll" grovetest 2>&1); rc=$?
expect_rc "two-boot dry-run" 0 "$rc"
has "Grove.exe: préflight" "$out" "two-boot: plan mentionne le préflight Grove.exe"
WARM_DLL=$(printf 'stub-warm-b-different' > "$TMPBASE/warm-b.dll"; echo "$TMPBASE/warm-b.dll")
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out-warm" CAND_MD5= bash "$WARM" --dry-run "$WARM_DLL" grovetest 2>&1); rc=$?
expect_rc "warmcache dry-run" 0 "$rc"
has "Grove.exe: préflight" "$out" "warmcache: plan mentionne le préflight Grove.exe"

# 3 — bornage presentmode : gta-unif seul (refus testé en local, cas 6 —
# le dry-run des sessions ne contacte jamais le partage, donc pas de
# refus dry-run sur SHARE_DIR : le refus 2 est prouvé par le helper)
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out-fair" bash "$FAIR" --dry-run --presentmode "$TMPBASE/b.dll" grovepm 2>&1); rc=$?
expect_rc "fair dry-run --presentmode" 0 "$rc"
has "presentmode=OUI-gta-unif-seul" "$out" "fair: presentmode annoncé borné à gta-unif"
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out-fair" SHARE_DIR=lego-unif bash "$FAIR" --dry-run --presentmode "$TMPBASE/b.dll" grovebad 2>&1); rc=$?
expect_rc "fair dry-run --presentmode (SHARE_DIR forcé, dry sans contact)" 0 "$rc"

# 4 — cas simulé local : md5 Grove.exe différent => marqueur + code 3
mkdir -p "$TMPBASE/share"
printf 'GROVE-FAKE-CONTENU-DIFFERENT-XXX' > "$TMPBASE/share/Grove.exe"
cat > "$TMPBASE/run-check.sh" <<'EOF'
#!/usr/bin/env bash
set -uo pipefail
OUT="$TMPBASE/out-sim"; LOG="$OUT/session.log"; mkdir -p "$OUT"; : > "$LOG"
say() { printf '%s\n' "$*" | tee -a "$LOG"; }
alarm() { printf 'ALARME: %s\n' "$*" | tee -a "$LOG" >&2; }
SHARE_DIR=gta-unif; PFN="local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe"
GROVE_LOCAL_DIR="$TMPBASE/share"
. "$HELPER"
grove_preflight_check "preflight"
echo "rc=$?"
EOF
# HELPER/TMPBASE exportés vers le script généré
export HELPER TMPBASE FAKE_MD5 FAKE_SIZE
out=$(bash "$TMPBASE/run-check.sh" 2>&1); rc=$?
expect_rc "simulé: wrapper rc" 0 "$rc"
has "rc=3" "$out" "simulé: md5 différent => grove_preflight_check rend 3"
[ -f "$TMPBASE/share/GROVE-DIRTY.txt" ] && pass "simulé: GROVE-DIRTY.txt posé" || fail "simulé: GROVE-DIRTY.txt absent"
grep -q "dirty" "$TMPBASE/share/GROVE-DIRTY.txt" 2>/dev/null && pass "simulé: marqueur décrit le dirty" || fail "simulé: marqueur sans mention dirty"
rm -f "$TMPBASE/share/GROVE-DIRTY.txt"

# 5 — md5 conforme (taille factice imposée par la réf simulée) => 0, pas de marqueur
printf 'GROVE-OFFICIEL-FAKE-VRAI' > "$TMPBASE/share/Grove.exe"
FAKE_MD5=$(md5sum "$TMPBASE/share/Grove.exe" | cut -d' ' -f1)
FAKE_SIZE=$(stat -c %s "$TMPBASE/share/Grove.exe")
cat > "$TMPBASE/run-ok.sh" <<'EOF'
#!/usr/bin/env bash
set -uo pipefail
OUT="$TMPBASE/out-sim"; LOG="$OUT/session.log"; mkdir -p "$OUT"; : > "$LOG"
say() { printf '%s\n' "$*" | tee -a "$LOG"; }
alarm() { printf 'ALARME: %s\n' "$*" | tee -a "$LOG" >&2; }
SHARE_DIR=gta-unif; PFN="local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe"
GROVE_LOCAL_DIR="$TMPBASE/share"
GROVE_REF_MD5="$FAKE_MD5"; GROVE_REF_SIZE="$FAKE_SIZE"
. "$HELPER"
grove_preflight_check "preflight"; echo "rc=$?"
EOF
out=$(bash "$TMPBASE/run-ok.sh" 2>&1); rc=$?
expect_rc "simulé conforme: wrapper rc" 0 "$rc"
has "rc=0" "$out" "simulé conforme: préflight rend 0"
[ ! -e "$TMPBASE/share/GROVE-DIRTY.txt" ] && pass "simulé conforme: aucun marqueur" || fail "simulé conforme: marqueur présent à tort"

# 6 — presentmode sur lego-unif : refus avant tout contact (retour 2)
cat > "$TMPBASE/run-lego.sh" <<'EOF'
#!/usr/bin/env bash
set -uo pipefail
OUT="$TMPBASE/out-sim"; LOG="$OUT/session.log"; mkdir -p "$OUT"; : > "$LOG"
say() { printf '%s\n' "$*" | tee -a "$LOG"; }
alarm() { printf 'ALARME: %s\n' "$*" | tee -a "$LOG" >&2; }
SHARE_DIR=lego-unif; PFN="lego-unif"; GROVE_PRESENTMODE=1
GROVE_LOCAL_DIR="$TMPBASE/share"
. "$HELPER"
grove_require_gta; echo "rc=$?"
EOF
out=$(bash "$TMPBASE/run-lego.sh" 2>&1); rc=$?
expect_rc "lego-unif: wrapper rc" 0 "$rc"
has "rc=2" "$out" "lego-unif + presentmode: refus 2 avant contact"

# 7 — dll-preflight.py : sans option = inchangé ; --share factice = refus 1 + message
out=$(python3 "$HERE/../tools/dll-preflight.py" "$REF_DLL" 2>&1); rc=$?
expect_rc "dll-preflight sans option" 0 "$rc"
out=$(python3 "$HERE/../tools/dll-preflight.py" --share "$TMPBASE/share" "$REF_DLL" 2>&1); rc=$?
expect_rc "dll-preflight --share factice (taille != réf)" 1 "$rc"
has "partage dirty" "$out" "dll-preflight --share: message dirty explicite"
out=$(python3 "$HERE/../tools/dll-preflight.py" --share "$TMPBASE/share-absent" "$REF_DLL" 2>&1); rc=$?
has "partage dirty" "$out" "dll-preflight --share absent: message dirty"
case "$rc" in 1) pass "dll-preflight --share absent rc=1 (exit=$rc)" ;; *) fail "dll-preflight --share absent rc=$rc attendu 1" ;; esac

echo "--- $CASES cas, $FAILS échec(s)"
[ "$FAILS" = 0 ]
