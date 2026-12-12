#!/usr/bin/env bash
# test_xbox_two_boot_session.sh — tests synthétiques du script deux-boots.
# Aucune console, aucun SMB, aucun http.server. Fichiers synthétiques
# sous /root/Dev/ps3/xbox-proof/.two-boot-test-$$ (purgés en trap EXIT).
# Vérifie : bash -n, --dry-run sans contact, refus si la DLL n'expose
# pas de compteur de mécanisme (`pipecache: loaded=`), refus budget/nav,
# --probe frames-hist (refus sans sonde, acceptation avec sentinelle).
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
SCRIPT="$HERE/xbox-two-boot-session.sh"
TMPBASE="/root/Dev/ps3/xbox-proof/.two-boot-test-$$"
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
expect_rc "bash -n script deux-boots" 0 "$rc"
[ -s "$TMPBASE/bash-n.err" ] && cat "$TMPBASE/bash-n.err" >&2 || true

A_DLL="/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll"
OUT="$TMPBASE/out"
COMMON_ENV=(XBOX_IMMUT=0 OUT="$OUT" A_DLL="$A_DLL")

# 2 — refus : DLL sans compteur de mécanisme pipecache: loaded=
printf 'MZ\x90\x00\x03\x00\x00\x00fake-pe-no-pipecache-string-here' > "$TMPBASE/no-pipe.dll"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run "$TMPBASE/no-pipe.dll" testnopipe 2>&1); rc=$?
expect_rc "dry-run refuse DLL sans compteur pipecache: loaded=" 2 "$rc"
case "$out" in
    *"pipecache: loaded="*) pass "message de refus cite le compteur pipecache:" ;;
    *) fail "message de refus sans mention pipecache: — sortie: $out" ;;
esac
[ ! -e "$OUT" ] && pass "dry-run refus n'a créé aucun dossier de sortie" \
    || fail "dry-run refus a créé $OUT (contact ou écriture suspecte)"

# 3 — acceptation : DLL avec compteur pipecache: loaded=
printf 'MZ\x90\x00\x03\x00\x00\x00pipecache: loaded=%%llu created=%%llu missed=%%llu hits=%%llu stub\x00\x01\x02' > "$TMPBASE/with-pipe.dll"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run "$TMPBASE/with-pipe.dll" testpipe 2>&1); rc=$?
expect_rc "dry-run accepte DLL avec compteur pipecache:" 0 "$rc"
case "$out" in
    *"DRY-RUN"*) pass "dry-run affiche le plan" ;;
    *) fail "dry-run sans plan — sortie: $out" ;;
esac
case "$out" in
    *"boot1"*boot2*|*"boot2"*) pass "dry-run documente boot1/boot2" ;;
    *) fail "dry-run sans boot1/boot2 — sortie: $out" ;;
esac
case "$out" in
    *"loaded="*) pass "dry-run documente la preuve loaded>0" ;;
    *) fail "dry-run sans preuve loaded — sortie: $out" ;;
esac
[ ! -e "$OUT" ] || fail "dry-run (cas valide) a créé $OUT"

# 4 — plan sans contact : séquence, budgets, marche, capteurs, mécanisme
case "$out" in
    *"PURGE"*) pass "dry-run documente la purge avant boot1" ;;
    *) fail "dry-run sans purge — sortie: $out" ;;
esac
case "$out" in
    *"SANS purge"*) pass "dry-run documente l'absence de purge entre boots" ;;
    *) fail "dry-run sans mention validation entre boots — sortie: $out" ;;
esac
case "$out" in
    *"960"*|*"16 min"*) pass "dry-run documente le budget ≤16 min" ;;
    *) fail "dry-run sans budget — sortie: $out" ;;
esac
case "$out" in
    *"ly-@0.20:62"*) pass "dry-run documente la marche par défaut" ;;
    *) fail "dry-run sans marche — sortie: $out" ;;
esac
case "$out" in
    *"frames.bin"*) pass "dry-run documente frames.bin" ;;
    *) fail "dry-run sans frames.bin — sortie: $out" ;;
esac
case "$out" in
    *"frametimeline.csv"*) pass "dry-run documente frametimeline.csv" ;;
    *) fail "dry-run sans frametimeline.csv — sortie: $out" ;;
esac
case "$out" in
    *"xbox-mechanism.py"*compare*) pass "dry-run documente xbox-mechanism --compare" ;;
    *) fail "dry-run sans xbox-mechanism — sortie: $out" ;;
esac
case "$out" in
    *"c36ba73b"*) pass "dry-run documente la restauration c36ba73b" ;;
    *) fail "dry-run sans restauration — sortie: $out" ;;
esac

# 5 — refus budget/nav hors limites (avant tout contact)
out=$(env "${COMMON_ENV[@]}" BUDGET=961 bash "$SCRIPT" --dry-run "$TMPBASE/with-pipe.dll" testbud961 2>&1); rc=$?
expect_rc "dry-run refuse BUDGET>960 (16 min)" 2 "$rc"
out=$(env "${COMMON_ENV[@]}" NAV_SECONDS=121 bash "$SCRIPT" --dry-run "$TMPBASE/with-pipe.dll" testnav121 2>&1); rc=$?
expect_rc "dry-run refuse NAV_SECONDS>120" 2 "$rc"
out=$(env "${COMMON_ENV[@]}" NAV_SECONDS=os bash "$SCRIPT" --dry-run "$TMPBASE/with-pipe.dll" testnavbad 2>&1); rc=$?
expect_rc "dry-run refuse NAV_SECONDS malformé" 2 "$rc"

# 6 — sonde frames-hist : refus sans mécanisme, acceptation avec sentinelle
printf 'MZ\x90\x00\x03\x00\x00\x00pipecache: loaded=%%llu stub\x00' > "$TMPBASE/pipe-no-probe.dll"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run --probe frames-hist "$TMPBASE/pipe-no-probe.dll" testnoprobe 2>&1); rc=$?
expect_rc "dry-run --probe refuse DLL sans sonde frames-hist" 2 "$rc"
case "$out" in
    *"sans mécanisme sonde frames-hist"*) pass "refus sonde cite l'absence des deux mécanismes" ;;
    *) fail "refus sonde incompréhensible — sortie: $out" ;;
esac

printf 'MZ\x90\x00\x03\x00\x00\x00pipecache: loaded=%%llu sessionframes stub\x00' > "$TMPBASE/with-probe.dll"
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run --probe frames-hist "$TMPBASE/with-probe.dll" testprobe 2>&1); rc=$?
expect_rc "dry-run --probe accepte DLL avec sentinelle sessionframes" 0 "$rc"
case "$out" in
    *"SONDE frames-hist"*) pass "dry-run --probe documente la sonde" ;;
    *) fail "dry-run --probe sans sonde — sortie: $out" ;;
esac
case "$out" in
    *"sessionframes armed"*) pass "dry-run --probe exige sessionframes armed" ;;
    *) fail "dry-run --probe sans preuve armed — sortie: $out" ;;
esac

# sans --probe : aucune mention de sonde active (inertie)
out=$(env "${COMMON_ENV[@]}" bash "$SCRIPT" --dry-run "$TMPBASE/with-pipe.dll" testnoprobe2 2>&1); rc=$?
expect_rc "dry-run sans --probe accepte" 0 "$rc"
case "$out" in
    *"SONDE frames-hist ("*) fail "dry-run sans --probe allume la sonde (inertie rompue)" ;;
    *) pass "dry-run sans --probe n'allume pas la sonde" ;;
esac

# 7 — l'artefact réel pipecache-disk-2350 doit passer le pré-contrôle compteur
REAL_DLL="/root/Dev/ps3/artifacts/xbox/pipecache-disk-2350.dll"
if [ -r "$REAL_DLL" ]; then
    out=$(env "${COMMON_ENV[@]}" CAND_MD5=57a253e243ef03893e4bb89ae113efee bash "$SCRIPT" --dry-run --probe frames-hist "$REAL_DLL" testreal 2>&1); rc=$?
    expect_rc "dry-run accepte l'artefact réel pipecache-disk-2350 (+sonde)" 0 "$rc"
    case "$out" in
        *57a253e243ef03893e4bb89ae113efee*) pass "dry-run artefact réel : md5 documenté" ;;
        *) fail "dry-run artefact réel sans md5 — sortie: $out" ;;
    esac
else
    pass "artefact réel pipecache-disk-2350 absent — cas sauté"
fi

printf '%s cas, %s échec(s)\n' "$CASES" "$FAILS"
[ "$FAILS" = 0 ]
