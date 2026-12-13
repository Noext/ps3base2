#!/usr/bin/env bash
# Tests synthétiques de xbox-jalon-check.sh — aucune console, aucun run.
# Fabrique des sessions A/B (frames.bin GFRM1[/GVBS1] + ps3base.log ly-)
# fenêtre 20 s couverte, n=400/manche : bonne (% ≥3 vb ≈ 4 %, apparié et
# ajusté), moyenne (≈ 12 % : ≤ 20 % par défaut, > 5 % si --seuil-pct-ge3 5),
# mauvaise (≈ 60 %), tronquée (fenêtre KO), source estimée (gap).
# Vérifie tableau + verdicts + codes retour + --json.
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
TOOL="$HERE/xbox-jalon-check.sh"
PY=python3
TMPD=$(mktemp -d "${TMPDIR:-/tmp/opencode}/jalon-test.XXXXXX" 2>/dev/null \
    || mktemp -d /tmp/jalon-test.XXXXXX) || { echo "mktemp impossible" >&2; exit 1; }
trap 'rm -rf "$TMPD"' EXIT
CASES=0; FAILS=0
check() { # $1=nom $2=0|1 $3=détail
    CASES=$((CASES+1))
    if [ "$2" = 0 ]; then echo "ok $CASES - $1";
    else FAILS=$((FAILS+1)); echo "FAIL $CASES - $1 $3" >&2; fi
}

"$PY" - "$TMPD" <<'PYEOF'
import os, struct, sys
tmp = sys.argv[1]
MAGIC = b"GFRM1\x00\x00\x00"
GFRM = struct.Struct("<d12f6I")
GVBS = struct.Struct("<4q3q2Q2I")
VB_MS = 1000.0 / 60.0
LY_T = 10.0


def vb_clean(i):
    if i % 200 == 0:
        return 4
    if i % 25 == 0:
        return 3
    return 2


def vb_bad(i):
    if i < 160:
        return 3
    if i < 240:
        return 4
    return 2


def vb_mid(i):
    if i % 100 == 0:
        return 4
    if i % 9 == 0:
        return 3
    return 2


def write_leg(root, name, kind, mode="log", truncated=False):
    leg = os.path.join(root, name)
    os.makedirs(leg, exist_ok=True)
    n = 400
    span = 17.0 if truncated else 19.8
    out = bytearray(MAGIC)
    lines = ["I   %.6f [ 100] input: vpad file: ly- at 0.20s for 62.00s" % LY_T]
    for i in range(n):
        t = LY_T + 5.2 + span * i / (n - 1)
        nb = vb_clean(i) if kind == "clean" else (
            vb_mid(i) if kind == "mid" else vb_bad(i))
        draws = 1100 + ((i % 5) - 2) * 10
        gap = nb * VB_MS
        out += GFRM.pack(float(t), float(gap), 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                         0.0, 0.0, 0.0, 0.0, 0.0, int(draws), 0, 0, 0, 0, 0)
        if mode == "log":
            out += GVBS.pack(int(t * 1e9), 0, 0, int(t * 1e9), 0, 0, 0,
                             int(nb), 1000, 0, 0)
            lines.append(
                "I   %.6f [ 200] wgpu: framebudget: f=%d draws=%d "
                "draw_ms=1.000 top1_ms=1.000 top5_ms=1.000 submit_ms=0.100 "
                "wait_ms=1.000 vb=%d total_ms=%.3f"
                % (t, i, draws, nb, gap))
    with open(os.path.join(leg, "frames.bin"), "wb") as fh:
        fh.write(bytes(out))
    with open(os.path.join(leg, "ps3base.log"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def sess(name, ka, kb, mode="log", trunc_a=False):
    root = os.path.join(tmp, name)
    os.makedirs(root)
    write_leg(root, "A", ka, mode, truncated=trunc_a)
    write_leg(root, "B", kb, mode, truncated=trunc_a)
    return root


sess("bonne1", "clean", "clean")
sess("bonne2", "clean", "clean")
sess("moyenne", "clean", "mid")
sess("mauvaise", "clean", "bad")
sess("tronquee", "clean", "clean", trunc_a=True)
sess("gap", "clean", "clean", mode="gap")
print("fixtures OK")
PYEOF
[ $? -eq 0 ] || { echo "génération des fixtures impossible" >&2; exit 1; }

run() { # $1=sortie-json-ou-vide, reste=args -> rc ; sortie dans $TMPD/out.txt
    local js="$1"; shift
    if [ -n "$js" ]; then
        timeout 900 "$TOOL" "$@" --json >"$TMPD/out.txt" 2>&1
    else
        timeout 900 "$TOOL" "$@" >"$TMPD/out.txt" 2>&1
    fi
    return $?
}
has() { grep -qF "$2" "$TMPD/out.txt"; }
tailof() { tail -c 400 "$TMPD/out.txt"; }

# 1. deux bonnes -> JALON ATTEINT rc=0
run "" "$TMPD/bonne1" "$TMPD/bonne2"; rc=$?
{ [ $rc -eq 0 ]; }; check "bonne+bonne rc=0" $? "$(tailof x)"
has x "JALON ATTEINT"; check "bonne+bonne verdict" $? "$(tailof x)"
has x "fenêtre   : exploitable"; check "bonne+bonne fenêtre OK affichée" $? "$(tailof x)"
has x "primaire  : apparié"; check "bonne+bonne primaire apparié" $? ""

# 2. une bonne + une mauvaise -> À CONFIRMER rc=1
run "" "$TMPD/bonne1" "$TMPD/mauvaise"; rc=$?
{ [ $rc -eq 1 ]; }; check "bonne+mauvaise rc=1" $? "$(tailof x)"
has x "À CONFIRMER"; check "bonne+mauvaise verdict" $? "$(tailof x)"

# 3. fenêtre KO -> INVALIDE rc=2
run "" "$TMPD/bonne1" "$TMPD/tronquee"; rc=$?
{ [ $rc -eq 2 ]; }; check "fenêtre KO rc=2" $? "$(tailof x)"
has x "INVALIDE"; check "fenêtre KO verdict" $? "$(tailof x)"
has x "fenêtre non exploitable"; check "fenêtre KO raison" $? "$(tailof x)"

# 4. deux mauvaises -> NON ATTEINT rc=1
run "" "$TMPD/mauvaise" "$TMPD/mauvaise"; rc=$?
{ [ $rc -eq 1 ]; }; check "mauvaise+mauvaise rc=1" $? "$(tailof x)"
has x "NON ATTEINT"; check "mauvaise+mauvaise verdict" $? "$(tailof x)"

# 5. sources ≠ (log exacte vs gap estimée) -> INVALIDE rc=2
run "" "$TMPD/bonne1" "$TMPD/gap"; rc=$?
{ [ $rc -eq 2 ]; }; check "sources ≠ rc=2" $? "$(tailof x)"
has x "INVALIDE"; check "sources ≠ verdict" $? "$(tailof x)"

# 6. --json : verdict + sessions + primaire
run j "$TMPD/bonne1" "$TMPD/bonne2"; rc=$?
"$PY" - "$TMPD/out.txt" "$rc" <<'PYEOF'
import json, sys
ok = True
try:
    d = json.load(open(sys.argv[1], encoding="utf-8"))
    ok = (d["verdict"] == "JALON ATTEINT" and d["code_retour"] == 0
          and int(sys.argv[2]) == 0
          and len(d["sessions"]) == 2
          and all(s["bonne"] and s["valide"] and s["primaire"] == "apparie"
                  and s["candidat"] == "B" for s in d["sessions"]))
except Exception as exc:
    ok = False
    print("json: %s" % exc, file=sys.stderr)
sys.exit(0 if ok else 1)
PYEOF
check "json JALON ATTEINT structuré" $? "$(tailof x)"

# 7. usage : une seule session -> rc=2, sans traceback
run "" "$TMPD/bonne1"; rc=$?
{ [ $rc -eq 2 ]; }; check "une session rc=2" $? "$(tailof x)"
has x "Traceback"; [ $? -ne 0 ]; check "usage sans traceback" $? ""

# 8. session absente -> rc=2
run "" "$TMPD/bonne1" "$TMPD/absente"; rc=$?
{ [ $rc -eq 2 ]; }; check "session absente rc=2" $? "$(tailof x)"

# 9. seuil par défaut 20 % : moyenne (≈12 %) + bonne (≈4 %) -> JALON ATTEINT rc=0
#    (à l'ancien seuil 5 %, la moyenne échouerait -> À CONFIRMER : discriminant)
run "" "$TMPD/bonne1" "$TMPD/moyenne"; rc=$?
{ [ $rc -eq 0 ]; }; check "seuil 20% bonne+moyenne rc=0" $? "$(tailof x)"
has x "JALON ATTEINT"; check "seuil 20% bonne+moyenne verdict" $? "$(tailof x)"
has x "≤ 20 %"; check "seuil 20% affiche" $? ""

# 10. --seuil-pct-ge3 5 : moyenne (>5 %) -> NON ATTEINT rc=1 (à seuil 5, rien ne passe)
run "" "$TMPD/moyenne" "$TMPD/moyenne" --seuil-pct-ge3 5; rc=$?
{ [ $rc -eq 1 ]; }; check "seuil 5% moyenne+moyenne rc=1" $? "$(tailof x)"
has x "NON ATTEINT"; check "seuil 5% moyenne+moyenne verdict" $? "$(tailof x)"
has x "≤ 5 %"; check "seuil 5% affiche" $? ""

echo "$CASES cas, $FAILS échec(s)"
[ "$FAILS" -eq 0 ]
