#!/usr/bin/env bash
# test_xbox_freeze_check.sh — test du gel des scripts de session.
# Cas factices (copies temporaires dans un répertoire durable purgé en
# trap EXIT) + cas réel (md5/ancienneté des copies de prod, lecture seule).
# Aucune console, aucun SMB, aucun serveur HTTP, aucun run.
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
CHK="$HERE/xbox-freeze-check.sh"
BASE=/root/Dev/ps3/xbox-proof/.freeze-test-$$
FAILS=0; CASES=0
pass() { CASES=$((CASES+1)); printf 'ok %s - %s\n' "$CASES" "$1"; }
fail() { CASES=$((CASES+1)); FAILS=$((FAILS+1)); printf 'FAIL %s - %s\n' "$CASES" "$1" >&2; }
cleanup() { rm -rf "$BASE"; }
trap cleanup EXIT
mkdir -p "$BASE"

# --- fabrique des copies factices ---------------------------------------------
mk() { # $1=répertoire $2=md5 voulu (default: contenu calculé) — echo md5
    mkdir -p "$1"
    printf '#!/usr/bin/env bash\necho factice\n' > "$1/xbox-fair-ab-session.sh"
    printf '#!/usr/bin/env bash\necho factice pixel\n' > "$1/xbox-pixel-campaign.sh"
    md5sum "$1/xbox-fair-ab-session.sh" | cut -d' ' -f1
}
D="$BASE/frozen"; FAKE_MD5=$(mk "$D")
PIX_MD5=$(md5sum "$D/xbox-pixel-campaign.sh" | cut -d' ' -f1)
touch -d '10 minutes ago' "$D/xbox-fair-ab-session.sh" "$D/xbox-pixel-campaign.sh"
export FREEZE_FAIR_SRC="$D/xbox-fair-ab-session.sh"
export FREEZE_PIXEL_SRC="$D/xbox-pixel-campaign.sh"
export FREEZE_FAIR_MD5="$FAKE_MD5" FREEZE_PIXEL_MD5="$PIX_MD5"

# 1) bash -n du script de contrôle lui-même
if bash -n "$CHK" 2>/dev/null; then pass "bash -n xbox-freeze-check.sh"; else fail "bash -n xbox-freeze-check.sh"; fi

# 2) cas gelé (md5 attendus, fichiers anciens) -> exit 0
OUT=$("$CHK" --stable 300 2>&1); RC=$?
if [ $RC -eq 0 ] && printf '%s' "$OUT" | grep -q 'FREEZE OK'; then pass "gelé -> exit 0"; else fail "gelé attendu exit 0, rc=$RC : $OUT"; fi

# 3) cas modifié il y a 10 s (mtime récent, contenu inchangé) -> exit 2
touch "$D/xbox-fair-ab-session.sh"
OUT=$("$CHK" --stable 300 2>&1); RC=$?
if [ $RC -eq 2 ] && printf '%s' "$OUT" | grep -q 'mouvant'; then pass "modifié il y a 10 s -> exit 2"; else fail "modifié attendu exit 2, rc=$RC : $OUT"; fi

# 4) cas md5 inattendu (contenu changé, touch ancien pour isoler le md5) -> exit 3
printf '#!/usr/bin/env bash\necho AUTRE\n' > "$D/xbox-fair-ab-session.sh"
touch -d '10 minutes ago' "$D/xbox-fair-ab-session.sh"
OUT=$("$CHK" --stable 300 2>&1); RC=$?
if [ $RC -eq 3 ] && printf '%s' "$OUT" | grep -q 'md5 inattendu'; then pass "md5 inattendu -> exit 3"; else fail "md5 attendu exit 3, rc=$RC : $OUT"; fi

# 5) restore + --stable 0 + md5 réel + copie absente -> exit 2
printf '#!/usr/bin/env bash\necho factice\n' > "$D/xbox-fair-ab-session.sh"
touch -d '10 minutes ago' "$D/xbox-fair-ab-session.sh"
OUT=$("$CHK" --stable 0 2>&1); RC=$?
if [ $RC -eq 0 ]; then pass "--stable 0 + md5 réel -> exit 0"; else fail "--stable 0 attendu exit 0, rc=$RC : $OUT"; fi
OUT=$(FREEZE_FAIR_SRC="$BASE/inexistant.sh" "$CHK" --stable 0 2>&1); RC=$?
if [ $RC -eq 2 ] && printf '%s' "$OUT" | grep -q 'absent'; then pass "copie absente -> exit 2"; else fail "absent attendu exit 2, rc=$RC : $OUT"; fi

# 6) --watch-until à +1 min : triche au milieu -> ALERTE journalisée, exit 1
rm -f "$BASE/watch.log"
# (copies fraîches pour ne pas déclencher de faux positif)
mk "$BASE/watch" >/dev/null
touch -d '10 minutes ago' "$BASE/watch/xbox-fair-ab-session.sh" "$BASE/watch/xbox-pixel-campaign.sh"
WM=$(md5sum "$BASE/watch/xbox-fair-ab-session.sh" | cut -d' ' -f1)
WP=$(md5sum "$BASE/watch/xbox-pixel-campaign.sh" | cut -d' ' -f1)
UNTIL=$(date -d '+1 minute' '+%H:%M:%S')
( sleep 3; printf '#!/usr/bin/env bash\necho TRICHE\n' > "$BASE/watch/xbox-fair-ab-session.sh" ) &
TRICHE=$!
OUT=$(FREEZE_FAIR_SRC="$BASE/watch/xbox-fair-ab-session.sh" \
      FREEZE_PIXEL_SRC="$BASE/watch/xbox-pixel-campaign.sh" \
      FREEZE_FAIR_MD5="$WM" FREEZE_PIXEL_MD5="$WP" \
      "$CHK" --watch-until "$UNTIL" --log "$BASE/watch.log" --poll 2 2>&1); RC=$?
wait "$TRICHE" 2>/dev/null
if [ $RC -eq 1 ] && grep -q 'ALERTE FREEZE.*MODIFIÉ' "$BASE/watch.log" 2>/dev/null \
   && printf '%s' "$OUT" | grep -q 'ALERTE FREEZE'; then
    pass "--watch-until (+1 min) : modification journalisée, exit 1"
else
    fail "watch attendu exit 1 + ALERTE, rc=$RC out='$OUT' log='$(cat "$BASE/watch.log" 2>/dev/null)'"
fi

# 7) --watch-until propre (fenêtre très courte, aucune édition) -> exit 0
rm -f "$BASE/watch2.log"
mk "$BASE/watch2" >/dev/null
touch -d '10 minutes ago' "$BASE/watch2/xbox-fair-ab-session.sh" "$BASE/watch2/xbox-pixel-campaign.sh"
WM2=$(md5sum "$BASE/watch2/xbox-fair-ab-session.sh" | cut -d' ' -f1)
WP2=$(md5sum "$BASE/watch2/xbox-pixel-campaign.sh" | cut -d' ' -f1)
UNTIL2=$(date -d '+12 seconds' '+%H:%M:%S')
OUT=$(FREEZE_FAIR_SRC="$BASE/watch2/xbox-fair-ab-session.sh" \
      FREEZE_PIXEL_SRC="$BASE/watch2/xbox-pixel-campaign.sh" \
      FREEZE_FAIR_MD5="$WM2" FREEZE_PIXEL_MD5="$WP2" \
      "$CHK" --watch-until "$UNTIL2" --log "$BASE/watch2.log" --poll 2 2>&1); RC=$?
if [ $RC -eq 0 ] && grep -q 'END propre' "$BASE/watch2.log" 2>/dev/null; then
    pass "--watch-until propre -> exit 0, END propre journalisé"
else
    fail "watch propre attendu exit 0, rc=$RC out='$OUT' log='$(cat "$BASE/watch2.log" 2>/dev/null)'"
fi

# 8) argument inconnu -> exit 2 (pas de crash)
OUT=$("$CHK" --nimporte-quoi 2>&1); RC=$?
if [ $RC -eq 2 ] && printf '%s' "$OUT" | grep -q 'argument inconnu'; then pass "argument inconnu -> exit 2"; else fail "arg inconnu attendu exit 2, rc=$RC : $OUT"; fi

# 9) cas réel (lecture seule) : md5 de prod = attendus, stable 300 -> exit 0
unset FREEZE_FAIR_SRC FREEZE_PIXEL_SRC FREEZE_FAIR_MD5 FREEZE_PIXEL_MD5
OUT=$("$CHK" --stable 300 2>&1); RC=$?
if [ $RC -eq 0 ] && printf '%s' "$OUT" | grep -q 'FREEZE OK'; then pass "réel : copies de prod gelées (exit 0)"; else fail "réel attendu exit 0, rc=$RC : $OUT"; fi

printf '%s/%s cas OK\n' "$((CASES-FAILS))" "$CASES"
[ "$FAILS" -eq 0 ]
