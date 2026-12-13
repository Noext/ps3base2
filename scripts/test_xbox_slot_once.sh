#!/usr/bin/env bash
# test_xbox_slot_once.sh — tests synthétiques de xbox-slot-once.sh (audit).
# --dry-run uniquement : le script ne lance JAMAIS de session réelle ici
# (les faux `pgrep`/`timeout`/`python3` sont injectés via PATH ; le faux
# `python3` simule xbox-nas-verify ARMABLE/non-ARMABLE sans réseau).
# Le faux `turn_guard_check` est injecté en remplaçant le fichier sourcé
# dans une copie temporaire du script (jamais le vrai fichier).
# Travaille dans un répertoire durable purgé en trap EXIT. Aucune console.
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
SCRIPT="$HERE/xbox-slot-once.sh"
BASE="/root/Dev/ps3/xbox-proof/.slot-once-test-$$"
mkdir -p "$BASE/xb/scripts" "$BASE/logs" "$BASE/bin" "$BASE/case"
cleanup() { rm -rf "$BASE"; }
trap cleanup EXIT

FAIL=0; N=0
ok()   { N=$((N+1)); printf 'ok %2d - %s\n' "$N" "$1"; }
ko()   { N=$((N+1)); FAIL=$((FAILS+=1)); printf 'FAIL %2d - %s | %s\n' "$N" "$1" "${2:-}" >&2; }
FAILS=0

# --- copie instrumentée du script : XP redirigé vers le bac à sable,
#     scripts de prod pointés sur des fichiers factices au bon md5,
#     logs dans le bac, garde de tour factice émulant OK/refus.
FAIR="$BASE/fair.sh"; CAMP="$BASE/camp.sh"
printf '# fair factice\n' > "$FAIR"; printf '# camp factice\n' > "$CAMP"
FAIR_MD5=$(md5sum "$FAIR" | cut -d' ' -f1)
CAMP_MD5=$(md5sum "$CAMP" | cut -d' ' -f1)

cat > "$BASE/xb/scripts/xbox-turn-guard.sh" <<'EOF'
turn_guard_check() {
  case "${FAKE_GUARD:-ok}" in
    ok)   printf 'tour dry-run owner=gta dernier_detenteur=lego verdict=OK tour: OK (>=300 s)\n' ;;
    refus) printf 'tour dry-run owner=gta verdict=REFUS tour: libre depuis 12s (<300)\n' >&2; return 2 ;;
    hang) sleep 15 ;;
  esac
}
EOF

# Faux binaires (PATH prioritaire) : pgrep / timeout / python3 déterministes.
cat > "$BASE/bin/pgrep" <<'EOF'
#!/usr/bin/env bash
# émule pgrep -af : lignes contrôlées par $FAKE_PGREP_OUT (vide = aucune session)
if [ -n "${FAKE_PGREP_OUT:-}" ]; then printf '%s\n' "$FAKE_PGREP_OUT"; exit 0; fi
exit 1
EOF
cat > "$BASE/bin/python3" <<'EOF'
#!/usr/bin/env bash
# émule xbox-nas-verify : $FAKE_NAS=armable -> rc 0, sinon rc 2
[ "${FAKE_NAS:-armable}" = armable ] && exit 0
printf 'NON-ARMABLE (factice)\n' >&2; exit 2
EOF
cat > "$BASE/bin/timeout" <<'EOF'
#!/usr/bin/env bash
# timeout factice : si $FAKE_TIMEOUT=hang, le garde de tour pend (sleep 2 +
# rc 124) ; sinon délègue au vrai timeout (bornes 10/120/180 s réelles).
# La garde de tour est la 1re commande après "timeout" : "<s> bash -c ...".
if [ "${1:-}" = "10" ]; then
  [ "${FAKE_GUARD:-ok}" = hang ] && { sleep 2; exit 124; }
  exec /usr/bin/timeout "$@"
fi
exec /usr/bin/timeout "$@"
EOF
chmod +x "$BASE/bin/"*

# Copie instrumentée : mêmes règles, chemins basculés vers le bac à sable.
cp -- "$SCRIPT" "$BASE/xb/scripts/xbox-slot-once.sh"
sed -i \
  -e "s|^XP=.*|XP=\"$BASE/xb\"|" \
  -e "s|^FAIR_SCRIPT=.*|FAIR_SCRIPT=\"$FAIR\"|" \
  -e "s|^CAMPAIGN=.*|CAMPAIGN=\"$CAMP\"|" \
  -e "s|PROD_FAIR_MD5=\".*\"|PROD_FAIR_MD5=\"$FAIR_MD5\"|" \
  -e "s|PROD_CAMP_MD5=\".*\"|PROD_CAMP_MD5=\"$CAMP_MD5\"|" \
  -e 's|"$ROOT/moteur/ps3base2/scripts/xbox-nas-verify.py"|python3|' \
  "$BASE/xb/scripts/xbox-slot-once.sh"

MARK="$BASE/xb/logs/.slot-once-$(date +%Y%m%d).done"
rm -f "$MARK" "$BASE/xb/logs/.slot-once.lock"
# Verrou commun (.slot-launch.lock) redirigé dans le bac : même fichier
# pris par les deux veilleurs (SLOT-QUEUE-WIRING.md).
export SLOT_LAUNCH_LOCK="$BASE/xb/logs/.slot-launch.lock"

run_slot() { # args... ; env FAKE_* lu par les faux binaires
  env PATH="$BASE/bin:/usr/bin:/bin" FAKE_GUARD="${FAKE_GUARD:-ok}" \
      FAKE_NAS="${FAKE_NAS:-armable}" FAKE_PGREP_OUT="${FAKE_PGREP_OUT:-}" \
      bash "$BASE/xb/scripts/xbox-slot-once.sh" "$@"
}

expect() { # $1=desc $2=cmd (évaluée) $3=info
  if eval "$2" >/dev/null 2>&1; then ok "$1"; else ko "$1" "$3"; fi
}
case_out() { OUT=$(run_slot --dry-run 2>&1); RC=$?; }

echo "== xbox-slot-once audit : cas --dry-run =="

# --- A : garde OK + NAS armable + aucune session : déciderait de lancer,
#         aucun marqueur écrit en dry-run.
FAKE_GUARD=ok FAKE_NAS=armable FAKE_PGREP_OUT=""
case_out
expect "A1 dry-run rc=0"            '[ "$RC" = 0 ]' "rc=$RC out=$OUT"
expect "A2 dry-run annonce le lancement" 'printf "%s" "$OUT" | grep -q "DRY-RUN: lancerait"' "$OUT"
expect "A3 dry-run n'écrit aucun marqueur" '[ ! -e "$MARK" ]' ""

# --- B : marqueur présent : un run réel sauterait (dry-run le signale).
: > "$MARK"
case_out
expect "B1 dry-run signale le marqueur présent" 'printf "%s" "$OUT" | grep -q "marqueur déjà présent"' "$OUT"
rm -f "$MARK"

# --- C : garde de tour en refus : SKIP dès le 1er check_free, NAS non appelé.
FAKE_GUARD=refus FAKE_NAS=armable FAKE_PGREP_OUT=""
case_out
expect "C1 refus de tour -> SKIP tour" 'printf "%s" "$OUT" | grep -q "SKIP tour:"' "$OUT"
expect "C2 refus de tour -> aucun lancement annoncé" '! printf "%s" "$OUT" | grep -q "lancerait"' "$OUT"

# --- D : garde qui pend : SKIP par timeout (borne courte), jamais de hang.
FAKE_GUARD=hang FAKE_NAS=armable FAKE_PGREP_OUT=""
T0=$(date +%s); case_out; T1=$(date +%s)
expect "D1 garde pendante -> SKIP borné (<25 s)" '[ "$RC" = 0 ] && [ $((T1-T0)) -lt 25 ] && printf "%s" "$OUT" | grep -q "SKIP tour:"' "dur=$((T1-T0))s rc=$RC out=$OUT"

# --- E : une session tourne déjà (pgrep matche) : SKIP immédiat.
FAKE_GUARD=ok FAKE_NAS=armable FAKE_PGREP_OUT="4242 bash /xbox-pixel-campaign.sh --only on"
case_out
expect "E1 session en cours -> SKIP" 'printf "%s" "$OUT" | grep -q "SKIP une session GTA tourne déjà"' "$OUT"

# --- F : pgrep qui ne matche que SA propre ligne / le pipeline slot-once :
#         le filtre doit ignorer ces lignes (pas de faux positif, pas de
#         faux négatif : une vraie session reste détectée, cf. E).
FAKE_GUARD=ok FAKE_NAS=armable FAKE_PGREP_OUT="$$ bash /root/Dev/ps3/xbox-proof/scripts/xbox-slot-once.sh --dry-run"
case_out
expect "F1 propre ligne pgrep ignorée -> lancerait" 'printf "%s" "$OUT" | grep -q "DRY-RUN: lancerait"' "$OUT"

# --- G : candidate non ARMABLE : SKIP après vérification NAS.
FAKE_GUARD=ok FAKE_NAS=non FAKE_PGREP_OUT=""
case_out
expect "G1 NAS non armable -> SKIP" 'printf "%s" "$OUT" | grep -q "SKIP candidate .* non ARMABLE"' "$OUT"

# --- H : sérialisation (flock commun) : invocation concurrente impossible.
# Le VERROU COMMUN (.slot-launch.lock, partagé avec xbox-slot-watcher.sh)
# est tenu par un processus factice ; le run (dry compris) doit sortir
# immédiatement en SKIP sans toucher aux autres gardes.
exec 8>>"$BASE/xb/logs/.slot-launch.lock"
flock -n 8 || { echo "FAIL setup flock" >&2; exit 1; }
FAKE_GUARD=ok FAKE_NAS=armable FAKE_PGREP_OUT=""
T0=$(date +%s); case_out; T1=$(date +%s)
exec 8>&-
expect "H1 verrou commun tenu -> SKIP immédiat (<10 s)" '[ $((T1-T0)) -lt 10 ] && printf "%s" "$OUT" | grep -q "SKIP verrou commun tenu"' "dur=$((T1-T0))s out=$OUT"

# --- I : md5 de prod incohérent : SKIP (script édité / re-pin requis).
printf '# fair édité pendant le test\n' >> "$FAIR"
FAKE_GUARD=ok FAKE_NAS=armable FAKE_PGREP_OUT=""
case_out
expect "I1 md5 prod divergent -> SKIP" 'printf "%s" "$OUT" | grep -q "SKIP md5"' "$OUT"

echo "---"
echo "résultat: $((N-FAILS))/$N cas OK"
[ "$FAILS" = 0 ] && echo "TOUS LES CAS PASSENT" || exit 1
