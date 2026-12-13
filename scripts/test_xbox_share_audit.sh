#!/usr/bin/env bash
# test_xbox_share_audit.sh — tests factices (aucun SMB réel, aucun run).
# Remplace smbclient par un faux lisant un arbre local factice.
set -uo pipefail
export LC_ALL=C

HERE=/root/Dev/ps3/moteur/ps3base2/scripts
SCRIPT="$HERE/xbox-share-audit.sh"
TMPBASE="${TMPDIR:-/tmp}/xbox-share-audit-test-$$"
FAKEBIN="$TMPBASE/bin"
SHARE_ROOT="$TMPBASE/share"
mkdir -p "$FAKEBIN" "$SHARE_ROOT"
cleanup_tmp() { rm -rf "$TMPBASE"; }
trap cleanup_tmp EXIT

FAILS=0; CASES=0
pass() { CASES=$((CASES+1)); printf 'ok %s - %s\n' "$CASES" "$1"; }
fail() { CASES=$((CASES+1)); FAILS=$((FAILS+1)); printf 'FAIL %s - %s\n' "$CASES" "$1" >&2; }
expect_rc() { if [ "$3" = "$2" ]; then pass "$1 (exit=$3)"; else fail "$1 (exit=$3 attendu=$2)"; fi; }

# 1 — syntaxe
bash -n "$SCRIPT" 2>"$TMPBASE/bash-n.err"; rc=$?
expect_rc "bash -n xbox-share-audit.sh" 0 "$rc"
[ -s "$TMPBASE/bash-n.err" ] && cat "$TMPBASE/bash-n.err" >&2 || true
[ -x "$SCRIPT" ] && pass "script exécutable" || fail "script non exécutable"

# faux smbclient : `get <f> /dev/stdout`, `ls [f]`, `dir` depuis $FAKE_SHARE_ROOT/$dir
cat > "$FAKEBIN/smbclient" <<'EOF'
#!/usr/bin/env bash
set -uo pipefail
DIR=""; CMD=""
while [ $# -gt 0 ]; do
  case "$1" in
    -A) shift 2 ;; -D) DIR="$2"; shift 2 ;;
    -c) CMD="$2"; shift 2 ;; *) shift ;;
  esac
done
ROOT="${FAKE_SHARE_ROOT:?}"
[ "$DIR" = "/" ] && BASE="$ROOT" || BASE="$ROOT/$DIR"
set -- $CMD
case "$1" in
  get) f="$2"; [ -f "$BASE/$f" ] && cat "$BASE/$f" || exit 1 ;;
  ls|dir)
    pat="${2:-}"
    if [ -n "$pat" ]; then
      [ -f "$BASE/$pat" ] || { echo "NT_STATUS_OBJECT_NAME_NOT_FOUND" >&2; exit 1; }
      sz=$(stat -c %s "$BASE/$pat"); printf '  %-20s A     %s  x\n' "$pat" "$sz"; exit 0
    fi
    for p in "$BASE"/*; do
      [ -e "$p" ] || continue
      n=$(basename "$p")
      if [ -d "$p" ]; then printf '  %s  D  0  x\n' "$n"; else printf '  %-20s A     %s  x\n' "$n" "$(stat -c %s "$p")"; fi
    done ;;
  *) exit 1 ;;
esac
EOF
chmod +x "$FAKEBIN/smbclient"

# fixture conforme : ref fake injectée (env XBHF_REF_*), petits fichiers
mkpkg() { # $1=fabrique Grove.exe:ref/diff/corrupt  $2=ps3base_uwp.dll:ref/autre
  local d="$1" g="$2" dd="$3"; shift 3
  for p in "$@"; do
    mkdir -p "$SHARE_ROOT/$p"
    printf 'DLLREF-FAKE-BYTES' > "$SHARE_ROOT/$p/ps3base_uwp.dll"
    printf 'GROVE-REF-FAKE-BYTES' > "$SHARE_ROOT/$p/Grove.exe"
  done
}
for p in gta-unif lego-unif; do
  mkdir -p "$SHARE_ROOT/$p"
  printf 'DLLREF-FAKE-BYTES' > "$SHARE_ROOT/$p/ps3base_uwp.dll"
  printf 'GROVE-REF-FAKE-BYTES' > "$SHARE_ROOT/$p/Grove.exe"
done
DLL_MD5=$(printf 'DLLREF-FAKE-BYTES' | md5sum | cut -d' ' -f1)
GROVE_MD5=$(printf 'GROVE-REF-FAKE-BYTES' | md5sum | cut -d' ' -f1)
DLL_SIZE=$(printf 'DLLREF-FAKE-BYTES' | wc -c); DLL_SIZE=$(echo $DLL_SIZE)
GROVE_SIZE=$(printf 'GROVE-REF-FAKE-BYTES' | wc -c); GROVE_SIZE=$(echo $GROVE_SIZE)

touch "$TMPBASE/fake.auth"
COMMON_ENV=(PATH="$FAKEBIN:$PATH" FAKE_SHARE_ROOT="$SHARE_ROOT" SMB_AUTH="$TMPBASE/fake.auth"
  XBHF_REF_DLL_MD5="$DLL_MD5" XBHF_REF_DLL_SIZE="$DLL_SIZE"
  XBHF_REF_GROVE_MD5="$GROVE_MD5" XBHF_REF_GROVE_SIZE="$GROVE_SIZE")

# 2 — conforme → 0 (affiche aussi la présence de local.privategrove.shell : absent ici)
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" 2>&1); rc=$?
expect_rc "partage conforme → exit 0" 0 "$rc"
case "$out" in *CONFORME*|*OK-REF*) pass "tableau conforme affiché" ;; *) fail "tableau conforme : $out" ;; esac

# 3 — Grove.exe différent → 3
printf 'DIFFERENT' > "$SHARE_ROOT/gta-unif/Grove.exe"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" 2>&1); rc=$?
expect_rc "Grove.exe (gta) différent → exit 3" 3 "$rc"
printf 'GROVE-REF-FAKE-BYTES' > "$SHARE_ROOT/gta-unif/Grove.exe"

# 4 — marqueur DIRTY → 3
: > "$SHARE_ROOT/lego-unif/GROVE-DIRTY.txt"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --json 2>&1); rc=$?
expect_rc "GROVE-DIRTY.txt présent → exit 3" 3 "$rc"
case "$out" in *DIRTY*) pass "--json rapporte DIRTY" ;; *) fail "--json sans DIRTY : $out" ;; esac
rm -f "$SHARE_ROOT/lego-unif/GROVE-DIRTY.txt"

# 5 — fichier manquant → 2
rm -f "$SHARE_ROOT/gta-unif/ps3base_uwp.dll"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" 2>&1); rc=$?
expect_rc "ps3base_uwp.dll manquant → exit 2" 2 "$rc"
printf 'DLLREF-FAKE-BYTES' > "$SHARE_ROOT/gta-unif/ps3base_uwp.dll"

# 6 — --json valide sur cas conforme
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --json 2>&1); rc=$?
expect_rc "--json conforme → exit 0" 0 "$rc"
printf '%s' "$out" | python3 -c 'import json,sys; d=json.load(sys.stdin); assert d["code"]==0; assert len(d["checks"])==4; print("json ok")' \
  && pass "JSON valide (code 0, 4 checks)" || fail "JSON invalide : $out"

# 7 — local.privategrove.shell exposé → audité aussi
mkdir -p "$SHARE_ROOT/local.privategrove.shell"
printf 'DLLREF-FAKE-BYTES' > "$SHARE_ROOT/local.privategrove.shell/ps3base_uwp.dll"
printf 'GROVE-REF-FAKE-BYTES' > "$SHARE_ROOT/local.privategrove.shell/Grove.exe"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --json 2>&1); rc=$?
expect_rc "local.privategrove.shell exposé (conforme) → exit 0" 0 "$rc"
case "$out" in *local.privategrove.shell*) pass "paquet shell audité" ;; *) fail "paquet shell absent du JSON : $out" ;; esac
printf 'AUTRE' > "$SHARE_ROOT/local.privategrove.shell/Grove.exe"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" 2>&1); rc=$?
expect_rc "local.privategrove.shell Grove diffère → exit 3" 3 "$rc"

# 8 — SMB_AUTH illisible → échec propre avant tout contact (exit 2, pas de Jonathan)
out=$(env -u SMB_AUTH PATH="$FAKEBIN:$PATH" FAKE_SHARE_ROOT="$SHARE_ROOT" SMB_AUTH=/nonexistent bash "$SCRIPT" 2>&1); rc=$?
expect_rc "SMB_AUTH illisible → exit 2 propre" 2 "$rc"
case "$out" in *"SMB_AUTH illisible"*) pass "message SMB_AUTH clair" ;; *) fail "message absent : $out" ;; esac

# 9 — pas de SMB_AUTH du tout : échec (ne doit pas contacter smbclient)
out=$(env PATH="/usr/bin:/bin" SMB_AUTH=/nonexistent bash "$SCRIPT" 2>&1); rc=$?
expect_rc "SMB_AUTH absent + pas de faux smbclient → exit 2" 2 "$rc"

printf '%s\n' "---"
printf 'TESTS: %d cas, %d échecs\n' "$CASES" "$FAILS"
[ "$FAILS" = 0 ]
