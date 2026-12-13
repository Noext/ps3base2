#!/usr/bin/env bash
# test_xbox_pixel_campaign.sh — tests synthétiques xbox-pixel-campaign.sh.
# Aucune console, aucun SMB, aucun http.server. Fixtures PNG 8x8
# synthétiques (même fabrique que test_xbox_pixel_proof.py) sous
# /root/Dev/ps3/moteur/.pixel-campaign-test-$$ (purgés en trap EXIT).
# Vérifie : bash -n, --dry-run sans contact (séquence OFF->ON, captures
# img-XXXX.png, intervalles, preuve --min 200, verdicts), refus
# COUNT<200 / levier invalide / DLL sans compteur, et une exécution sur
# fixtures (mode CAPTURE_DIR_ON/OFF) : 200 paires identiques => preuve
# OK (0), 1 pixel différent => divergent (1), 199 paires => preuve
# insuffisante (2).
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
SCRIPT="$HERE/xbox-pixel-campaign.sh"
TMPBASE="/root/Dev/ps3/moteur/.pixel-campaign-test-$$"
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
expect_rc "bash -n script pixel-campaign" 0 "$rc"
[ -s "$TMPBASE/bash-n.err" ] && cat "$TMPBASE/bash-n.err" >&2 || true

A_DLL="/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll"
OUT_DRY="$TMPBASE/out-dry"

# DLL factice portant le compteur frustumcull (chaine ASCII).
printf 'MZ\x90\x00\x03\x00\x00\x00frustumcull: tested=%%llu skipped=%%llu stub\x00\x01\x02' > "$TMPBASE/with-frustum.dll"

# 2 — dry-run : plan affiche, aucun contact, aucun dossier de sortie
out=$(env OUT="$OUT_DRY" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run "$TMPBASE/with-frustum.dll" testdry 2>&1); rc=$?
expect_rc "dry-run accepte DLL avec compteur frustumcull:" 0 "$rc"
case "$out" in
    *"DRY-RUN"*) pass "dry-run affiche le plan" ;;
    *) fail "dry-run sans plan — sortie: $out" ;;
esac
case "$out" in
    *"OFF"*ON*|*ON*OFF*) pass "dry-run documente OFF/ON" ;;
    *) fail "dry-run sans OFF/ON — sortie: $out" ;;
esac
case "$out" in
    *"img-0001"*) pass "dry-run documente img-0001.png" ;;
    *) fail "dry-run sans img-0001 — sortie: $out" ;;
esac
case "$out" in
    *"--min 200"*) pass "dry-run documente --min 200" ;;
    *) fail "dry-run sans --min 200 — sortie: $out" ;;
esac
case "$out" in
    *"0.2"*) pass "dry-run documente l'intervalle 0.2s" ;;
    *) fail "dry-run sans intervalle — sortie: $out" ;;
esac
[ ! -e "$OUT_DRY" ] && pass "dry-run n'a créé aucun dossier de sortie" \
    || fail "dry-run a créé $OUT_DRY (contact ou écriture suspecte)"

# 3 — dry-run --reverse : ON d'abord
out=$(env OUT="$TMPBASE/out-rev" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --reverse "$TMPBASE/with-frustum.dll" testrev 2>&1); rc=$?
expect_rc "dry-run --reverse accepte" 0 "$rc"
case "$out" in
    *"manche ON"*) pass "dry-run --reverse documente ON d'abord" ;;
    *) fail "dry-run --reverse sans ON d'abord — sortie: $out" ;;
esac

# 4 — refus : DLL sans compteur frustumcull
printf 'MZ\x90\x00\x03\x00\x00\x00fake-pe-no-frustumcull-string-here' > "$TMPBASE/no-frustum.dll"
out=$(env OUT="$TMPBASE/out-no" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run "$TMPBASE/no-frustum.dll" testno 2>&1); rc=$?
expect_rc "dry-run refuse DLL sans compteur frustumcull:" 2 "$rc"
case "$out" in
    *"frustumcull: tested="*) pass "message de refus cite le compteur frustumcull:" ;;
    *) fail "message de refus sans mention frustumcull: — sortie: $out" ;;
esac

# 5 — refus : COUNT < 200 (preuve impossible, refus de conclure)
out=$(env OUT="$TMPBASE/out-c" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --count 199 "$TMPBASE/with-frustum.dll" testc 2>&1); rc=$?
expect_rc "dry-run refuse --count 199 (<200)" 2 "$rc"

# 6 — refus : levier invalide
out=$(env OUT="$TMPBASE/out-l" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --levier nope "$TMPBASE/with-frustum.dll" testl 2>&1); rc=$?
expect_rc "dry-run refuse --levier nope" 2 "$rc"

# 7 — fixtures : fabrique de series PNG 8x8 deterministes (img-XXXX.png)
python3 - "$TMPBASE" <<'PYEOF'
import os, struct, sys, zlib
tmp = sys.argv[1]
def write_png(path, w, h, pixels):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            raw.extend(pixels[y*w+x])
    def chunk(tag, data):
        c = tag + data
        return (struct.pack(">I", len(data)) + c
                + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF))
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw)))
    png += chunk(b"IEND", b"")
    open(path, "wb").write(png)
def synth(seed, flip=False):
    px = []
    for y in range(8):
        for x in range(8):
            px.append(((x*31+y*17+seed*7) % 256, (x*13+y*41+seed*3) % 256,
                       (x*7+y*23+seed*11) % 256))
    if flip:
        r, g, b = px[3*8+5]
        px[3*8+5] = (r, (g+1) % 256, b)
    return px
def series(d, n, flip_at=None):
    os.makedirs(d, exist_ok=True)
    for i in range(1, n+1):
        write_png(os.path.join(d, "img-%04d.png" % i), 8, 8,
                  synth(i, flip=(i == flip_at)))
series(os.path.join(tmp, "fix-on"), 200)
series(os.path.join(tmp, "fix-off"), 200)
series(os.path.join(tmp, "fix-off-flip"), 200, flip_at=137)
series(os.path.join(tmp, "fix-off-199"), 199)
PYEOF
rc=$?
expect_rc "fixtures PNG fabriquées (200/200/200flip/199)" 0 "$rc"

# 8 — execution fixtures : 200 paires identiques => preuve OK (0)
out=$(env CAPTURE_DIR_ON="$TMPBASE/fix-on" CAPTURE_DIR_OFF="$TMPBASE/fix-off" bash "$SCRIPT" 2>&1); rc=$?
expect_rc "fixtures 200 identiques => preuve OK" 0 "$rc"
case "$out" in
    *"preuve OK"*) pass "fixtures 200 identiques : verdict preuve OK" ;;
    *) fail "fixtures 200 identiques sans preuve OK — sortie: $out" ;;
esac

# 9 — execution fixtures : 1 pixel different => divergent (1)
out=$(env CAPTURE_DIR_ON="$TMPBASE/fix-on" CAPTURE_DIR_OFF="$TMPBASE/fix-off-flip" bash "$SCRIPT" 2>&1); rc=$?
expect_rc "fixtures 1 pixel => divergent" 1 "$rc"
case "$out" in
    *"divergent"*) pass "fixtures 1 pixel : verdict divergent" ;;
    *) fail "fixtures 1 pixel sans divergent — sortie: $out" ;;
esac

# 10 — execution fixtures : 199 paires => preuve insuffisante (2, refus de conclure)
out=$(env CAPTURE_DIR_ON="$TMPBASE/fix-on" CAPTURE_DIR_OFF="$TMPBASE/fix-off-199" bash "$SCRIPT" 2>&1); rc=$?
expect_rc "fixtures 199 paires => preuve insuffisante" 2 "$rc"
case "$out" in
    *"preuve insuffisante"*) pass "fixtures 199 paires : verdict preuve insuffisante" ;;
    *) fail "fixtures 199 paires sans insuffisante — sortie: $out" ;;
esac

# 11 — dry-run presence (frustumcull-sentinel-0555) : sentinelle frustumcull_on
#      fichier vide = ON / absent = OFF, mode vérifié avant captures
out=$(env OUT="$TMPBASE/out-pres" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --sentinel frustumcull_on --mode presence "$TMPBASE/with-frustum.dll" testpres 2>&1); rc=$?
expect_rc "dry-run --mode presence frustumcull_on accepte" 0 "$rc"
case "$out" in
    *"frustumcull_on"*presence*) pass "dry-run presence documente frustumcull_on+presence" ;;
    *) fail "dry-run presence sans frustumcull_on/presence — sortie: $out" ;;
esac
case "$out" in
    *"AVANT captures"*) pass "dry-run presence documente la verification avant captures" ;;
    *) fail "dry-run presence sans verification avant captures — sortie: $out" ;;
esac

# 12 — refus : --mode invalide / --values incoherent / --sentinel avec chemin
out=$(env OUT="$TMPBASE/out-mb" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --mode nope "$TMPBASE/with-frustum.dll" testmb 2>&1); rc=$?
expect_rc "dry-run refuse --mode nope" 2 "$rc"
out=$(env OUT="$TMPBASE/out-vb" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --levier smallcull --values 0,99 "$TMPBASE/with-frustum.dll" testvb 2>&1); rc=$?
expect_rc "dry-run refuse --values sans VAL_ON" 2 "$rc"
out=$(env OUT="$TMPBASE/out-sp" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --sentinel 'LocalState/frustumcull_on' "$TMPBASE/with-frustum.dll" testsp 2>&1); rc=$?
expect_rc "dry-run refuse --sentinel avec chemin" 2 "$rc"

# 13 — cas simulé : sentinelle non prise (presence mismatch avant captures).
#      Extraction de check_sentinel_log du script (même code que la manche) :
#      manche ON attendue, log de boot « sentinel=absent … mode=OFF » => refus.
#      Et manche ON conforme (« sentinel=found env=1 mode=ON ») => acceptée.
SIM_LOG="$TMPBASE/sim-boot.log"
printf 'frustumcull: sentinel=found env=1 mode=ON\n' > "$SIM_LOG"
out=$(bash -c '
    SENT_MODE=presence; LEVIER=frustumcull; VAL_ON=1; VAL_OFF=0
    say() { printf "%s\n" "$*"; }
    eval "$(sed -n "/^check_sentinel_log()/,/^}/p" "$1")"
    check_sentinel_log "$2" ON
' _ "$SCRIPT" "$SIM_LOG" 2>&1); rc=$?
expect_rc "simulé presence ON conforme acceptee" 0 "$rc"
printf 'frustumcull: sentinel=absent env=absent mode=OFF\n' > "$SIM_LOG"
out=$(bash -c '
    SENT_MODE=presence; LEVIER=frustumcull; VAL_ON=1; VAL_OFF=0
    say() { printf "%s\n" "$*"; }
    eval "$(sed -n "/^check_sentinel_log()/,/^}/p" "$1")"
    check_sentinel_log "$2" ON
' _ "$SCRIPT" "$SIM_LOG" 2>&1); rc=$?
expect_rc "simulé presence ON non prise refusee" 1 "$rc"
case "$out" in
    *"MISMATCH"*) pass "simulé ON-non-prise : mismatch journalise (manche invalide code 4 en vrai run)" ;;
    *) fail "simulé ON-non-prise sans mismatch — sortie: $out" ;;
esac
printf 'frustumcull: sentinel=found env=1 mode=ON\n' > "$SIM_LOG"
out=$(bash -c '
    SENT_MODE=presence; LEVIER=frustumcull; VAL_ON=1; VAL_OFF=0
    say() { printf "%s\n" "$*"; }
    eval "$(sed -n "/^check_sentinel_log()/,/^}/p" "$1")"
    check_sentinel_log "$2" OFF
' _ "$SCRIPT" "$SIM_LOG" 2>&1); rc=$?
expect_rc "simulé presence OFF avec mode=ON refusee" 1 "$rc"

# 14 — --only : refus sans verification mode=ON|OFF (mode explicite exige)
out=$(env OUT="$TMPBASE/out-only-nomode" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --only on "$TMPBASE/with-frustum.dll" testonlynm 2>&1); rc=$?
expect_rc "--only sans --mode refuse (mode=ON|OFF non verifiable)" 2 "$rc"
case "$out" in
    *"mode=ON|OFF"*) pass "--only sans mode : refus cite la verification mode=ON|OFF" ;;
    *) fail "--only sans mode : refus sans mention mode=ON|OFF — sortie: $out" ;;
esac
out=$(env OUT="$TMPBASE/out-only-val" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --only on --mode value "$TMPBASE/with-frustum.dll" testonlyval 2>&1); rc=$?
expect_rc "--only --mode value refuse (pas de mode=ON|OFF journalise)" 2 "$rc"
out=$(env OUT="$TMPBASE/out-only-bad" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --only banana --mode presence "$TMPBASE/with-frustum.dll" testonlybad 2>&1); rc=$?
expect_rc "--only banana refuse" 2 "$rc"
out=$(env OUT="$TMPBASE/out-only-rev" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --only on --mode presence --reverse "$TMPBASE/with-frustum.dll" testonlyrev 2>&1); rc=$?
expect_rc "--only --reverse refuse" 2 "$rc"

# 15 — dry-run --only on --mode presence : plan manche unique, pas de proof
out=$(env OUT="$TMPBASE/out-only-dry" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --only on --mode presence "$TMPBASE/with-frustum.dll" testonlydry 2>&1); rc=$?
expect_rc "dry-run --only on --mode presence accepte" 0 "$rc"
case "$out" in
    *"--only ON"*) pass "dry-run --only documente l'option" ;;
    *) fail "dry-run --only sans mention --only — sortie: $out" ;;
esac
case "$out" in
    *"AUCUNE manche"*|*"UNE manche seule"*) pass "dry-run --only documente la manche unique" ;;
    *) fail "dry-run --only sans manche unique — sortie: $out" ;;
esac
case "$out" in
    *"xbox-pixel-proof.py"*) pass "dry-run --only documente l'absence de preuve pixel" ;;
    *) fail "dry-run --only sans mention proof — sortie: $out" ;;
esac
[ ! -e "$TMPBASE/out-only-dry" ] && pass "dry-run --only n'a créé aucun dossier de sortie" \
    || fail "dry-run --only a créé $TMPBASE/out-only-dry"

# 16 — fixtures --only : logs synthétiques (fenetre ly-, deltas frustumcull:)
python3 - "$TMPBASE" <<'PYEOF'
import os, sys
tmp = sys.argv[1]
def w(path, txt):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "w").write(txt)
# ON vivant : 2 deltas dans la fenetre (t_inj=100 -> [105.2,162.2]) + 1 hors fenetre
w(os.path.join(tmp, "only-on/ps3base.log"),
  "A 100.00 [vpad file: ly-@0.20:62] injection\n"
  "A 110.00 [counters: draws 2000000]\n"
  "A 111.00 [frustumcull: tested=5000 skipped=800 skipped_state=12 vp_nonaffine=3 us=420 planes=x+:1 x-:2 y+:3 y-:4 z+:5 z-:6]\n"
  "A 120.00 [counters: draws 2600000]\n"
  "A 121.00 [frustumcull: tested=5000 skipped=700 skipped_state=8 vp_nonaffine=2 us=380 planes=x+:1 x-:2 y+:3 y-:4 z+:5 z-:6]\n"
  "A 50.00 [frustumcull: tested=999999 skipped=999999 skipped_state=0 vp_nonaffine=0 us=1 planes=x+:0 x-:0 y+:0 y-:0 z+:0 z-:0]\n")
w(os.path.join(tmp, "only-on/grove-start.log"),
  "frustumcull: sentinel=found env=1 mode=ON\n")
for i in (1, 2):
    open(os.path.join(tmp, "only-on/img-%04d.png" % i), "wb").write(b"\x89PNG\r\n\x1a\n")
# ON mort : ratio 5 % (<10 %), mode=ON present
w(os.path.join(tmp, "only-mort/ps3base.log"),
  "A 100.00 [vpad file: ly-@0.20:62] injection\n"
  "A 110.00 [frustumcull: tested=10000 skipped=500 skipped_state=0 vp_nonaffine=0 us=100 planes=x+:0 x-:0 y+:0 y-:0 z+:0 z-:0]\n")
w(os.path.join(tmp, "only-mort/grove-start.log"),
  "frustumcull: sentinel=found env=1 mode=ON\n")
# ON invalide : mode=OFF en manche ON (mismatch)
w(os.path.join(tmp, "only-bad/ps3base.log"),
  "A 100.00 [vpad file: ly-@0.20:62] injection\n"
  "A 110.00 [frustumcull: tested=10000 skipped=5000 skipped_state=0 vp_nonaffine=0 us=100 planes=x+:0 x-:0 y+:0 y-:0 z+:0 z-:0]\n")
w(os.path.join(tmp, "only-bad/grove-start.log"),
  "frustumcull: sentinel=absent env=absent mode=OFF\n")
# OFF propre : aucune ligne frustumcull:, mode=OFF
w(os.path.join(tmp, "only-off/ps3base.log"),
  "A 100.00 [vpad file: ly-@0.20:62] injection\n"
  "A 110.00 [counters: draws 1234567]\n")
w(os.path.join(tmp, "only-off/grove-start.log"),
  "frustumcull: sentinel=absent env=absent mode=OFF\n")
PYEOF
rc=$?
expect_rc "fixtures --only fabriquées (vivant/mort/bad/off)" 0 "$rc"

# 17 — execution fixtures --only ON vivant => code 0, rapport complet
out=$(env OUT="$TMPBASE/out-only-vivant" CAPTURE_DIR_ON="$TMPBASE/only-on" bash "$SCRIPT" --only on --mode presence 2>&1); rc=$?
expect_rc "fixtures --only ON vivant => levier vivant (0)" 0 "$rc"
case "$out" in
    *"levier vivant"*) pass "fixtures --only vivant : verdict preliminaire" ;;
    *) fail "fixtures --only vivant sans verdict — sortie: $out" ;;
esac
case "$out" in
    *"tested=10000 skipped=1500"*) pass "fixtures --only vivant : sommes deltas fenetre (hors-fenetre ignore)" ;;
    *) fail "fixtures --only vivant sans sommes — sortie: $out" ;;
esac
case "$out" in
    *"draws/image="*) pass "fixtures --only vivant : draws/image present" ;;
    *) fail "fixtures --only vivant sans draws/image — sortie: $out" ;;
esac
[ -s "$TMPBASE/out-only-vivant/manifest.md" ] && pass "fixtures --only vivant : manifest.md ecrit" \
    || fail "fixtures --only vivant sans manifest.md"

# 18 — execution fixtures --only ON mort (5 %) => code 1
out=$(env OUT="$TMPBASE/out-only-mort" CAPTURE_DIR_ON="$TMPBASE/only-mort" bash "$SCRIPT" --only on --mode presence 2>&1); rc=$?
expect_rc "fixtures --only ON mort (5 %) => preliminaire mort (1)" 1 "$rc"
case "$out" in
    *"preliminaire mort"*) pass "fixtures --only mort : verdict preliminaire mort" ;;
    *) fail "fixtures --only mort sans verdict — sortie: $out" ;;
esac

# 19 — execution fixtures --only ON mode=OFF => manche invalide (4)
out=$(env OUT="$TMPBASE/out-only-bad" CAPTURE_DIR_ON="$TMPBASE/only-bad" bash "$SCRIPT" --only on --mode presence 2>&1); rc=$?
expect_rc "fixtures --only ON avec mode=OFF => manche invalide (4)" 4 "$rc"
case "$out" in
    *"INVALIDE"*) pass "fixtures --only mismatch : manche invalide rapportee" ;;
    *) fail "fixtures --only mismatch sans INVALIDE — sortie: $out" ;;
esac

# 20 — execution fixtures --only OFF propre => code 0 (aucune ligne attendue)
out=$(env OUT="$TMPBASE/out-only-off" CAPTURE_DIR_OFF="$TMPBASE/only-off" bash "$SCRIPT" --only off --mode presence 2>&1); rc=$?
expect_rc "fixtures --only OFF propre => 0" 0 "$rc"
[ -s "$TMPBASE/out-only-off/manifest.md" ] && pass "fixtures --only OFF : manifest.md ecrit" \
    || fail "fixtures --only OFF sans manifest.md"


# 21 — dossiers de manche : libellé réel (ON/OFF) créé ; purge journalisée dedans.
#      purge_cache extraite (mêmes stubs que cas 13) sur un dossier JAMAIS créé :
#      son mkdir interne doit produire purge.log + pipecache-list-*.txt
#      (régression 07:12 : $OUT/ON absent => purge non journalisée).
out=$(bash -c '
    say() { :; }; alarm() { :; }; die() { echo "DIE $*"; exit 1; }
    del_file_sc() { echo "del_file_sc $1"; }; del_file() { echo "del_file $1"; }; del_file_pc() { echo "del_file_pc $1"; }
    list_dir() { :; }; get_file_sc() { :; }
    MANCHE_LABEL=ON
    eval "$(sed -n "/^purge_cache()/,/^}/p" "$1")"
    purge_cache "$2"
' _ "$SCRIPT" "$TMPBASE/out-purge/ON" 2>&1); rc=$?
expect_rc "purge_cache cree le dossier au libelle reel (ON)" 0 "$rc"
[ -s "$TMPBASE/out-purge/ON/purge.log" ] && pass "purge.log journalisee dans le dossier ON" \
    || fail "purge.log absent/vide dans out-purge/ON — sortie: $out"
[ -f "$TMPBASE/out-purge/ON/pipecache-list-after.txt" ] && pass "pipecache-list-after.txt cree dans ON" \
    || fail "pipecache-list-after.txt absent de ON"
# 21b — fixtures --only : le rapport atterrit dans le dossier au libellé réel.
out=$(env OUT="$TMPBASE/out-label" CAPTURE_DIR_ON="$TMPBASE/only-on" bash "$SCRIPT" --only on --mode presence 2>&1); rc=$?
expect_rc "fixtures --only ON (dossier libelle reel)" 0 "$rc"
[ -d "$TMPBASE/out-label/ON" ] && pass "dossier manche au libelle reel ON cree" \
    || fail "dossier OUT/ON absent — sortie: $out"
[ -s "$TMPBASE/out-label/ON/only-report.txt" ] && pass "only-report.txt dans le dossier ON" \
    || fail "only-report.txt absent de ON"

# 22 — garde d'intégrité : source modifiée pendant l'exécution => code 5 + marqueur.
#      guard_session_integrity extraite (même code que la fin de session) :
#      md5 de départ figé, source modifiée ensuite => rc 5, marqueur au log ;
#      source inchangée => rc 0, aucun marqueur (pas de faux positif).
printf 'script v1\n' > "$TMPBASE/guard-src.sh"
mkdir -p "$TMPBASE/guard-out"
out=$(bash -c '
    SCRIPT_SRC="$2"; LOG="$3/session.log"; OUT="$3"
    SCRIPT_MD5_START=$(md5sum -- "$2" | cut -d" " -f1)
    eval "$(sed -n "/^guard_session_integrity()/,/^}/p" "$1")"
    echo "# edition pendant lexecution" >> "$2"
    guard_session_integrity
' _ "$SCRIPT" "$TMPBASE/guard-src.sh" "$TMPBASE/guard-out" 2>&1); rc=$?
expect_rc "script modifie pendant execution => code 5" 5 "$rc"
case "$out" in
    *SCRIPT-CHANGED-DURING-RUN*) pass "marqueur SCRIPT-CHANGED-DURING-RUN emis" ;;
    *) fail "marqueur SCRIPT-CHANGED-DURING-RUN absent — sortie: $out" ;;
esac
[ -s "$TMPBASE/guard-out/session.log" ] && grep -qa 'SCRIPT-CHANGED-DURING-RUN' "$TMPBASE/guard-out/session.log" \
    && pass "marqueur ecrit dans le log de session" \
    || fail "marqueur absent du log de session"
out=$(bash -c '
    SCRIPT_SRC="$2"; LOG="$3/session.log"; OUT="$3"
    SCRIPT_MD5_START=$(md5sum -- "$2" | cut -d" " -f1)
    eval "$(sed -n "/^guard_session_integrity()/,/^}/p" "$1")"
    guard_session_integrity
' _ "$SCRIPT" "$TMPBASE/guard-src.sh" "$TMPBASE/guard-out" 2>&1); rc=$?
expect_rc "source inchangee => garde rc 0" 0 "$rc"

# 23 — smallcull16-0745 presence : dry-run 2 manches + --only smallcull
#      (sentinelle smallcull_on, mode presence, aiguille `smallcull: tested=`,
#      ligne de boot `smallcull: sentinel=… mode=ON|OFF legacy=…`).
printf 'MZ\x90\x00\x03\x00\x00\x00smallcull: tested=%%llu skipped=%%llu skipped_us=%%llu threshold=%%u draws=%%llu stub\x00\x01\x02' > "$TMPBASE/with-smallcull16.dll"
out=$(env OUT="$TMPBASE/out-sc-pres" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --levier smallcull --sentinel smallcull_on --mode presence --val-on 16 --count 200 --interval 0.2 "$TMPBASE/with-smallcull16.dll" testscpres 2>&1); rc=$?
expect_rc "dry-run smallcull presence accepte (aiguille tested=)" 0 "$rc"
case "$out" in
    *"smallcull_on"*presence*) pass "dry-run smallcull presence documente smallcull_on+presence" ;;
    *) fail "dry-run smallcull presence sans smallcull_on/presence — sortie: $out" ;;
esac
case "$out" in
    *"AVANT captures"*) pass "dry-run smallcull presence documente la verification avant captures" ;;
    *) fail "dry-run smallcull presence sans verification avant captures — sortie: $out" ;;
esac
case "$out" in
    *"threshold=16"*) pass "dry-run smallcull presence documente threshold=16" ;;
    *) fail "dry-run smallcull presence sans threshold=16 — sortie: $out" ;;
esac
# cas simulé : ligne de boot smallcull16 (presence:*) — conforme / mismatch / recroisee
printf 'smallcull: sentinel=found env=16 mode=ON legacy=absent\n' > "$SIM_LOG"
out=$(bash -c '
    SENT_MODE=presence; LEVIER=smallcull; VAL_ON=16; VAL_OFF=0
    say() { printf "%s\n" "$*"; }
    eval "$(sed -n "/^check_sentinel_log()/,/^}/p" "$1")"
    check_sentinel_log "$2" ON
' _ "$SCRIPT" "$SIM_LOG" 2>&1); rc=$?
expect_rc "simulé smallcull presence ON conforme acceptee (mode=ON lu)" 0 "$rc"
printf 'smallcull: sentinel=absent env=absent mode=OFF legacy=absent\n' > "$SIM_LOG"
out=$(bash -c '
    SENT_MODE=presence; LEVIER=smallcull; VAL_ON=16; VAL_OFF=0
    say() { printf "%s\n" "$*"; }
    eval "$(sed -n "/^check_sentinel_log()/,/^}/p" "$1")"
    check_sentinel_log "$2" ON
' _ "$SCRIPT" "$SIM_LOG" 2>&1); rc=$?
expect_rc "simulé smallcull presence ON non prise refusee (mode=OFF)" 1 "$rc"
printf 'smallcull: sentinel=absent env=absent mode=OFF legacy=absent\n' > "$SIM_LOG"
out=$(bash -c '
    SENT_MODE=presence; LEVIER=smallcull; VAL_ON=16; VAL_OFF=0
    say() { printf "%s\n" "$*"; }
    eval "$(sed -n "/^check_sentinel_log()/,/^}/p" "$1")"
    check_sentinel_log "$2" OFF
' _ "$SCRIPT" "$SIM_LOG" 2>&1); rc=$?
expect_rc "simulé smallcull presence OFF conforme acceptee (mode=OFF lu)" 0 "$rc"
# --only smallcull : dry-run accepte (presence explicite), refus sans mode conserve
out=$(env OUT="$TMPBASE/out-sc-only-dry" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --only on --levier smallcull --sentinel smallcull_on --mode presence --val-on 16 "$TMPBASE/with-smallcull16.dll" testonlysc 2>&1); rc=$?
expect_rc "dry-run --only smallcull presence accepte" 0 "$rc"
case "$out" in
    *"smallcull: tested"*) pass "dry-run --only smallcull documente les compteurs smallcull:" ;;
    *) fail "dry-run --only smallcull sans compteurs smallcull: — sortie: $out" ;;
esac
out=$(env OUT="$TMPBASE/out-sc-only-nomode" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --only on --levier smallcull --sentinel smallcull_on "$TMPBASE/with-smallcull16.dll" testonlyscnm 2>&1); rc=$?
expect_rc "dry-run --only smallcull sans --mode refuse (mode=ON|OFF non verifiable)" 2 "$rc"

# 24 — fixtures --only smallcull16 : logs `smallcull: tested/skipped/skipped_us/
#      threshold/draws` + boot `smallcull: sentinel=… mode=ON|OFF legacy=…`.
python3 - "$TMPBASE" <<'PYEOF'
import os, sys
tmp = sys.argv[1]
def w(path, txt):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "w").write(txt)
# ON vivant : 2 deltas dans la fenetre (t_inj=100 -> [105.2,162.2]) + 1 hors fenetre
w(os.path.join(tmp, "sc-only-on/ps3base.log"),
  "A 100.00 [vpad file: ly-@0.20:62] injection\n"
  "A 110.00 [counters: draws 2000000]\n"
  "A 111.00 [smallcull: tested=5000 skipped=4500 skipped_us=75000 threshold=16 draws=5000]\n"
  "A 120.00 [counters: draws 2600000]\n"
  "A 121.00 [smallcull: tested=5000 skipped=4500 skipped_us=75000 threshold=16 draws=5000]\n"
  "A 50.00 [smallcull: tested=999999 skipped=999999 skipped_us=999999 threshold=16 draws=999999]\n")
w(os.path.join(tmp, "sc-only-on/grove-start.log"),
  "smallcull: sentinel=found env=16 mode=ON legacy=absent\n")
# ON threshold faux (32) : manche invalide (4)
w(os.path.join(tmp, "sc-only-badthresh/ps3base.log"),
  "A 100.00 [vpad file: ly-@0.20:62] injection\n"
  "A 110.00 [smallcull: tested=10000 skipped=9000 skipped_us=150000 threshold=32 draws=10000]\n")
w(os.path.join(tmp, "sc-only-badthresh/grove-start.log"),
  "smallcull: sentinel=found env=16 mode=ON legacy=absent\n")
# OFF propre : aucune ligne smallcull:, mode=OFF
w(os.path.join(tmp, "sc-only-off/ps3base.log"),
  "A 100.00 [vpad file: ly-@0.20:62] injection\n"
  "A 110.00 [counters: draws 1234567]\n")
w(os.path.join(tmp, "sc-only-off/grove-start.log"),
  "smallcull: sentinel=absent env=absent mode=OFF legacy=absent\n")
PYEOF
rc=$?
expect_rc "fixtures --only smallcull fabriquées (vivant/seuil-faux/off)" 0 "$rc"

# 25 — execution fixtures --only smallcull ON vivant => code 0, rapport smallcull
out=$(env OUT="$TMPBASE/out-sc-only-vivant" CAPTURE_DIR_ON="$TMPBASE/sc-only-on" bash "$SCRIPT" --only on --levier smallcull --sentinel smallcull_on --mode presence 2>&1); rc=$?
expect_rc "fixtures --only smallcull ON vivant => levier vivant (0)" 0 "$rc"
case "$out" in
    *"levier vivant"*) pass "fixtures --only smallcull vivant : verdict preliminaire" ;;
    *) fail "fixtures --only smallcull vivant sans verdict — sortie: $out" ;;
esac
case "$out" in
    *"tested=10000 skipped=9000"*) pass "fixtures --only smallcull vivant : sommes deltas fenetre (hors-fenetre ignore)" ;;
    *) fail "fixtures --only smallcull vivant sans sommes — sortie: $out" ;;
esac
case "$out" in
    *"skipped_us=150000"*) pass "fixtures --only smallcull vivant : skipped_us somme" ;;
    *) fail "fixtures --only smallcull vivant sans skipped_us — sortie: $out" ;;
esac
case "$out" in
    *"threshold=16"*) pass "fixtures --only smallcull vivant : threshold=16 rapporte" ;;
    *) fail "fixtures --only smallcull vivant sans threshold — sortie: $out" ;;
esac
[ -s "$TMPBASE/out-sc-only-vivant/manifest.md" ] && pass "fixtures --only smallcull vivant : manifest.md ecrit" \
    || fail "fixtures --only smallcull vivant sans manifest.md"

# 26 — execution fixtures --only smallcull threshold=32 => manche invalide (4)
out=$(env OUT="$TMPBASE/out-sc-only-bad" CAPTURE_DIR_ON="$TMPBASE/sc-only-badthresh" bash "$SCRIPT" --only on --levier smallcull --sentinel smallcull_on --mode presence 2>&1); rc=$?
expect_rc "fixtures --only smallcull threshold=32 => manche invalide (4)" 4 "$rc"
case "$out" in
    *"threshold"*"!= 16"*|*"INVALIDE"*) pass "fixtures --only smallcull seuil faux : manche invalide rapportee" ;;
    *) fail "fixtures --only smallcull seuil faux sans INVALIDE — sortie: $out" ;;
esac

# 27 — execution fixtures --only smallcull OFF propre => code 0 (aucune ligne attendue)
out=$(env OUT="$TMPBASE/out-sc-only-off" CAPTURE_DIR_OFF="$TMPBASE/sc-only-off" bash "$SCRIPT" --only off --levier smallcull --sentinel smallcull_on --mode presence 2>&1); rc=$?
expect_rc "fixtures --only smallcull OFF propre => 0" 0 "$rc"
[ -s "$TMPBASE/out-sc-only-off/manifest.md" ] && pass "fixtures --only smallcull OFF : manifest.md ecrit" \
    || fail "fixtures --only smallcull OFF sans manifest.md"

# 28 — mirrorlite / mode env-kv (meme DLL, PS3BASE_MIRROR_LITE=1 puis =0 via
#      LocalState\env.txt relu put+get ; bascule prouvee par les compteurs
#      mirrorlite: relus AVANT captures, jamais presumee).
printf 'MZ\x90\x00\x03\x00\x00\x00mirrorlite: us_per_draw p50=%%llu PS3BASE_MIRROR_LITE stub\x00\x01\x02' > "$TMPBASE/with-mirrorlite.dll"
out=$(env OUT="$TMPBASE/out-ml-dry" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --levier mirrorlite --count 200 --interval 0.2 "$TMPBASE/with-mirrorlite.dll" testml 2>&1); rc=$?
expect_rc "dry-run --levier mirrorlite accepte (aiguilles mirrorlite:+PS3BASE_MIRROR_LITE)" 0 "$rc"
case "$out" in
    *"env.txt PS3BASE_MIRROR_LITE=0"*ON*PS3BASE_MIRROR_LITE=1*) pass "dry-run mirrorlite documente env.txt =0 OFF puis =1 ON" ;;
    *) fail "dry-run mirrorlite sans bascule env.txt — sortie: $out" ;;
esac
case "$out" in
    *"hash_hits>0"*) pass "dry-run mirrorlite documente l'armement hash_hits>0" ;;
    *) fail "dry-run mirrorlite sans hash_hits>0 — sortie: $out" ;;
esac
case "$out" in
    *"AVANT captures"*) pass "dry-run mirrorlite documente la verification avant captures" ;;
    *) fail "dry-run mirrorlite sans verification avant captures — sortie: $out" ;;
esac
[ ! -e "$TMPBASE/out-ml-dry" ] && pass "dry-run mirrorlite n'a créé aucun dossier de sortie" \
    || fail "dry-run mirrorlite a créé $TMPBASE/out-ml-dry"
# generic --mode env-kv : meme fichier env.txt, aiguille du levier sentinelle
out=$(env OUT="$TMPBASE/out-gk-dry" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --mode env-kv --env-kv FOO=1,0 --count 200 --interval 0.2 "$TMPBASE/with-frustum.dll" testgk 2>&1); rc=$?
expect_rc "dry-run --mode env-kv FOO=1,0 accepte (aiguille frustumcull:)" 0 "$rc"
case "$out" in
    *"env.txt FOO=0"*FOO=1*) pass "dry-run env-kv generique documente env.txt FOO=0/1" ;;
    *) fail "dry-run env-kv generique sans env.txt FOO — sortie: $out" ;;
esac
# refus : --env-kv hors mode env-kv / malforme / ON==OFF / --sentinel+mirrorlite
out=$(env OUT="$TMPBASE/out-ml-r1" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --env-kv FOO=1,0 "$TMPBASE/with-mirrorlite.dll" testmlr1 2>&1); rc=$?
expect_rc "dry-run refuse --env-kv sans --mode env-kv" 2 "$rc"
out=$(env OUT="$TMPBASE/out-ml-r2" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --levier mirrorlite --env-kv 'PS3BASE_MIRROR_LITE=1' "$TMPBASE/with-mirrorlite.dll" testmlr2 2>&1); rc=$?
expect_rc "dry-run refuse --env-kv malforme (sans ,OFF)" 2 "$rc"
out=$(env OUT="$TMPBASE/out-ml-r3" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --levier mirrorlite --env-kv 'PS3BASE_MIRROR_LITE=1,1' "$TMPBASE/with-mirrorlite.dll" testmlr3 2>&1); rc=$?
expect_rc "dry-run refuse --env-kv ONVAL==OFFVAL" 2 "$rc"
out=$(env OUT="$TMPBASE/out-ml-r4" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --levier mirrorlite --sentinel foo "$TMPBASE/with-mirrorlite.dll" testmlr4 2>&1); rc=$?
expect_rc "dry-run refuse --levier mirrorlite + --sentinel" 2 "$rc"
out=$(env OUT="$TMPBASE/out-ml-r5" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --only on --levier mirrorlite "$TMPBASE/with-mirrorlite.dll" testmlr5 2>&1); rc=$?
expect_rc "dry-run refuse --only mirrorlite (rapport defini sur frustumcull|smallcull)" 2 "$rc"
case "$out" in
    *"frustumcull|smallcull"*) pass "refus --only mirrorlite cite le perimetre frustumcull|smallcull" ;;
    *) fail "refus --only mirrorlite sans perimetre — sortie: $out" ;;
esac
out=$(env OUT="$TMPBASE/out-ml-r6" A_DLL="$A_DLL" bash "$SCRIPT" --dry-run --levier mirrorlite "$TMPBASE/no-frustum.dll" testmlr6 2>&1); rc=$?
expect_rc "dry-run refuse DLL sans aiguille mirrorlite:" 2 "$rc"
case "$out" in
    *"mirrorlite: us_per_draw"*) pass "message de refus cite l'aiguille mirrorlite:" ;;
    *) fail "message de refus sans aiguille mirrorlite: — sortie: $out" ;;
esac
# cas simules check_sentinel_log env-kv:mirrorlite (meme extraction que cas 13)
printf 'X [mirrorlite: us_per_draw p50=12 avg=12 candidates=5000 hash_hits=4990 hash_miss=10 hash_hit_pct=99 memo_hits=400 draws=5000]\n' > "$SIM_LOG"
out=$(bash -c '
    SENT_MODE=env-kv; LEVIER=mirrorlite; ENV_KV_NAME=PS3BASE_MIRROR_LITE; ENV_KV_ON=1; ENV_KV_OFF=0
    say() { printf "%s\n" "$*"; }
    eval "$(sed -n "/^check_sentinel_log()/,/^}/p" "$1")"
    check_sentinel_log "$2" ON
' _ "$SCRIPT" "$SIM_LOG" 2>&1); rc=$?
expect_rc "simulé env-kv ON hash_hits>0 acceptee" 0 "$rc"
printf 'X [counters: draws 1234567]\n' > "$SIM_LOG"
out=$(bash -c '
    SENT_MODE=env-kv; LEVIER=mirrorlite; ENV_KV_NAME=PS3BASE_MIRROR_LITE; ENV_KV_ON=1; ENV_KV_OFF=0
    say() { printf "%s\n" "$*"; }
    eval "$(sed -n "/^check_sentinel_log()/,/^}/p" "$1")"
    check_sentinel_log "$2" OFF
' _ "$SCRIPT" "$SIM_LOG" 2>&1); rc=$?
expect_rc "simulé env-kv OFF sans mirrorlite: acceptee" 0 "$rc"
out=$(bash -c '
    SENT_MODE=env-kv; LEVIER=mirrorlite; ENV_KV_NAME=PS3BASE_MIRROR_LITE; ENV_KV_ON=1; ENV_KV_OFF=0
    say() { printf "%s\n" "$*"; }
    eval "$(sed -n "/^check_sentinel_log()/,/^}/p" "$1")"
    check_sentinel_log "$2" ON
' _ "$SCRIPT" "$SIM_LOG" 2>&1); rc=$?
expect_rc "simulé env-kv ON sans mirrorlite: refusee (variable non prise)" 1 "$rc"
printf 'X [mirrorlite: us_per_draw p50=12 avg=12 candidates=5000 hash_hits=4990 hash_miss=10 hash_hit_pct=99 memo_hits=400 draws=5000]\n' > "$SIM_LOG"
out=$(bash -c '
    SENT_MODE=env-kv; LEVIER=mirrorlite; ENV_KV_NAME=PS3BASE_MIRROR_LITE; ENV_KV_ON=1; ENV_KV_OFF=0
    say() { printf "%s\n" "$*"; }
    eval "$(sed -n "/^check_sentinel_log()/,/^}/p" "$1")"
    check_sentinel_log "$2" OFF
' _ "$SCRIPT" "$SIM_LOG" 2>&1); rc=$?
expect_rc "simulé env-kv OFF avec mirrorlite: refusee (env.txt non consomme)" 1 "$rc"
case "$out" in
    *"MISMATCH"*) pass "simulé env-kv OFF polluee : mismatch journalise (manche invalide code 4 en vrai run)" ;;
    *) fail "simulé env-kv OFF polluee sans mismatch — sortie: $out" ;;
esac
printf 'X [mirrorlite: us_per_draw p50=0 avg=0 candidates=0 hash_hits=0 hash_miss=0 hash_hit_pct=0 memo_hits=0 draws=0]\n' > "$SIM_LOG"
out=$(bash -c '
    SENT_MODE=env-kv; LEVIER=mirrorlite; ENV_KV_NAME=PS3BASE_MIRROR_LITE; ENV_KV_ON=1; ENV_KV_OFF=0
    say() { printf "%s\n" "$*"; }
    eval "$(sed -n "/^check_sentinel_log()/,/^}/p" "$1")"
    check_sentinel_log "$2" ON
' _ "$SCRIPT" "$SIM_LOG" 2>&1); rc=$?
expect_rc "simulé env-kv ON hash_hits=0 refusee (mecanisme jamais exerce)" 1 "$rc"

echo
printf '%d cas, %d échec(s)\n' "$CASES" "$FAILS"
[ "$FAILS" = 0 ]
